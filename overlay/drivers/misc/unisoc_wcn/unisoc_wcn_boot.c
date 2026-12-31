// SPDX-License-Identifier: GPL-2.0-only
/*
 * Unisoc Marlin3 Lite WCN/GNSS boot and firmware validation
 *
 * This is an original, reduced boot-transport implementation for the RMX3830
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
 *   - options: SDIO boot transport for sdio1: requests the card scan once the
 *     chip is powered, sets the system-address window through function-0 FBR
 *     0x15c..0x15f using the public sdio_f0 helpers, streams through the
 *     function-1 CMD53 data window (address 0x0f), uploads the WCN image to
 *     system 0x40500000, releases the Cortex-M reset, runs the CALI handshake
 *     and polls for ready at 0x405e73b0;
 *   - an optional guarded GNSS power-domain open/readback probe;
 *   - optional default-off GNSS upload and start gates that mirror the vendor
 *     request_firmware path (full linear raw image to system 0x40a50000),
 *     reset release at 0x40bc8280, CALI/efuse reads and the bootstatus poll.
 * Every hardware-touching step is behind its own module parameter that
 * defaults to off, and logs what it would do when disabled.
 *
 * What this driver deliberately does not do:
 *   - no packet mode, no slave interrupt, no PM/sleep, no SIPC;
 *   - no GNSS calibration restore/writeback or Wi-Fi/BT/FM;
 *   - no claim that Q32's full GNSS window has been verified on hardware
 *     (the readback probe and the upload offset log are the checks).
 */

#include <linux/bits.h>
#include <linux/clk.h>
#include <linux/completion.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/errno.h>
#include <linux/firmware.h>
#include <linux/gpio/consumer.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/mmc/card.h>
#include <linux/mmc/host.h>
#include <linux/mmc/sdio.h>
#include <linux/mmc/sdio_func.h>
#include <linux/mmc/sdio_ids.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/regulator/consumer.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/types.h>
#include <linux/unaligned.h>
#include <linux/workqueue.h>

#include "unisoc_wcn_core.h"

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

/*
 * SDIO / system-address constants.  Source: vendor GPL
 * bsp/unisoc_wcn_bsp/sdio/sdiohal.h and include/umw2652_glb.h,
 * include/marlin3_base_glb.h.
 */
#define WCN_SDIO_BLKSZ 840u /* SDIOHAL_BLK_SIZE */
#define WCN_SDIO_BYTE_MAX 512u /* vendor max_bytes() ceiling */
#define WCN_SDIO_DT_ADDR 0x0f /* SDIOHAL_DT_MODE_ADDR */
#define WCN_SDIO_PKT_ADDR 0x20 /* SDIOHAL_PACKET_MODE_ADDR */
#define WCN_SDIO_PKT_MAX (256u * 1024u)
#define WCN_SDIO_FBR_SYSADDR0 0x15c /* ..0x15f, accessed as "function 0" */
#define WCN_SDIO_CCCR_ABORT 0x06
#define WCN_SDIO_BOUNCE_64K (64u * 1024u)
#define WCN_SDIO_BOUNCE_32K (32u * 1024u)
/*
 * Function-0 AON registers used by the vendor slp/cp interface
 * (marlin3_base_glb.h, sdio_int.h).  REG_PUB_INT_EN0 is a byte register:
 * bit0 mem_save_bin, bit1 wakeup_ack, bit2 req_slp, bit3 wifi_open,
 * bit4 bt_open, bit5 wifi_close, bit6 bt_close, bit7 gnss_cali_done.
 * Vendor sdio_pub_int_btwf_en0() sets bits 0/2/3/4/5/6 (0x7d) before the
 * WCN reset release; sdio_pub_int_gnss_en0() sets bit7 (0x80) before the
 * GNSS reset release on unisoc_wcn_slp=true parts (Marlin3 Lite).
 */
#define WCN_AON_PUB_INT_EN0 0x1c0u
#define WCN_PUB_INT_WCN_MASK 0x7du
#define WCN_PUB_INT_GNSS_BIT 0x80u

#define WCN_M3L_CP_START_ADDR 0x40500000u /* CP_START_ADDR */
#define WCN_M3L_SYNC_ADDR 0x405e73b0u /* M3L_SYNC_ADDR == start + 0xe73b0 */
#define WCN_M3L_CP_RESET_REG 0x40088288u /* M3L_CP_RESET_REG, bit0 = reset */
#define WCN_M3L_CHIPID_REG 0x4083c208u /* M3L_CHIPID_REG */
#define WCN_AON_APB_CHIP_SLP_REG (0x4083c000u + 0x000c)
#define WCN_AON_APB_PD_GNSS_CFG4 (0x4083c000u + 0x00c8)
#define WCN_AON_FORCE_DEEP_SLEEP BIT(3)
#define WCN_AON_GNSS_SS_PWRON_FINISH BIT(12)
#define WCN_AON_GNSS_PWR_FINISH BIT(13)
#define WCN_M3L_GNSS_CP_START_ADDR 0x40a50000u /* M3L_GNSS_CP_START_ADDR */
/*
 * GNSS image/control constants from vendor umw2652_glb.h and gnss_common.h.
 * The live C51 gnssmodem.bin is 0x91802 bytes; the vendor request_firmware
 * path writes the whole raw file linearly without M3L_GNSS_FIRMWARE_MAX_SIZE
 * (0x2b000) clamping.  The live DT dump windows cover file offsets
 * 0x00000..0x2b000 (IRAM at 0x40a50000) and 0x30000..0x60000 (DRAM at
 * 0x40a80000, reached at the same linear address 0x40a50000 + offset).
 * Q32 is the hardware confirmation of the rest of that linear image.
 */
#define WCN_M3L_GNSS_UPLOAD_MAX 0x00091802u /* verified C51 raw image length */
#define WCN_M3L_GNSS_CP_RESET_REG 0x40bc8280u /* M3L_GNSS_CP_RESET_REG */
#define WCN_M3L_GNSS_CALI_ADDR 0x40aabf4cu
#define WCN_M3L_GNSS_CALI_SIZE 0x1cu
#define WCN_M3L_GNSS_CALI_DONE_FLAG 0x01314520u
#define WCN_M3L_GNSS_EFUSE_ADDR 0x40aabf40u
#define WCN_M3L_GNSS_EFUSE_SIZE 12u
#define WCN_M3L_GNSS_BOOTSTATUS_ADDR 0x40aabf6cu
#define WCN_M3L_GNSS_BOOTSTATUS_MAGIC 0x12345678u
#define WCN_SYNC_IN_PROGRESS 0xf0f0f0f0u
#define WCN_SYNC_CALI_WAITING 0xf0f0f0f1u
#define WCN_SYNC_CALI_WRITE_DONE 0xf0f0f0f2u
#define WCN_SYNC_ALL_FINISHED 0xf0f0f0ffu
#define WCN_SYNC_TSX_DAC_OFF 0x18 /* offsetof(wcn_sync_info_t, tsx_dac_data) */
#define WCN_SYNC_INFO_SIZE 28 /* sizeof(struct wcn_sync_info_t) (packed) */
#define WCN_TSX_DAC_DEFAULT 0xffffu /* marlin_tsx_cali_data_get() default */
#define WCN_SEC_IMAGE_MAGIC 0x42544844u /* "BTHD": signed wrapper, refused */
/* Image must end before the sync area that starts at CP_START + 0xe73b0. */
#define WCN_M3L_IMAGE_UPLOAD_MAX (WCN_M3L_SYNC_ADDR - WCN_M3L_CP_START_ADDR)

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
	struct mutex transport_lock;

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

	/* SDIO transport (stage 2) */
	const char *wcn_fw_name;
	const char *gnss_fw_name;
	struct device_node *host_np; /* sdhci-name phandle (sdio1) */
	struct sdio_func *func1;
	struct mmc_host *mmc_host; /* pinned host for mmc_detect_change() */
	void *bounce;
	size_t bounce_size;
	struct work_struct boot_work;
	struct delayed_work scan_work;
	unsigned int scan_retries;
	bool boot_attempted;
	bool gnss_domain_open;
	bool removing;
};

