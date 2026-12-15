// SPDX-License-Identifier: GPL-2.0-only
/*
 * Unisoc integrated WCN/GNSS (UMW2631 "l6") boot and firmware upload
 *
 * This is an original, reduced stage-1 implementation for the RMX3830
 * (UMS9230 HULK) port.  It is based on the observed power/reset ordering and
 * raw-firmware format of the existing hardware and on the public GPL-2.0
 * vendor WCN driver behaviour, without copying the vendor driver stack.
 *
 * The C51 is an *integrated* WCN, not the Marlin3 Lite SDIO part.  Its active
 * dtbo overlay describes the WCN as:
 *
 *     cpwcn-btwf {
 *         compatible = "unisoc,integrate_marlin";
 *         reg = <0x00 0x87000000 0x00 0x200000    // 2 MiB WCN RAM window
 *                0x00 0x7c00a000 0x00 0x74>;       // register block
 *         ...
 *     };
 *
 * which is why firmware reaches the core over a CPU-visible memory window
 * (wcn_write_data_to_phy_addr() in the vendor tree) rather than over SDIO
 * block writes: sdio1 ("sdio_wifi") is disabled on this board and the only
 * enabled controller, sdio3, is the eMMC bus.
 *
 * What this stage does:
 *   - binds the "unisoc,integrate_marlin" board node;
 *   - acquires the board regulators, clocks and GPIOs;
 *   - replays the sprd,ctrl-* register tables that gate the WCN core;
 *   - implements the observed power-on / reset / power-off sequence;
 *   - requests and validates the raw Cortex-M images (wcnmodem.bin and
 *     gnssmodem.bin), logs their vector-table metadata and version tags, and
 *     uploads wcnmodem.bin into the window read from the DT reg property.
 *
 * What this stage deliberately does not do:
 *   - it does not start the Cortex-M core; upload is gated behind the
 *     upload_firmware module parameter, off by default.
 *   - it has no SIPC transport, so Wi-Fi does not associate yet: the
 *     "sprd,sc2355-sipc-wifi" child still needs the SIPC glue.
 */

#include <linux/bits.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/firmware.h>
#include <linux/gpio/consumer.h>
#include <linux/io.h>
#include <linux/ioport.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/regulator/consumer.h>
#include <linux/string.h>
#include <linux/types.h>
#include <linux/unaligned.h>

#define UNISOC_WCN_DRV_NAME "unisoc-wcn-boot"

/*
 * Cortex-M link bases for the vector-table check.  These are the offsets the
 * firmware is linked at, i.e. relative to the WCN RAM window, so they are used
 * to sanity-check the image and not as physical addresses.  On the integrated
 * part the firmware target address *is* the window from the DT reg property
 * (0x87000000 on the C51), which is why nothing here hardcodes 0x40500000.
 *
 * The GNSS file on the live C51 (595,970 B) is larger than the vendor
 * M3L_GNSS_FIRMWARE_MAX_SIZE constant, so its upper bound is not enforced
 * here until the GNSS SRAM window is confirmed (Q32 in PROGRESS.md).
 */
#define UNISOC_INTEG_WCN_LINK_BASE 0x00100000u
#define UNISOC_INTEG_WCN_MAX_SIZE 0x00200000u
#define UNISOC_INTEG_GNSS_LINK_BASE 0x00050000u
#define UNISOC_INTEG_GNSS_IRAM_SIZE 0x0002b000u

/* sprd,ctrl-* tables on cpwcn-btwf: 10 control steps in the live overlay. */
#define UNISOC_WCN_CTRL_MAX 16

#define UNISOC_WCN_FW_STR_LEN 48

struct unisoc_wcn_image_info {
	u32 size;
	u32 initial_sp;
	u32 reset_vector;
	char version[UNISOC_WCN_FW_STR_LEN];
	char project[UNISOC_WCN_FW_STR_LEN];
};

struct unisoc_wcn_pmic_bound {
	bool present;
	char name[32];
	u32 cfg[4]; /* register, mask, unbound value, bound value */
};

struct unisoc_wcn {
	struct device *dev;
	struct mutex lock;

	struct regulator *dcxo18;
	struct regulator *dvdd12;
	struct regulator *avdd12;
	struct regulator *avdd33;

	struct clk *clk_32k;
	struct clk *clk_source;
	struct clk *clk_enable;

	struct gpio_desc *gpio_enable;
	struct gpio_desc *gpio_reset;
	struct gpio_desc *gpio_wakeup_ap;
	struct gpio_desc *gpio_irq_ap;

