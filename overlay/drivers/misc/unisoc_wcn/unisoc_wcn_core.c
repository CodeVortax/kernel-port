// SPDX-License-Identifier: GPL-2.0-only
/*
 * Open Unisoc Marlin3 Lite WCN service core (SDIO packet transport).
 *
 * This is the next stage after unisoc_wcn_boot.c: once the boot driver has
 * uploaded the Cortex-M firmware and observed the CALI/ready handshake, it
 * attaches this core.  The core owns the function-1 packet-mode window, the
 * SDIO wakeup GPIO interrupt, the function-0 public-interrupt register pair
 * and the logical channel/mbuf API that the WLAN (and later BT/GNSS) service
 * driver registers against.
 *
 * The on-wire framing is the public packet header used by the vendor SDIO
 * HAL (GPL-2.0):
 *
 *   [struct bus_puh_t][payload][padding to 4 bytes] ... [EOF puh]
 *
 * TX packets are padded to the 840-byte SDIO block size.  RX reads start at
 * 1680 bytes; the last 8 bytes of each transfer are the next transfer size
 * and valid payload length supplied by the firmware.  This implementation is
 * intentionally a compact, reviewable core rather than a copy of the ~1 MB
 * vendor BSP.  It is gated by unisoc_wcn_core.enable=1 and defaults to off,
 * so firmware readback/probe images keep their previous behaviour.
 */

#include <linux/atomic.h>
#include <linux/bits.h>
#include <linux/device.h>
#include <linux/errno.h>
#include <linux/gfp.h>
#include <linux/interrupt.h>
#include <linux/kernel.h>
#include <linux/list.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <linux/types.h>
#include <linux/unaligned.h>
#include <linux/workqueue.h>

#include "unisoc_wcn_core.h"

#define WCN_CORE_DRV_NAME "unisoc-wcn-core"

#define WCN_CORE_RX_DEFAULT_LEN (2u * UNISOC_WCN_SDIO_BLOCK_SIZE)
#define WCN_CORE_RX_MAX_LEN (100u * 2048u)
#define WCN_CORE_RX_FALLBACK_LEN (64u * 1024u)
#define WCN_CORE_TX_MAX_LEN (100u * 2048u)
#define WCN_CORE_MAX_MBUF_LEN \
	(UNISOC_WCN_SDIO_MAX_PACKET_SIZE - sizeof(struct bus_puh_t))
#define WCN_CORE_MAX_RX_LOOPS 64u
#define WCN_CORE_MAX_CHAIN 100u

static bool enable;
module_param(enable, bool, 0444);
MODULE_PARM_DESC(enable,
		 "Attach the open WCN core packet transport after boot completes (default off)");

struct wcn_chn_pool {
	spinlock_t lock;
	struct mbuf_t *free_head;
	void *mem;
	unsigned int total;
	unsigned int free;
};

struct wcn_chn_slot {
	struct mutex cb_lock;
	struct mchn_ops_t *ops;
	struct wcn_chn_pool pool;
};

struct wcn_tx_batch {
	struct list_head list;
	int channel;
	struct mbuf_t *head;
	struct mbuf_t *tail;
	int num;
};

struct wcn_core_dev {
	bool attached;
	struct device *dev;

	struct wcn_chn_slot channels[UNISOC_WCN_CHN_MAX];

	spinlock_t tx_lock;
	struct list_head tx_pending;
	struct work_struct tx_work;
	struct mutex tx_io_lock;

	struct work_struct rx_work;
	void *rx_buf;
	size_t rx_buf_size;
	size_t rx_len;

	struct work_struct pub_work;

	unsigned int wake_irq;
	unsigned int pub_irq;
	bool wake_irq_requested;
	bool pub_irq_requested;
	atomic_t wake_irq_off;
	atomic_t pub_irq_off;

	spinlock_t pub_cb_lock;
	void (*pub_cb[UNISOC_WCN_PUB_INT_MAX])(void);

	unsigned long tx_packets;
	unsigned long rx_packets;
	unsigned long tx_errors;
	unsigned long rx_errors;
};

static struct wcn_core_dev wcn_core;
static u32 wcn_core_attach_generation;
static DEFINE_MUTEX(wcn_core_lifecycle_lock);

static bool wcn_core_is_attached(void)
{
	return READ_ONCE(wcn_core.attached);
}

static void wcn_pool_cleanup(struct wcn_chn_pool *pool)
{
	void *mem = NULL;
	unsigned long flags;

	spin_lock_irqsave(&pool->lock, flags);
	mem = pool->mem;
	pool->mem = NULL;
	pool->free_head = NULL;
	pool->total = 0;
	pool->free = 0;
	spin_unlock_irqrestore(&pool->lock, flags);
	kfree(mem);
}