static bool auto_power;
static bool sdio_transport;
static bool sdio_readback;
static bool pub_int_en0;
static bool gnss_readback;
static bool gnss_upload;
static bool gnss_start;
static bool upload_firmware;
static bool start_core;

module_param(auto_power, bool, 0444);
MODULE_PARM_DESC(auto_power,
		 "Power up the WCN core during probe (default off)");
module_param(sdio_transport, bool, 0444);
MODULE_PARM_DESC(
	sdio_transport,
	"Register the SDIO function driver and bring up func1 on the sdio1 card (default off)");
module_param(sdio_readback, bool, 0444);
MODULE_PARM_DESC(
	sdio_readback,
	"After SDIO is up, read (never write) chip-id/reset/sleep/sync registers and the WCN window head (default off)");
module_param(pub_int_en0, bool, 0444);
MODULE_PARM_DESC(
	pub_int_en0,
	"Before reset release, set vendor slp PUB_INT_EN0 bits through function-0 AON register 0x1c0 (WCN 0x7d, GNSS 0x80); requires sdio_transport and the matching start gate (default off)");
module_param(gnss_readback, bool, 0444);
MODULE_PARM_DESC(
	gnss_readback,
	"Open the GNSS power domain via PD_GNSS_SS_AON_CFG4 and read GNSS window probe points (default off)");
module_param(gnss_upload, bool, 0444);
MODULE_PARM_DESC(
	gnss_upload,
	"Upload raw gnssmodem.bin linearly to system 0x40a50000 as vendor request_firmware does; requires sdio_transport (default off)");
module_param(gnss_start, bool, 0444);
MODULE_PARM_DESC(
	gnss_start,
	"After a successful GNSS upload release reset 0x40bc8280 and read GNSS CALI/efuse/bootstatus; requires gnss_upload (default off)");
module_param(upload_firmware, bool, 0444);
MODULE_PARM_DESC(
	upload_firmware,
	"Upload wcnmodem.bin to system 0x40500000 over SDIO; requires sdio_transport (default off)");
module_param(start_core, bool, 0444);
MODULE_PARM_DESC(
	start_core,
	"After a successful upload release the WCN Cortex-M reset and run the CALI/ready handshake; requires upload_firmware (default off)");

/* Single-instance device (one WCN on the board), set by platform probe. */
static struct unisoc_wcn *g_wcn;
static DEFINE_MUTEX(unisoc_wcn_instance_lock);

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
	wcn->gnss_domain_open = false;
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

/* ------------------------------------------------------------------ */
/* Minimal polled SDIO transport (stage 2)                             */
/* ------------------------------------------------------------------ */

/*
 * Function-0 access.  The Marlin3 Lite function reports 0x0000:0x0000 and
 * its boot protocol needs function-0 writes outside the vendor CCCR window:
 * the system-address FBR bytes 0x15c..0x15f, the AON PUB_INT_EN0 byte at
 * 0x1c0 and the CCCR I/O abort register 0x06.  unisoc_wcn_sdio_probe() marks
 * the card with MMC_QUIRK_LENIENT_FN0, so the public sdio_f0_readb()/
 * sdio_f0_writeb() helpers accept those addresses.  No fake struct sdio_func
 * or private mmc_io_rw_direct() is needed (closes Q37).
 */
static int unisoc_wcn_set_sysaddr(struct unisoc_wcn *wcn, u32 addr)
{
	struct sdio_func *f = wcn->func1;
	int i, err = 0;

	for (i = 0; i < 4 && !err; i++)
		sdio_f0_writeb(f, (addr >> (8 * i)) & 0xff,
			       WCN_SDIO_FBR_SYSADDR0 + i, &err);
	return err;
}

static void unisoc_wcn_sdio_abort(struct unisoc_wcn *wcn)
{
	struct sdio_func *f = wcn->func1;
	int err = 0;

	/* CCCR I/O abort for function 1 (vendor sdiohal_abort()). */
	sdio_f0_writeb(f, 0x01, WCN_SDIO_CCCR_ABORT, &err);
	dev_warn(wcn->dev, "SDIO abort issued (err %d)\n", err);
}

static size_t unisoc_wcn_chunk(struct sdio_func *f, size_t remainder)
{
	/* One CMD53 per chunk with the address held at 0x0f (vendor dt_write). */
	if (remainder >= f->cur_blksize)
		return f->cur_blksize;
	return min_t(size_t, remainder, WCN_SDIO_BYTE_MAX);
}

/* Stream @len bytes to system address @addr (CP auto-increments the address). */
static int unisoc_wcn_dt_write(struct unisoc_wcn *wcn, u32 addr,
			       const void *src, size_t len)
{
	struct sdio_func *f = wcn->func1;
	size_t done = 0;
	int ret;

	sdio_claim_host(f);
	ret = unisoc_wcn_set_sysaddr(wcn, addr);
	while (!ret && done < len) {
		size_t piece = min(len - done, wcn->bounce_size);
		size_t off = 0;

		memcpy(wcn->bounce, src + done, piece);
		while (!ret && off < piece) {
			size_t chunk = unisoc_wcn_chunk(f, piece - off);

			ret = sdio_memcpy_toio(f, WCN_SDIO_DT_ADDR,
					       wcn->bounce + off, chunk);
			off += chunk;
		}
		done += piece;
	}
	if (ret) {
		dev_err(wcn->dev, "dt write 0x%08x+0x%zx failed: %d\n", addr,
			done, ret);
		unisoc_wcn_sdio_abort(wcn);
	}
	sdio_release_host(f);
	return ret;
}

static int unisoc_wcn_dt_read(struct unisoc_wcn *wcn, u32 addr, void *dst,
			      size_t len)
{
	struct sdio_func *f = wcn->func1;
	size_t done = 0;
	int ret;

	sdio_claim_host(f);
	ret = unisoc_wcn_set_sysaddr(wcn, addr);
	while (!ret && done < len) {
		size_t piece = min(len - done, wcn->bounce_size);
		size_t off = 0;

		while (!ret && off < piece) {
			size_t chunk = unisoc_wcn_chunk(f, piece - off);

			ret = sdio_memcpy_fromio(f, wcn->bounce + off,
						 WCN_SDIO_DT_ADDR, chunk);
			off += chunk;
		}
		if (!ret)
			memcpy(dst + done, wcn->bounce, piece);
		done += piece;
	}
	if (ret) {
		dev_err(wcn->dev, "dt read 0x%08x+0x%zx failed: %d\n", addr,
			done, ret);
		unisoc_wcn_sdio_abort(wcn);
	}
	sdio_release_host(f);
	return ret;
}

/* 32-bit register access: vendor sdiohal_readl()/sdiohal_writel(). */
static int unisoc_wcn_readl(struct unisoc_wcn *wcn, u32 addr, u32 *val)
{
	struct sdio_func *f = wcn->func1;
	int ret;

	sdio_claim_host(f);
	ret = unisoc_wcn_set_sysaddr(wcn, addr);
	if (!ret)
		*val = sdio_readl(f, WCN_SDIO_DT_ADDR, &ret);
	if (ret) {
		dev_err(wcn->dev, "readl 0x%08x failed: %d\n", addr, ret);
		unisoc_wcn_sdio_abort(wcn);
	}
	sdio_release_host(f);
	return ret;
}

