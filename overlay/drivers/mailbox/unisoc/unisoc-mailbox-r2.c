// SPDX-License-Identifier: GPL-2.0-only
/*
 * Minimal Unisoc Mailbox R2 controller driver for UMS9230 (RMX3830 / Hulk).
 *
 * Adapted from vendor-kernel-5.15:
 *   drivers/unisoc_platform/modem/mailbox/unisoc-mailbox-hal.c
 *   drivers/unisoc_platform/modem/mailbox/unisoc-mailbox-phy-r2.c
 *
 * 5.15 -> 7.1 notes:
 *   - Drops the legacy CONFIG_DEBUG_FS chrdev (class_create(THIS_MODULE, ...))
 *     and global singletons in favor of per-device state and devm_*.
 *   - Uses devm_platform_ioremap_resource_byname() with graceful fallback to
 *     resource index so both DT styles work cleanly.
 */

#include <linux/bitops.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/jiffies.h>
#include <linux/kthread.h>
#include <linux/mailbox_controller.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/spinlock.h>
#include <linux/suspend.h>
#include <linux/wait.h>

#define SPRD_MBOX_ID			0x00
#define SPRD_MBOX_MSG_LOW		0x04
#define SPRD_MBOX_MSG_HIGH		0x08
#define SPRD_MBOX_TRIGGER		0x0c
#define SPRD_MBOX_FIFO_RST		0x10
#define SPRD_INBOX_FIFO_STS1		0x14
#define SPRD_OUTBOX_FIFO_STS1		0x14
#define SPRD_MBOX_IRQ_STS		0x18
#define SPRD_MBOX_IRQ_MSK		0x1c
#define SPRD_MBOX_LOCK			0x20
#define SPRD_INBOX_FIFO_STS2		0x24
#define SPRD_OUTBOX_FIFO_DEPTH		0x24
#define SPRD_OUTBOX_FIFO_STS2		0x28
#define SPRD_MBOX_VERSION		0x08

#define SPRD_INBOX_FIFO_RST_ALL		GENMASK(31, 0)
#define SPRD_INBOX_FIFO_RECV_SHIFT	16
#define SPRD_INBOX_FIFO_DELIVER_MASK	GENMASK(15, 0)
#define SPRD_INBOX_FIFO_BLOCK_MASK	GENMASK(15, 0)

#define SPRD_OUTBOX_FIFO_FULL		BIT(2)
#define SPRD_OUTBOX_FIFO_WR_SHIFT	16
#define SPRD_OUTBOX_FIFO_RD_SHIFT	24
#define SPRD_OUTBOX_FIFO_POS_MASK	GENMASK(7, 0)

#define SPRD_OUTBOX_SCR_FIFO_WR_IRQ	GENMASK(16, 0)
#define SPRD_INBOX_SCR_FIFO_IRQ		BIT(0)

#define SPRD_INBOX_FIFO_BLOCK_IRQ	BIT(0)
#define SPRD_INBOX_FIFO_OVERFLOW_IRQ	BIT(1)
#define SPRD_INBOX_FIFO_DELIVER_IRQ	BIT(2)
#define SPRD_INBOX_FIFO_IRQ_MASK	GENMASK(2, 0)

#define SPRD_OUTBOX_FIFO_NOT_EMPTY_IRQ	BIT(0)
#define SPRD_OUTBOX_FIFO_IRQ_MASK	GENMASK(4, 0)
#define SPRD_OUTBOX_DISABLE_ALL_IRQ	GENMASK(31, 0)

#define SPRD_MBOX_VERSION_MASK		GENMASK(15, 0)
#define SPRD_MBOX_CHAN_MAX		16
#define SPRD_MBOX_SPAN			0x1000
#define SPRD_MBOX_TX_FIFO_LEN		64
#define SPRD_INBOX_RECV_TIMEOUT		1000

struct sprd_mbox_tx_fifo {
	u64 fifo[SPRD_MBOX_TX_FIFO_LEN];
	u32 wt_cnt;
	u32 rd_cnt;
};

struct sprd_mbox_r2 {
	struct mbox_controller mbox;
	struct device *dev;
	void __iomem *inbox_base;
	void __iomem *outbox_base;
	void __iomem *common_base;
	void __iomem *oob_outbox_base;

