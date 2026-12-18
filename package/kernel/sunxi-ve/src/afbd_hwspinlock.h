/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Minimal replacement for the BSP afbd_hwspinlock.h: the A523 VE register
 * access serialization only ever uses one lock, so a plain spinlock suffices.
 */
#ifndef __AFBD_HWSPINLOCK_H
#define __AFBD_HWSPINLOCK_H

#include <linux/spinlock.h>

static DEFINE_SPINLOCK(ve_reg_lock);

enum afbd_hwlock_type {
	HWLOCK_IRQSTATE,
	HWLOCK_IN_ATOMIC,
};

static inline int __afbd_hwspinlock_lock(enum afbd_hwlock_type type,
					 unsigned long *flags)
{
	if (type == HWLOCK_IRQSTATE)
		spin_lock_irqsave(&ve_reg_lock, *flags);
	else
		spin_lock(&ve_reg_lock);

	return 0;
}

static inline void __afbd_hwspinlock_unlock(enum afbd_hwlock_type type,
					    unsigned long *flags)
{
	if (type == HWLOCK_IRQSTATE)
		spin_unlock_irqrestore(&ve_reg_lock, *flags);
	else
		spin_unlock(&ve_reg_lock);
}

static inline int afbd_read_lock(unsigned long *flags)
{
	return __afbd_hwspinlock_lock(HWLOCK_IRQSTATE, flags);
}

static inline void afbd_read_unlock(unsigned long *flags)
{
	__afbd_hwspinlock_unlock(HWLOCK_IRQSTATE, flags);
}

#endif /* __AFBD_HWSPINLOCK_H */