static int wcn_pool_init(struct wcn_chn_pool *pool, unsigned int count)
{
	struct mbuf_t *mbuf;
	void *mem;
	unsigned int i;

	if (!count)
		return 0;

	mem = kzalloc(sizeof(*mbuf) * count, GFP_KERNEL);
	if (!mem)
		return -ENOMEM;

	spin_lock_init(&pool->lock);
	pool->mem = mem;
	pool->total = count;
	pool->free = count;
	pool->free_head = mem;
	for (i = 0; i < count; i++) {
		mbuf = (struct mbuf_t *)mem + i;
		mbuf->seq = i;
		mbuf->buf = (unsigned char *)(mbuf + 1);
		mbuf->len = 0;
		mbuf->next = (i + 1 < count) ? (mbuf + 1) : NULL;
	}
	return 0;
}

static int wcn_pool_alloc(struct wcn_chn_pool *pool, struct mbuf_t **head,
			  struct mbuf_t **tail, int *num)
{
	struct mbuf_t *mbuf;
	unsigned long flags;
	int count;
	int i;

	if (!head || !tail || !num || *num <= 0)
		return -EINVAL;

	spin_lock_irqsave(&pool->lock, flags);
	if (!pool->mem || !pool->free_head || pool->free == 0) {
		*head = NULL;
		*tail = NULL;
		*num = 0;
		spin_unlock_irqrestore(&pool->lock, flags);
		return -1;
	}

	count = min_t(int, *num, pool->free);
	*head = pool->free_head;
	mbuf = pool->free_head;
	for (i = 1; i < count; i++)
		mbuf = mbuf->next;
	*tail = mbuf;
	pool->free_head = mbuf->next;
	mbuf->next = NULL;
	pool->free -= count;
	*num = count;
	spin_unlock_irqrestore(&pool->lock, flags);
	return 0;
}

static int wcn_pool_free(struct wcn_chn_pool *pool, struct mbuf_t *head,
			 struct mbuf_t *tail, int num)
{
	unsigned long flags;

	if (!head || !tail || num <= 0)
		return -EINVAL;

	spin_lock_irqsave(&pool->lock, flags);
	if (!pool->mem) {
		spin_unlock_irqrestore(&pool->lock, flags);
		return -ENODEV;
	}
	tail->next = pool->free_head;
	pool->free_head = head;
	pool->free += num;
	spin_unlock_irqrestore(&pool->lock, flags);
	return 0;
}

static void wcn_rx_free_list(struct mbuf_t *head, int num)
{
	struct mbuf_t *mbuf = head;
	struct mbuf_t *next;
	int i;

	for (i = 0; i < num && mbuf; i++) {
		next = mbuf->next;
		if (mbuf->buf)
			put_page(virt_to_head_page(mbuf->buf));
		kfree(mbuf);
		mbuf = next;
	}
}

static int wcn_call_pop(int chn, struct mbuf_t *head, struct mbuf_t *tail,
			int num)
{
	struct wcn_chn_slot *slot = &wcn_core.channels[chn];
	struct mchn_ops_t *ops;
	int ret = -ENODEV;

	mutex_lock(&slot->cb_lock);
	ops = slot->ops;
	if (ops && ops->pop_link)
		ret = ops->pop_link(chn, head, tail, num);
	mutex_unlock(&slot->cb_lock);
	return ret;
}

static int wcn_check_chain(struct mbuf_t *head, struct mbuf_t *tail, int num)
{
	struct mbuf_t *mbuf = head;
	int i;

	if (!head || !tail || num <= 0 || num > (int)WCN_CORE_MAX_CHAIN)
		return -EINVAL;

	for (i = 0; i < num; i++) {
		if (!mbuf)
			return -EINVAL;
		if (!mbuf->buf)
			return -EINVAL;
		if (i == num - 1 && mbuf != tail)
			return -EINVAL;
		mbuf = mbuf->next;
	}
	return 0;
}