	bool bound_avdd12;
	bool bound_dcxo18;
	bool gen1_bound;
	struct unisoc_wcn_pmic_bound avdd12_parent_bound_chip;
	struct unisoc_wcn_pmic_bound avdd12_bound_wbreq;
	struct unisoc_wcn_pmic_bound avdd33_bound_wbreq;
	struct regmap *pmic_regmap;

	bool clk_32k_enabled;
	bool clk_enable_enabled;
	bool dcxo18_enabled;
	bool dvdd12_enabled;
	bool avdd12_enabled;
	bool avdd33_enabled;
	bool powered;

	struct unisoc_wcn_image_info wcn_image;
	struct unisoc_wcn_image_info gnss_image;

	/* Firmware upload window, from the DT reg property (0x87000000). */
	phys_addr_t wcn_ram_base;
	phys_addr_t wcn_ram_size;
	void __iomem *wcn_ram;

	/* sprd,ctrl-* register tables that gate the WCN core. */
	u32 ctrl_reg[UNISOC_WCN_CTRL_MAX];
	u32 ctrl_mask[UNISOC_WCN_CTRL_MAX];
	u32 ctrl_value[UNISOC_WCN_CTRL_MAX];
	u32 ctrl_rw_offset[UNISOC_WCN_CTRL_MAX];
	u32 ctrl_type[UNISOC_WCN_CTRL_MAX];
	u32 ctrl_us_delay[UNISOC_WCN_CTRL_MAX];
	int ctrl_num;
};

static bool auto_power;
static bool upload_firmware;

module_param(auto_power, bool, 0444);
MODULE_PARM_DESC(
	auto_power,
	"Power up the WCN core during probe (upload stays behind upload_firmware; default off)");

module_param(upload_firmware, bool, 0444);
MODULE_PARM_DESC(
	upload_firmware,
	"Write wcnmodem.bin into the WCN RAM window during probe (default off; needs auto_power)");

static int unisoc_wcn_get_regulator(struct device *dev, const char *id,
				    struct regulator **out)
{
	struct regulator *reg;

	reg = devm_regulator_get_optional(dev, id);
	if (IS_ERR(reg)) {
		if (PTR_ERR(reg) == -ENODEV) {
			*out = NULL;
			return 0;
		}
		return PTR_ERR(reg);
	}

	*out = reg;
	return 0;
}

static int unisoc_wcn_get_clock(struct device *dev, const char *id,
				struct clk **out)
{
	struct clk *clk;

	clk = devm_clk_get_optional(dev, id);
	if (IS_ERR(clk))
		return PTR_ERR(clk);

	*out = clk;
	return 0;
}

static int unisoc_wcn_get_gpio(struct device *dev, const char *id,
			       enum gpiod_flags flags, struct gpio_desc **out)
{
	struct gpio_desc *desc;

	desc = devm_gpiod_get_optional(dev, id, flags);
	if (IS_ERR(desc))
		return PTR_ERR(desc);

	*out = desc;
	return 0;
}

static int unisoc_wcn_get_regulator_any(struct device *dev,
					const char *const *ids, size_t count,
					struct regulator **out)
{
	size_t i;
	int ret;

	*out = NULL;
	for (i = 0; i < count; i++) {
		ret = unisoc_wcn_get_regulator(dev, ids[i], out);
		if (ret)
			return ret;
		if (*out)
			return 0;
	}
	return 0;
}

static int unisoc_wcn_get_gpio_any(struct device *dev, const char *const *ids,
				   size_t count, enum gpiod_flags flags,
				   struct gpio_desc **out)
{
	size_t i;
	int ret;

	*out = NULL;
	for (i = 0; i < count; i++) {
		ret = unisoc_wcn_get_gpio(dev, ids[i], flags, out);
		if (ret)
			return ret;
		if (*out)
			return 0;
	}
	return 0;
}

static void unisoc_wcn_parse_bound(struct device_node *np, const char *name,
				   struct unisoc_wcn_pmic_bound *bound)
{
	strscpy(bound->name, name, sizeof(bound->name));
	bound->present = false;
	memset(bound->cfg, 0, sizeof(bound->cfg));

	if (!of_property_read_u32_array(np, name, bound->cfg,
					ARRAY_SIZE(bound->cfg)))
		bound->present = true;
}

static struct regmap *unisoc_wcn_find_pmic_regmap(struct device *dev)
{
	static const char *const compatibles[] = {
		"sprd,sc27xx-syscon",
		"sprd,ump962x-syscon",
		"sprd,ump965x-syscon",
	};
	struct platform_device *regmap_pdev;
	struct device_node *np;
	struct regmap *map;
	size_t i;

