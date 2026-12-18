// SPDX-License-Identifier: GPL-2.0-only
/* No-op stand-in for the BSP sunxi-iommu fault callback registration. */
#include <sunxi-iommu.h>
int sunxi_iommu_register_fault_cb(void (*cb)(void), int id)
{
	return 0;
}
