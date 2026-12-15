/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Small compatibility header for the vendor FocalTech touch driver.
 *
 * The legacy of_get_named_gpio_flags() helper was removed together with
 * include/linux/of_gpio.h, and the old helper returned a controller-local
 * number that callers treated as a global GPIO number.  The C51's AP GPIO
 * chip uses a dynamic gpiochip base, so resolve the controller phandle back
 * to the registered gpio_device and add its base.  This keeps the vendor
 * driver's gpio_request()/gpio_to_irq() calls independent of probe order.
 */
#ifndef _LINUX_OF_GPIO_H
#define _LINUX_OF_GPIO_H

#include <linux/gpio/driver.h>
#include <linux/of.h>
#include <linux/types.h>

enum of_gpio_flags {
	OF_GPIO_ACTIVE_LOW = 0x1,
	OF_GPIO_SINGLE_ENDED = 0x2,
	OF_GPIO_OPEN_DRAIN = 0x4,
	OF_GPIO_TRANSITORY = 0x8,
	OF_GPIO_PULL_UP = 0x10,
	OF_GPIO_PULL_DOWN = 0x20,
	OF_GPIO_PULL_DISABLE = 0x40,
};

static inline int of_get_named_gpio_flags(const struct device_node *np,
					  const char *propname, int index,
					  enum of_gpio_flags *flags)
{
	struct of_phandle_args args;
	struct gpio_device *gdev;
	int gpio;
	int ret;

	ret = of_parse_phandle_with_args(np, propname, "#gpio-cells", index,
					 &args);
	if (ret)
		return ret;

	if (!args.np)
		return -ENOENT;

	gdev = gpio_device_find_by_fwnode(of_fwnode_handle(args.np));
	if (!gdev) {
		of_node_put(args.np);
		return -EPROBE_DEFER;
	}

	gpio = gpio_device_get_base(gdev) + args.args[0];
	if (flags)
		*flags = args.args_count > 1 ? args.args[1] : 0;

	gpio_device_put(gdev);
	of_node_put(args.np);
	return gpio;
}

#endif /* _LINUX_OF_GPIO_H */