	for (i = 0; i < ARRAY_SIZE(compatibles); i++) {
		np = of_find_compatible_node(NULL, NULL, compatibles[i]);
		if (!np)
			continue;

		regmap_pdev = of_find_device_by_node(np);
		of_node_put(np);
		if (!regmap_pdev) {
			dev_dbg(dev,
				"PMIC syscon %s is not a platform device\n",
				compatibles[i]);
			return NULL;
		}

		map = dev_get_regmap(regmap_pdev->dev.parent, NULL);
		put_device(&regmap_pdev->dev);
		if (IS_ERR_OR_NULL(map)) {
			dev_warn(dev, "no regmap for PMIC syscon %s\n",
				 compatibles[i]);
			return NULL;
		}

		dev_info(dev, "using PMIC syscon %s\n", compatibles[i]);
		return map;
	}

	return NULL;
}

static int unisoc_wcn_pmic_update(struct unisoc_wcn *wcn,
				  struct unisoc_wcn_pmic_bound *bound,
				  bool bound_state)
{
	u32 val;
	int ret;

	if (!wcn->pmic_regmap || !bound->present)
		return 0;

	val = bound_state ? bound->cfg[3] : bound->cfg[2];
	ret = regmap_update_bits(wcn->pmic_regmap, bound->cfg[0], bound->cfg[1],
				 val);
	if (ret)
		dev_warn(wcn->dev, "PMIC bound %s (%s) failed: %d\n",
			 bound->name, bound_state ? "set" : "clear", ret);

	usleep_range(1000, 2000);
	return 0;
}

static void unisoc_wcn_parent_bound_chip(struct unisoc_wcn *wcn, bool bound)
{
	if (!wcn->gen1_bound)
		return;

	unisoc_wcn_pmic_update(wcn, &wcn->avdd12_parent_bound_chip, bound);
}

static int unisoc_wcn_regulator_on(struct device *dev, struct regulator *reg,
				   int min_uv, int max_uv, bool *enabled)
{
	int ret;

	if (!reg)
		return 0;

	ret = regulator_set_voltage(reg, min_uv, max_uv);
	if (ret) {
		dev_err(dev, "regulator voltage %d..%d uV failed: %d\n", min_uv,
			max_uv, ret);
		return ret;
	}

	if (regulator_is_enabled(reg))
		return 0;

	ret = regulator_enable(reg);
	if (ret) {
		dev_err(dev, "regulator enable failed: %d\n", ret);
		return ret;
	}

	*enabled = true;
	return 0;
}

static void unisoc_wcn_regulator_off(struct device *dev, struct regulator *reg,
				     bool *enabled)
{
	int ret;

	if (!reg || !*enabled)
		return;

	if (regulator_is_enabled(reg)) {
		ret = regulator_disable(reg);
		if (ret)
			dev_warn(dev, "regulator disable failed: %d\n", ret);
	}

	*enabled = false;
}

static void unisoc_wcn_clock_off(struct unisoc_wcn *wcn)
{
	if (wcn->clk_enable_enabled) {
		clk_disable_unprepare(wcn->clk_enable);
		wcn->clk_enable_enabled = false;
	}

	if (wcn->clk_32k_enabled) {
		clk_disable_unprepare(wcn->clk_32k);
		wcn->clk_32k_enabled = false;
	}
}

static void unisoc_wcn_power_off_locked(struct unisoc_wcn *wcn)
{
	struct device *dev = wcn->dev;

	unisoc_wcn_pmic_update(wcn, &wcn->avdd12_bound_wbreq, false);
	unisoc_wcn_pmic_update(wcn, &wcn->avdd33_bound_wbreq, false);
	unisoc_wcn_parent_bound_chip(wcn, true);

	unisoc_wcn_regulator_off(dev, wcn->avdd33, &wcn->avdd33_enabled);
	if (!wcn->bound_dcxo18)
		unisoc_wcn_regulator_off(dev, wcn->dcxo18,
					 &wcn->dcxo18_enabled);
	unisoc_wcn_clock_off(wcn);

	gpiod_set_value_cansleep(wcn->gpio_enable, 0);
	gpiod_set_value_cansleep(wcn->gpio_reset, 0);

	unisoc_wcn_regulator_off(dev, wcn->dvdd12, &wcn->dvdd12_enabled);
	if (!wcn->bound_avdd12)
		unisoc_wcn_regulator_off(dev, wcn->avdd12,
					 &wcn->avdd12_enabled);

	wcn->powered = false;
}

