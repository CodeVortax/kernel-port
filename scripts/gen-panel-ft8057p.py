#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Generate the FT8057P-S panel driver command tables from the vendor DTSI.

The vendor driver sends every entry of sprd,initial-command and
sprd,sleep-in-command with mipi_dsi_generic_write().  Each entry is:

    type, delay_ms, payload_len_high, payload_len_low, payload...

The type byte is ignored by the vendor driver, so the generated tables keep
it only to preserve the vendor data.  The driver ignores it too.
"""

import argparse
import re
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / "vendor-kernel-5.15"
DTSI = "arch/arm64/boot/dts/sprd/lcd/lcd_ft8057p_s_ld_mipi_hd.dtsi"


def read_dtsi():
    return subprocess.check_output(
        ["git", "-C", str(VENDOR), "show", "HEAD:" + DTSI], text=True
    )


def command_blob(text, prop):
    match = re.search(
        r"sprd," + re.escape(prop) + r"\s*=\s*\[(.*?)\];", text, re.S
    )
    if not match:
        raise SystemExit(f"property sprd,{prop} not found in {DTSI}")

    body = re.sub(r"//.*", "", match.group(1))
    body = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
    tokens = re.findall(r"\b[0-9A-Fa-f]{2}\b", body)
    data = bytes(int(token, 16) for token in tokens)

    offset = 0
    while offset < len(data):
        if offset + 4 > len(data):
            raise SystemExit(f"sprd,{prop}: truncated header at {offset}")
        payload_len = (data[offset + 2] << 8) | data[offset + 3]
        if offset + 4 + payload_len > len(data):
            raise SystemExit(
                f"sprd,{prop}: truncated payload at {offset} "
                f"(want {payload_len} bytes)"
            )
        offset += 4 + payload_len

    return data


def c_array(name, data):
    lines = [f"static const u8 {name}[] = {{"]
    for start in range(0, len(data), 12):
        chunk = data[start : start + 12]
        lines.append("\t" + " ".join(f"0x{byte:02x}," for byte in chunk))
    lines.append("};")
    return "\n".join(lines)


TEMPLATE = """\
// SPDX-License-Identifier: GPL-2.0-only
/*
 * FocalTech FT8057P-S 720x1600 MIPI-DSI panel
 *
 * The vendor kernel describes this panel in
 * arch/arm64/boot/dts/sprd/lcd/lcd_ft8057p_s_ld_mipi_hd.dtsi and sends
 * every command in that table with mipi_dsi_generic_write().  The four-byte
 * command header is: type, delay in ms, payload length high byte, payload
 * length low byte.  The vendor driver ignores the type byte, so this driver
 * does too.
 *
 * The stock board has no reset GPIO for this panel: the bootloader leaves the
 * panel powered and out of reset.  reset-gpios is therefore optional.
 */

#include <linux/delay.h>
#include <linux/device.h>
#include <linux/gpio/consumer.h>
#include <linux/kernel.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/types.h>

#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>
#include <drm/drm_probe_helper.h>

struct ft8057p_panel {{
	struct drm_panel panel;
	struct mipi_dsi_device *dsi;
	struct gpio_desc *reset;
}};

{sequences}

static inline struct ft8057p_panel *to_ft8057p_panel(struct drm_panel *panel)
{{
	return container_of(panel, struct ft8057p_panel, panel);
}}

static int ft8057p_send_seq(struct mipi_dsi_device *dsi,
			    const u8 *seq, size_t len)
{{
	while (len >= 4) {{
		unsigned int wait = seq[1];
		unsigned int payload_len = (seq[2] << 8) | seq[3];
		int ret;

		if (len < 4 + payload_len)
			return -EINVAL;

		if (payload_len) {{
			ret = mipi_dsi_generic_write(dsi, seq + 4, payload_len);
			if (ret < 0)
				return ret;
		}}

		if (wait)
			msleep(wait);

		seq += 4 + payload_len;
		len -= 4 + payload_len;
	}}

	return len ? -EINVAL : 0;
}}

static void ft8057p_reset(struct ft8057p_panel *ctx)
{{
	if (!ctx->reset)
		return;

	/* Vendor reset-on sequence: <1 5>, <0 5>, <1 30>. */
	gpiod_direction_output_raw(ctx->reset, 1);
	usleep_range(5000, 6000);
	gpiod_direction_output_raw(ctx->reset, 0);
	usleep_range(5000, 6000);
	gpiod_direction_output_raw(ctx->reset, 1);
	msleep(30);
}}

static int ft8057p_prepare(struct drm_panel *panel)
{{
	struct ft8057p_panel *ctx = to_ft8057p_panel(panel);

	ft8057p_reset(ctx);

	return 0;
}}

static int ft8057p_enable(struct drm_panel *panel)
{{
	struct ft8057p_panel *ctx = to_ft8057p_panel(panel);
	int ret;

	ret = ft8057p_send_seq(ctx->dsi, ft8057p_init_seq,
			       sizeof(ft8057p_init_seq));
	if (ret < 0) {{
		dev_err(&ctx->dsi->dev, "failed to initialize panel: %d\\n", ret);
		return ret;
	}}

	/*
	 * The vendor oled-backlight node has default-brightness 1306 out of
	 * 4095.  The panel init table leaves the brightness at zero, so send
	 * the default explicitly.
	 */
	ret = mipi_dsi_generic_write(ctx->dsi, ft8057p_brightness,
				     sizeof(ft8057p_brightness));
	if (ret < 0)
		dev_err(&ctx->dsi->dev, "failed to set brightness: %d\\n", ret);

	return ret;
}}

