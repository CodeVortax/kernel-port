// SPDX-License-Identifier: GPL-2.0-only
/*
 * Unisoc Marlin3 Lite WCN/GNSS boot and firmware validation
 *
 * This is an original, reduced stage-1 implementation for the RMX3830
 * (UMS9230 HULK) port.  It is based on the live C51 DT, the raw-firmware
 * format and the public GPL-2.0 vendor WCN driver behaviour, without copying
 * the vendor driver stack.
 *
 * The C51 is a Marlin3 Lite SDIO WCN: its live DT node has compatible
 * "unisoc,marlin3lite_sdio", sdhci-name = <&sdio1>, a clock/GPIO power
 * sequence, and vddwcn / vddwifipa / vddsim2 supplies.  The SDIO transport
 * runs over the dedicated sdio1 controller; sdio3 is the eMMC controller.
 *
 * What this stage does:
 *   - binds the "unisoc,marlin3lite_sdio" board node;
 *   - acquires the board regulators, clocks and GPIOs;
 *   - implements the vendor power-on / reset / power-off ordering;
 *   - requests and validates the raw Cortex-M images (wcnmodem.bin and
 *     gnssmodem.bin) and logs their vector-table metadata and version tags.
 *
 * What this stage deliberately does not do:
 *   - it has no SDIO transport or upload path yet, so it never writes the
 *     firmware into the WCN core or starts the Cortex-M cores.  The next
 *     stage is the minimal SDIO boot/upload transport derived from the vendor
 *     WCN protocol.
 */

#include <linux/bits.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/firmware.h>
#include <linux/gpio/consumer.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/regulator/consumer.h>
#include <linux/string.h>
#include <linux/types.h>
#include <linux/unaligned.h>

#define UNISOC_WCN_DRV_NAME "unisoc-wcn-boot"

/*
 * Marlin3 Lite Cortex-M link bases and WCN firmware window.  The GNSS file on
 * the live C51 is larger than the M3L_GNSS_FIRMWARE_MAX_SIZE constant in the
 * vendor headers, so its upper bound is intentionally not enforced here until
 * the actual GNSS SRAM window is confirmed (tracked as Q32 in PROGRESS.md).
 */
#define UNISOC_M3L_WCN_LINK_BASE 0x00100000u
#define UNISOC_M3L_WCN_MAX_SIZE 0x000e7400u
#define UNISOC_M3L_GNSS_LINK_BASE 0x00050000u
#define UNISOC_M3L_GNSS_IRAM_SIZE 0x0002b000u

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
};

static bool auto_power;

module_param(auto_power, bool, 0444);
MODULE_PARM_DESC(
	auto_power,
	"Power up the WCN core during probe (transport is not connected yet; default off)");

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

static void unisoc_wcn_parse_bound(struct device_node *np, const char *name,
				   struct unisoc_wcn_pmic_bound *bound)
{
	strscpy(bound->name, name, sizeof(bound->name));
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

	unisoc_wcn_regulator_off(dev, wcn->dvdd12, &wcn->dvdd12_enabled);
	if (!wcn->bound_avdd12)
		unisoc_wcn_regulator_off(dev, wcn->avdd12,
					 &wcn->avdd12_enabled);

	/* reset is active-low: logical 1 asserts reset (physical low). */
	gpiod_set_value_cansleep(wcn->gpio_reset, 1);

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

