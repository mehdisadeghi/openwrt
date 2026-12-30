/* SPDX-License-Identifier: GPL-2.0-only */
/* Stub for BSP-local <sunxi-iommu.h>: fault-cb registration only. */
#ifndef _SUNXI_IOMMU_H
#define _SUNXI_IOMMU_H
int sunxi_iommu_register_fault_cb(void (*cb)(void), int id);
#endif
