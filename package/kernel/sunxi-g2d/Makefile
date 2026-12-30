# SPDX-License-Identifier: GPL-2.0-only
#
# Copyright (c) 2020 - 2023 Allwinner Technology Co.,Ltd.
# Out-of-tree OpenWrt package wrapping the vendor Allwinner G2D (RCQ)
# 2D graphics accelerator driver, adapted for mainline 6.18.

include $(TOPDIR)/rules.mk

PKG_NAME:=sunxi-g2d
PKG_VERSION:=1.0.0
PKG_RELEASE:=1

PKG_BUILD_DIR:=$(BUILD_DIR)/$(PKG_NAME)-$(PKG_VERSION)
PKG_SOURCE:=src

include $(INCLUDE_DIR)/package.mk
include $(INCLUDE_DIR)/kernel.mk

define KernelPackage/sunxi-g2d
  SUBMENU:=Graphics support
  TITLE:=Allwinner G2D 2D graphics accelerator (sun50i-a523)
  DEPENDS:=@TARGET_sunxi_cortexa53 +kmod-dma-buf
  KCONFIG:= \
	CONFIG_SYNC_FILE=m
  FILES:=$(PKG_BUILD_DIR)/g2d_sunxi.ko
  AUTOLOAD:=$(call AutoLoad,60,g2d_sunxi)
endef

define KernelPackage/sunxi-g2d/description
  Vendor Allwinner G2D (RCQ) 2D engine driver for the A523/A527
  SoC family, adapted out-of-tree for mainline Linux 6.18.
  Provides /dev/g2d with bitblt/stretch-blit/fill/rotate/mixer
  ioctls (see include/uapi/linux/sunxi-g2d.h).
endef

define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) ./src/. $(PKG_BUILD_DIR)/
endef

define Build/Compile
	+$(MAKE) $(KERNEL_MAKEOPTS) M="$(PKG_BUILD_DIR)" modules
endef

define KernelPackage/sunxi-g2d/install
	$(INSTALL_DIR) $(1)/usr/include/linux
	$(CP) $(PKG_BUILD_DIR)/include/uapi/linux/sunxi-g2d.h $(1)/usr/include/linux/
endef

$(eval $(call KernelPackage,sunxi-g2d))