static int unisoc_wcn_power_on(struct unisoc_wcn *wcn)
{
	struct device *dev = wcn->dev;
	int ret;

	mutex_lock(&wcn->lock);
	if (wcn->powered) {
		ret = 0;
		goto out;
	}

	unisoc_wcn_parent_bound_chip(wcn, false);

	/* VDDIO / DCXO 1.8 V rail (unless the board has it fixed on). */
	if (wcn->dcxo18) {
		ret = regulator_set_voltage(wcn->dcxo18, 1800000, 1800000);
		if (ret) {
			dev_err(dev, "dcxo18 voltage failed: %d\n", ret);
			goto err_off;
		}
		if (!wcn->bound_dcxo18 && !regulator_is_enabled(wcn->dcxo18)) {
			ret = regulator_enable(wcn->dcxo18);
			if (ret) {
				dev_err(dev, "dcxo18 enable failed: %d\n", ret);
				goto err_off;
			}
			wcn->dcxo18_enabled = true;
		}
	}

	if (wcn->clk_32k && wcn->clk_source) {
		ret = clk_set_parent(wcn->clk_32k, wcn->clk_source);
		if (ret)
			dev_warn(dev, "clk_32k set parent failed: %d\n", ret);
	}
	if (wcn->clk_32k) {
		ret = clk_set_rate(wcn->clk_32k, 32768);
		if (ret) {
			dev_err(dev, "clk_32k set rate failed: %d\n", ret);
			goto err_off;
		}
		ret = clk_prepare_enable(wcn->clk_32k);
		if (ret) {
			dev_err(dev, "clk_32k enable failed: %d\n", ret);
			goto err_off;
		}
		wcn->clk_32k_enabled = true;
	}
	if (wcn->clk_enable) {
		ret = clk_prepare_enable(wcn->clk_enable);
		if (ret) {
			dev_err(dev, "WCN enable clock failed: %d\n", ret);
			goto err_off;
		}
		wcn->clk_enable_enabled = true;
	}

	ret = unisoc_wcn_regulator_on(dev, wcn->dvdd12, 200000, 1200000,
				      &wcn->dvdd12_enabled);
	if (ret)
		goto err_off;

	/* Chip enable pulse, then wait before releasing reset. */
	gpiod_set_value_cansleep(wcn->gpio_enable, 0);
	usleep_range(1000, 2000);
	gpiod_set_value_cansleep(wcn->gpio_enable, 1);
	usleep_range(1000, 2000);
	usleep_range(4000, 5000);
	gpiod_set_value_cansleep(wcn->gpio_reset, 1);

	/* Analog 1.2 V rail after reset release. */
	usleep_range(4000, 5000);
	if (wcn->avdd12) {
		ret = regulator_set_voltage(wcn->avdd12, 1200000, 1200000);
		if (ret) {
			dev_err(dev, "avdd12 voltage failed: %d\n", ret);
			goto err_off;
		}
		if (!wcn->bound_avdd12 && !regulator_is_enabled(wcn->avdd12)) {
			ret = regulator_enable(wcn->avdd12);
			if (ret) {
				dev_err(dev, "avdd12 enable failed: %d\n", ret);
				goto err_off;
			}
			wcn->avdd12_enabled = true;
		}
	}
	unisoc_wcn_pmic_update(wcn, &wcn->avdd12_bound_wbreq, true);
	usleep_range(50, 60);

	/* Wi-Fi PA / BT / FM 3.3 V rail. */
	usleep_range(4000, 5000);
	ret = unisoc_wcn_regulator_on(dev, wcn->avdd33, 3300000, 3300000,
				      &wcn->avdd33_enabled);
	if (ret)
		goto err_off;
	unisoc_wcn_pmic_update(wcn, &wcn->avdd33_bound_wbreq, true);

	wcn->powered = true;
	dev_info(dev, "Marlin3 Lite WCN power/reset sequence complete\n");
	ret = 0;
	goto out;

err_off:
	unisoc_wcn_power_off_locked(wcn);
out:
	mutex_unlock(&wcn->lock);
	return ret;
}

static void unisoc_wcn_power_off(struct unisoc_wcn *wcn)
{
	mutex_lock(&wcn->lock);
	if (wcn->powered)
		dev_info(wcn->dev, "powering off Marlin3 Lite WCN\n");
	unisoc_wcn_power_off_locked(wcn);
	mutex_unlock(&wcn->lock);
}

static void unisoc_wcn_read_tag(const u8 *data, size_t size, const char *needle,
				char *out, size_t out_len)
{
	size_t needle_len = strlen(needle);
	size_t start, end, i;

	if (!out_len)
		return;

	out[0] = '\0';
	if (!needle_len || needle_len > size)
		return;

	for (start = 0; start + needle_len <= size; start++) {
		if (memcmp(data + start, needle, needle_len))
			continue;

		end = start;
		while (end < size && end - start < out_len - 1 &&
		       data[end] >= 0x20 && data[end] <= 0x7e)
			end++;

		for (i = start; i < end; i++)
			out[i - start] = data[i];
		out[end - start] = '\0';
		return;
	}
}

