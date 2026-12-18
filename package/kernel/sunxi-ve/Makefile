# SPDX-License-Identifier: GPL-2.0-only
#
# Copyright (C) 2024 Allwinner Technology Co., Ltd. (vendor dec driver)
#
# Out-of-tree OpenWrt package for the Allwinner A523 CedarX Video Engine
# (VE) decoder driver, adapted from the Radxa BSP drivers/video/sunxi/dec.

include $(TOPDIR)/rules.mk

PKG_NAME:=sunxi-ve
PKG_VERSION:=1.0.0
PKG_RELEASE:=1

PKG_BUILD_DIR:=$(BUILD_DIR)/$(PKG_NAME)-$(PKG_VERSION)

include $(INCLUDE_DIR)/kernel.mk
include $(INCLUDE_DIR)/package.mk

define KernelPackage/sunxi-ve
  SUBMENU:=Video Decoder Drivers
  TITLE:=Allwinner A523 CedarX Video Engine (VE) decoder
  DEPENDS:=@TARGET_sunxi +kmod-video-core
  FILES:=$(PKG_BUILD_DIR)/decd.ko
  KCONFIG:=
  AUTOLOAD:=$(call AutoLoad,60,decd)
endef

define KernelPackage/sunxi-ve/description
  CedarX Video Engine driver for the Allwinner A523 (sun55i) VE unit
  (H.264/HEVC/VP9 decode). Character device /dev/decd, consumed by the
  CedarX userspace library.
endef

define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) ./src/. $(PKG_BUILD_DIR)/
endef

define Build/Compile
	+$(MAKE) $(KERNEL_MAKEOPTS) M="$(PKG_BUILD_DIR)" modules
endef

$(eval $(call KernelPackage,sunxi-ve))