	struct regmap *clk_regmap;
	u32 clk_reg;
	u32 clk_mask;

	u32 outbox_fifo_depth;
	u32 version;
	int inbox_irq;
	int outbox_irq;
	int oob_irq;
	unsigned long oob_id;

	u32 started;
	bool oob_started;

	spinlock_t lock;
	struct sprd_mbox_tx_fifo tx_fifo[SPRD_MBOX_CHAN_MAX];
	u32 tx_mask;
	struct task_struct *deliver_thread;
	wait_queue_head_t deliver_wait;

	u32 oob_irq_msk_backup;
	struct notifier_block pm_nb;
};

static inline struct sprd_mbox_r2 *to_sprd_mbox_r2(struct mbox_controller *m)
{
	return container_of(m, struct sprd_mbox_r2, mbox);
}

static u32 sprd_mbox_r2_fifo_len(struct sprd_mbox_r2 *priv, u32 fifo_sts)
{
	u32 wr_pos = (fifo_sts >> SPRD_OUTBOX_FIFO_WR_SHIFT) &
		     SPRD_OUTBOX_FIFO_POS_MASK;
	u32 rd_pos = (fifo_sts >> SPRD_OUTBOX_FIFO_RD_SHIFT) &
		     SPRD_OUTBOX_FIFO_POS_MASK;

	if (wr_pos == rd_pos)
		return (fifo_sts & SPRD_OUTBOX_FIFO_FULL) ?
			priv->outbox_fifo_depth : 0;
	if (wr_pos > rd_pos)
		return wr_pos - rd_pos;

	return priv->outbox_fifo_depth - rd_pos + wr_pos;
}

static int sprd_mbox_r2_check_chan(struct sprd_mbox_r2 *priv, unsigned long id)
{
	u32 sts1, sts2, recv_flag = BIT(id + SPRD_INBOX_FIFO_RECV_SHIFT);
	u32 cnt = 0;

	sts1 = readl(priv->inbox_base + SPRD_INBOX_FIFO_STS1);
	sts2 = readl(priv->inbox_base + SPRD_INBOX_FIFO_STS2);
	if (sts2 & BIT(id) & SPRD_INBOX_FIFO_BLOCK_MASK)
		return -ENOBUFS;

	while (sts1 & recv_flag) {
		if (++cnt >= SPRD_INBOX_RECV_TIMEOUT)
			return -ETIMEDOUT;
		sts1 = readl(priv->inbox_base + SPRD_INBOX_FIFO_STS1);
		sts2 = readl(priv->inbox_base + SPRD_INBOX_FIFO_STS2);
		if (sts2 & BIT(id) & SPRD_INBOX_FIFO_BLOCK_MASK)
			return -ENOBUFS;
	}

	return 0;
}

static int sprd_mbox_r2_hw_send(struct sprd_mbox_r2 *priv, unsigned long id,
				const u32 *data)
{
	int ret;

	ret = sprd_mbox_r2_check_chan(priv, id);
	if (ret)
		return ret;

	writel(data[0], priv->inbox_base + SPRD_MBOX_MSG_LOW);
	writel(data[1], priv->inbox_base + SPRD_MBOX_MSG_HIGH);
	writel(id, priv->inbox_base + SPRD_MBOX_ID);
	writel(0x1, priv->inbox_base + SPRD_MBOX_TRIGGER);

	return 0;
}

static void sprd_mbox_r2_queue_tx(struct sprd_mbox_r2 *priv, unsigned long id,
				  const void *msg)
{
	struct sprd_mbox_tx_fifo *q = &priv->tx_fifo[id];
	u32 pos;

	if ((q->wt_cnt - q->rd_cnt) >= SPRD_MBOX_TX_FIFO_LEN) {
		dev_warn_ratelimited(priv->dev, "tx fifo full on chan %lu\n", id);
		return;
	}

	pos = q->wt_cnt % SPRD_MBOX_TX_FIFO_LEN;
	q->fifo[pos] = *(const u64 *)msg;
	q->wt_cnt++;
}