/*
 * Vendor slp PUB_INT_EN0 setup (sdio_pub_int_btwf_en0()/gnss_en0()) through
 * function-0 CMD52 (sdiohal_aon_readb()/writeb()).  Read-modify-write so all
 * unrelated bit enables are preserved, then read back and log the result.
 */
static int unisoc_wcn_pub_int_en0_set(struct unisoc_wcn *wcn, u8 mask,
				      const char *who)
{
	struct sdio_func *f = wcn->func1;
	u8 before = 0, after = 0, readback = 0;
	int ret = 0;

	sdio_claim_host(f);
	before = sdio_f0_readb(f, WCN_AON_PUB_INT_EN0, &ret);
	if (!ret) {
		after = before | mask;
		sdio_f0_writeb(f, after, WCN_AON_PUB_INT_EN0, &ret);
		if (!ret)
			readback = sdio_f0_readb(f, WCN_AON_PUB_INT_EN0,
						 &ret);
	}
	if (ret) {
		dev_err(wcn->dev,
			"AON PUB_INT_EN0 mask 0x%02x (%s) failed: %d\n",
			mask, who, ret);
		unisoc_wcn_sdio_abort(wcn);
	} else {
		dev_info(wcn->dev,
			 "AON PUB_INT_EN0 0x%02x -> 0x%02x (readback 0x%02x, mask 0x%02x, %s)\n",
			 before, after, readback, mask, who);
	}
	sdio_release_host(f);
	return ret;
}

static int unisoc_wcn_writel(struct unisoc_wcn *wcn, u32 addr, u32 val)
{
	struct sdio_func *f = wcn->func1;
	int ret;

	sdio_claim_host(f);
	ret = unisoc_wcn_set_sysaddr(wcn, addr);
	if (!ret)
		sdio_writel(f, val, WCN_SDIO_DT_ADDR, &ret);
	if (ret) {
		dev_err(wcn->dev, "writel 0x%08x failed: %d\n", addr, ret);
		unisoc_wcn_sdio_abort(wcn);
	}
	sdio_release_host(f);
	return ret;
}

/* ------------------------------------------------------------------ */
/* Transport hooks for the open WCN service core                      */
/* ------------------------------------------------------------------ */

int unisoc_wcn_transport_is_ready(void)
{
	struct unisoc_wcn *wcn = READ_ONCE(g_wcn);

	return wcn && READ_ONCE(wcn->func1);
}
EXPORT_SYMBOL_GPL(unisoc_wcn_transport_is_ready);

static int unisoc_wcn_desc_irq(struct gpio_desc *desc)
{
	int irq;

	if (!desc)
		return -ENODEV;
	irq = gpiod_to_irq(desc);
	if (irq < 0)
		return irq;
	if (!irq)
		return -ENODEV;
	return irq;
}

int unisoc_wcn_transport_get_irqs(unsigned int *wake_irq,
				  unsigned int *pub_irq)
{
	struct unisoc_wcn *wcn = READ_ONCE(g_wcn);
	int wake;
	int pub;

	if (!wake_irq || !pub_irq)
		return -EINVAL;
	if (!wcn)
		return -ENODEV;

	wake = unisoc_wcn_desc_irq(wcn->gpio_wakeup_ap);
	if (wake < 0)
		return wake;
	pub = unisoc_wcn_desc_irq(wcn->gpio_irq_ap);
	if (pub < 0)
		return pub;
	if (wake == pub)
		return -EINVAL;

	*wake_irq = (unsigned int)wake;
	*pub_irq = (unsigned int)pub;
	return 0;
}
EXPORT_SYMBOL_GPL(unisoc_wcn_transport_get_irqs);

