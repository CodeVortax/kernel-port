/*
* SPDX-FileCopyrightText: 2020-2023 Unisoc (Shanghai) Technologies Co. Ltd
* SPDX-License-Identifier: GPL-2.0-only
*/
// SPDX-License-Identifier: GPL-2.0
#include <linux/errno.h>
#include <linux/module.h>
#include <linux/of_device.h>
#include <linux/platform_device.h>

#include "common.h"
#include "iface.h"
#include "wcn_bus.h"

/* value can be passed to wfa_cap via "insmod sprd_wlan_combo.ko wfa_cap=1" */
unsigned int wfa_cap;
module_param(wfa_cap, uint, 0644);
MODULE_PARM_DESC(wfa_cap, "set capability for WFA test");

extern int sc2355_sdio_probe(struct platform_device *pdev);

static const struct of_device_id wlan_global_match_table[] = {
	{ .compatible = "sprd,sc2355-sdio-wifi" },
	{ },
};
MODULE_DEVICE_TABLE(of, wlan_global_match_table);

static int sprd_wlan_probe(struct platform_device *pdev)
{
	/*
	 * The open WCN core owns firmware upload/reset and must be attached
	 * before the WLAN service driver registers its SDIO channels.
	 */
	if (!unisoc_wcn_core_is_attached()) {
		if (unisoc_wcn_core_is_enabled())
			return -EPROBE_DEFER;

		dev_info(&pdev->dev,
			 "unisoc_wcn_core is not attached (enable=0)\n");
		return -ENODEV;
	}

	return sc2355_sdio_probe(pdev);
}

static void sprd_wlan_remove(struct platform_device *pdev)
{
	int ret = sprd_iface_remove(pdev);

	if (ret)
		dev_warn(&pdev->dev, "sprd_iface_remove failed: %d\n", ret);
}

static struct platform_driver sprd_wlan_driver = {
	.probe = sprd_wlan_probe,
	.remove = sprd_wlan_remove,
	.driver = {
		.name = "unisoc-wlan-combo",
		.of_match_table = wlan_global_match_table,
	},
};

module_platform_driver(sprd_wlan_driver);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Spreadtrum SC2355 SDIO WLAN driver on unisoc_wcn_core");
MODULE_AUTHOR("Unisoc (Shanghai) Technologies Co. Ltd");