static int sprd_mbox_r2_deliver_thread(void *data)
{
	struct sprd_mbox_r2 *priv = data;
	unsigned long flags;
	u32 dst, rd, pos;
	u64 msg;

	while (!kthread_should_stop()) {
		int ret = wait_event_interruptible(priv->deliver_wait,
						   READ_ONCE(priv->tx_mask) ||
						   kthread_should_stop());
		if (ret)
			continue;
		if (kthread_should_stop())
			break;

		spin_lock_irqsave(&priv->lock, flags);
		for (dst = 0; dst < SPRD_MBOX_CHAN_MAX; dst++) {
			struct sprd_mbox_tx_fifo *q = &priv->tx_fifo[dst];

			if (!(priv->tx_mask & BIT(dst)))
				continue;

			rd = q->rd_cnt;
			while (q->wt_cnt != rd) {
				pos = rd % SPRD_MBOX_TX_FIFO_LEN;
				msg = q->fifo[pos];
				if (sprd_mbox_r2_hw_send(priv, dst, (const u32 *)&msg))
					break;
				q->rd_cnt = ++rd;
			}
		}
		priv->tx_mask = 0;
		spin_unlock_irqrestore(&priv->lock, flags);
	}

	return 0;
}

static irqreturn_t sprd_mbox_r2_inbox_isr(int irq, void *data)
{
	struct sprd_mbox_r2 *priv = data;
	u32 sts1, sts2, block, deliver, irq_msk;
	u32 pending = 0;
	unsigned long flags;
	int i;

	sts1 = readl(priv->inbox_base + SPRD_INBOX_FIFO_STS1);
	sts2 = readl(priv->inbox_base + SPRD_INBOX_FIFO_STS2);

	writel(SPRD_INBOX_FIFO_RST_ALL, priv->inbox_base + SPRD_MBOX_FIFO_RST);

	deliver = sts1 & SPRD_INBOX_FIFO_DELIVER_MASK;
	block = sts2 & SPRD_INBOX_FIFO_BLOCK_MASK;

	spin_lock_irqsave(&priv->lock, flags);
	for (i = 0; i < SPRD_MBOX_CHAN_MAX; i++) {
		if ((deliver & ~block) & BIT(i) &&
		    priv->tx_fifo[i].wt_cnt != priv->tx_fifo[i].rd_cnt)
			pending |= BIT(i);
	}
	if (pending) {
		priv->tx_mask |= pending;
		wake_up(&priv->deliver_wait);
	}
	spin_unlock_irqrestore(&priv->lock, flags);

	if (block)
		irq_msk = ~((u32)SPRD_INBOX_FIFO_DELIVER_IRQ);
	else
		irq_msk = ~((u32)(SPRD_INBOX_FIFO_BLOCK_IRQ |
				  SPRD_INBOX_FIFO_OVERFLOW_IRQ));
	irq_msk &= SPRD_INBOX_FIFO_IRQ_MASK;
	writel(irq_msk, priv->inbox_base + SPRD_MBOX_IRQ_MSK);
	writel(SPRD_INBOX_SCR_FIFO_IRQ, priv->inbox_base + SPRD_MBOX_IRQ_STS);

	return IRQ_HANDLED;
}

static irqreturn_t sprd_mbox_r2_outbox_isr(int irq, void *data)
{
	struct sprd_mbox_r2 *priv = data;
	bool is_oob = priv->oob_irq > 0 && irq == priv->oob_irq &&
		      priv->oob_outbox_base;
	void __iomem *base = is_oob ? priv->oob_outbox_base :
			     priv->outbox_base;
	u32 fifo_sts, irq_sts, fifo_len, i;

	fifo_sts = readl(base + SPRD_OUTBOX_FIFO_STS1);
	fifo_len = sprd_mbox_r2_fifo_len(priv, fifo_sts);
	if (!fifo_len)
		dev_warn_ratelimited(priv->dev, "spurious outbox irq\n");

	irq_sts = readl(base + SPRD_MBOX_IRQ_STS) & SPRD_OUTBOX_SCR_FIFO_WR_IRQ;

	for (i = 0; i < fifo_len; i++) {
		u32 msg[2];
		u32 id;

		msg[0] = readl(base + SPRD_MBOX_MSG_LOW);
		msg[1] = readl(base + SPRD_MBOX_MSG_HIGH);
		id = is_oob ? priv->oob_id : readl(base + SPRD_MBOX_ID);

		if (id < SPRD_MBOX_CHAN_MAX) {
			struct mbox_chan *chan = &priv->mbox.chans[id];

			if (chan->cl)
				mbox_chan_received_data(chan, msg);
		}
		writel(0x1, base + SPRD_MBOX_TRIGGER);
	}

	writel(irq_sts, base + SPRD_MBOX_IRQ_STS);

	return IRQ_HANDLED;
}

