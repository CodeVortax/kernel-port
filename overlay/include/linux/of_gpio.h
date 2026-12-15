/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Small compatibility header for the vendor FocalTech touch driver.
 *
 * The legacy of_get_named_gpio_flags() helper was removed together with
 * include/linux/of_gpio.h.  The C51 uses the UMS9230 AP GPIO controller whose
 * legacy GPIO base is 0, so the controller-local pin number in the first cell
 * is also the legacy GPIO number used by gpio_request()/gpio_to_irq().
 */
#ifndef _LINUX_OF_GPIO_H
#define _LINUX_OF_GPIO_H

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
	int ret;

	ret = of_parse_phandle_with_args(np, propname, "#gpio-cells", index,
					 &args);
	if (ret)
		return ret;

	if (flags)
		*flags = args.args[1];

	ret = args.args[0];
	of_node_put(args.np);
	return ret;
}

#endif /* _LINUX_OF_GPIO_H */