static int unisoc_wcn_parse_image(struct device *dev, const struct firmware *fw,
				  const char *name, u32 link_base, u32 max_size,
				  const char *version_tag,
				  const char *project_tag,
				  struct unisoc_wcn_image_info *info)
{
	u32 initial_sp, reset_vector, reset_addr;
	u64 image_end;
	int ret = 0;

	if (!fw || !fw->data || fw->size < 8) {
		dev_err(dev, "%s: firmware image is too small\n", name);
		return -EINVAL;
	}
	if (max_size && fw->size > max_size) {
		dev_err(dev,
			"%s: image %zu bytes exceeds WCN window %u bytes\n",
			name, fw->size, max_size);
		return -E2BIG;
	}

	initial_sp = get_unaligned_le32(fw->data);
	reset_vector = get_unaligned_le32(fw->data + 4);
	image_end = (u64)link_base + fw->size;

	if (!(reset_vector & BIT(0))) {
		dev_err(dev, "%s: reset vector 0x%08x is not a Thumb address\n",
			name, reset_vector);
		return -EINVAL;
	}

	reset_addr = reset_vector & ~BIT(0);
	if (reset_addr < link_base || (u64)reset_addr >= image_end) {
		dev_err(dev,
			"%s: reset target 0x%08x is outside 0x%08x..0x%08llx\n",
			name, reset_addr, link_base, image_end - 1);
		return -EINVAL;
	}
	if ((initial_sp & 0x3) || initial_sp < link_base ||
	    (u64)initial_sp > image_end) {
		dev_err(dev,
			"%s: initial SP 0x%08x is outside 0x%08x..0x%08llx\n",
			name, initial_sp, link_base, image_end);
		return -EINVAL;
	}

	memset(info, 0, sizeof(*info));
	info->size = fw->size;
	info->initial_sp = initial_sp;
	info->reset_vector = reset_vector;
	unisoc_wcn_read_tag(fw->data, fw->size, version_tag, info->version,
			    sizeof(info->version));
	unisoc_wcn_read_tag(fw->data, fw->size, project_tag, info->project,
			    sizeof(info->project));

	dev_info(
		dev,
		"%s: %zu bytes, link base 0x%08x, SP 0x%08x, reset 0x%08x, version '%s', project '%s'\n",
		name, fw->size, link_base, initial_sp, reset_vector,
		info->version[0] ? info->version : "?",
		info->project[0] ? info->project : "?");
	return ret;
}

static int unisoc_wcn_load_image(struct unisoc_wcn *wcn, const char *name,
				 u32 link_base, u32 max_size,
				 const char *version_tag,
				 const char *project_tag,
				 struct unisoc_wcn_image_info *info)
{
	const struct firmware *fw;
	int ret;

	ret = request_firmware(&fw, name, wcn->dev);
	if (ret) {
		dev_warn(
			wcn->dev,
			"request_firmware(%s) failed: %d (check firmware_class.path)\n",
			name, ret);
		return ret;
	}

	ret = unisoc_wcn_parse_image(wcn->dev, fw, name, link_base, max_size,
				     version_tag, project_tag, info);
	release_firmware(fw);
	return ret;
}

/*
 * The integrated WCN takes its firmware through a CPU-visible RAM window
 * described by the first reg entry of cpwcn-btwf.  The vendor driver does the
 * same: of_address_to_resource(np, 0, &res) then a vmap'd memcpy_toio
 * (wcn_write_data_to_phy_addr).  We map it once and keep it.
 */
static int unisoc_wcn_map_window(struct unisoc_wcn *wcn)
{
	struct device *dev = wcn->dev;
	struct resource res;
	int ret;

	ret = of_address_to_resource(dev->of_node, 0, &res);
	if (ret)
		return dev_err_probe(
			dev, ret, "no WCN RAM window in the DT reg property\n");

	if (!resource_size(&res))
		return dev_err_probe(dev, -EINVAL, "empty WCN RAM window\n");

	wcn->wcn_ram_base = res.start;
	wcn->wcn_ram_size = resource_size(&res);

	wcn->wcn_ram = devm_ioremap(dev, wcn->wcn_ram_base, wcn->wcn_ram_size);
	if (!wcn->wcn_ram)
		return dev_err_probe(
			dev, -ENOMEM,
			"cannot map the WCN RAM window at 0x%llx size 0x%llx\n",
			(u64)wcn->wcn_ram_base, (u64)wcn->wcn_ram_size);

	dev_info(dev, "WCN RAM window at 0x%llx size 0x%llx mapped\n",
		 (u64)wcn->wcn_ram_base, (u64)wcn->wcn_ram_size);
	return 0;
}