static int sprd_mbox_r2_send_data(struct mbox_chan *chan, void *msg)
{
	struct sprd_mbox_r2 *priv = to_sprd_mbox_r2(chan->mbox);
	unsigned long id = (unsigned long)chan->con_priv;
	struct sprd_mbox_tx_fifo *q = &priv->tx_fifo[id];
	unsigned long flags;

	spin_lock_irqsave(&priv->lock, flags);
	if (q->rd_cnt != q->wt_cnt ||
	    sprd_mbox_r2_hw_send(priv, id, msg))
		sprd_mbox_r2_queue_tx(priv, id, msg);
	spin_unlock_irqrestore(&priv->lock, flags);

	return 0;
}

static int sprd_mbox_r2_flush(struct mbox_chan *chan, unsigned long timeout)
{
	struct sprd_mbox_r2 *priv = to_sprd_mbox_r2(chan->mbox);
	unsigned long id = (unsigned long)chan->con_priv;
	unsigned long deadline = jiffies + msecs_to_jiffies(timeout);

	while (time_before(jiffies, deadline)) {
		u32 busy = readl(priv->inbox_base + SPRD_INBOX_FIFO_STS2) &
			   SPRD_INBOX_FIFO_BLOCK_MASK;

		if (!(busy & BIT(id))) {
			mbox_chan_txdone(chan, 0);
			return 0;
		}
		udelay(1);
	}

	return -ETIME;
}

static int sprd_mbox_r2_startup(struct mbox_chan *chan)
{
	struct sprd_mbox_r2 *priv = to_sprd_mbox_r2(chan->mbox);
	unsigned long id = (unsigned long)chan->con_priv;
	u32 val;

	if (!priv->started++) {
		writel(0x0, priv->outbox_base + SPRD_MBOX_FIFO_RST);

		val = readl(priv->inbox_base + SPRD_MBOX_IRQ_MSK);
		val &= ~(SPRD_INBOX_FIFO_BLOCK_IRQ | SPRD_INBOX_FIFO_OVERFLOW_IRQ);
		val |= SPRD_INBOX_FIFO_DELIVER_IRQ;
		writel(val, priv->inbox_base + SPRD_MBOX_IRQ_MSK);

		val = readl(priv->outbox_base + SPRD_MBOX_IRQ_MSK);
		val &= ~SPRD_OUTBOX_FIFO_NOT_EMPTY_IRQ;
		writel(val, priv->outbox_base + SPRD_MBOX_IRQ_MSK);
	}

	if (priv->oob_outbox_base && id == priv->oob_id && !priv->oob_started) {
		writel(0x0, priv->oob_outbox_base + SPRD_MBOX_FIFO_RST);
		val = readl(priv->oob_outbox_base + SPRD_MBOX_IRQ_MSK);
		val &= ~SPRD_OUTBOX_FIFO_NOT_EMPTY_IRQ;
		writel(val, priv->oob_outbox_base + SPRD_MBOX_IRQ_MSK);
		priv->oob_started = true;
	}

	return 0;
}

static void sprd_mbox_r2_shutdown(struct mbox_chan *chan)
{
	struct sprd_mbox_r2 *priv = to_sprd_mbox_r2(chan->mbox);
	unsigned long id = (unsigned long)chan->con_priv;

	if (!--priv->started) {
		writel(SPRD_INBOX_FIFO_IRQ_MASK,
		       priv->inbox_base + SPRD_MBOX_IRQ_MSK);
		writel(SPRD_OUTBOX_FIFO_IRQ_MASK,
		       priv->outbox_base + SPRD_MBOX_IRQ_MSK);
	}

	if (priv->oob_outbox_base && id == priv->oob_id && priv->oob_started) {
		writel(SPRD_OUTBOX_FIFO_IRQ_MASK,
		       priv->oob_outbox_base + SPRD_MBOX_IRQ_MSK);
		priv->oob_started = false;
	}
}

