/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Open-source WCN platform glue for the SC2355 SDIO WLAN driver.
 * Matches the GPL-2.0 vendor marlin_platform.h API subset used by wlan_combo.
 */
#ifndef __MARLIN_H__
#define __MARLIN_H__

#include <linux/types.h>
#include "wcn_bus.h"

#define FALSE	(0)
#define TRUE	(1)

/* sync with wcn_get_chip_type() and wcn_get_chip_name() */
enum wcn_chip_id_type {
	WCN_CHIP_ID_INVALID,
	WCN_CHIP_ID_AA,
	WCN_CHIP_ID_AB,
	WCN_CHIP_ID_AC,
	WCN_CHIP_ID_AD,
	WCN_CHIP_ID_MAX,
};

const char *wcn_get_chip_name(void);
enum wcn_chip_id_type wcn_get_chip_type(void);
int start_marlin(enum wcn_sub_sys subsys);
int stop_marlin(enum wcn_sub_sys subsys);
int cali_ini_need_download(enum wcn_sub_sys subsys);
void mdbg_assert_interface(char *str);

struct sched_attr;
int wcn_thread_setattr(unsigned int dir, struct sched_attr *attr);

/* Open-core hook: called after the RF INI sections were accepted by firmware. */
void cali_ini_download_done(enum wcn_sub_sys subsys);

#endif /* __MARLIN_H__ */
