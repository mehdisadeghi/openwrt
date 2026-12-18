/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __AICWF_BT_H
#define __AICWF_BT_H

#include <linux/types.h>

struct aicwf_hw;
struct device;

#if IS_ENABLED(CONFIG_AIC8800_BT_SUPPORT)
bool aicwf_bt_supported(struct device *dev);
int aicwf_bt_power_on(struct device *dev);
void aicwf_bt_power_off(void);
int aicwf_bt_download(struct aicwf_hw *hw);
void aicwf_bt_ready(void);
int aicwf_bt_wait_ready(unsigned long timeout);
void aicwf_bt_abort(int err);
#else
static inline bool aicwf_bt_supported(struct device *dev)
{
	return false;
}

static inline int aicwf_bt_power_on(struct device *dev)
{
	return 0;
}

static inline void aicwf_bt_power_off(void)
{
}

static inline int aicwf_bt_download(struct aicwf_hw *hw)
{
	return 0;
}

static inline void aicwf_bt_ready(void)
{
}

static inline int aicwf_bt_wait_ready(unsigned long timeout)
{
	return 0;
}

static inline void aicwf_bt_abort(int err)
{
}
#endif

#endif