	if (wcn->clk_32k) {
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

	/* Chip-enable pulse (active high), then release active-low reset. */
	gpiod_set_value_cansleep(wcn->gpio_enable, 0);
	usleep_range(1000, 2000);
	gpiod_set_value_cansleep(wcn->gpio_enable, 1);
	usleep_range(4000, 5000);
	gpiod_set_value_cansleep(wcn->gpio_reset, 0);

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

static int unisoc_wcn_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *np = dev->of_node;
	struct unisoc_wcn *wcn;
	const char *wcn_fw_name = "wcnmodem.bin";
	const char *gnss_fw_name = "gnssmodem.bin";
	int ret;

	wcn = devm_kzalloc(dev, sizeof(*wcn), GFP_KERNEL);
	if (!wcn)
		return -ENOMEM;

	wcn->dev = dev;
	mutex_init(&wcn->lock);
	platform_set_drvdata(pdev, wcn);

	ret = unisoc_wcn_get_regulator(dev, "dcxo18", &wcn->dcxo18);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get dcxo18 supply\n");
	ret = unisoc_wcn_get_regulator(dev, "dvdd12", &wcn->dvdd12);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get dvdd12 supply\n");
	ret = unisoc_wcn_get_regulator(dev, "avdd12", &wcn->avdd12);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get avdd12 supply\n");
	ret = unisoc_wcn_get_regulator(dev, "avdd33", &wcn->avdd33);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get avdd33 supply\n");

	ret = unisoc_wcn_get_clock(dev, "clk_32k", &wcn->clk_32k);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get clk_32k\n");
	ret = unisoc_wcn_get_clock(dev, "source", &wcn->clk_source);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get source clock\n");
	ret = unisoc_wcn_get_clock(dev, "enable", &wcn->clk_enable);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get enable clock\n");

	ret = unisoc_wcn_get_gpio(dev, "enable", GPIOD_OUT_LOW,
				  &wcn->gpio_enable);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get enable GPIO\n");
	ret = unisoc_wcn_get_gpio(dev, "reset", GPIOD_OUT_HIGH,
				  &wcn->gpio_reset);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get reset GPIO\n");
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

	/*
	 * The vendor driver configures the 32 kHz parent/rate once at probe
	 * and treats errors as non-fatal; power-on only enables the clocks.
	 */
	if (wcn->clk_32k && wcn->clk_source) {
		ret = clk_set_parent(wcn->clk_32k, wcn->clk_source);
		if (ret)
			dev_warn(dev, "clk_32k set parent failed: %d\n", ret);
	}
	if (wcn->clk_32k) {
		ret = clk_set_rate(wcn->clk_32k, 32768);
		if (ret)
			dev_warn(dev, "clk_32k set rate failed: %d\n", ret);
	}

	of_property_read_string(np, "firmware-name", &wcn_fw_name);
	of_property_read_string(np, "gnss-firmware-name", &gnss_fw_name);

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

	ret = unisoc_wcn_load_image(wcn, wcn_fw_name,
				    UNISOC_M3L_WCN_LINK_BASE,
				    UNISOC_M3L_WCN_MAX_SIZE, "MARLIN3_",
				    "sc2355_marlin3_lite", &wcn->wcn_image);
	if (ret)
		dev_warn(dev, "%s: validation skipped/failed: %d\n",
			 wcn_fw_name, ret);
	else if (wcn->wcn_image.size > UNISOC_M3L_WCN_MAX_SIZE)
		dev_warn(dev, "%s exceeds Marlin3 Lite WCN window\n",
			 wcn_fw_name);

	ret = unisoc_wcn_load_image(wcn, gnss_fw_name,
				    UNISOC_M3L_GNSS_LINK_BASE, 0, "GNSS_",
				    "W24.", &wcn->gnss_image);
	if (ret)
		dev_warn(dev, "%s: validation skipped/failed: %d\n",
			 gnss_fw_name, ret);
	else if (wcn->gnss_image.size > UNISOC_M3L_GNSS_IRAM_SIZE)
		dev_warn(
			dev,
			"%s is %u bytes, larger than the M3L GNSS IRAM constant %u (verify upload window before enabling GNSS)\n",
			gnss_fw_name, wcn->gnss_image.size,
			UNISOC_M3L_GNSS_IRAM_SIZE);

	if (auto_power) {
		ret = unisoc_wcn_power_on(wcn);
		if (ret)
			dev_err(dev, "auto power-on failed: %d\n", ret);
	}

	dev_info(
		dev,
		"stage-1 WCN boot driver ready (no SDIO upload transport yet)\n");
	return 0;
}

static void unisoc_wcn_remove(struct platform_device *pdev)
{
	struct unisoc_wcn *wcn = platform_get_drvdata(pdev);

	unisoc_wcn_power_off(wcn);
}

static const struct of_device_id unisoc_wcn_of_match[] = {
	{ .compatible = "unisoc,marlin3lite_sdio" },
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
	"Unisoc Marlin3 Lite WCN/GNSS stage-1 boot and firmware validation");
MODULE_LICENSE("GPL");
