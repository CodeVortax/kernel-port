// SPDX-License-Identifier: GPL-2.0-only
/*
 * Minimal Unisoc SIPC (smsg over mailbox) driver for UMS9230 (RMX3830 / Hulk).
 *
 * Adapted from vendor-kernel-5.15:
 *   drivers/unisoc_platform/modem/sipc/sipc.c
 *   drivers/unisoc_platform/modem/sipc/smsg.c
 *
 * Uses the standard Linux mailbox client API (pairs with unisoc-mailbox-r2)
 * and keeps all state per-device with devm_*.
 */

#include <linux/device.h>
#include <linux/errno.h>
#include <linux/export.h>
#include <linux/io.h>
#include <linux/jiffies.h>
#include <linux/mailbox_client.h>
#include <linux/mailbox_controller.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <linux/wait.h>

#include "unisoc_sipc.h"

struct unisoc_smsg_chan {
	bool open;
	wait_queue_head_t rxwait;
	struct mutex rxlock;
	spinlock_t cache_lock;
	u32 wrptr;
	u32 rdptr;
	struct unisoc_smsg caches[UNISOC_SMSG_CACHE_NR];
};

struct unisoc_sipc {
	struct device *dev;
	const char *name;
	u8 dst;

	struct mbox_client cl;
	struct mbox_chan *chan;

	struct unisoc_sipc_smem *smem;
	unsigned int smem_cnt;

	struct unisoc_smsg_chan *chans[SMSG_CH_NR];
	struct mutex chans_lock;
};

static struct unisoc_sipc *g_sipc_ipcs[SIPC_ID_NR];
static DEFINE_MUTEX(g_sipc_lock);

static struct unisoc_sipc *unisoc_sipc_get(u8 dst)
{
	struct unisoc_sipc *ipc;

	if (dst >= SIPC_ID_NR)
		return NULL;

	mutex_lock(&g_sipc_lock);
	ipc = g_sipc_ipcs[dst];
	mutex_unlock(&g_sipc_lock);

	return ipc;
}

static void unisoc_sipc_rx_enqueue(struct unisoc_sipc *ipc,
				   const struct unisoc_smsg *msg)
{
	struct unisoc_smsg_chan *ch;
	unsigned long flags;
	u32 next_wr;

	if (msg->channel >= SMSG_CH_NR)
		return;

	ch = READ_ONCE(ipc->chans[msg->channel]);
	if (!ch || !READ_ONCE(ch->open))
		return;

	spin_lock_irqsave(&ch->cache_lock, flags);
	next_wr = (ch->wrptr + 1) % UNISOC_SMSG_CACHE_NR;
	if (next_wr == ch->rdptr) {
		dev_warn_ratelimited(ipc->dev,
				     "rx cache full on dst %u ch %u\n",
				     ipc->dst, msg->channel);
		spin_unlock_irqrestore(&ch->cache_lock, flags);
		return;
	}
	ch->caches[ch->wrptr] = *msg;
	ch->wrptr = next_wr;
	spin_unlock_irqrestore(&ch->cache_lock, flags);

	wake_up_interruptible(&ch->rxwait);
}

static void unisoc_sipc_rx_callback(struct mbox_client *cl, void *message)
{
	struct unisoc_sipc *ipc = dev_get_drvdata(cl->dev);
	const u32 *words = message;
	struct unisoc_smsg msg;
	u64 raw;

	if (!ipc || !words)
		return;

	raw = ((u64)words[1] << 32) | words[0];
	if (!raw)
		return;

	memcpy(&msg, &raw, sizeof(msg));
	unisoc_sipc_rx_enqueue(ipc, &msg);
}

int unisoc_sipc_ch_open(u8 dst, u8 channel)
{
	struct unisoc_sipc *ipc = unisoc_sipc_get(dst);
	struct unisoc_smsg_chan *ch;

	if (!ipc || channel >= SMSG_CH_NR)
		return -ENODEV;

	mutex_lock(&ipc->chans_lock);
	ch = ipc->chans[channel];
	if (!ch) {
		ch = devm_kzalloc(ipc->dev, sizeof(*ch), GFP_KERNEL);
		if (!ch) {
			mutex_unlock(&ipc->chans_lock);
			return -ENOMEM;
		}
		init_waitqueue_head(&ch->rxwait);
		mutex_init(&ch->rxlock);
		spin_lock_init(&ch->cache_lock);
		ipc->chans[channel] = ch;
	}

	spin_lock(&ch->cache_lock);
	ch->wrptr = 0;
	ch->rdptr = 0;
	spin_unlock(&ch->cache_lock);
	WRITE_ONCE(ch->open, true);
	mutex_unlock(&ipc->chans_lock);

	return 0;
}
EXPORT_SYMBOL_GPL(unisoc_sipc_ch_open);