static const struct mbox_chan_ops sprd_mbox_r2_ops = {
	.send_data	= sprd_mbox_r2_send_data,
	.flush		= sprd_mbox_r2_flush,
	.startup	= sprd_mbox_r2_startup,
	.shutdown	= sprd_mbox_r2_shutdown,
};

static struct mbox_chan *sprd_mbox_r2_xlate(struct mbox_controller *mbox,
					    const struct of_phandle_args *spec)
{
	struct sprd_mbox_r2 *priv = to_sprd_mbox_r2(mbox);
	u32 id;

	if (spec->args_count < 1)
		return ERR_PTR(-EINVAL);

	id = spec->args[0];
	if (id >= SPRD_MBOX_CHAN_MAX)
		return ERR_PTR(-EINVAL);

	/*
	 * A non-zero second cell selects a no-wakeup outbox window offset by
	 * the number of message spans equal to the mailbox channel id.
	 */
	if (spec->args_count >= 2 && spec->args[1]) {
		priv->oob_id = id;
		priv->oob_outbox_base = priv->outbox_base +
					SPRD_MBOX_SPAN * id;
	}

	return &mbox->chans[id];
}

static int sprd_mbox_r2_pm_event(struct notifier_block *nb,
				 unsigned long event, void *unused)
{
	struct sprd_mbox_r2 *priv = container_of(nb, struct sprd_mbox_r2, pm_nb);

	if (!priv->oob_outbox_base || !priv->oob_started)
		return NOTIFY_DONE;

	switch (event) {
	case PM_SUSPEND_PREPARE:
		priv->oob_irq_msk_backup =
			readl(priv->oob_outbox_base + SPRD_MBOX_IRQ_MSK);
		writel_relaxed(SPRD_OUTBOX_DISABLE_ALL_IRQ,
			       priv->oob_outbox_base + SPRD_MBOX_IRQ_MSK);
		break;
	case PM_POST_SUSPEND:
		writel_relaxed(priv->oob_irq_msk_backup,
			       priv->oob_outbox_base + SPRD_MBOX_IRQ_MSK);
		break;
	default:
		break;
	}

	return NOTIFY_DONE;
}

static void sprd_mbox_r2_disable_clk(void *data)
{
	struct sprd_mbox_r2 *priv = data;

	if (priv->clk_regmap)
		regmap_update_bits(priv->clk_regmap, priv->clk_reg,
				   priv->clk_mask, 0);
}

static void sprd_mbox_r2_stop_thread(void *data)
{
	struct sprd_mbox_r2 *priv = data;

	if (priv->deliver_thread)
		kthread_stop(priv->deliver_thread);
}

static void sprd_mbox_r2_unreg_pm(void *data)
{
	struct sprd_mbox_r2 *priv = data;

	unregister_pm_notifier(&priv->pm_nb);
}

