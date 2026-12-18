/* SPDX-License-Identifier: GPL-2.0-only */
/* Compat shim: replaces the Allwinner BSP <sunxi-log.h> so the vendor
 * G2D driver builds against a mainline kernel tree. */
#ifndef _COMPAT_SUNXI_LOG_H
#define _COMPAT_SUNXI_LOG_H

#include <linux/kernel.h>
#include <linux/device.h>

#define sunxi_emerg(dev, fmt, ...)	pr_emerg(fmt, ##__VA_ARGS__)
#define sunxi_alert(dev, fmt, ...)	pr_alert(fmt, ##__VA_ARGS__)
#define sunxi_crit(dev, fmt, ...)	pr_crit(fmt, ##__VA_ARGS__)
#define sunxi_err(dev, fmt, ...)	dev_err(dev, fmt, ##__VA_ARGS__)
#define sunxi_warn(dev, fmt, ...)	dev_warn(dev, fmt, ##__VA_ARGS__)
#define sunxi_info(dev, fmt, ...)	dev_info(dev, fmt, ##__VA_ARGS__)
#define sunxi_notice(dev, fmt, ...)	pr_notice(fmt, ##__VA_ARGS__)
#define sunxi_debug(dev, fmt, ...)	dev_dbg(dev, fmt, ##__VA_ARGS__)

#endif /* _COMPAT_SUNXI_LOG_H */