static int wcn_pack_tx(int chn, struct mbuf_t *head, int num, u8 **out_buf,
		       size_t *out_len)
{
	struct bus_puh_t hdr;
	struct bus_puh_t eof;
	struct mbuf_t *mbuf = head;
	size_t total = sizeof(eof);
	unsigned int i;
	unsigned char *buf;
	size_t off = 0;
	int ret = 0;

	for (i = 0; i < (unsigned int)num; i++) {
		if (!mbuf || !mbuf->buf)
			return -EINVAL;
		if (!mbuf->len || mbuf->len > WCN_CORE_MAX_MBUF_LEN)
			return -EINVAL;
		total += sizeof(hdr) + ALIGN((unsigned int)mbuf->len, 4u);
		if (total > WCN_CORE_TX_MAX_LEN)
			return -E2BIG;
		mbuf = mbuf->next;
	}
	total = ALIGN(total, UNISOC_WCN_SDIO_BLOCK_SIZE);
	if (total > WCN_CORE_TX_MAX_LEN)
		return -E2BIG;

	buf = kzalloc(total, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;

	mbuf = head;
	for (i = 0; i < (unsigned int)num; i++) {
		unsigned int payload = mbuf->len;

		memset(&hdr, 0, sizeof(hdr));
		hdr.type = 0;
		hdr.subtype = chn;
		hdr.len = payload;
		hdr.eof = 0;
		hdr.check_sum = 0;
		hdr.pad = 0;

		memcpy(buf + off, &hdr, sizeof(hdr));
		memcpy(buf + off + sizeof(hdr), mbuf->buf + sizeof(hdr),
		       payload);
		off += sizeof(hdr) + ALIGN(payload, 4u);
		mbuf = mbuf->next;
	}

	memset(&eof, 0, sizeof(eof));
	eof.eof = 1;
	eof.type = 0;
	eof.subtype = 0;
	eof.len = 0;
	memcpy(buf + off, &eof, sizeof(eof));

	*out_buf = buf;
	*out_len = total;
	return ret;
}

static int wcn_write_tx_batch(int chn, struct mbuf_t *head, int num)
{
	unsigned char *packed = NULL;
	size_t packed_len = 0;
	int ret;

	ret = wcn_pack_tx(chn, head, num, &packed, &packed_len);
	if (ret) {
		wcn_core.tx_errors++;
		return ret;
	}

	mutex_lock(&wcn_core.tx_io_lock);
	ret = unisoc_wcn_transport_pkt_write(packed, packed_len);
	mutex_unlock(&wcn_core.tx_io_lock);
	kfree(packed);

	if (!ret)
		wcn_core.tx_packets++;
	else
		wcn_core.tx_errors++;
	return ret;
}

static void wcn_tx_work(struct work_struct *work)
{
	struct wcn_tx_batch *batch;
	struct mbuf_t *head;
	struct mbuf_t *tail;
	unsigned long flags;
	int chn, num, ret;

	for (;;) {
		spin_lock_irqsave(&wcn_core.tx_lock, flags);
		if (list_empty(&wcn_core.tx_pending)) {
			spin_unlock_irqrestore(&wcn_core.tx_lock, flags);
			break;
		}
		batch = list_first_entry(&wcn_core.tx_pending,
					 struct wcn_tx_batch, list);
		list_del(&batch->list);
		spin_unlock_irqrestore(&wcn_core.tx_lock, flags);

		chn = batch->channel;
		head = batch->head;
		tail = batch->tail;
		num = batch->num;

		if (!wcn_core_is_attached()) {
			kfree(batch);
			continue;
		}

		ret = wcn_write_tx_batch(chn, head, num);
		if (ret)
			dev_warn_ratelimited(wcn_core.dev,
					     "TX channel %d (%d pkts) failed: %d\n",
					     chn, num, ret);
		/*
		 * Async senders have already returned success, so hand the
		 * mbufs back even on a transport error; otherwise the WLAN
		 * tx queue would never make progress.
		 */
		if (wcn_call_pop(chn, head, tail, num))
			dev_dbg_ratelimited(wcn_core.dev,
					    "TX pop channel %d had no handler\n",
					    chn);
		kfree(batch);
		cond_resched();
	}
}

static int wcn_next_rx_len(unsigned int dtbs, size_t max_len)
{
	unsigned int off;
	unsigned int len;

	if (!dtbs)
		len = WCN_CORE_RX_DEFAULT_LEN;
	else {
		off = (dtbs >> 10) + 1;
		len = ALIGN(dtbs + 8 * off + 64,
			    UNISOC_WCN_SDIO_BLOCK_SIZE);
	}
	if (len > max_len)
		len = max_len;
	if (len < sizeof(u32) * 2)
		len = ALIGN(sizeof(u32) * 2, 4u);
	return (int)len;
}

struct wcn_rx_acc {
	struct mbuf_t *head;
	struct mbuf_t *tail;
	int num;
};

static void wcn_rx_dispatch(struct wcn_rx_acc *acc)
{
	struct mchn_ops_t *ops;
	struct wcn_chn_slot *slot;
	int ch;
	int ret;

	for (ch = UNISOC_WCN_SDIO_TX_CHANNELS;
	     ch < (int)UNISOC_WCN_SDIO_CHANNELS; ch++) {
		if (!acc[ch].num)
			continue;
		slot = &wcn_core.channels[ch];
		mutex_lock(&slot->cb_lock);
		ops = slot->ops;
		if (ops && ops->pop_link)
			ret = ops->pop_link(ch, acc[ch].head, acc[ch].tail,
					    acc[ch].num);
		else
			ret = -ENODEV;
		mutex_unlock(&slot->cb_lock);
		if (ret) {
			wcn_rx_free_list(acc[ch].head, acc[ch].num);
			wcn_core.rx_errors++;
		}
		memset(&acc[ch], 0, sizeof(acc[ch]));
	}
}

static void wcn_rx_parse(struct wcn_rx_acc *acc, unsigned char *buf,
			 unsigned int read_len, unsigned int valid_len)
{
	struct bus_puh_t hdr;
	struct mbuf_t *mbuf;
	struct page *page;
	unsigned char *dst;
	unsigned int end = read_len - sizeof(u32) * 2;
	unsigned int off = 0;
	unsigned int parse_len = 0;

	if (valid_len > end)
		valid_len = end;

	while (parse_len < valid_len && off + sizeof(hdr) <= end) {
		unsigned int payload_len;
		unsigned int step;
		int ch;

		memcpy(&hdr, buf + off, sizeof(hdr));
		if (hdr.eof)
			break;

		if (hdr.type == 0xf) {
			step = sizeof(hdr) + ALIGN((unsigned int)hdr.len, 4u);
			if (off + step > end)
				break;
			off += step;
			continue;
		}

		parse_len += hdr.len;
		payload_len = hdr.len;
		if (hdr.check_sum)
			payload_len += 2;
		step = sizeof(hdr) + ALIGN(payload_len, 4u);
		ch = UNISOC_WCN_SDIO_TX_CHANNELS + hdr.subtype;

		if (ch >= (int)UNISOC_WCN_SDIO_CHANNELS || !payload_len ||
		    payload_len > WCN_CORE_MAX_MBUF_LEN || off + step > end) {
			if (off + step > end)
				break;
			off += step;
			continue;
		}

		mbuf = kzalloc(sizeof(*mbuf), GFP_ATOMIC);
		page = alloc_page(GFP_ATOMIC);
		if (!mbuf || !page) {
			kfree(mbuf);
			if (page)
				put_page(page);
			wcn_core.rx_errors++;
			off += step;
			continue;
		}

		dst = page_address(page);
		memcpy(dst, buf + off, sizeof(hdr) + payload_len);
		/* Record the post-checksum length in the copy, matching HAL. */
		((struct bus_puh_t *)dst)->len = payload_len;
		mbuf->buf = dst;
		mbuf->len = payload_len;
		mbuf->next = NULL;

		if (!acc[ch].head)
			acc[ch].head = mbuf;
		else
			acc[ch].tail->next = mbuf;
		acc[ch].tail = mbuf;
		acc[ch].num++;
		off += step;
	}
}

static void wcn_rx_work(struct work_struct *work)
{
	struct wcn_rx_acc acc[UNISOC_WCN_CHN_MAX];
	unsigned int loops = 0;
	unsigned int rx_dtbs;
	unsigned int valid_len;
	int ret;

	for (;;) {
		if (!wcn_core_is_attached())
			return;

		memset(acc, 0, sizeof(acc));
		ret = unisoc_wcn_transport_pkt_read(wcn_core.rx_buf,
						    wcn_core.rx_len);
		if (ret) {
			wcn_core.rx_errors++;
			dev_warn_ratelimited(wcn_core.dev,
					     "RX read of %zu bytes failed: %d\n",
					     wcn_core.rx_len, ret);
			rx_dtbs = 0;
			wcn_core.rx_len = WCN_CORE_RX_DEFAULT_LEN;
			break;
		}

		if (wcn_core.rx_len < sizeof(u32) * 2)
			break;
		rx_dtbs = get_unaligned_le32(wcn_core.rx_buf +
					    wcn_core.rx_len - sizeof(u32));
		valid_len = get_unaligned_le32(wcn_core.rx_buf +
					      wcn_core.rx_len - sizeof(u32) * 2);
		wcn_rx_parse(acc, wcn_core.rx_buf, wcn_core.rx_len,
			     valid_len);
		wcn_rx_dispatch(acc);
		wcn_core.rx_packets++;

		wcn_core.rx_len = wcn_next_rx_len(rx_dtbs,
						  wcn_core.rx_buf_size);
		if (!rx_dtbs)
			break;
		if (++loops >= WCN_CORE_MAX_RX_LOOPS) {
			/* Keep the IRQ masked until the backlog is drained. */
			queue_work(system_wq, &wcn_core.rx_work);
			return;
		}
	}

	if (wcn_core_is_attached() &&
	    atomic_xchg(&wcn_core.wake_irq_off, 0))
		enable_irq(wcn_core.wake_irq);
}

static irqreturn_t wcn_wake_isr(int irq, void *data)
{
	if (!wcn_core_is_attached())
		return IRQ_NONE;

	if (atomic_cmpxchg(&wcn_core.wake_irq_off, 0, 1) == 0) {
		disable_irq_nosync(irq);
		schedule_work(&wcn_core.rx_work);
	}
	return IRQ_HANDLED;
}

static void wcn_pub_work(struct work_struct *work)
{
	void (*callbacks[UNISOC_WCN_PUB_INT_MAX])(void);
	unsigned long flags;
	u8 status = 0;
	int ret;
	unsigned int bit;

	if (!wcn_core_is_attached())
		return;

	ret = unisoc_wcn_transport_aon_readb(UNISOC_WCN_AON_PUB_INT_STS0,
					     &status);
	if (ret) {
		dev_warn_ratelimited(wcn_core.dev,
				     "PUB_INT_STS0 read failed: %d\n", ret);
	} else {
		/* Clear all latched status bits before running callbacks. */
		ret = unisoc_wcn_transport_aon_writeb(
			UNISOC_WCN_AON_PUB_INT_CLR0, status);
		if (ret)
			dev_warn_ratelimited(wcn_core.dev,
					     "PUB_INT_CLR0 write failed: %d\n",
					     ret);

		spin_lock_irqsave(&wcn_core.pub_cb_lock, flags);
		memcpy(callbacks, wcn_core.pub_cb, sizeof(callbacks));
		spin_unlock_irqrestore(&wcn_core.pub_cb_lock, flags);

		for (bit = 0; bit < UNISOC_WCN_PUB_INT_MAX; bit++) {
			if ((status & BIT(bit)) && callbacks[bit])
				callbacks[bit]();
		}
	}

	if (wcn_core_is_attached() &&
	    atomic_xchg(&wcn_core.pub_irq_off, 0))
		enable_irq(wcn_core.pub_irq);
}

static irqreturn_t wcn_pub_isr(int irq, void *data)
{
	if (!wcn_core_is_attached())
		return IRQ_NONE;

	if (atomic_cmpxchg(&wcn_core.pub_irq_off, 0, 1) == 0) {
		disable_irq_nosync(irq);
		schedule_work(&wcn_core.pub_work);
	}
	return IRQ_HANDLED;
}

static void wcn_core_free_pending_tx(void)
{
	struct wcn_tx_batch *batch;
	struct wcn_tx_batch *tmp;
	unsigned long flags;

	spin_lock_irqsave(&wcn_core.tx_lock, flags);
	list_for_each_entry_safe(batch, tmp, &wcn_core.tx_pending, list) {
		list_del(&batch->list);
		kfree(batch);
	}
	spin_unlock_irqrestore(&wcn_core.tx_lock, flags);
}

bool unisoc_wcn_core_is_attached(void)
{
	return wcn_core_is_attached();
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_is_attached);

bool unisoc_wcn_core_is_enabled(void)
{
	return READ_ONCE(enable);
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_is_enabled);

u32 unisoc_wcn_core_attach_generation(void)
{
	return READ_ONCE(wcn_core_attach_generation);
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_attach_generation);

int unisoc_wcn_core_attach(struct device *dev)
{
	u8 val = 0;
	int ret;

	if (!enable) {
		dev_info(dev,
			 "open WCN core transport disabled (unisoc_wcn_core.enable=0)\n");
		return 0;
	}

	mutex_lock(&wcn_core_lifecycle_lock);
	if (wcn_core.attached) {
		mutex_unlock(&wcn_core_lifecycle_lock);
		return -EBUSY;
	}
	if (!unisoc_wcn_transport_is_ready()) {
		mutex_unlock(&wcn_core_lifecycle_lock);
		return -ENODEV;
	}

	memset(&wcn_core, 0, sizeof(wcn_core));
	wcn_core.dev = dev;
	spin_lock_init(&wcn_core.tx_lock);
	INIT_LIST_HEAD(&wcn_core.tx_pending);
	INIT_WORK(&wcn_core.tx_work, wcn_tx_work);
	INIT_WORK(&wcn_core.rx_work, wcn_rx_work);
	INIT_WORK(&wcn_core.pub_work, wcn_pub_work);
	mutex_init(&wcn_core.tx_io_lock);
	spin_lock_init(&wcn_core.pub_cb_lock);
	atomic_set(&wcn_core.wake_irq_off, 0);
	atomic_set(&wcn_core.pub_irq_off, 0);
	{
		unsigned int i;

		for (i = 0; i < UNISOC_WCN_CHN_MAX; i++) {
			mutex_init(&wcn_core.channels[i].cb_lock);
			spin_lock_init(&wcn_core.channels[i].pool.lock);
		}
	}

	wcn_core.rx_buf_size = WCN_CORE_RX_MAX_LEN;
	wcn_core.rx_buf = kmalloc(wcn_core.rx_buf_size, GFP_KERNEL);
	if (!wcn_core.rx_buf) {
		wcn_core.rx_buf_size = WCN_CORE_RX_FALLBACK_LEN;
		wcn_core.rx_buf = kmalloc(wcn_core.rx_buf_size, GFP_KERNEL);
	}
	if (!wcn_core.rx_buf) {
		ret = -ENOMEM;
		goto err_out;
	}
	wcn_core.rx_len = WCN_CORE_RX_DEFAULT_LEN;

	ret = unisoc_wcn_transport_get_irqs(&wcn_core.wake_irq,
					    &wcn_core.pub_irq);
	if (ret) {
		dev_err(dev, "WCN IRQ GPIO lookup failed: %d\n", ret);
		goto err_out;
	}

	/* Enable the slave de-interrupt line in function-0 FBR 0x1ca. */
	ret = unisoc_wcn_transport_aon_readb(UNISOC_WCN_FBR_DEINT_EN, &val);
	if (!ret)
		ret = unisoc_wcn_transport_aon_writeb(
			UNISOC_WCN_FBR_DEINT_EN,
			val | UNISOC_WCN_DEINT_ENABLE);
	if (ret) {
		dev_err(dev,
			"failed to enable function-0 de-interrupt (0x%x): %d\n",
			UNISOC_WCN_FBR_DEINT_EN, ret);
		goto err_out;
	}

	/* A new attachment starts a new firmware/service session. */
	WRITE_ONCE(wcn_core_attach_generation,
		   READ_ONCE(wcn_core_attach_generation) + 1);
	wcn_core.attached = true;

	ret = request_irq(wcn_core.wake_irq, wcn_wake_isr,
			  IRQF_TRIGGER_HIGH | IRQF_NO_SUSPEND,
			  "unisoc-wcn-wake", &wcn_core);
	if (ret) {
		dev_err(dev, "request wake IRQ %u failed: %d\n",
			wcn_core.wake_irq, ret);
		goto err_out;
	}
	wcn_core.wake_irq_requested = true;

	ret = request_irq(wcn_core.pub_irq, wcn_pub_isr,
			  IRQF_TRIGGER_HIGH | IRQF_NO_SUSPEND,
			  "unisoc-wcn-pub", &wcn_core);
	if (ret) {
		dev_err(dev, "request public IRQ %u failed: %d\n",
			wcn_core.pub_irq, ret);
		goto err_out;
	}
	wcn_core.pub_irq_requested = true;
	mutex_unlock(&wcn_core_lifecycle_lock);

	dev_info(dev,
		 "open WCN core transport attached (wake irq %u, public irq %u, rx %zu bytes, deint 0x%02x)\n",
		 wcn_core.wake_irq, wcn_core.pub_irq, wcn_core.rx_buf_size,
		 val | UNISOC_WCN_DEINT_ENABLE);
	return 0;

err_out:
	wcn_core.attached = false;
	cancel_work_sync(&wcn_core.tx_work);
	cancel_work_sync(&wcn_core.rx_work);
	cancel_work_sync(&wcn_core.pub_work);
	if (wcn_core.wake_irq_requested) {
		if (atomic_xchg(&wcn_core.wake_irq_off, 0))
			enable_irq(wcn_core.wake_irq);
		free_irq(wcn_core.wake_irq, &wcn_core);
		wcn_core.wake_irq_requested = false;
	}
	if (wcn_core.pub_irq_requested) {
		if (atomic_xchg(&wcn_core.pub_irq_off, 0))
			enable_irq(wcn_core.pub_irq);
		free_irq(wcn_core.pub_irq, &wcn_core);
		wcn_core.pub_irq_requested = false;
	}
	kfree(wcn_core.rx_buf);
	wcn_core.rx_buf = NULL;
	wcn_core.rx_buf_size = 0;
	wcn_core.dev = NULL;
	mutex_unlock(&wcn_core_lifecycle_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_attach);

void unisoc_wcn_core_detach(void)
{
	unsigned int i;

	mutex_lock(&wcn_core_lifecycle_lock);
	if (!wcn_core.attached) {
		mutex_unlock(&wcn_core_lifecycle_lock);
		return;
	}

	wcn_core.attached = false;

	cancel_work_sync(&wcn_core.tx_work);
	cancel_work_sync(&wcn_core.rx_work);
	cancel_work_sync(&wcn_core.pub_work);

	/* IRQ handlers may have disabled the lines; restore the count. */
	if (wcn_core.wake_irq_requested &&
	    atomic_xchg(&wcn_core.wake_irq_off, 0))
		enable_irq(wcn_core.wake_irq);
	if (wcn_core.pub_irq_requested &&
	    atomic_xchg(&wcn_core.pub_irq_off, 0))
		enable_irq(wcn_core.pub_irq);

	if (wcn_core.pub_irq_requested) {
		free_irq(wcn_core.pub_irq, &wcn_core);
		wcn_core.pub_irq_requested = false;
	}
	if (wcn_core.wake_irq_requested) {
		free_irq(wcn_core.wake_irq, &wcn_core);
		wcn_core.wake_irq_requested = false;
	}

	wcn_core_free_pending_tx();
	kfree(wcn_core.rx_buf);
	wcn_core.rx_buf = NULL;
	wcn_core.rx_buf_size = 0;

	for (i = 0; i < UNISOC_WCN_CHN_MAX; i++) {
		struct wcn_chn_slot *slot = &wcn_core.channels[i];

		mutex_lock(&slot->cb_lock);
		slot->ops = NULL;
		mutex_unlock(&slot->cb_lock);
		wcn_pool_cleanup(&slot->pool);
	}
	memset(&wcn_core.pub_cb, 0, sizeof(wcn_core.pub_cb));

	dev_info(wcn_core.dev, "open WCN core transport detached\n");
	wcn_core.dev = NULL;
	mutex_unlock(&wcn_core_lifecycle_lock);
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_detach);

int unisoc_wcn_core_register_channel(struct mchn_ops_t *ops)
{
	struct wcn_chn_slot *slot;
	int ret;

	if (!ops || ops->channel < 0 ||
	    ops->channel >= (int)UNISOC_WCN_SDIO_CHANNELS)
		return -EINVAL;
	if (!wcn_core_is_attached())
		return -ENODEV;
	if ((ops->channel < (int)UNISOC_WCN_SDIO_TX_CHANNELS &&
	     ops->inout != 1) ||
	    (ops->channel >= (int)UNISOC_WCN_SDIO_TX_CHANNELS &&
	     ops->inout != 0))
		return -EINVAL;

	slot = &wcn_core.channels[ops->channel];
	mutex_lock(&slot->cb_lock);
	if (slot->ops) {
		mutex_unlock(&slot->cb_lock);
		return -EBUSY;
	}
	if (ops->pool_size > 0) {
		ret = wcn_pool_init(&slot->pool, ops->pool_size);
		if (ret) {
			mutex_unlock(&slot->cb_lock);
			return ret;
		}
	}
	slot->ops = ops;
	mutex_unlock(&slot->cb_lock);
	return 0;
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_register_channel);

int unisoc_wcn_core_unregister_channel(struct mchn_ops_t *ops)
{
	struct wcn_chn_slot *slot;

	if (!ops || ops->channel < 0 ||
	    ops->channel >= (int)UNISOC_WCN_SDIO_CHANNELS)
		return -EINVAL;

	slot = &wcn_core.channels[ops->channel];
	mutex_lock(&slot->cb_lock);
	if (!slot->ops) {
		mutex_unlock(&slot->cb_lock);
		return -ENODEV;
	}
	slot->ops = NULL;
	mutex_unlock(&slot->cb_lock);
	wcn_pool_cleanup(&slot->pool);
	return 0;
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_unregister_channel);

int unisoc_wcn_core_alloc_mbuf(int chn, struct mbuf_t **head,
			       struct mbuf_t **tail, int *num)
{
	if (chn < 0 || chn >= (int)UNISOC_WCN_SDIO_TX_CHANNELS || !head ||
	    !tail || !num)
		return -EINVAL;
	if (!wcn_core_is_attached())
		return -ENODEV;
	return wcn_pool_alloc(&wcn_core.channels[chn].pool, head, tail, num);
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_alloc_mbuf);

int unisoc_wcn_core_free_mbuf(int chn, struct mbuf_t *head,
			      struct mbuf_t *tail, int num)
{
	if (chn < 0 || chn >= (int)UNISOC_WCN_SDIO_TX_CHANNELS)
		return -EINVAL;
	return wcn_pool_free(&wcn_core.channels[chn].pool, head, tail, num);
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_free_mbuf);

int unisoc_wcn_core_push_list(int chn, struct mbuf_t *head,
			      struct mbuf_t *tail, int num)
{
	struct wcn_tx_batch *batch;
	unsigned long flags;
	int ret;

	if (chn < 0 || chn >= (int)UNISOC_WCN_SDIO_CHANNELS)
		return -EINVAL;
	if (!wcn_core_is_attached())
		return -ENODEV;

	if (chn >= (int)UNISOC_WCN_SDIO_TX_CHANNELS) {
		if (!head || !tail || num <= 0)
			return -EINVAL;
		wcn_rx_free_list(head, num);
		return 0;
	}

	ret = wcn_check_chain(head, tail, num);
	if (ret)
		return ret;

	batch = kzalloc(sizeof(*batch), GFP_ATOMIC);
	if (!batch)
		return -ENOMEM;
	batch->channel = chn;
	batch->head = head;
	batch->tail = tail;
	batch->num = num;

	spin_lock_irqsave(&wcn_core.tx_lock, flags);
	list_add_tail(&batch->list, &wcn_core.tx_pending);
	spin_unlock_irqrestore(&wcn_core.tx_lock, flags);
	schedule_work(&wcn_core.tx_work);
	return 0;
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_push_list);

int unisoc_wcn_core_push_list_direct(int chn, struct mbuf_t *head,
				     struct mbuf_t *tail, int num)
{
	struct wcn_chn_slot *slot;
	int ret;

	if (chn < 0 || chn >= (int)UNISOC_WCN_SDIO_TX_CHANNELS)
		return -EINVAL;
	if (!wcn_core_is_attached())
		return -ENODEV;
	ret = wcn_check_chain(head, tail, num);
	if (ret)
		return ret;

	slot = &wcn_core.channels[chn];
	mutex_lock(&slot->cb_lock);
	if (!slot->ops) {
		mutex_unlock(&slot->cb_lock);
		return -ENODEV;
	}
	mutex_unlock(&slot->cb_lock);

	ret = wcn_write_tx_batch(chn, head, num);
	if (ret)
		return ret;
	wcn_call_pop(chn, head, tail, num);
	return 0;
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_push_list_direct);

int unisoc_wcn_core_register_pub_int_cb(unsigned int bit, void (*fn)(void))
{
	unsigned long flags;

	if (bit >= UNISOC_WCN_PUB_INT_MAX)
		return -EINVAL;
	spin_lock_irqsave(&wcn_core.pub_cb_lock, flags);
	wcn_core.pub_cb[bit] = fn;
	spin_unlock_irqrestore(&wcn_core.pub_cb_lock, flags);
	return 0;
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_register_pub_int_cb);

int unisoc_wcn_core_readl(u32 addr, u32 *val)
{
	if (!wcn_core_is_attached())
		return -ENODEV;
	return unisoc_wcn_transport_readl(addr, val);
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_readl);

int unisoc_wcn_core_writel(u32 addr, u32 val)
{
	if (!wcn_core_is_attached())
		return -ENODEV;
	return unisoc_wcn_transport_writel(addr, val);
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_writel);

int unisoc_wcn_core_dt_read(u32 addr, void *buf, size_t len)
{
	if (!wcn_core_is_attached())
		return -ENODEV;
	return unisoc_wcn_transport_dt_read(addr, buf, len);
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_dt_read);

int unisoc_wcn_core_dt_write(u32 addr, const void *buf, size_t len)
{
	if (!wcn_core_is_attached())
		return -ENODEV;
	return unisoc_wcn_transport_dt_write(addr, buf, len);
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_dt_write);

int unisoc_wcn_core_aon_readb(u32 addr, u8 *val)
{
	if (!wcn_core_is_attached())
		return -ENODEV;
	return unisoc_wcn_transport_aon_readb(addr, val);
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_aon_readb);

int unisoc_wcn_core_aon_writeb(u32 addr, u8 val)
{
	if (!wcn_core_is_attached())
		return -ENODEV;
	return unisoc_wcn_transport_aon_writeb(addr, val);
}
EXPORT_SYMBOL_GPL(unisoc_wcn_core_aon_writeb);

static int __init unisoc_wcn_core_init(void)
{
	pr_info("%s: open WCN core transport registered (enable=%d)\n",
		WCN_CORE_DRV_NAME, enable);
	return 0;
}
module_init(unisoc_wcn_core_init);

static void __exit unisoc_wcn_core_exit(void)
{
	unisoc_wcn_core_detach();
}
module_exit(unisoc_wcn_core_exit);

MODULE_DESCRIPTION("Open Unisoc Marlin3 Lite WCN core SDIO packet transport");
MODULE_LICENSE("GPL");
