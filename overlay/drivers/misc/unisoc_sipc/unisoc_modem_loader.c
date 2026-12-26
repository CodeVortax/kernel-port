// SPDX-License-Identifier: GPL-2.0-only
/*
 * Minimal Unisoc modem syscon controller for UMS9230 (RMX3830 / Hulk).
 *
 * Adapted from vendor-kernel-5.15:
 *   drivers/unisoc_platform/modem/modem_loader/sprd_modem_loader.{h,c}
 *
 * Deliberately does NOT assert reset or power-gate the modem on probe.
 * It parses the syscon0..N / syscon-names table from DT and exposes
 * read-only status/version info as the base for staged modem bring-up.
 */

#include <linux/device.h>
#include <linux/err.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/sprintf.h>
#include <linux/string.h>
#include <linux/sysfs.h>

#define UNISOC_MODEM_INVALID_REG	0xffu

enum unisoc_modem_ctrl_id {
	MODEM_CTRL_SHUT_DOWN = 0,
	MODEM_CTRL_DEEP_SLEEP,
	MODEM_CTRL_CORE_RESET,
	MODEM_CTRL_SYS_RESET,
	MODEM_CTRL_DSP_RESET,
	MODEM_CTRL_GET_STATUS,
	MODEM_CTRL_FSHUT_DOWN,
	MODEM_CTRL_AUTO_SHUT_DOWN,
	MODEM_CTRL_NR
};

static const char *const unisoc_modem_ctrl_names[MODEM_CTRL_NR] = {
	[MODEM_CTRL_SHUT_DOWN]		= "shutdown",
	[MODEM_CTRL_DEEP_SLEEP]		= "deepsleep",
	[MODEM_CTRL_CORE_RESET]		= "corereset",
	[MODEM_CTRL_SYS_RESET]		= "sysreset",
	[MODEM_CTRL_DSP_RESET]		= "dspreset",
	[MODEM_CTRL_GET_STATUS]		= "getstatus",
	[MODEM_CTRL_FSHUT_DOWN]		= "fshutdown",
	[MODEM_CTRL_AUTO_SHUT_DOWN]	= "autoshutdown",
};

struct unisoc_modem_ctrl {
	struct regmap *map;
	u32 reg;
	u32 mask;
	bool valid;
};

struct unisoc_modem_dev {
	struct device *dev;
	u32 version;
	bool use_decoup;
	struct unisoc_modem_ctrl ctrl[MODEM_CTRL_NR];
};

static int unisoc_modem_ctrl_id_from_name(const char *name)
{
	int i;

	for (i = 0; i < MODEM_CTRL_NR; i++) {
		if (!strcmp(name, unisoc_modem_ctrl_names[i]))
			return i;
	}

	return -EINVAL;
}

static int unisoc_modem_read_ctrl(struct unisoc_modem_dev *mdev,
				  enum unisoc_modem_ctrl_id id, u32 *val)
{
	struct unisoc_modem_ctrl *c = &mdev->ctrl[id];

	if (!c->valid || !c->map)
		return -EOPNOTSUPP;

	return regmap_read(c->map, c->reg, val);
}

static ssize_t version_show(struct device *dev, struct device_attribute *attr,
			    char *buf)
{
	struct unisoc_modem_dev *mdev = dev_get_drvdata(dev);

	return sysfs_emit(buf, "0x%x\n", mdev->version);
}
static DEVICE_ATTR_RO(version);

static ssize_t status_show(struct device *dev, struct device_attribute *attr,
			   char *buf)
{
	struct unisoc_modem_dev *mdev = dev_get_drvdata(dev);
	u32 val;
	int ret;

	ret = unisoc_modem_read_ctrl(mdev, MODEM_CTRL_GET_STATUS, &val);
	if (ret)
		return ret;

	return sysfs_emit(buf, "0x%08x\n", val & mdev->ctrl[MODEM_CTRL_GET_STATUS].mask);
}
static DEVICE_ATTR_RO(status);

static struct attribute *unisoc_modem_attrs[] = {
	&dev_attr_version.attr,
	&dev_attr_status.attr,
	NULL,
};
ATTRIBUTE_GROUPS(unisoc_modem);

static int unisoc_modem_parse_dt(struct unisoc_modem_dev *mdev)
{
	struct device *dev = mdev->dev;
	struct device_node *np = dev->of_node;
	int count, i;

	of_property_read_u32(np, "sprd,version", &mdev->version);
	mdev->use_decoup = of_property_present(np, "sprd,decoup");

	count = of_property_count_strings(np, "syscon-names");
	if (count < 0)
		return dev_err_probe(dev, count, "missing syscon-names\n");

	for (i = 0; i < count; i++) {
		char prop[16];
		const char *name;
		struct regmap *map;
		u32 args[2];
		int id, ret;

		ret = of_property_read_string_index(np, "syscon-names", i, &name);
		if (ret)
			continue;

		id = unisoc_modem_ctrl_id_from_name(name);
		if (id < 0) {
			dev_dbg(dev, "ignoring unknown syscon '%s'\n", name);
			continue;
		}

		snprintf(prop, sizeof(prop), "syscon%d", i);
		map = syscon_regmap_lookup_by_phandle_args(np, prop, 2, args);
		if (IS_ERR(map)) {
			dev_warn(dev, "failed to parse %s (%s): %ld\n",
				 prop, name, PTR_ERR(map));
			continue;
		}

		if (args[0] == UNISOC_MODEM_INVALID_REG)
			continue;

		mdev->ctrl[id].map = map;
		mdev->ctrl[id].reg = args[0];
		mdev->ctrl[id].mask = args[1];
		mdev->ctrl[id].valid = true;
		dev_dbg(dev, "ctrl[%s]: reg=0x%x mask=0x%x\n",
			name, args[0], args[1]);
	}

	return 0;
}

static int unisoc_modem_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct unisoc_modem_dev *mdev;
	int ret, i, valid = 0;

	mdev = devm_kzalloc(dev, sizeof(*mdev), GFP_KERNEL);
	if (!mdev)
		return -ENOMEM;

	mdev->dev = dev;
	platform_set_drvdata(pdev, mdev);

	ret = unisoc_modem_parse_dt(mdev);
	if (ret)
		return ret;

	for (i = 0; i < MODEM_CTRL_NR; i++) {
		if (mdev->ctrl[i].valid)
			valid++;
	}

	dev_info(dev, "UMS9230 modem node ready (ver=0x%x, decoup=%d, ctrls=%d)\n",
		 mdev->version, (int)mdev->use_decoup, valid);
	return 0;
}

static const struct of_device_id unisoc_modem_of_match[] = {
	{ .compatible = "unisoc,modem" },
	{}
};
MODULE_DEVICE_TABLE(of, unisoc_modem_of_match);

static struct platform_driver unisoc_modem_driver = {
	.probe = unisoc_modem_probe,
	.driver = {
		.name = "unisoc-modem-loader",
		.of_match_table = unisoc_modem_of_match,
		.dev_groups = unisoc_modem_groups,
	},
};
module_platform_driver(unisoc_modem_driver);

MODULE_AUTHOR("RMX3830 Linux 7.1 port");
MODULE_DESCRIPTION("Minimal Unisoc modem syscon controller driver");
MODULE_LICENSE("GPL");
