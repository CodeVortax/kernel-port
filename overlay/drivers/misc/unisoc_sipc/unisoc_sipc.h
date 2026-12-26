/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Short-message (smsg over mailbox) IPC header for UMS9230 (RMX3830 / Hulk).
 *
 * Adapted from vendor-kernel-5.15:
 *   include/linux/sipc.h
 *   drivers/unisoc_platform/modem/sipc/sipc_priv.h
 *
 * This minimal layer carries the 8-byte smsg short message through the
 * mailbox only.  The ring layout below documents the vendor ABI for the
 * later shared-memory/spipe/sbuf port; it is not mapped or accessed here,
 * and channel open/close currently does local bookkeeping only (no remote
 * SMSG_TYPE_OPEN/CLOSE handshake yet).
 */
#ifndef __UNISOC_SIPC_H__
#define __UNISOC_SIPC_H__

#include <linux/types.h>

/* SIPC processor IDs (include/linux/sipc.h) */
enum unisoc_sipc_id {
	SIPC_ID_AP = 0,
	SIPC_ID_MINIAP,
	SIPC_ID_CPW,
	SIPC_ID_WCN,
	SIPC_ID_GNSS,
	SIPC_ID_PSCP,		/* LTE protocol stack processor (core@5) */
	SIPC_ID_PM_SYS,		/* Power management processor (core@6) */
	SIPC_ID_NR_PHY,
	SIPC_ID_V3_PHY,
	SIPC_ID_CH,
	SIPC_ID_NR,
};

#define SIPC_ID_LTE		SIPC_ID_PSCP

/* On-wire 8-byte short message carried in mailbox low/high words */
struct unisoc_smsg {
	u8 channel;
	u8 type;
	u16 flag;
	u32 value;
} __packed;

/* Common smsg channels */
enum unisoc_smsg_ch {
	SMSG_CH_CTRL = 0,
	SMSG_CH_COMM,
	SMSG_CH_IMSBR_DATA,
	SMSG_CH_IMSBR_CTRL,
	SMSG_CH_PIPE,
	SMSG_CH_PLOG,
	SMSG_CH_TTY,
	SMSG_CH_DATA0,
	SMSG_CH_DATA1,
	SMSG_CH_DATA2,
	SMSG_CH_VBC,
	SMSG_CH_PLAYBACK,
	SMSG_CH_CAPTURE,
	SMSG_CH_MONITOR_AUDIO,
	SMSG_CH_DIAG = 21,
	SMSG_CH_PM_CTRL = 22,
	SMSG_CH_DUAL_SIM_PLUG = 23,
	SMSG_CH_NR = 255,
};

/* Shared-memory ring buffer layout (drivers/unisoc_platform/modem/sipc/smsg.c) */
#define UNISOC_SMSG_TXBUF_ADDR		0x000u
#define UNISOC_SMSG_TXBUF_SIZE		0x400u	/* 1 KiB */
#define UNISOC_SMSG_RXBUF_ADDR		0x400u
#define UNISOC_SMSG_RXBUF_SIZE		0x400u	/* 1 KiB */

#define UNISOC_SMSG_RINGHDR		0x800u
#define UNISOC_SMSG_TXBUF_RDPTR		(UNISOC_SMSG_RINGHDR + 0)
#define UNISOC_SMSG_TXBUF_WRPTR		(UNISOC_SMSG_RINGHDR + 4)
#define UNISOC_SMSG_RXBUF_RDPTR		(UNISOC_SMSG_RINGHDR + 8)
#define UNISOC_SMSG_RXBUF_WRPTR		(UNISOC_SMSG_RINGHDR + 12)
#define UNISOC_SMSG_RING_TOTAL		(UNISOC_SMSG_RINGHDR + 16)

#define UNISOC_SMSG_CACHE_NR		256u

struct unisoc_sipc_smem {
	u32 base;
	u32 dst_base;
	u32 size;
};

/*
 * Public minimal smsg API for modem/PM/audio bring-up.
 * ch_open/ch_close only manage the local RX cache and open state for now.
 */
int unisoc_sipc_ch_open(u8 dst, u8 channel);
int unisoc_sipc_ch_close(u8 dst, u8 channel);
int unisoc_sipc_send(u8 dst, const struct unisoc_smsg *msg, int timeout_ms);
int unisoc_sipc_recv(u8 dst, u8 channel, struct unisoc_smsg *msg, int timeout_ms);

#endif /* __UNISOC_SIPC_H__ */