int unisoc_sipc_ch_close(u8 dst, u8 channel)
{
	struct unisoc_sipc *ipc = unisoc_sipc_get(dst);
	struct unisoc_smsg_chan *ch;

	if (!ipc || channel >= SMSG_CH_NR)
		return -ENODEV;

	mutex_lock(&ipc->chans_lock);
	ch = ipc->chans[channel];
	if (ch) {
		WRITE_ONCE(ch->open, false);
		wake_up_interruptible(&ch->rxwait);
	}
	mutex_unlock(&ipc->chans_lock);

	return 0;
}
EXPORT_SYMBOL_GPL(unisoc_sipc_ch_close);

int unisoc_sipc_send(u8 dst, const struct unisoc_smsg *msg, int timeout_ms)
{
	struct unisoc_sipc *ipc = unisoc_sipc_get(dst);
	u32 words[2];
	int ret;

	if (!ipc || !msg || !ipc->chan)
		return -ENODEV;

	memcpy(words, msg, sizeof(words));

	ret = mbox_send_message(ipc->chan, words);
	if (ret < 0)
		return ret;

	/*
	 * The controller uses the vendor txdone_irq=true model but completions
	 * are driven manually by the client.  With a timeout, mbox_flush()
	 * busy-waits for the hardware channel and calls mbox_chan_txdone() on
	 * success; otherwise complete the transaction right after queueing.
	 */
	if (timeout_ms > 0) {
		ret = mbox_flush(ipc->chan, timeout_ms);
		if (ret < 0)
			return ret;
	} else {
		mbox_chan_txdone(ipc->chan, 0);
	}

	return 0;
}
EXPORT_SYMBOL_GPL(unisoc_sipc_send);

int unisoc_sipc_recv(u8 dst, u8 channel, struct unisoc_smsg *msg, int timeout_ms)
{
	struct unisoc_sipc *ipc = unisoc_sipc_get(dst);
	struct unisoc_smsg_chan *ch;
	unsigned long flags;
	int ret = 0;

	if (!ipc || !msg || channel >= SMSG_CH_NR)
		return -ENODEV;

	ch = READ_ONCE(ipc->chans[channel]);
	if (!ch || !READ_ONCE(ch->open))
		return -EBADF;

	mutex_lock(&ch->rxlock);
	if (ch->rdptr == ch->wrptr) {
		if (timeout_ms == 0) {
			ret = -EAGAIN;
			goto out_unlock;
		}
		if (timeout_ms < 0) {
			ret = wait_event_interruptible(ch->rxwait,
						       ch->rdptr != ch->wrptr ||
						       !READ_ONCE(ch->open));
		} else {
			long j = wait_event_interruptible_timeout(
				ch->rxwait,
				ch->rdptr != ch->wrptr || !READ_ONCE(ch->open),
				msecs_to_jiffies(timeout_ms));
			if (j == 0)
				ret = -ETIMEDOUT;
			else if (j < 0)
				ret = (int)j;
		}
		if (ret)
			goto out_unlock;
		if (!READ_ONCE(ch->open)) {
			ret = -ENODEV;
			goto out_unlock;
		}
	}

	spin_lock_irqsave(&ch->cache_lock, flags);
	*msg = ch->caches[ch->rdptr];
	ch->rdptr = (ch->rdptr + 1) % UNISOC_SMSG_CACHE_NR;
	spin_unlock_irqrestore(&ch->cache_lock, flags);

out_unlock:
	mutex_unlock(&ch->rxlock);
	return ret;
}
EXPORT_SYMBOL_GPL(unisoc_sipc_recv);

static int unisoc_sipc_parse_smem(struct unisoc_sipc *ipc,
				  struct device_node *np)
{
	const __be32 *prop;
	int bytes, i, count;