int unisoc_wcn_transport_readl(u32 addr, u32 *val)
{
	struct unisoc_wcn *wcn = READ_ONCE(g_wcn);
	int ret;

	if (!val)
		return -EINVAL;
	if (!wcn)
		return -ENODEV;

	mutex_lock(&wcn->transport_lock);
	if (!READ_ONCE(wcn->func1))
		ret = -ENODEV;
	else
		ret = unisoc_wcn_readl(wcn, addr, val);
	mutex_unlock(&wcn->transport_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(unisoc_wcn_transport_readl);

int unisoc_wcn_transport_writel(u32 addr, u32 val)
{
	struct unisoc_wcn *wcn = READ_ONCE(g_wcn);
	int ret;

	if (!wcn)
		return -ENODEV;

	mutex_lock(&wcn->transport_lock);
	if (!READ_ONCE(wcn->func1))
		ret = -ENODEV;
	else
		ret = unisoc_wcn_writel(wcn, addr, val);
	mutex_unlock(&wcn->transport_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(unisoc_wcn_transport_writel);

int unisoc_wcn_transport_dt_read(u32 addr, void *buf, size_t len)
{
	struct unisoc_wcn *wcn = READ_ONCE(g_wcn);
	int ret;

	if (!buf || !len)
		return -EINVAL;
	if (!wcn)
		return -ENODEV;

	mutex_lock(&wcn->transport_lock);
	if (!READ_ONCE(wcn->func1))
		ret = -ENODEV;
	else
		ret = unisoc_wcn_dt_read(wcn, addr, buf, len);
	mutex_unlock(&wcn->transport_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(unisoc_wcn_transport_dt_read);

int unisoc_wcn_transport_dt_write(u32 addr, const void *buf, size_t len)
{
	struct unisoc_wcn *wcn = READ_ONCE(g_wcn);
	int ret;

	if (!buf || !len)
		return -EINVAL;
	if (!wcn)
		return -ENODEV;

	mutex_lock(&wcn->transport_lock);
	if (!READ_ONCE(wcn->func1))
		ret = -ENODEV;
	else
		ret = unisoc_wcn_dt_write(wcn, addr, buf, len);
	mutex_unlock(&wcn->transport_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(unisoc_wcn_transport_dt_write);

int unisoc_wcn_transport_aon_readb(u32 addr, u8 *val)
{
	struct unisoc_wcn *wcn = READ_ONCE(g_wcn);
	struct sdio_func *f;
	int ret = 0;

	if (!val)
		return -EINVAL;
	if (!wcn)
		return -ENODEV;

	mutex_lock(&wcn->transport_lock);
	f = READ_ONCE(wcn->func1);
	if (!f) {
		ret = -ENODEV;
		goto out;
	}
	sdio_claim_host(f);
	*val = sdio_f0_readb(f, addr, &ret);
	if (ret) {
		dev_err(wcn->dev, "aon readb 0x%03x failed: %d\n", addr, ret);
		unisoc_wcn_sdio_abort(wcn);
	}
	sdio_release_host(f);
out:
	mutex_unlock(&wcn->transport_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(unisoc_wcn_transport_aon_readb);

int unisoc_wcn_transport_aon_writeb(u32 addr, u8 val)
{
	struct unisoc_wcn *wcn = READ_ONCE(g_wcn);
	struct sdio_func *f;
	int ret = 0;

	if (!wcn)
		return -ENODEV;

	mutex_lock(&wcn->transport_lock);
	f = READ_ONCE(wcn->func1);
	if (!f) {
		ret = -ENODEV;
		goto out;
	}
	sdio_claim_host(f);
	sdio_f0_writeb(f, val, addr, &ret);
	if (ret) {
		dev_err(wcn->dev, "aon writeb 0x%03x failed: %d\n", addr, ret);
		unisoc_wcn_sdio_abort(wcn);
	}
	sdio_release_host(f);
out:
	mutex_unlock(&wcn->transport_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(unisoc_wcn_transport_aon_writeb);

int unisoc_wcn_transport_pkt_read(void *buf, size_t len)
{
	struct unisoc_wcn *wcn = READ_ONCE(g_wcn);
	struct sdio_func *f;
	int ret = 0;

	if (!buf || !len || (len & 3) || len > WCN_SDIO_PKT_MAX)
		return -EINVAL;
	if (!wcn)
		return -ENODEV;

	mutex_lock(&wcn->transport_lock);
	f = READ_ONCE(wcn->func1);
	if (!f) {
		ret = -ENODEV;
		goto out;
	}
	sdio_claim_host(f);
	ret = sdio_readsb(f, buf, WCN_SDIO_PKT_ADDR, (int)len);
	if (ret) {
		dev_err(wcn->dev,
			"packet read %zu bytes at 0x%02x failed: %d\n", len,
			WCN_SDIO_PKT_ADDR, ret);
		unisoc_wcn_sdio_abort(wcn);
	}
	sdio_release_host(f);
out:
	mutex_unlock(&wcn->transport_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(unisoc_wcn_transport_pkt_read);

int unisoc_wcn_transport_pkt_write(const void *buf, size_t len)
{
	struct unisoc_wcn *wcn = READ_ONCE(g_wcn);
	struct sdio_func *f;
	int ret = 0;

	if (!buf || !len || (len & 3) || len > WCN_SDIO_PKT_MAX)
		return -EINVAL;
	if (!wcn)
		return -ENODEV;

	mutex_lock(&wcn->transport_lock);
	f = READ_ONCE(wcn->func1);
	if (!f) {
		ret = -ENODEV;
		goto out;
	}
	sdio_claim_host(f);
	ret = sdio_writesb(f, WCN_SDIO_PKT_ADDR, (void *)buf, (int)len);
	if (ret) {
		dev_err(wcn->dev,
			"packet write %zu bytes at 0x%02x failed: %d\n", len,
			WCN_SDIO_PKT_ADDR, ret);
		unisoc_wcn_sdio_abort(wcn);
	}
	sdio_release_host(f);
out:
	mutex_unlock(&wcn->transport_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(unisoc_wcn_transport_pkt_write);

/* Read-only experiment: nothing is written to the chip. */
static void unisoc_wcn_do_readback(struct unisoc_wcn *wcn)
{
	static const struct {
		u32 addr;
		const char *name;
	} regs[] = {
		{ WCN_M3L_CHIPID_REG, "chip id (AON APB 0x208)" },
		{ WCN_M3L_CP_RESET_REG, "WCN CP reset reg (bit0 = reset)" },
		{ WCN_AON_APB_CHIP_SLP_REG, "CHIP_SLP (bit12/13 = GNSS pwr ok)" },
		{ WCN_AON_APB_PD_GNSS_CFG4, "PD_GNSS_SS_AON_CFG4" },
		{ WCN_M3L_SYNC_ADDR, "sync init_status" },
	};
	u8 sync[WCN_SYNC_INFO_SIZE];
	u8 head[16];
	u8 aon_pub_int_en0 = 0;
	int aon_ret = 0;
	size_t i;
	u32 v;

	for (i = 0; i < ARRAY_SIZE(regs); i++) {
		if (unisoc_wcn_readl(wcn, regs[i].addr, &v))
			return;
		dev_info(wcn->dev, "readback 0x%08x = 0x%08x  %s\n",
			 regs[i].addr, v, regs[i].name);
	}
	sdio_claim_host(wcn->func1);
	aon_pub_int_en0 = sdio_f0_readb(wcn->func1, WCN_AON_PUB_INT_EN0,
					&aon_ret);
	sdio_release_host(wcn->func1);
	if (aon_ret)
		dev_warn(wcn->dev,
			 "readback function-0 AON PUB_INT_EN0 (0x%03x) failed: %d\n",
			 WCN_AON_PUB_INT_EN0, aon_ret);
	else
		dev_info(wcn->dev,
			 "readback function-0 AON PUB_INT_EN0 (0x%03x) = 0x%02x\n",
			 WCN_AON_PUB_INT_EN0, aon_pub_int_en0);
	if (!unisoc_wcn_dt_read(wcn, WCN_M3L_SYNC_ADDR, sync, sizeof(sync)))
		dev_info(wcn->dev, "readback sync area: %*ph\n",
			 (int)sizeof(sync), sync);
	if (!unisoc_wcn_dt_read(wcn, WCN_M3L_CP_START_ADDR, head, sizeof(head)))
		dev_info(wcn->dev, "readback 0x%08x: %*ph\n",
			 WCN_M3L_CP_START_ADDR, (int)sizeof(head), head);
	dev_info(wcn->dev,
		 "GNSS windows are not read here: enable gnss_readback to open the GNSS power domain first (vendor gnss_powerdomain_open() writes PD_GNSS_SS_AON_CFG4); see Q32 notes\n");
}

/*
 * Open the GNSS power domain as vendor gnss_powerdomain_open() does: clear
 * FORCE_DEEP_SLEEP in PD_GNSS_SS_AON_CFG4, then poll CHIP_SLP bits 12/13 up
 * to 3 times at 3..6 ms.  Unlike the vendor path, fail if the domain does not
 * report power-up so we never read GNSS windows while still gated.
 */
static int unisoc_wcn_gnss_open_domain(struct unisoc_wcn *wcn)
{
	u32 v;
	int i, ret;

	ret = unisoc_wcn_readl(wcn, WCN_AON_APB_PD_GNSS_CFG4, &v);
	if (ret)
		return ret;
	dev_info(wcn->dev, "GNSS PD_GNSS_SS_AON_CFG4 before: 0x%08x\n", v);
	v &= ~WCN_AON_FORCE_DEEP_SLEEP;
	ret = unisoc_wcn_writel(wcn, WCN_AON_APB_PD_GNSS_CFG4, v);
	if (ret)
		return ret;

	for (i = 0; i < 3; i++) {
		usleep_range(3000, 6000);
		ret = unisoc_wcn_readl(wcn, WCN_AON_APB_CHIP_SLP_REG, &v);
		if (ret)
			return ret;
		dev_info(wcn->dev, "GNSS power-up poll %d: CHIP_SLP 0x%08x\n",
			 i, v);
		if (v & (WCN_AON_GNSS_SS_PWRON_FINISH |
			 WCN_AON_GNSS_PWR_FINISH))
			return 0;
	}
	dev_err(wcn->dev,
		"GNSS domain did not report power-up after 3 polls (CHIP_SLP 0x%08x)\n",
		v);
	return -ETIMEDOUT;
}

static int unisoc_wcn_gnss_ensure_domain(struct unisoc_wcn *wcn)
{
	int ret;

	if (wcn->gnss_domain_open)
		return 0;
	ret = unisoc_wcn_gnss_open_domain(wcn);
	if (!ret)
		wcn->gnss_domain_open = true;
	return ret;
}

/* Standalone Q32 probe: no GNSS upload, reset or start. */
static void unisoc_wcn_do_gnss_readback(struct unisoc_wcn *wcn)
{
	static const struct {
		u32 offset;
		const char *where;
	} probes[] = {
		{ 0x00000, "image start (SP/reset vectors in file)" },
		{ 0x2b000, "first M3L_GNSS_FIRMWARE_MAX_SIZE boundary" },
		{ 0x30000, "end of inferred zero gap" },
		{ 0x53fc0, "Thumb code block in file layout" },
		{ 0x60000, "end of second inferred segment" },
		{ 0x88000, "start of printable-ASCII tail" },
		{ 0x917f0, "near end of file (16 bytes, file ends at 0x91802)" },
	};
	u8 buf[16];
	size_t i;
	int ret;

	dev_info(wcn->dev,
		 "GNSS readback: opening GNSS power domain (writes PD_GNSS_SS_AON_CFG4)\n");
	ret = unisoc_wcn_gnss_ensure_domain(wcn);
	if (ret)
		return;

	for (i = 0; i < ARRAY_SIZE(probes); i++) {
		ret = unisoc_wcn_dt_read(wcn,
					 WCN_M3L_GNSS_CP_START_ADDR +
						 probes[i].offset,
					 buf, sizeof(buf));
		if (ret) {
			dev_err(wcn->dev,
				"GNSS read +0x%05x failed: %d (stopping probe)\n",
				probes[i].offset, ret);
			return;
		}
		dev_info(wcn->dev,
			 "GNSS +0x%05x (0x%08x): %*ph  %s\n",
			 probes[i].offset,
			 WCN_M3L_GNSS_CP_START_ADDR + probes[i].offset,
			 (int)sizeof(buf), buf, probes[i].where);
	}
	dev_info(wcn->dev,
		 "GNSS window probe done; no GNSS upload/start was performed\n");
}

static int unisoc_wcn_upload_wcn(struct unisoc_wcn *wcn)
{
	const struct firmware *fw;
	struct unisoc_wcn_image_info info;
	int ret;

	ret = request_firmware(&fw, wcn->wcn_fw_name, wcn->dev);
	if (ret) {
		dev_err(wcn->dev, "request_firmware(%s): %d\n",
			wcn->wcn_fw_name, ret);
		return ret;
	}

	if (fw->size >= 4 &&
	    get_unaligned_le32(fw->data) == WCN_SEC_IMAGE_MAGIC) {
		dev_err(wcn->dev,
			"%s is a signed (BTHD) wrapper; not supported\n",
			wcn->wcn_fw_name);
		ret = -EOPNOTSUPP;
		goto out;
	}
	if (fw->size > WCN_M3L_IMAGE_UPLOAD_MAX) {
		dev_err(wcn->dev,
			"%s is %zu bytes; the sync area starts at +0x%x\n",
			wcn->wcn_fw_name, fw->size, WCN_M3L_IMAGE_UPLOAD_MAX);
		ret = -E2BIG;
		goto out;
	}
	ret = unisoc_wcn_parse_image(wcn->dev, fw, wcn->wcn_fw_name,
				     UNISOC_M3L_WCN_LINK_BASE,
				     UNISOC_M3L_WCN_MAX_SIZE, "MARLIN3_",
				     "sc2355_marlin3_lite", &info);
	if (ret)
		goto out;

	dev_info(wcn->dev, "uploading %zu bytes to system 0x%08x\n", fw->size,
		 WCN_M3L_CP_START_ADDR);
	ret = unisoc_wcn_dt_write(wcn, WCN_M3L_CP_START_ADDR, fw->data,
				  fw->size);
	if (!ret)
		dev_info(wcn->dev, "upload finished\n");
out:
	release_firmware(fw);
	return ret;
}

static int unisoc_wcn_upload_gnss(struct unisoc_wcn *wcn)
{
	const struct firmware *fw;
	struct unisoc_wcn_image_info info;
	int ret;

	ret = request_firmware(&fw, wcn->gnss_fw_name, wcn->dev);
	if (ret) {
		dev_err(wcn->dev, "request_firmware(%s): %d\n",
			wcn->gnss_fw_name, ret);
		return ret;
	}

	if (fw->size >= 4 &&
	    get_unaligned_le32(fw->data) == WCN_SEC_IMAGE_MAGIC) {
		dev_err(wcn->dev,
			"%s is a signed (BTHD) wrapper; not supported\n",
			wcn->gnss_fw_name);
		ret = -EOPNOTSUPP;
		goto out;
	}
	if (fw->size > WCN_M3L_GNSS_UPLOAD_MAX) {
		dev_err(wcn->dev,
			"%s is %zu bytes; C51 full-image cap is %u bytes\n",
			wcn->gnss_fw_name, fw->size,
			WCN_M3L_GNSS_UPLOAD_MAX);
		ret = -E2BIG;
		goto out;
	}
	ret = unisoc_wcn_parse_image(wcn->dev, fw, wcn->gnss_fw_name,
				     UNISOC_M3L_GNSS_LINK_BASE, 0, "GNSS_",
				     "W24.", &info);
	if (ret)
		goto out;

	ret = unisoc_wcn_gnss_ensure_domain(wcn);
	if (ret)
		goto out;

	dev_info(wcn->dev,
		 "uploading %zu bytes linearly to system 0x%08x (vendor request_firmware path; Q32 window still under test)\n",
		 fw->size, WCN_M3L_GNSS_CP_START_ADDR);
	ret = unisoc_wcn_dt_write(wcn, WCN_M3L_GNSS_CP_START_ADDR, fw->data,
				  fw->size);
	if (!ret)
		dev_info(wcn->dev,
			 "GNSS upload finished (failed-address logs would identify a Q32 hole)\n");
out:
	release_firmware(fw);
	return ret;
}

static int unisoc_wcn_gnss_release_reset(struct unisoc_wcn *wcn)
{
	u32 v;
	int ret;

	ret = unisoc_wcn_readl(wcn, WCN_M3L_GNSS_CP_RESET_REG, &v);
	if (ret)
		return ret;
	dev_info(wcn->dev, "GNSS reset reg before: 0x%08x\n", v);
	v &= ~BIT(0);
	ret = unisoc_wcn_writel(wcn, WCN_M3L_GNSS_CP_RESET_REG, v);
	if (ret)
		return ret;
	ret = unisoc_wcn_readl(wcn, WCN_M3L_GNSS_CP_RESET_REG, &v);
	if (!ret)
		dev_info(wcn->dev, "GNSS reset reg after: 0x%08x\n", v);
	return ret;
}

/*
 * Read-only diagnostic after GNSS reset release, mirroring vendor
 * gnss_backup_data() (15 x 100 ms for the CALI flag, then efuse) and
 * gnss_boot_wait() (125 x 20 ms for 0x12345678 at GNSS bootstatus).
 */
static int unisoc_wcn_gnss_wait_state(struct unisoc_wcn *wcn)
{
	u8 cali[WCN_M3L_GNSS_CALI_SIZE];
	u8 efuse[WCN_M3L_GNSS_EFUSE_SIZE];
	u8 raw[4];
	u32 status = 0;
	bool cali_done = false;
	int i, ret;

	for (i = 0; i < 15; i++) {
		ret = unisoc_wcn_dt_read(wcn, WCN_M3L_GNSS_CALI_ADDR, cali,
					 sizeof(cali));
		if (ret)
			return ret;
		if (get_unaligned_le32(cali) == WCN_M3L_GNSS_CALI_DONE_FLAG) {
			cali_done = true;
			break;
		}
		msleep(100);
	}
	if (cali_done) {
		dev_info(wcn->dev,
			 "GNSS CALI flag set after %d polls: %*ph\n", i,
			 (int)sizeof(cali), cali);
		ret = unisoc_wcn_dt_read(wcn, WCN_M3L_GNSS_EFUSE_ADDR,
					 efuse, sizeof(efuse));
		if (!ret)
			dev_info(wcn->dev, "GNSS efuse: %*ph\n",
				 (int)sizeof(efuse), efuse);
		else
			dev_warn(wcn->dev, "GNSS efuse read failed: %d\n",
				 ret);
	} else {
		dev_warn(wcn->dev,
			 "GNSS CALI flag not set after 15 polls (last first word 0x%08x)\n",
			 get_unaligned_le32(cali));
	}

	ret = 0;
	for (i = 0; i < 125; i++) {
		ret = unisoc_wcn_dt_read(wcn, WCN_M3L_GNSS_BOOTSTATUS_ADDR,
					 raw, sizeof(raw));
		if (ret)
			return ret;
		status = get_unaligned_le32(raw);
		if (status == WCN_M3L_GNSS_BOOTSTATUS_MAGIC) {
			dev_info(wcn->dev,
				 "GNSS bootstatus magic seen after %d polls\n",
				 i);
			return 0;
		}
		msleep(20);
	}
	dev_warn(wcn->dev,
		 "GNSS bootstatus magic not seen after 125 polls (last 0x%08x)\n",
		 status);
	return -ETIMEDOUT;
}

/* Release the Cortex-M reset: read, clear bit 0, write (marlin_start_run). */
static int unisoc_wcn_release_reset(struct unisoc_wcn *wcn)
{
	u32 v;
	int ret;

	ret = unisoc_wcn_readl(wcn, WCN_M3L_CP_RESET_REG, &v);
	if (ret)
		return ret;
	dev_info(wcn->dev, "CP reset reg before: 0x%08x\n", v);
	v &= ~BIT(0);
	ret = unisoc_wcn_writel(wcn, WCN_M3L_CP_RESET_REG, v);
	if (ret)
		return ret;
	ret = unisoc_wcn_readl(wcn, WCN_M3L_CP_RESET_REG, &v);
	if (!ret)
		dev_info(wcn->dev, "CP reset reg after: 0x%08x\n", v);
	return ret;
}

/*
 * marlin_write_cali_data(): wait (66 x 3..5 ms) for the firmware's
 * SYNC_CALI_WAITING, write the 16-bit TSX DAC value at sync+0x18, then
 * SYNC_CALI_WRITE_DONE.  The firmware side is the handshake at 0x103db2.
 * Note: the firmware polls for the 0xf0f0f0f2 acknowledge only 150 times
 * and then continues anyway ([BLOB] 0x103dd2..0x103de2), so a missed
 * acknowledge delays/degrades rather than hard-blocks readiness.
 */
static int unisoc_wcn_cali(struct unisoc_wcn *wcn)
{
	__le16 dac = cpu_to_le16(WCN_TSX_DAC_DEFAULT);
	u32 v = 0;
	int i, ret;

	for (i = 0; i <= 65; i++) {
		ret = unisoc_wcn_readl(wcn, WCN_M3L_SYNC_ADDR, &v);
		if (ret)
			return ret;
		if (v != WCN_SYNC_CALI_WAITING) {
			usleep_range(3000, 5000);
			continue;
		}
		ret = unisoc_wcn_dt_write(wcn,
					  WCN_M3L_SYNC_ADDR +
						  WCN_SYNC_TSX_DAC_OFF,
					  &dac, sizeof(dac));
		if (ret)
			return ret;
		ret = unisoc_wcn_writel(wcn, WCN_M3L_SYNC_ADDR,
					WCN_SYNC_CALI_WRITE_DONE);
		if (!ret)
			dev_info(wcn->dev,
				 "CALI acknowledged after %d polls (tsx dac 0x%04x)\n",
				 i, WCN_TSX_DAC_DEFAULT);
		return ret;
	}
	dev_err(wcn->dev, "CP never reached SYNC_CALI_WAITING (last 0x%08x)\n",
		v);
	return -ETIMEDOUT;
}

/* check_cp_ready(): 201 x 3..5 ms for SYNC_ALL_FINISHED. */
static int unisoc_wcn_wait_ready(struct unisoc_wcn *wcn)
{
	u8 sync[WCN_SYNC_INFO_SIZE];
	u32 status = 0;
	int i, ret;

	for (i = 0; i <= 200; i++) {
		ret = unisoc_wcn_dt_read(wcn, WCN_M3L_SYNC_ADDR, sync,
					 sizeof(sync));
		if (ret)
			return ret;
		usleep_range(3000, 5000);
		status = get_unaligned_le32(sync);
		if (status == WCN_SYNC_ALL_FINISHED) {
			dev_info(wcn->dev, "CP ready after %d polls: %*ph\n", i,
				 (int)sizeof(sync), sync);
			return 0;
		}
	}
	dev_err(wcn->dev, "CP not ready, init_status 0x%08x: %*ph\n", status,
		(int)sizeof(sync), sync);
	return -ETIMEDOUT;
}

static void unisoc_wcn_boot_work(struct work_struct *work)
{
	struct unisoc_wcn *wcn = container_of(work, struct unisoc_wcn,
					      boot_work);
	int ret;

	if (!wcn->func1)
		return;

	dev_info(wcn->dev,
		 "SDIO func1 up (blksz %u); gates: readback=%d pub_int_en0=%d gnss_readback=%d gnss_upload=%d gnss_start=%d upload=%d start=%d\n",
		 wcn->func1->cur_blksize, sdio_readback, pub_int_en0,
		 gnss_readback, gnss_upload, gnss_start, upload_firmware,
		 start_core);

	if (sdio_readback)
		unisoc_wcn_do_readback(wcn);
	else
		dev_info(wcn->dev,
			 "would read back chip-id/reset/sync regs (sdio_readback=0)\n");

	if (gnss_readback)
		unisoc_wcn_do_gnss_readback(wcn);
	else
		dev_info(wcn->dev,
			 "would open GNSS power domain/read GNSS probe points (gnss_readback=0)\n");

	if (!gnss_upload && !upload_firmware) {
		dev_info(wcn->dev,
			 "would upload %s to 0x%08x (gnss_upload=0)\n",
			 wcn->gnss_fw_name, WCN_M3L_GNSS_CP_START_ADDR);
		dev_info(wcn->dev,
			 "would upload %s to 0x%08x (upload_firmware=0)\n",
			 wcn->wcn_fw_name, WCN_M3L_CP_START_ADDR);
		if (gnss_start)
			dev_warn(wcn->dev,
				 "gnss_start=1 ignored without gnss_upload=1\n");
		return;
	}
	if (wcn->boot_attempted) {
		dev_warn(wcn->dev, "boot already attempted for this power cycle; power-cycle the chip first\n");
		return;
	}
	wcn->boot_attempted = true;

	/* Vendor first-boot order uploads/starts GNSS before BT/Wi-Fi. */
	if (gnss_upload) {
		ret = unisoc_wcn_upload_gnss(wcn);
		if (ret) {
			dev_err(wcn->dev, "GNSS upload failed: %d\n", ret);
			if (!upload_firmware)
				return;
		} else if (!gnss_start) {
			dev_info(wcn->dev,
				 "would clear bit0 of 0x%08x and read GNSS CALI/efuse/bootstatus (gnss_start=0)\n",
				 WCN_M3L_GNSS_CP_RESET_REG);
		} else {
			ret = 0;
			if (pub_int_en0) {
				ret = unisoc_wcn_pub_int_en0_set(
					wcn, WCN_PUB_INT_GNSS_BIT,
					"GNSS gnss_cali_done");
			} else {
				dev_info(wcn->dev,
					 "would set AON PUB_INT_EN0 bit7 (GNSS gnss_cali_done) before reset release (pub_int_en0=0)\n");
			}
			if (!ret)
				ret = unisoc_wcn_gnss_release_reset(wcn);
			if (!ret)
				ret = unisoc_wcn_gnss_wait_state(wcn);
			if (ret)
				dev_err(wcn->dev, "GNSS start failed: %d\n",
					ret);
			else
				dev_info(wcn->dev, "GNSS boot confirmed\n");
		}
	} else {
		dev_info(wcn->dev,
			 "would upload %s to 0x%08x (gnss_upload=0)\n",
			 wcn->gnss_fw_name, WCN_M3L_GNSS_CP_START_ADDR);
		if (gnss_start)
			dev_warn(wcn->dev,
				 "gnss_start=1 ignored without gnss_upload=1\n");
	}

	if (!upload_firmware) {
		dev_info(wcn->dev,
			 "would upload %s to system 0x%08x (upload_firmware=0)\n",
			 wcn->wcn_fw_name, WCN_M3L_CP_START_ADDR);
		return;
	}

	ret = unisoc_wcn_upload_wcn(wcn);
	if (ret)
		return;

	if (!start_core) {
		dev_info(wcn->dev,
			 "would clear bit0 of 0x%08x, run CALI and wait for 0x%08x at 0x%08x (start_core=0)\n",
			 WCN_M3L_CP_RESET_REG, WCN_SYNC_ALL_FINISHED,
			 WCN_M3L_SYNC_ADDR);
		return;
	}

	if (pub_int_en0) {
		ret = unisoc_wcn_pub_int_en0_set(wcn, WCN_PUB_INT_WCN_MASK,
						  "WCN BT/Wi-Fi/slp");
		if (ret)
			return;
	} else {
		dev_info(wcn->dev,
			 "would set AON PUB_INT_EN0 mask 0x%02x (WCN BT/Wi-Fi/slp) before reset release (pub_int_en0=0)\n",
			 WCN_PUB_INT_WCN_MASK);
	}

	ret = unisoc_wcn_release_reset(wcn);
	if (ret)
		return;
	ret = unisoc_wcn_cali(wcn);
	if (ret)
		dev_warn(wcn->dev, "CALI handshake failed: %d (continuing to poll)\n", ret);
	ret = unisoc_wcn_wait_ready(wcn);
	dev_info(wcn->dev, "WCN boot %s\n", ret ? "FAILED" : "complete");
#if IS_ENABLED(CONFIG_UNISOC_WCN_CORE)
	if (!ret) {
		ret = unisoc_wcn_core_attach(wcn->dev);
		if (ret) {
			dev_warn(wcn->dev, "WCN core attach failed: %d\n", ret);
		} else {
			struct device_node *child = NULL;
			struct platform_device *wlan_pdev;

			/*
			 * The WLAN child deferred its probe until the core
			 * attached.  Kick it now that the transport is ready.
			 */
			for_each_child_of_node(wcn->dev->of_node, child) {
				if (!of_device_is_compatible(child,
							     "sprd,sc2355-sdio-wifi"))
					continue;
				wlan_pdev = of_find_device_by_node(child);
				if (wlan_pdev) {
					device_reprobe(&wlan_pdev->dev);
					put_device(&wlan_pdev->dev);
				}
				break;
			}
			of_node_put(child);
		}
	}
#endif
}

#define WCN_SCAN_RETRIES 100U
#define WCN_SCAN_DELAY_MS 50U

/*
 * The SDIO-only sdio1 controller clears MMC_CAP_NEEDS_POLL, so no card scan
 * happens unless the WCN driver requests one after power-on.  Find the
 * mmc_host class device that sdhci-sprd created under our sdhci-name phandle
 * without including an SDHCI-private header.  The returned mmc_host carries
 * a device reference owned by the caller.
 */
static int unisoc_wcn_match_mmc_host(struct device *dev, const void *data)
{
	const char *name;

	(void)data;
	if (!dev->class)
		return 0;
	name = dev_name(dev);
	if (!name || !strstarts(name, "mmc"))
		return 0;
	return name[3] >= '0' && name[3] <= '9';
}

static struct mmc_host *unisoc_wcn_get_mmc_host(struct unisoc_wcn *wcn)
{
	struct platform_device *pdev;
	struct device *child;

	if (!wcn->host_np)
		return NULL;

	pdev = of_find_device_by_node(wcn->host_np);
	if (!pdev)
		return NULL;

	child = device_find_child(&pdev->dev, NULL,
				  unisoc_wcn_match_mmc_host);
	put_device(&pdev->dev);
	if (!child)
		return NULL;

	return container_of(child, struct mmc_host, class_dev);
}

static void unisoc_wcn_scan_work(struct work_struct *work)
{
	struct unisoc_wcn *wcn = container_of(to_delayed_work(work),
					      struct unisoc_wcn, scan_work);
	struct mmc_host *host;

	host = unisoc_wcn_get_mmc_host(wcn);
	if (!host) {
		if (wcn->scan_retries++ < WCN_SCAN_RETRIES) {
			schedule_delayed_work(&wcn->scan_work,
					      msecs_to_jiffies(WCN_SCAN_DELAY_MS));
			return;
		}
		dev_warn(wcn->dev,
			 "sdhci-name phandle has no mmc host after %u retries; SDIO card scan not requested\n",
			 WCN_SCAN_RETRIES);
		return;
	}

	if (wcn->mmc_host && wcn->mmc_host != host) {
		put_device(&wcn->mmc_host->class_dev);
		wcn->mmc_host = NULL;
	}
	if (wcn->mmc_host)
		put_device(&host->class_dev);
	else
		wcn->mmc_host = host;

	dev_info(wcn->dev, "requesting SDIO card scan on %s\n",
		 mmc_hostname(wcn->mmc_host));
	mmc_detect_change(wcn->mmc_host, 0);
}

static int unisoc_wcn_sdio_probe(struct sdio_func *func,
				 const struct sdio_device_id *id)
{
	struct unisoc_wcn *wcn;
	struct mmc_host *host = func->card->host;
	int ret;

	mutex_lock(&unisoc_wcn_instance_lock);
	wcn = READ_ONCE(g_wcn);

	/*
	 * The vendor match table is SDIO_DEVICE(0, 0), which is not a wildcard
	 * in mainline.  Real IDs are unread (Q35), so match any card but accept
	 * only function 1 on the controller named by sdhci-name.
	 */
	if (!wcn || !wcn->host_np || func->num != 1 ||
	    dev_of_node(host->parent) != wcn->host_np) {
		ret = -ENODEV;
		goto out_instance;
	}

	mutex_lock(&wcn->lock);
	if (wcn->removing || READ_ONCE(g_wcn) != wcn) {
		ret = -ENODEV;
		goto out_wcn;
	}
	if (wcn->func1) {
		ret = -EBUSY;
		goto out_wcn;
	}

	wcn->bounce_size = WCN_SDIO_BOUNCE_64K;
	wcn->bounce = kmalloc(wcn->bounce_size, GFP_KERNEL);
	if (!wcn->bounce) {
		wcn->bounce_size = WCN_SDIO_BOUNCE_32K;
		wcn->bounce = kmalloc(wcn->bounce_size, GFP_KERNEL);
	}
	if (!wcn->bounce) {
		ret = -ENOMEM;
		goto err_free;
	}

	/*
	 * The chip reports SDIO ID 0000:0000 and the boot protocol needs
	 * function-0 writes at 0x15c..0x15f, 0x1c0 and 0x06.  Mark the card
	 * lenient so the public sdio_f0_readb()/sdio_f0_writeb() helpers
	 * permit those addresses; no fake struct sdio_func is needed.
	 */
	func->card->quirks |= MMC_QUIRK_LENIENT_FN0;

	sdio_claim_host(func);
	ret = sdio_enable_func(func);
	if (!ret) {
		if (func->card->host->max_blk_size < WCN_SDIO_BLKSZ) {
			dev_err(wcn->dev,
				"sdio1 host max_blk_size %u is below required block size %u\n",
				func->card->host->max_blk_size,
				WCN_SDIO_BLKSZ);
			ret = -EINVAL;
		} else {
			ret = sdio_set_block_size(func, WCN_SDIO_BLKSZ);
		}
		if (ret)
			sdio_disable_func(func);
	}
	sdio_release_host(func);
	if (ret) {
		dev_err(wcn->dev,
			"enable func1 / block size failed: %d (host max_blk_size=%u, func max_blksize=%u)\n",
			ret, func->card->host->max_blk_size,
			func->max_blksize);
		goto err_free;
	}

	wcn->func1 = func;
	sdio_set_drvdata(func, wcn);
	dev_info(wcn->dev,
		 "SDIO card %04x:%04x found on sdio1 (blksz %u, func max_blksize %u, host max_blk_size %u)\n",
		 func->vendor, func->device, func->cur_blksize,
		 func->max_blksize, func->card->host->max_blk_size);
	schedule_work(&wcn->boot_work);
	mutex_unlock(&wcn->lock);
	mutex_unlock(&unisoc_wcn_instance_lock);
	return 0;

err_free:
	kfree(wcn->bounce);
	wcn->bounce = NULL;
out_wcn:
	mutex_unlock(&wcn->lock);
out_instance:
	mutex_unlock(&unisoc_wcn_instance_lock);
	return ret;
}

static void unisoc_wcn_sdio_remove(struct sdio_func *func)
{
	struct unisoc_wcn *wcn = sdio_get_drvdata(func);
	int ret;

	if (!wcn)
		return;

	cancel_work_sync(&wcn->boot_work);
#if IS_ENABLED(CONFIG_UNISOC_WCN_CORE)
	unisoc_wcn_core_detach();
#endif
	mutex_lock(&wcn->lock);
	sdio_claim_host(func);
	ret = sdio_disable_func(func);
	sdio_release_host(func);
	if (ret)
		dev_warn(wcn->dev, "sdio_disable_func failed: %d\n", ret);
	wcn->func1 = NULL;
	kfree(wcn->bounce);
	wcn->bounce = NULL;
	wcn->boot_attempted = false;
	wcn->gnss_domain_open = false;
	mutex_unlock(&wcn->lock);
}

static const struct sdio_device_id unisoc_wcn_sdio_ids[] = {
	{ SDIO_DEVICE(SDIO_ANY_ID, SDIO_ANY_ID) },
	{}
};
MODULE_DEVICE_TABLE(sdio, unisoc_wcn_sdio_ids);

static struct sdio_driver unisoc_wcn_sdio_driver = {
	.name = "unisoc-wcn-sdio",
	.id_table = unisoc_wcn_sdio_ids,
	.probe = unisoc_wcn_sdio_probe,
	.remove = unisoc_wcn_sdio_remove,
};

static int unisoc_wcn_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *np = dev->of_node;
	struct unisoc_wcn *wcn;
	const char *wcn_fw_name = "wcnmodem.bin";
	const char *gnss_fw_name = "gnssmodem.bin";
	bool scan_after_power = false;
	int ret;

	wcn = devm_kzalloc(dev, sizeof(*wcn), GFP_KERNEL);
	if (!wcn)
		return -ENOMEM;

	wcn->dev = dev;
	mutex_init(&wcn->lock);
	mutex_init(&wcn->transport_lock);
	INIT_WORK(&wcn->boot_work, unisoc_wcn_boot_work);
	INIT_DELAYED_WORK(&wcn->scan_work, unisoc_wcn_scan_work);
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
	wcn->wcn_fw_name = wcn_fw_name; /* DT string, lives as long as the DT */
	wcn->gnss_fw_name = gnss_fw_name;
	wcn->host_np = of_parse_phandle(np, "sdhci-name", 0);
	if (sdio_transport && !wcn->host_np)
		dev_warn(dev, "sdio_transport set but no sdhci-name phandle\n");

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
		else if (sdio_transport && wcn->host_np)
			scan_after_power = true;
	}

	mutex_lock(&unisoc_wcn_instance_lock);
	WRITE_ONCE(g_wcn, wcn);
	mutex_unlock(&unisoc_wcn_instance_lock);

	dev_info(
		dev,
		"WCN boot driver ready (sdio_transport=%d auto_power=%d pub_int_en0=%d gnss_upload=%d gnss_start=%d upload=%d start=%d)\n",
		sdio_transport, auto_power, pub_int_en0, gnss_upload,
		gnss_start, upload_firmware, start_core);

	/* The WLAN service driver is a child platform device. */
	ret = of_platform_populate(np, NULL, NULL, dev);
	if (ret)
		dev_warn(dev, "failed to populate WCN child devices: %d\n", ret);

	/* Publish g_wcn before scanning so an immediate SDIO probe can bind. */
	if (scan_after_power) {
		wcn->scan_retries = 0;
		schedule_delayed_work(&wcn->scan_work, 0);
	}
	return 0;
}

static void unisoc_wcn_remove(struct platform_device *pdev)
{
	struct unisoc_wcn *wcn = platform_get_drvdata(pdev);
	struct sdio_func *func = NULL;

	mutex_lock(&unisoc_wcn_instance_lock);
	WRITE_ONCE(g_wcn, NULL);
	cancel_work_sync(&wcn->boot_work);
	cancel_delayed_work_sync(&wcn->scan_work);
	of_platform_depopulate(&pdev->dev);
	if (wcn->mmc_host) {
		put_device(&wcn->mmc_host->class_dev);
		wcn->mmc_host = NULL;
	}

	mutex_lock(&wcn->lock);
	wcn->removing = true;
	func = wcn->func1;
	if (func)
		get_device(&func->dev);
	mutex_unlock(&wcn->lock);

	/*
	 * If the platform device is unbound while the SDIO function is still
	 * bound, detach our SDIO driver before devres resources (and this
	 * driver's state) are released.  Normal module unload has already
	 * unregistered the SDIO driver, so func is NULL there.  Let
	 * unisoc_wcn_sdio_remove() cancel work before it clears func1/frees.
	 */
	if (func) {
		device_release_driver(&func->dev);
		put_device(&func->dev);
	}

	mutex_lock(&wcn->lock);
	wcn->func1 = NULL;
	mutex_unlock(&wcn->lock);

	unisoc_wcn_power_off(wcn);
	of_node_put(wcn->host_np);
	mutex_unlock(&unisoc_wcn_instance_lock);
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

static int __init unisoc_wcn_init(void)
{
	int ret;

	ret = platform_driver_register(&unisoc_wcn_driver);
	if (ret)
		return ret;

	if (sdio_transport) {
		ret = sdio_register_driver(&unisoc_wcn_sdio_driver);
		if (ret)
			platform_driver_unregister(&unisoc_wcn_driver);
	}
	return ret;
}
module_init(unisoc_wcn_init);

static void __exit unisoc_wcn_exit(void)
{
	if (sdio_transport)
		sdio_unregister_driver(&unisoc_wcn_sdio_driver);
	platform_driver_unregister(&unisoc_wcn_driver);
}
module_exit(unisoc_wcn_exit);

MODULE_FIRMWARE("wcnmodem.bin");
MODULE_FIRMWARE("gnssmodem.bin");
MODULE_DESCRIPTION(
	"Unisoc Marlin3 Lite WCN/GNSS boot transport, firmware validation and guarded probes");
MODULE_LICENSE("GPL");