static int sprd_mbox_r2_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *np = dev->of_node;
	struct sprd_mbox_r2 *priv;
	u32 args[2];
	int i, ret;

	priv = devm_kzalloc(dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;

	priv->dev = dev;
	spin_lock_init(&priv->lock);
	init_waitqueue_head(&priv->deliver_wait);

	priv->clk_regmap = syscon_regmap_lookup_by_phandle_args(np,
				"sprd,mailbox_clk", 2, args);
	if (IS_ERR(priv->clk_regmap))
		return dev_err_probe(dev, PTR_ERR(priv->clk_regmap),
				     "failed to look up sprd,mailbox_clk\n");

	priv->clk_reg = args[0];
	priv->clk_mask = args[1];
	regmap_update_bits(priv->clk_regmap, priv->clk_reg,
			   priv->clk_mask, priv->clk_mask);
	ret = devm_add_action_or_reset(dev, sprd_mbox_r2_disable_clk, priv);
	if (ret)
		return ret;

	priv->inbox_base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(priv->inbox_base))
		return PTR_ERR(priv->inbox_base);

	priv->outbox_base = devm_platform_ioremap_resource(pdev, 1);
	if (IS_ERR(priv->outbox_base))
		return PTR_ERR(priv->outbox_base);

	priv->common_base = devm_platform_ioremap_resource(pdev, 2);
	if (IS_ERR(priv->common_base))
		return PTR_ERR(priv->common_base);

	priv->outbox_fifo_depth =
		readl(priv->outbox_base + SPRD_OUTBOX_FIFO_DEPTH) + 1;
	priv->version = readl(priv->common_base + SPRD_MBOX_VERSION) &
			SPRD_MBOX_VERSION_MASK;

	priv->mbox.dev = dev;
	priv->mbox.ops = &sprd_mbox_r2_ops;
	priv->mbox.of_xlate = sprd_mbox_r2_xlate;
	priv->mbox.num_chans = SPRD_MBOX_CHAN_MAX;
	priv->mbox.txdone_irq = true;
	priv->mbox.txdone_poll = false;
	priv->mbox.chans = devm_kcalloc(dev, SPRD_MBOX_CHAN_MAX,
					sizeof(*priv->mbox.chans), GFP_KERNEL);
	if (!priv->mbox.chans)
		return -ENOMEM;

	for (i = 0; i < SPRD_MBOX_CHAN_MAX; i++)
		priv->mbox.chans[i].con_priv = (void *)(unsigned long)i;

	platform_set_drvdata(pdev, priv);

	priv->inbox_irq = platform_get_irq_byname(pdev, "inbox");
	if (priv->inbox_irq < 0)
		return priv->inbox_irq;

	ret = devm_request_irq(dev, priv->inbox_irq, sprd_mbox_r2_inbox_isr,
			       IRQF_NO_SUSPEND, dev_name(dev), priv);
	if (ret)
		return dev_err_probe(dev, ret, "failed to request inbox irq\n");

	priv->outbox_irq = platform_get_irq_byname(pdev, "outbox");
	if (priv->outbox_irq < 0)
		return priv->outbox_irq;

	ret = devm_request_irq(dev, priv->outbox_irq, sprd_mbox_r2_outbox_isr,
			       IRQF_NO_SUSPEND, dev_name(dev), priv);
	if (ret)
		return dev_err_probe(dev, ret, "failed to request outbox irq\n");

	priv->oob_irq = platform_get_irq_byname_optional(pdev, "oob-outbox");
	if (priv->oob_irq >= 0) {
		ret = devm_request_irq(dev, priv->oob_irq,
				       sprd_mbox_r2_outbox_isr, 0,
				       dev_name(dev), priv);
		if (ret)
			return dev_err_probe(dev, ret,
					     "failed to request oob-outbox irq\n");
	}

	priv->deliver_thread = kthread_run(sprd_mbox_r2_deliver_thread, priv,
					   "sprd-mbox-r2");
	if (IS_ERR(priv->deliver_thread))
		return PTR_ERR(priv->deliver_thread);
	ret = devm_add_action_or_reset(dev, sprd_mbox_r2_stop_thread, priv);
	if (ret)
		return ret;

	priv->pm_nb.notifier_call = sprd_mbox_r2_pm_event;
	ret = register_pm_notifier(&priv->pm_nb);
	if (ret)
		return ret;
	ret = devm_add_action_or_reset(dev, sprd_mbox_r2_unreg_pm, priv);
	if (ret)
		return ret;

	ret = devm_mbox_controller_register(dev, &priv->mbox);
	if (ret)
		return dev_err_probe(dev, ret, "failed to register mbox\n");

	dev_info(dev, "UMS9230 mailbox R2 ready (ver 0x%x, outbox depth %u)\n",
		 priv->version, priv->outbox_fifo_depth);
	return 0;
}

static const struct of_device_id sprd_mbox_r2_of_match[] = {
	{ .compatible = "unisoc,mailbox" },
	{}
};
MODULE_DEVICE_TABLE(of, sprd_mbox_r2_of_match);

static struct platform_driver sprd_mbox_r2_driver = {
	.probe = sprd_mbox_r2_probe,
	.driver = {
		.name = "unisoc-mailbox-r2",
		.of_match_table = sprd_mbox_r2_of_match,
	},
};
module_platform_driver(sprd_mbox_r2_driver);

MODULE_AUTHOR("RMX3830 Linux 7.1 port");
MODULE_DESCRIPTION("Minimal Unisoc Mailbox R2 controller driver");
MODULE_LICENSE("GPL");
