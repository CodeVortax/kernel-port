/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __HARDWARE_INFO_H__
#define __HARDWARE_INFO_H__

/*
 * The vendor FocalTech flash-upgrade path records the CTP firmware version in
 * a Huaqin hardware-info driver that does not exist in mainline.  The mainline
 * port does not rely on that Android factory database, so make the two writes
 * harmless no-ops.
 */
enum hardware_id {
	HWID_CTP_DRIVER,
	HWID_CTP_FW_INFO,
};

static inline void get_hardware_info_data(enum hardware_id id, const void *data)
{
}

#endif /* __HARDWARE_INFO_H__ */