static int ft8057p_disable(struct drm_panel *panel)
{{
	struct ft8057p_panel *ctx = to_ft8057p_panel(panel);
	int ret;

	ret = ft8057p_send_seq(ctx->dsi, ft8057p_sleep_in_seq,
			       sizeof(ft8057p_sleep_in_seq));
	if (ret < 0)
		dev_err(&ctx->dsi->dev, "failed to put panel to sleep: %d\\n",
			ret);

	return ret;
}}

static int ft8057p_unprepare(struct drm_panel *panel)
{{
	struct ft8057p_panel *ctx = to_ft8057p_panel(panel);

	if (ctx->reset) {{
		gpiod_direction_output_raw(ctx->reset, 0);
		usleep_range(5000, 6000);
	}}

	return 0;
}}

static const struct drm_display_mode ft8057p_mode = {{
	.clock = 168000,
	.hdisplay = 720,
	.hsync_start = 720 + 172,
	.hsync_end = 720 + 172 + 8,
	.htotal = 720 + 172 + 8 + 32,
	.vdisplay = 1600,
	.vsync_start = 1600 + 1349,
	.vsync_end = 1600 + 1349 + 10,
	.vtotal = 1600 + 1349 + 10 + 34,
	.width_mm = 71,
	.height_mm = 156,
	.type = DRM_MODE_TYPE_DRIVER,
}};

static int ft8057p_get_modes(struct drm_panel *panel,
			     struct drm_connector *connector)
{{
	return drm_connector_helper_get_modes_fixed(connector, &ft8057p_mode);
}}

static const struct drm_panel_funcs ft8057p_panel_funcs = {{
	.prepare = ft8057p_prepare,
	.enable = ft8057p_enable,
	.disable = ft8057p_disable,
	.unprepare = ft8057p_unprepare,
	.get_modes = ft8057p_get_modes,
}};

static int ft8057p_probe(struct mipi_dsi_device *dsi)
{{
	struct device *dev = &dsi->dev;
	struct ft8057p_panel *ctx;
	int ret;

	ctx = devm_kzalloc(dev, sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;

	ctx->dsi = dsi;
	ctx->reset = devm_gpiod_get_optional(dev, "reset", GPIOD_ASIS);
	if (IS_ERR(ctx->reset))
		return dev_err_probe(dev, PTR_ERR(ctx->reset),
				     "failed to get reset GPIO\\n");

	mipi_dsi_set_drvdata(dsi, ctx);

	dsi->lanes = 4;
	dsi->format = MIPI_DSI_FMT_RGB888;
	dsi->mode_flags = MIPI_DSI_MODE_VIDEO | MIPI_DSI_MODE_VIDEO_BURST |
			  MIPI_DSI_MODE_VIDEO_HSE;
	dsi->hs_rate = 1008000000;
	dsi->lp_rate = 20000000;

	drm_panel_init(&ctx->panel, dev, &ft8057p_panel_funcs,
		       DRM_MODE_CONNECTOR_DSI);
	ctx->panel.prepare_prev_first = true;

	ret = drm_panel_add(&ctx->panel);
	if (ret)
		return ret;

	ret = mipi_dsi_attach(dsi);
	if (ret) {{
		drm_panel_remove(&ctx->panel);
		return ret;
	}}

	return 0;
}}

static void ft8057p_remove(struct mipi_dsi_device *dsi)
{{
	struct ft8057p_panel *ctx = mipi_dsi_get_drvdata(dsi);
	int ret;

	ret = mipi_dsi_detach(dsi);
	if (ret < 0)
		dev_err(&dsi->dev, "failed to detach from DSI host: %d\\n", ret);

	drm_panel_remove(&ctx->panel);
}}

static const struct of_device_id ft8057p_of_match[] = {{
	{{ .compatible = "focaltech,ft8057p-s-720x1600-panel" }},
	{{ /* sentinel */ }}
}};
MODULE_DEVICE_TABLE(of, ft8057p_of_match);

static struct mipi_dsi_driver ft8057p_driver = {{
	.probe = ft8057p_probe,
	.remove = ft8057p_remove,
	.driver = {{
		.name = "panel-ft8057p-s-720x1600",
		.of_match_table = ft8057p_of_match,
	}},
}};
module_mipi_dsi_driver(ft8057p_driver);

MODULE_AUTHOR("kernel-port contributors");
MODULE_DESCRIPTION("DRM driver for FocalTech FT8057P-S 720x1600 DSI panel");
MODULE_LICENSE("GPL");
"""


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "output",
        nargs="?",
        default=str(
            ROOT
            / "fork-base-src/drivers/gpu/drm/panel/panel-focaltech-ft8057p-s-720x1600.c"
        ),
    )
    args = parser.parse_args()

    text = read_dtsi()
    init = command_blob(text, "initial-command")
    sleep_in = command_blob(text, "sleep-in-command")

    sequences = "\n\n".join(
        [
            c_array("ft8057p_init_seq", init),
            c_array("ft8057p_sleep_in_seq", sleep_in),
            "static const u8 ft8057p_brightness[] = { 0x51, 0x05, 0x1a };",
        ]
    )

    output = Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(TEMPLATE.format(sequences=sequences))
    print(f"wrote {output} ({len(init)} init bytes, {len(sleep_in)} sleep-in bytes)")


if __name__ == "__main__":
    main()
