# SPDX-License-Identifier: GPL-2.0-only
#
# Copyright (C) 2013-2016 OpenWrt.org
# Copyright (C) 2016 Yousong Zhou

KERNEL_LOADADDR:=0x40080000

define Device/sun50i
  $(call Device/FitImageLzma)
  SUNXI_DTS_DIR := allwinner/
  KERNEL_NAME := Image
endef

define Device/sun55i
  $(call Device/FitImageLzma)
  SUNXI_DTS_DIR := allwinner/
  KERNEL_NAME := Image
endef

define Device/sun50i-a64
  SOC := sun50i-a64
  $(Device/sun50i)
endef

define Device/sun50i-h5
  SOC := sun50i-h5
  $(Device/sun50i)
endef

define Device/sun50i-h6
  SOC := sun50i-h6
  $(Device/sun50i)
endef

define Device/sun50i-h616
  SOC := sun50i-h616
  $(Device/sun50i)
endef

define Device/sun50i-h618
  SOC := sun50i-h618
  $(Device/sun50i)
endef

define Device/sun55i-a527
  SOC := sun55i-a527
  $(Device/sun55i)
endef

define Device/sun55i-t527
  SOC := sun55i-t527
  $(Device/sun55i)
endef

define Device/friendlyarm_nanopi-neo-plus2
  DEVICE_VENDOR := FriendlyARM
  DEVICE_MODEL := NanoPi NEO Plus2
  SUPPORTED_DEVICES += nanopi-neo-plus2
  $(Device/sun50i-h5)
endef
TARGET_DEVICES += friendlyarm_nanopi-neo-plus2

define Device/friendlyarm_nanopi-neo2
  DEVICE_VENDOR := FriendlyARM
  DEVICE_MODEL := NanoPi NEO2
  SUPPORTED_DEVICES += nanopi-neo2
  $(Device/sun50i-h5)
endef
TARGET_DEVICES += friendlyarm_nanopi-neo2

define Device/friendlyarm_nanopi-r1s-h5
  DEVICE_VENDOR := FriendlyARM
  DEVICE_MODEL := Nanopi R1S H5
  DEVICE_PACKAGES := kmod-gpio-button-hotplug kmod-usb-net-rtl8152
  SUPPORTED_DEVICES += nanopi-r1s-h5
  $(Device/sun50i-h5)
endef
TARGET_DEVICES += friendlyarm_nanopi-r1s-h5

define Device/libretech_all-h3-cc-h5
  DEVICE_VENDOR := Libre Computer
  DEVICE_MODEL := ALL-H3-CC
  DEVICE_VARIANT := H5
  $(Device/sun50i-h5)
  SUNXI_DTS := $$(SUNXI_DTS_DIR)$$(SOC)-libretech-all-h3-cc
endef
TARGET_DEVICES += libretech_all-h3-cc-h5

define Device/olimex_a64-olinuxino
  DEVICE_VENDOR := Olimex
  DEVICE_MODEL := A64-Olinuxino
  DEVICE_PACKAGES := kmod-rtl8723bs rtl8723bu-firmware
  $(Device/sun50i-a64)
  SUNXI_DTS := $$(SUNXI_DTS_DIR)$$(SOC)-olinuxino
endef
TARGET_DEVICES += olimex_a64-olinuxino

define Device/olimex_a64-olinuxino-emmc
  DEVICE_VENDOR := Olimex
  DEVICE_MODEL := A64-Olinuxino
  DEVICE_VARIANT := eMMC
  DEVICE_PACKAGES := kmod-rtl8723bs rtl8723bu-firmware
  $(Device/sun50i-a64)
  SUNXI_DTS := $$(SUNXI_DTS_DIR)$$(SOC)-olinuxino-emmc
endef
TARGET_DEVICES += olimex_a64-olinuxino-emmc

define Device/pine64_pine64-plus
  DEVICE_VENDOR := Pine64
  DEVICE_MODEL := Pine64+
  DEVICE_PACKAGES := kmod-rtl8723bs rtl8723bu-firmware
  $(Device/sun50i-a64)