static int unisoc_wcn_parse_ctrl(struct unisoc_wcn *wcn)
{
	static const char *const names[] = {
		"sprd,ctrl-reg",       "sprd,ctrl-mask",     "sprd,ctrl-value",
		"sprd,ctrl-rw-offset", "sprd,ctrl-us-delay", "sprd,ctrl-type",
	};
	struct device *dev = wcn->dev;
	int num;
	size_t i;

	/*
	 * Every table is indexed by the same step number, so a short or long
	 * property would silently misalign the replay. Check them all.
	 */
	num = of_property_count_u32_elems(dev->of_node, names[0]);
	if (num <= 0 || num > UNISOC_WCN_CTRL_MAX)
		return dev_err_probe(dev, -EINVAL,
				     "%s has %d entries, expected 1..%d\n",
				     names[0], num, UNISOC_WCN_CTRL_MAX);

	for (i = 1; i < ARRAY_SIZE(names); i++) {
		int n = of_property_count_u32_elems(dev->of_node, names[i]);

		if (n != num)
			return dev_err_probe(
				dev, -EINVAL,
				"%s has %d entries but %s has %d\n", names[i],
				n, names[0], num);
	}

	wcn->ctrl_num = num;
	of_property_read_u32_array(dev->of_node, "sprd,ctrl-reg", wcn->ctrl_reg,
				   num);
	of_property_read_u32_array(dev->of_node, "sprd,ctrl-mask",
				   wcn->ctrl_mask, num);
	of_property_read_u32_array(dev->of_node, "sprd,ctrl-value",
				   wcn->ctrl_value, num);
	of_property_read_u32_array(dev->of_node, "sprd,ctrl-rw-offset",
				   wcn->ctrl_rw_offset, num);
	of_property_read_u32_array(dev->of_node, "sprd,ctrl-us-delay",
				   wcn->ctrl_us_delay, num);
	of_property_read_u32_array(dev->of_node, "sprd,ctrl-type",
				   wcn->ctrl_type, num);

	dev_info(dev, "parsed %d WCN control steps\n", wcn->ctrl_num);
	return 0;
}

/*
 * Walk the control table.  Each entry is (register, mask, value, read/write
 * offset); sprd,ctrl-type selects which of the node's syscons the step is
 * meant for.
 *
 * Nothing is written yet, on purpose: the fork's DTS does not describe any of
 * the six syscons (aon_apb, pmu_apb, wcncp_aon_apb, wcncp_aon_ahb, pub_apb,
 * wcncp_btwf_ahb), so there is no valid regmap to write through and guessing
 * one would poke an unrelated register.  Until those nodes exist this walks
 * the table, honours the documented settling delays and logs every step, so a
 * boot report shows exactly what the sequence would do.
 */
static void unisoc_wcn_walk_ctrl(struct unisoc_wcn *wcn)
{
	struct device *dev = wcn->dev;
	int i;

	for (i = 0; i < wcn->ctrl_num; i++) {
		dev_info(
			dev,
			"ctrl[%d] reg=0x%x mask=0x%x val=0x%x off=0x%x type=%u delay=%uus (not written)\n",
			i, wcn->ctrl_reg[i], wcn->ctrl_mask[i],
			wcn->ctrl_value[i], wcn->ctrl_rw_offset[i],
			wcn->ctrl_type[i], wcn->ctrl_us_delay[i]);

		if (wcn->ctrl_us_delay[i])
			usleep_range(wcn->ctrl_us_delay[i],
				     wcn->ctrl_us_delay[i] + 100);
	}

	dev_info(
		dev,
		"WCN control table walked (%d steps, no writes: syscons not described)\n",
		wcn->ctrl_num);
}

/*
 * Upload the raw Cortex-M image into the window.  The vendor driver writes the
 * file bytes straight into the window when the image carries no SEC_IMAGE_MAGIC
 * wrapper, which is the case for the C51's wcnmodem.bin, so this is a plain
 * copy with a bounds check against the DT window size.
 */
static int unisoc_wcn_upload(struct unisoc_wcn *wcn,
			     const struct unisoc_wcn_image_info *image,
			     const char *name)
{
	struct device *dev = wcn->dev;
	const struct firmware *fw;
	int ret;

	ret = request_firmware(&fw, name, dev);
	if (ret)
		return dev_err_probe(dev, ret, "cannot load %s\n", name);

	if (fw->size > wcn->wcn_ram_size) {
		dev_err(dev, "%s is %zu bytes, window is 0x%llx\n", name,
			fw->size, (u64)wcn->wcn_ram_size);
		ret = -EFBIG;
		goto out;
	}

	if (wcn->wcn_image.size && fw->size != image->size)
		dev_warn(dev, "%s changed between validation and upload\n",
			 name);

	memcpy_toio(wcn->wcn_ram, fw->data, fw->size);
	wmb();

	dev_info(dev, "uploaded %s (%zu bytes) to 0x%llx\n", name, fw->size,
		 (u64)wcn->wcn_ram_base);

	/* Read a word back so a dead window is obvious in dmesg. */
	dev_info(dev, "window[0] after upload = 0x%08x (image 0x%08x)\n",
		 ioread32(wcn->wcn_ram), get_unaligned_le32(fw->data));
	ret = 0;
out:
	release_firmware(fw);
	return ret;
}

