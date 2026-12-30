#
# Copyright (C) OpenWrt.org
# This is free software, licensed under the GNU General Public License v2.
# See /LICENSE for more information.
#
include $(TOPDIR)/rules.mk

PKG_NAME:=sunxi-npu
PKG_VERSION:=1.0
PKG_RELEASE:=2

PKG_BUILD_DIR:=$(BUILD_DIR)/$(PKG_NAME)-$(PKG_VERSION)

include $(INCLUDE_DIR)/kernel.mk
include $(INCLUDE_DIR)/package.mk

define KernelPackage/sunxi-npu
  SUBMENU:=Other modules
  TITLE:=Allwinner A523 NPU (VeriSilicon VIP/NNA vipcore) support
  DEPENDS:=@TARGET_sunxi +kmod-dma-buf
  KCONFIG:=CONFIG_AW_NNA_VIP=m CONFIG_NNA_VIP1=y
  FILES:=$(PKG_BUILD_DIR)/aw_nna_vip/vip1/vipcore.ko
  AUTOLOAD:=$(call AutoLoad,60,vipcore,1)
endef

define KernelPackage/sunxi-npu/description
  Out-of-tree VeriSilicon VIP/NNA NPU stack (vipcore) for the Allwinner
  A523 (sun55i-a523/sun55iw3) NPU at npu@7122000, adapted from the
  Allwinner BSP (bsp/drivers/npu, aw_nna_vip). Provides clocks/reset/
  IRQ/power-domain bring-up, job submission ioctls, DMA-BUF and
  contiguous-memory allocators, and the /dev misc device used by the
  vendor libnpu/nna userspace runtime. Kept out of the kernel tree so
  it never conflicts on rebase.
endef

define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) ./src/* $(PKG_BUILD_DIR)/
endef

define Build/Compile
	+$(MAKE) $(KERNEL_MAKEOPTS) M="$(PKG_BUILD_DIR)/aw_nna_vip/vip1" modules
endef

$(eval $(call KernelPackage,sunxi-npu))