endef
TARGET_DEVICES += pine64_pine64-plus

define Device/pine64_sopine-baseboard
  DEVICE_VENDOR := Pine64
  DEVICE_MODEL := SoPine
  DEVICE_PACKAGES := kmod-rtl8723bs rtl8723bu-firmware
  $(Device/sun50i-a64)
endef
TARGET_DEVICES += pine64_sopine-baseboard

define Device/radxa_cubie-a5e
  $(Device/sun55i-a527)
  DEVICE_VENDOR := Radxa
  DEVICE_MODEL := Cubie A5E
  DEVICE_PACKAGES := audio-support kmod-drm-sun4i kmod-drm-sun8i-mixer kmod-drm-dw-hdmi-cec kmod-rc-core \
	kmod-drm-sun8i-dw-hdmi kmod-drm-dw-hdmi-i2s-audio kmod-drm-client kmod-sound-soc-sun4i-i2s \
	kmod-sound-soc-simple-card kmod-nvme kmod-usb-dwc3 kmod-usb3 kmod-usb-hid \
	kmod-drm-panfrost kmod-drm-virtio-gpu kmod-aic8800 aic8800d80-firmware \
	kmod-btaic aic8800d80-bt-firmware wpad-basic-mbedtls \
	kmod-phy-maxio kmod-iio-sun20i-gpadc kmod-hwmon-core kmod-sunxi-ir input-support kmod-input-evdev \
	kmod-sound-soc-sunxi-i2s kmod-sound-soc-sunxi-spdif \
	kmod-sound-sun55i-a523-codec kmod-sound-sun50i-dmic \
	kmod-crypto-sun55i-ce kmod-mailbox-sun55i kmod-typec-axp717 \
	kmod-devfreq-sunxi-dmcfreq kmod-clk-sun55i-ddr \
	kmod-sunxi-npu kmod-sunxi-g2d kmod-sunxi-vin \
	kmod-video-sun8i-di alsa-utils
  # Fork-only travel-router profile (not for upstreaming): WireGuard VPN,
  # LuCI over HTTPS, BlueZ for the AIC8800 BT, USB tethering / cellular WAN
  # helpers and diagnostics.
  DEVICE_PACKAGES += kmod-wireguard wireguard-tools luci-proto-wireguard \
	luci-ssl bluez-daemon bluez-utils \
	kmod-usb-net-rndis kmod-usb-net-cdc-ether kmod-usb-net-cdc-ncm \
	kmod-usb-serial-option usb-modeswitch uqmi umbim comgt \
	modemmanager luci-proto-qmi luci-proto-ncm luci-proto-modemmanager \
	curl tcpdump socat iw usbutils \
	video-support ffmpeg v4l-utils libdrm libudev-zero podman
  SUNXI_EXTRA_DTS := allwinner/sun55i-a527-cubie-a5e-usb3
  SUPPORTED_DEVICES += cubie-a5e
endef
TARGET_DEVICES += radxa_cubie-a5e

define Device/radxa_cubie-a5e-1gb
  $(Device/radxa_cubie-a5e)
  DEVICE_VARIANT := 1GB
  SUNXI_EXTRA_DTS := allwinner/sun55i-a527-cubie-a5e-1gb-usb3
  SUPPORTED_DEVICES := radxa,cubie-a5e-1gb
endef
TARGET_DEVICES += radxa_cubie-a5e-1gb

