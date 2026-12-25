/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Open-source Unisoc Marlin3 Lite WCN core transport (RMX3830 / UMS9230).
 *
 * This header defines the small SDIO packet/core bus used by the open WCN
 * service drivers.  The on-wire header layout and mbuf/channel vocabulary
 * follow the GPL-2.0 vendor wcn_bus.h so that the open WLAN driver can be
 * adapted without changing the firmware ABI.
 */
#ifndef __UNISOC_WCN_CORE_H__
#define __UNISOC_WCN_CORE_H__

#include <linux/device.h>
#include <linux/errno.h>
#include <linux/types.h>

#define UNISOC_WCN_SDIO_BLOCK_SIZE 840u
#define UNISOC_WCN_SDIO_MAX_PACKET_SIZE (2u * UNISOC_WCN_SDIO_BLOCK_SIZE)
#define UNISOC_WCN_SDIO_PKT_ADDR 0x20u

#define UNISOC_WCN_SDIO_TX_CHANNELS 12u
#define UNISOC_WCN_SDIO_RX_CHANNELS 14u
#define UNISOC_WCN_SDIO_CHANNELS \
	(UNISOC_WCN_SDIO_TX_CHANNELS + UNISOC_WCN_SDIO_RX_CHANNELS)

#define UNISOC_WCN_CHN_MAX 32u

/* Function-0 AON registers used by the public interrupt path. */
#define UNISOC_WCN_AON_PUB_INT_EN0 0x1c0u
#define UNISOC_WCN_AON_PUB_INT_CLR0 0x1d0u
#define UNISOC_WCN_AON_PUB_INT_STS0 0x1f0u
#define UNISOC_WCN_FBR_DEINT_EN 0x1cau
#define UNISOC_WCN_DEINT_ENABLE 0x03u

enum unisoc_wcn_pub_int_bit {
	UNISOC_WCN_PUB_INT_MEM_SAVE_BIN = 0,
	UNISOC_WCN_PUB_INT_WAKEUP_ACK,
	UNISOC_WCN_PUB_INT_REQ_SLP,
	UNISOC_WCN_PUB_INT_WIFI_OPEN,
	UNISOC_WCN_PUB_INT_BT_OPEN,
	UNISOC_WCN_PUB_INT_WIFI_CLOSE,
	UNISOC_WCN_PUB_INT_BT_CLOSE,
	UNISOC_WCN_PUB_INT_GNSS_CALI_DONE,
	UNISOC_WCN_PUB_INT_MAX
};

/* Matches the vendor SDIO HAL ABI (GPL-2.0 wcn_bus.h). */
enum wcn_hard_intf_type {
	HW_TYPE_SDIO = 0,
	HW_TYPE_PCIE,
	HW_TYPE_SIPC,
	HW_TYPE_INVALIED
};

struct mbuf_t {
	struct mbuf_t *next;
	unsigned char *buf;
	unsigned long phy;
	unsigned short len;
	unsigned short rsvd;
	unsigned int seq;
};

struct mchn_ops_t {
	enum wcn_hard_intf_type hif_type;
	int channel;
	int inout; /* 1 = TX side, 0 = RX side */
	int intr_interval;
	int buf_size;
	int pool_size;
	int once_max_trans;
	int rx_threshold;
	int timeout;
	int cb_in_irq;
	int max_pending;
	int (*pop_link)(int chn, struct mbuf_t *head,
			struct mbuf_t *tail, int num);
	int (*push_link)(int chn, struct mbuf_t **head,
			 struct mbuf_t **tail, int *num);
	int (*tx_complete)(int chn, int timeout);
	int (*power_notify)(int chn, int notify);
};

struct bus_puh_t {
	unsigned int pad:6;
	unsigned int check_sum:1;
	unsigned int len:16;
	unsigned int eof:1;
	unsigned int subtype:4;
	unsigned int type:4;
}; /* 32-bit public packet header */

/* Lifecycle, driven by the boot/transport driver once the firmware is up. */
int unisoc_wcn_core_attach(struct device *dev);
void unisoc_wcn_core_detach(void);

/* Channel and mbuf API used by the WLAN/BT/GNSS service drivers. */
int unisoc_wcn_core_register_channel(struct mchn_ops_t *ops);
int unisoc_wcn_core_unregister_channel(struct mchn_ops_t *ops);
int unisoc_wcn_core_alloc_mbuf(int chn, struct mbuf_t **head,
			       struct mbuf_t **tail, int *num);
int unisoc_wcn_core_free_mbuf(int chn, struct mbuf_t *head,
			      struct mbuf_t *tail, int num);
int unisoc_wcn_core_push_list(int chn, struct mbuf_t *head,
			      struct mbuf_t *tail, int num);
int unisoc_wcn_core_push_list_direct(int chn, struct mbuf_t *head,
				     struct mbuf_t *tail, int num);

/* Public-interrupt callback registration (bits 0..7). */
int unisoc_wcn_core_register_pub_int_cb(unsigned int bit, void (*fn)(void));

/* Transport helpers for service drivers (register/file-0 and DT windows). */
int unisoc_wcn_core_readl(u32 addr, u32 *val);
int unisoc_wcn_core_writel(u32 addr, u32 val);
int unisoc_wcn_core_dt_read(u32 addr, void *buf, size_t len);
int unisoc_wcn_core_dt_write(u32 addr, const void *buf, size_t len);
int unisoc_wcn_core_aon_readb(u32 addr, u8 *val);
int unisoc_wcn_core_aon_writeb(u32 addr, u8 val);

/*
 * Transport hooks exported by unisoc_wcn_boot.c.  These are internal to the
 * unisoc_wcn driver directory and are only valid while the core is attached.
 */
int unisoc_wcn_transport_is_ready(void);
int unisoc_wcn_transport_get_irqs(unsigned int *wake_irq,
				  unsigned int *pub_irq);
int unisoc_wcn_transport_readl(u32 addr, u32 *val);
int unisoc_wcn_transport_writel(u32 addr, u32 val);
int unisoc_wcn_transport_dt_read(u32 addr, void *buf, size_t len);
int unisoc_wcn_transport_dt_write(u32 addr, const void *buf, size_t len);
int unisoc_wcn_transport_aon_readb(u32 addr, u8 *val);
int unisoc_wcn_transport_aon_writeb(u32 addr, u8 val);
int unisoc_wcn_transport_pkt_read(void *buf, size_t len);
int unisoc_wcn_transport_pkt_write(const void *buf, size_t len);

#endif /* __UNISOC_WCN_CORE_H__ */
