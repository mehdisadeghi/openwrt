#
# Copyright (C) 2024-2026 OpenWrt.org
# This is free software, licensed under the GNU General v2.
# See /LICENSE for more information.
#
include $(TOPDIR)/rules.mk

PKG_NAME:=aic8800
PKG_VERSION:=1.0
PKG_RELEASE:=1

PKG_LICENSE:=GPL-2.0-only
PKG_MAINTAINER:=Mehdi Sadeghi <mehdi@mehdix.org>

PKG_BUILD_DIR:=$(BUILD_DIR)/$(PKG_NAME)-$(PKG_VERSION)
PKG_BUILD_PARALLEL:=1

# Rebuild once the mac80211 backports headers are installed.
STAMP_CONFIGURED_DEPENDS := $(STAGING_DIR)/usr/include/mac80211-backport/backport/autoconf.h

include $(INCLUDE_DIR)/kernel.mk
include $(INCLUDE_DIR)/package.mk

define KernelPackage/aic8800
  SUBMENU:=Wireless Drivers
  TITLE:=AIC8800D80/D80N SDIO Wi-Fi driver
  DEPENDS:=@TARGET_sunxi +kmod-cfg80211 +kmod-mmc +kmod-crypto-md5
  FILES:=$(PKG_BUILD_DIR)/aic8800_fdrv/aic8800_fdrv.ko
  AUTOLOAD:=$(call AutoProbe,aic8800_fdrv)
endef

define KernelPackage/aic8800/description
  Kernel module for the AIC8800D80 and AIC8800D80N SDIO Wi-Fi 6 chipsets.
  Backport of the in-flight upstream wireless-next FullMAC driver; loads
  firmware from /lib/firmware/aic8800d80/ (aic8800d80-firmware). Built
  out of tree against the OpenWrt mac80211 cfg80211 backports.
endef

define KernelPackage/btaic
  SUBMENU:=Bluetooth Support
  TITLE:=AIC8800D80 Bluetooth support
  DEPENDS:=@TARGET_sunxi +kmod-bluetooth +kmod-hci-uart +kmod-aic8800
  FILES:=$(PKG_BUILD_DIR)/btaic/btaic.ko
  AUTOLOAD:=$(call AutoProbe,btaic)
endef

define KernelPackage/btaic/description
 Kernel support for the AIC8800D80 combination chip: the shared SDIO
 Wi-Fi driver loads the Bluetooth firmware, HCI runs over a serdev UART (H4).
 Built out of tree together with aic8800_fdrv so btaic links against the
 aicwf_bt_wait_ready() export of the same package.
endef

NOSTDINC_FLAGS := \
	$(KERNEL_NOSTDINC_FLAGS) \
	-I$(PKG_BUILD_DIR) \
	-I$(STAGING_DIR)/usr/include/mac80211-backport/uapi \
	-I$(STAGING_DIR)/usr/include/mac80211-backport \
	-I$(STAGING_DIR)/usr/include/mac80211/uapi \
	-I$(STAGING_DIR)/usr/include/mac80211 \
	-include backport/backport.h

define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) ./src/* $(PKG_BUILD_DIR)/
endef

define Build/Compile
	+$(KERNEL_MAKE) $(PKG_JOBS) \
		M="$(PKG_BUILD_DIR)" \
		NOSTDINC_FLAGS="$(NOSTDINC_FLAGS)" \
		modules
endef

$(eval $(call KernelPackage,aic8800))
$(eval $(call KernelPackage,btaic))