	prop = of_get_property(np, "sprd,smem-info", &bytes);
	if (!prop || bytes < (int)(3 * sizeof(__be32)))
		return -ENODEV;

	count = bytes / (3 * sizeof(__be32));
	ipc->smem = devm_kcalloc(ipc->dev, count, sizeof(*ipc->smem), GFP_KERNEL);
	if (!ipc->smem)
		return -ENOMEM;

	for (i = 0; i < count; i++) {
		ipc->smem[i].base = be32_to_cpup(prop++);
		ipc->smem[i].dst_base = be32_to_cpup(prop++);
		ipc->smem[i].size = be32_to_cpup(prop++);
		dev_info(ipc->dev, "smem[%d]: base=0x%x dst=0x%x size=0x%x\n",
			 i, ipc->smem[i].base, ipc->smem[i].dst_base,
			 ipc->smem[i].size);
	}
	ipc->smem_cnt = count;

	return 0;
}

static void unisoc_sipc_release_chan(void *data)
{
	struct unisoc_sipc *ipc = data;

	mutex_lock(&g_sipc_lock);
	if (ipc->dst < SIPC_ID_NR && g_sipc_ipcs[ipc->dst] == ipc)
		g_sipc_ipcs[ipc->dst] = NULL;
	mutex_unlock(&g_sipc_lock);

	if (ipc->chan)
		mbox_free_channel(ipc->chan);
}

static int unisoc_sipc_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *np = dev->of_node;
	struct unisoc_sipc *ipc;
	u32 dst;
	int ret;

	ipc = devm_kzalloc(dev, sizeof(*ipc), GFP_KERNEL);
	if (!ipc)
		return -ENOMEM;

	ipc->dev = dev;
	mutex_init(&ipc->chans_lock);

	ret = of_property_read_string(np, "label", &ipc->name);
	if (ret)
		return dev_err_probe(dev, ret, "missing label property\n");

	ret = of_property_read_u32(np, "reg", &dst);
	if (ret || dst >= SIPC_ID_NR)
		return dev_err_probe(dev, ret ? ret : -EINVAL,
				     "invalid SIPC dst reg %u\n", dst);
	ipc->dst = (u8)dst;

	ret = unisoc_sipc_parse_smem(ipc, np);
	if (ret)
		return dev_err_probe(dev, ret, "failed to parse sprd,smem-info\n");

	platform_set_drvdata(pdev, ipc);

	ipc->cl.dev = dev;
	ipc->cl.rx_callback = unisoc_sipc_rx_callback;
	ipc->cl.tx_block = false;
	ipc->chan = mbox_request_channel(&ipc->cl, 0);
	if (IS_ERR(ipc->chan)) {
		ret = PTR_ERR(ipc->chan);
		ipc->chan = NULL;
		return dev_err_probe(dev, ret, "failed to request mbox chan\n");
	}

	ret = devm_add_action_or_reset(dev, unisoc_sipc_release_chan, ipc);
	if (ret)
		return ret;

	mutex_lock(&g_sipc_lock);
	if (g_sipc_ipcs[ipc->dst]) {
		mutex_unlock(&g_sipc_lock);
		return dev_err_probe(dev, -EBUSY,
				     "SIPC dst %u already registered\n",
				     ipc->dst);
	}
	g_sipc_ipcs[ipc->dst] = ipc;
	mutex_unlock(&g_sipc_lock);

	dev_info(dev, "SIPC '%s' ready (dst=%u, smem entries=%u)\n",
		 ipc->name, ipc->dst, ipc->smem_cnt);
	return 0;
}

static const struct of_device_id unisoc_sipc_of_match[] = {
	{ .compatible = "sprd,sipc" },
	{}
};
MODULE_DEVICE_TABLE(of, unisoc_sipc_of_match);

static struct platform_driver unisoc_sipc_driver = {
	.probe = unisoc_sipc_probe,
	.driver = {
		.name = "unisoc-sipc",
		.of_match_table = unisoc_sipc_of_match,
	},
};
module_platform_driver(unisoc_sipc_driver);

MODULE_AUTHOR("RMX3830 Linux 7.1 port");
MODULE_DESCRIPTION("Minimal Unisoc SIPC (smsg over mailbox) driver");
MODULE_LICENSE("GPL");