static int unisoc_wcn_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *np = dev->of_node;
	struct unisoc_wcn *wcn;
	int ret;

	wcn = devm_kzalloc(dev, sizeof(*wcn), GFP_KERNEL);
	if (!wcn)
		return -ENOMEM;

	wcn->dev = dev;
	mutex_init(&wcn->lock);
	platform_set_drvdata(pdev, wcn);

	/*
	 * The integrated Marlin node uses the merlion/vddwcn property names,
	 * while the older SDIO description uses enable/reset/avdd12/avdd33.
	 * Accept both so the driver can describe either board variant.
	 */
	{
		static const char *const dcxo_ids[] = { "dcxo18", "dcxo1v8" };
		static const char *const dvdd_ids[] = { "dvdd12" };
		static const char *const avdd12_ids[] = { "avdd12", "vddwcn" };
		static const char *const avdd33_ids[] = { "avdd33",
							  "vddwifipa" };
		static const char *const enable_ids[] = { "merlion-chip-en",
							  "enable" };
		static const char *const reset_ids[] = { "merlion-rst",
							 "reset" };

		ret = unisoc_wcn_get_regulator_any(
			dev, dcxo_ids, ARRAY_SIZE(dcxo_ids), &wcn->dcxo18);
		if (ret)
			return dev_err_probe(dev, ret,
					     "failed to get DCXO supply\n");
		ret = unisoc_wcn_get_regulator_any(
			dev, dvdd_ids, ARRAY_SIZE(dvdd_ids), &wcn->dvdd12);
		if (ret)
			return dev_err_probe(dev, ret,
					     "failed to get DVDD supply\n");
		ret = unisoc_wcn_get_regulator_any(
			dev, avdd12_ids, ARRAY_SIZE(avdd12_ids), &wcn->avdd12);
		if (ret)
			return dev_err_probe(dev, ret,
					     "failed to get 1.2 V supply\n");
		ret = unisoc_wcn_get_regulator_any(
			dev, avdd33_ids, ARRAY_SIZE(avdd33_ids), &wcn->avdd33);
		if (ret)
			return dev_err_probe(dev, ret,
					     "failed to get 3.3 V supply\n");

		ret = unisoc_wcn_get_gpio_any(dev, enable_ids,
					      ARRAY_SIZE(enable_ids),
					      GPIOD_OUT_LOW, &wcn->gpio_enable);
		if (ret)
			return dev_err_probe(
				dev, ret, "failed to get chip-enable GPIO\n");
		ret = unisoc_wcn_get_gpio_any(dev, reset_ids,
					      ARRAY_SIZE(reset_ids),
					      GPIOD_OUT_LOW, &wcn->gpio_reset);
		if (ret)
			return dev_err_probe(dev, ret,
					     "failed to get reset GPIO\n");
	}

	ret = unisoc_wcn_get_clock(dev, "clk_32k", &wcn->clk_32k);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get clk_32k\n");
	ret = unisoc_wcn_get_clock(dev, "source", &wcn->clk_source);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get source clock\n");
	ret = unisoc_wcn_get_clock(dev, "enable", &wcn->clk_enable);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get enable clock\n");

	ret = unisoc_wcn_get_gpio(dev, "m2-wakeup-ap", GPIOD_IN,
				  &wcn->gpio_wakeup_ap);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get wakeup GPIO\n");
	ret = unisoc_wcn_get_gpio(dev, "m2-to-ap-irq", GPIOD_IN,
				  &wcn->gpio_irq_ap);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get IRQ GPIO\n");

	if (!wcn->gpio_enable || !wcn->gpio_reset)
		return dev_err_probe(dev, -EINVAL,
				     "enable and reset GPIOs are required\n");

	ret = unisoc_wcn_map_window(wcn);
	if (ret)
		return ret;

	ret = unisoc_wcn_parse_ctrl(wcn);
	if (ret)
		return ret;

	wcn->bound_avdd12 = of_property_read_bool(np, "bound-avdd12");
	wcn->bound_dcxo18 = of_property_read_bool(np, "bound-dcxo18");

	unisoc_wcn_parse_bound(np, "avdd12-parent-bound-chip",
			       &wcn->avdd12_parent_bound_chip);
	unisoc_wcn_parse_bound(np, "avdd12-bound-wbreq",
			       &wcn->avdd12_bound_wbreq);
	unisoc_wcn_parse_bound(np, "avdd33-bound-wbreq",
			       &wcn->avdd33_bound_wbreq);
	wcn->pmic_regmap = unisoc_wcn_find_pmic_regmap(dev);

	if (wcn->pmic_regmap && wcn->avdd12_parent_bound_chip.present) {
		u32 val = 0;
		u32 *cfg = wcn->avdd12_parent_bound_chip.cfg;

		ret = regmap_read(wcn->pmic_regmap, cfg[0], &val);
		if (!ret)
			wcn->gen1_bound = !!(val & cfg[1]);
		dev_info(
			dev,
			"PMIC parent bound register 0x%x = 0x%x (gen1_bound=%s)\n",
			cfg[0], val, wcn->gen1_bound ? "yes" : "no");
	}

	dev_info(
		dev,
		"resources: dcxo18=%s dvdd12=%s avdd12=%s avdd33=%s clk_32k=%s clk_source=%s clk_enable=%s\n",
		wcn->dcxo18 ? "yes" : "no", wcn->dvdd12 ? "yes" : "no",
		wcn->avdd12 ? "yes" : "no", wcn->avdd33 ? "yes" : "no",
		wcn->clk_32k ? "yes" : "no", wcn->clk_source ? "yes" : "no",
		wcn->clk_enable ? "yes" : "no");

	ret = unisoc_wcn_load_image(wcn, "wcnmodem.bin",
				    UNISOC_INTEG_WCN_LINK_BASE,
				    UNISOC_INTEG_WCN_MAX_SIZE, "MARLIN3_",
				    "sc2355_marlin3_lite", &wcn->wcn_image);
	if (ret)
		dev_warn(dev, "wcnmodem.bin validation skipped/failed: %d\n",
			 ret);
	else if (wcn->wcn_image.size > UNISOC_INTEG_WCN_MAX_SIZE)
		dev_warn(dev, "wcnmodem.bin exceeds the WCN window\n");

	ret = unisoc_wcn_load_image(wcn, "gnssmodem.bin",
				    UNISOC_INTEG_GNSS_LINK_BASE, 0, "GNSS_",
				    "W24.", &wcn->gnss_image);
	if (ret)
		dev_warn(dev, "gnssmodem.bin validation skipped/failed: %d\n",
			 ret);
	else if (wcn->gnss_image.size > UNISOC_INTEG_GNSS_IRAM_SIZE)
		dev_warn(
			dev,
			"gnssmodem.bin is %u bytes, larger than the GNSS IRAM constant %u (verify upload window before enabling GNSS)\n",
			wcn->gnss_image.size, UNISOC_INTEG_GNSS_IRAM_SIZE);

	if (auto_power) {
		ret = unisoc_wcn_power_on(wcn);
		if (ret)
			dev_err(dev, "auto power-on failed: %d\n", ret);
		else
			unisoc_wcn_walk_ctrl(wcn);

		if (!ret && upload_firmware) {
			ret = unisoc_wcn_upload(wcn, &wcn->wcn_image,
						"wcnmodem.bin");
			if (ret)
				dev_err(dev, "firmware upload failed: %d\n",
					ret);
		}
	}

	dev_info(
		dev,
		"stage-1 integrated WCN boot driver ready (upload=%s, SIPC not connected)\n",
		upload_firmware ? "enabled" : "off");
	return 0;
}

static void unisoc_wcn_remove(struct platform_device *pdev)
{
	struct unisoc_wcn *wcn = platform_get_drvdata(pdev);

	unisoc_wcn_power_off(wcn);
}

static const struct of_device_id unisoc_wcn_of_match[] = {
	{ .compatible = "unisoc,integrate_marlin" },
	{}
};
MODULE_DEVICE_TABLE(of, unisoc_wcn_of_match);

static struct platform_driver unisoc_wcn_driver = {
	.driver = {
		.name = UNISOC_WCN_DRV_NAME,
		.of_match_table = unisoc_wcn_of_match,
	},
	.probe = unisoc_wcn_probe,
	.remove = unisoc_wcn_remove,
};
module_platform_driver(unisoc_wcn_driver);

MODULE_FIRMWARE("wcnmodem.bin");
MODULE_FIRMWARE("gnssmodem.bin");
MODULE_DESCRIPTION(
	"Unisoc integrated Marlin WCN/GNSS stage-1 boot and firmware upload");
MODULE_LICENSE("GPL");
