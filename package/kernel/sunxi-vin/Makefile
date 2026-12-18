#
# Copyright (C) 2025 OpenWrt.org
#
# This is free software, licensed under the GNU General Public License v2.
# See /LICENSE for more information.
#

include $(TOPDIR)/rules.mk

PKG_NAME:=sunxi-vin
PKG_VERSION:=1
PKG_RELEASE:=1

PKG_BUILD_DIR:=$(BUILD_DIR)/$(PKG_NAME)-$(PKG_VERSION)

include $(INCLUDE_DIR)/kernel.mk
include $(INCLUDE_DIR)/package.mk

PKG_MAINTAINER:=meiti <meiti@example.com>
PKG_LICENSE:=GPL-2.0-only

define KernelPackage/sunxi-vin
  SUBMENU:=Video
  TITLE:=Allwinner A523 VIN/CSI camera input + ISP driver
  DEPENDS:=@TARGET_sunxi +kmod-video-core +kmod-video-videobuf2 +kmod-video-dma-contig
  FILES:=$(PKG_BUILD_DIR)/sunxi-vin.ko
  AUTOLOAD:=$(call AutoLoad,60,sunxi-vin)
endef

define KernelPackage/sunxi-vin/description
  Out-of-tree V4L2 driver for the Allwinner A523 (sun55i-a523) camera
  input stack: CSI receiver (allwinner,sunxi-csi), ISP
  (allwinner,sunxi-isp) and scaler (allwinner,sunxi-scaler) as described
  by the Radxa BSP device trees. Independent of the kernel git tree.
endef

define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) ./src/. $(PKG_BUILD_DIR)/
endef

define Build/Compile
	+$(MAKE) $(KERNEL_MAKEOPTS) M="$(PKG_BUILD_DIR)" modules
endef

$(eval $(call KernelPackage,sunxi-vin))