# Fork-only vendor-free QEMU test profile for the Radxa Cubie A5E (not for
# upstreaming, not the real-board parity image).  Same mainline hardware
# stack as radxa_cubie-a5e minus:
#   - out-of-tree vendor driver stacks: kmod-sunxi-npu (VeriSilicon/Allwinner
#     BSP vipcore), kmod-sunxi-g2d (Allwinner G2D), kmod-sunxi-vin (Allwinner
#     BSP VIN/CSI/ISP); legacy sunxi-ve is not selected here either.
#   - out-of-tree radio packages kmod-aic8800 / kmod-btaic and their firmware
#     blobs: not vendor drivers (aic8800 is a backport of the in-flight
#     upstream wireless-next FullMAC driver, btaic is our own serdev driver),
#     but QEMU does not emulate the SDIO Wi-Fi/BT path so they are excluded
#     as not meaningful in QEMU.  They stay in the real board profile.
# Keeps kmod-drm-virtio-gpu for the virtio-gpu console and adds the
# fork-only qemu-fbcon-console package for an interactive tty1 fbcon shell.
define Device/radxa_cubie-a5e-qemu
  $(Device/sun55i-a527)
  DEVICE_VENDOR := Radxa
  DEVICE_MODEL := Cubie A5E (QEMU)
  DEVICE_PACKAGES := audio-support kmod-drm-sun4i kmod-drm-sun8i-mixer kmod-drm-dw-hdmi-cec kmod-rc-core \
	kmod-drm-sun8i-dw-hdmi kmod-drm-dw-hdmi-i2s-audio kmod-drm-client kmod-sound-soc-sun4i-i2s \
	kmod-sound-soc-simple-card kmod-nvme kmod-usb-dwc3 kmod-usb3 kmod-usb-hid \
	kmod-drm-panfrost kmod-drm-virtio-gpu video-support \
	kmod-phy-maxio kmod-iio-sun20i-gpadc kmod-hwmon-core kmod-sunxi-ir input-support kmod-input-evdev \
	kmod-sound-soc-sunxi-i2s kmod-sound-soc-sunxi-spdif \
	kmod-sound-sun55i-a523-codec kmod-sound-sun50i-dmic \
	kmod-crypto-sun55i-ce kmod-mailbox-sun55i kmod-typec-axp717 \
	kmod-devfreq-sunxi-dmcfreq kmod-clk-sun55i-ddr \
	kmod-video-sun8i-di qemu-fbcon-console alsa-utils
  SUNXI_DTS := allwinner/sun55i-a527-cubie-a5e
  SUNXI_EXTRA_DTS := allwinner/sun55i-a527-cubie-a5e-usb3
  SUPPORTED_DEVICES += cubie-a5e-qemu
endef
TARGET_DEVICES += radxa_cubie-a5e-qemu

define Device/xunlong_orangepi-one-plus
  $(Device/sun50i-h6)
  DEVICE_VENDOR := Xunlong
  DEVICE_MODEL := Orange Pi One Plus
endef
TARGET_DEVICES += xunlong_orangepi-one-plus

define Device/xunlong_orangepi-pc2
  DEVICE_VENDOR := Xunlong
  DEVICE_MODEL := Orange Pi PC 2
  $(Device/sun50i-h5)
endef
TARGET_DEVICES += xunlong_orangepi-pc2

define Device/xunlong_orangepi-zero2
  DEVICE_VENDOR := Xunlong
  DEVICE_MODEL := Orange Pi Zero 2
  $(Device/sun50i-h616)
endef
TARGET_DEVICES += xunlong_orangepi-zero2

define Device/xunlong_orangepi-zero2w
  DEVICE_VENDOR := Xunlong
  DEVICE_MODEL := Orange Pi Zero 2W
  $(Device/sun50i-h618)
endef
TARGET_DEVICES += xunlong_orangepi-zero2w

define Device/xunlong_orangepi-zero3
  DEVICE_VENDOR := Xunlong
  DEVICE_MODEL := Orange Pi Zero 3
  $(Device/sun50i-h618)
endef
TARGET_DEVICES += xunlong_orangepi-zero3

define Device/xunlong_orangepi-zero-plus
  DEVICE_VENDOR := Xunlong
  DEVICE_MODEL := Orange Pi Zero Plus
  $(Device/sun50i-h5)
endef
TARGET_DEVICES += xunlong_orangepi-zero-plus

define Device/yuzukihd_avaota-a1
  DEVICE_VENDOR := YuzukiHD
  DEVICE_MODEL := Avaota A1
  SUPPORTED_DEVICES += avaota-a1
  $(Device/sun55i)
  SOC := sun55i-t527
endef
TARGET_DEVICES += yuzukihd_avaota-a1
