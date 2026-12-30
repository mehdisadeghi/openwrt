# SPDX-License-Identifier: GPL-2.0-only
#
# Copyright (C) 2013-2016 OpenWrt.org

define KernelPackage/mfd-ac100
    SUBMENU:=$(OTHER_MENU)
    TITLE:=X-Powers AC100 MFD support
    DEPENDS:=@TARGET_sunxi
    KCONFIG:= \
	CONFIG_MFD_AC100
    FILES:=$(LINUX_DIR)/drivers/mfd/ac100.ko
    AUTOLOAD:=$(call AutoLoad,50,ac100)
endef

define KernelPackage/mfd-ac100/description
 Support for the X-Powers AC100 RTC/audio chip
endef

$(eval $(call KernelPackage,mfd-ac100))

define KernelPackage/rtc-ac100
    SUBMENU:=$(OTHER_MENU)
    TITLE:=X-Powers AC100 RTC support
    DEPENDS:=@TARGET_sunxi +kmod-mfd-ac100
    $(call AddDepends/rtc)
    KCONFIG:= \
	CONFIG_RTC_DRV_AC100 \
	CONFIG_RTC_CLASS=y
    FILES:=$(LINUX_DIR)/drivers/rtc/rtc-ac100.ko
    AUTOLOAD:=$(call AutoLoad,50,rtc-ac100)
endef

define KernelPackage/rtc-ac100/description
 Support for the X-Powers AC100 RTC
endef

$(eval $(call KernelPackage,rtc-ac100))

define KernelPackage/rtc-sunxi
    SUBMENU:=$(OTHER_MENU)
    TITLE:=Sunxi SoC built-in RTC support
    DEPENDS:=@(TARGET_sunxi&&RTC_SUPPORT)
    KCONFIG:= \
	CONFIG_RTC_DRV_SUNXI \
	CONFIG_RTC_CLASS=y
    FILES:=$(LINUX_DIR)/drivers/rtc/rtc-sunxi.ko
    AUTOLOAD:=$(call AutoLoad,50,rtc-sunxi)
endef

define KernelPackage/rtc-sunxi/description
 Support for the AllWinner sunXi SoC's onboard RTC
endef

$(eval $(call KernelPackage,rtc-sunxi))

define KernelPackage/sunxi-ir
    SUBMENU:=$(OTHER_MENU)
    TITLE:=Sunxi SoC built-in IR support
    DEPENDS:=@(TARGET_sunxi&&RTC_SUPPORT) +kmod-input-core
    KCONFIG:= \
	CONFIG_MEDIA_SUPPORT=y \
	CONFIG_RC_DEVICES=y \
	CONFIG_RC_CORE=y \
	CONFIG_IR_SUNXI
    FILES:=$(LINUX_DIR)/drivers/media/rc/sunxi-cir.ko
    AUTOLOAD:=$(call AutoLoad,50,sunxi-cir)
endef

define KernelPackage/sunxi-ir/description
 Support for the AllWinner sunXi SoC's onboard IR
endef

$(eval $(call KernelPackage,sunxi-ir))

define KernelPackage/ata-sunxi
    TITLE:=AllWinner sunXi AHCI SATA support
    SUBMENU:=$(BLOCK_MENU)
    DEPENDS:=@TARGET_sunxi +kmod-ata-ahci-platform +kmod-scsi-core
    KCONFIG:=CONFIG_AHCI_SUNXI
    FILES:=$(LINUX_DIR)/drivers/ata/ahci_sunxi.ko
    AUTOLOAD:=$(call AutoLoad,41,ahci_sunxi,1)
endef

define KernelPackage/ata-sunxi/description
 SATA support for the AllWinner sunXi SoC's onboard AHCI SATA
endef

$(eval $(call KernelPackage,ata-sunxi))

define KernelPackage/sun4i-emac
  SUBMENU:=$(NETWORK_DEVICES_MENU)
  TITLE:=AllWinner EMAC Ethernet support
  DEPENDS:=@TARGET_sunxi +kmod-of-mdio +kmod-libphy
  KCONFIG:=CONFIG_SUN4I_EMAC
  FILES:=$(LINUX_DIR)/drivers/net/ethernet/allwinner/sun4i-emac.ko
  AUTOLOAD:=$(call AutoProbe,sun4i-emac)
endef

$(eval $(call KernelPackage,sun4i-emac))

define KernelPackage/sound-soc-sunxi
  TITLE:=AllWinner built-in SoC sound support
  KCONFIG:=CONFIG_SND_SUN4I_CODEC
  FILES:=$(LINUX_DIR)/sound/soc/sunxi/sun4i-codec.ko
  AUTOLOAD:=$(call AutoLoad,65,sun4i-codec)
  DEPENDS:=@TARGET_sunxi +kmod-sound-soc-core
  $(call AddDepends/sound)
endef

define KernelPackage/sound-soc-sunxi/description
  Kernel support for AllWinner built-in SoC audio
endef

$(eval $(call KernelPackage,sound-soc-sunxi))

define KernelPackage/sound-soc-sunxi-spdif
  TITLE:=Allwinner A10 SPDIF Support
  KCONFIG:=CONFIG_SND_SUN4I_SPDIF
  FILES:=$(LINUX_DIR)/sound/soc/sunxi/sun4i-spdif.ko
  AUTOLOAD:=$(call AutoLoad,65,sun4i-spdif)
  DEPENDS:=@TARGET_sunxi +kmod-sound-soc-spdif
  $(call AddDepends/sound)
endef

define KernelPackage/sound-soc-sunxi-spdif/description
  Kernel support for Allwinner A10 SPDIF Support
endef

$(eval $(call KernelPackage,sound-soc-sunxi-spdif))

define KernelPackage/phy-sun6i-mipi-dphy
  SUBMENU:=$(VIDEO_MENU)
  TITLE:=Allwinner MIPI D-PHY support
  DEPENDS:=@TARGET_sunxi +kmod-phy-mipi-dphy
  KCONFIG:=CONFIG_PHY_SUN6I_MIPI_DPHY
  FILES:=$(LINUX_DIR)/drivers/phy/allwinner/phy-sun6i-mipi-dphy.ko
  AUTOLOAD:=$(call AutoProbe,phy-sun6i-mipi-dphy,1)
endef

define KernelPackage/phy-sun6i-mipi-dphy/description
  MIPI D-PHY of the Allwinner A31 and later SoCs, which serves the MIPI
  DSI transmitter and the MIPI CSI-2 receiver.
endef

$(eval $(call KernelPackage,phy-sun6i-mipi-dphy))

define KernelPackage/drm-sun4i
  SUBMENU:=$(VIDEO_MENU)
  TITLE:=Allwinner display engine DRM support
  DEPENDS:=@TARGET_sunxi video-support +kmod-drm-kms-helper \
	+kmod-drm-dma-helper +kmod-drm-client \
	+PACKAGE_kmod-drm-sun8i-mixer:kmod-drm-sun8i-tcon-top
  KCONFIG:=CONFIG_DRM_SUN4I
  FILES:= \
	$(LINUX_DIR)/drivers/gpu/drm/sun4i/sun4i-drm.ko \
	$(LINUX_DIR)/drivers/gpu/drm/sun4i/sun4i-tcon.ko \
	$(LINUX_DIR)/drivers/gpu/drm/sun4i/sun4i_tv.ko \
	$(LINUX_DIR)/drivers/gpu/drm/sun4i/sun6i_drc.ko \
	$(if $(CONFIG_DRM_SUN4I_BACKEND),$(LINUX_DIR)/drivers/gpu/drm/sun4i/sun4i-frontend.ko)
  AUTOLOAD:=$(call AutoProbe,sun4i-drm sun4i-tcon sun4i_tv sun6i_drc \
	$(if $(CONFIG_DRM_SUN4I_BACKEND),sun4i-frontend),1)
endef

define KernelPackage/drm-sun4i/description
  Direct Rendering Manager (DRM) support for the display engine of
  Allwinner SoCs with its TCON timing controllers, the TV encoder and
  the dynamic range controller, and the Display Engine 1.0 frontend
  where the backend is built.
endef

$(eval $(call KernelPackage,drm-sun4i))

define KernelPackage/drm-sun4i-backend
  SUBMENU:=$(VIDEO_MENU)
  TITLE:=Allwinner Display Engine 1.0 backend support
  DEPENDS:=@TARGET_sunxi @arm +kmod-drm-sun4i
  KCONFIG:=CONFIG_DRM_SUN4I_BACKEND
  FILES:=$(LINUX_DIR)/drivers/gpu/drm/sun4i/sun4i-backend.ko
  AUTOLOAD:=$(call AutoProbe,sun4i-backend,1)
endef

define KernelPackage/drm-sun4i-backend/description
  Backend of the original Allwinner Display Engine, which blends the
  layers and feeds a TCON on the A10, A13, A20, A23, A31 and A33. The
  frontend, which scales them, is built along with the display engine
  core.
endef

$(eval $(call KernelPackage,drm-sun4i-backend))

define KernelPackage/drm-sun4i-hdmi
  SUBMENU:=$(VIDEO_MENU)
  TITLE:=Allwinner A10/A20/A31 HDMI support
  DEPENDS:=@TARGET_sunxi @arm +kmod-drm-sun4i +kmod-drm-display-helper
  KCONFIG:= \
	CONFIG_DRM_SUN4I_HDMI \
	CONFIG_DRM_SUN4I_HDMI_CEC=n
  FILES:=$(LINUX_DIR)/drivers/gpu/drm/sun4i/sun4i-drm-hdmi.ko
  AUTOLOAD:=$(call AutoProbe,sun4i-drm-hdmi,1)
endef

define KernelPackage/drm-sun4i-hdmi/description
  HDMI controller of the Allwinner A10, A10s, A20 and A31.
endef

$(eval $(call KernelPackage,drm-sun4i-hdmi))

define KernelPackage/drm-sun6i-dsi
  SUBMENU:=$(VIDEO_MENU)
  TITLE:=Allwinner MIPI DSI support
  DEPENDS:=@TARGET_sunxi +kmod-drm-sun4i +kmod-phy-sun6i-mipi-dphy \
	+kmod-drm-mipi-dsi +kmod-lib-crc-ccitt
  KCONFIG:=CONFIG_DRM_SUN6I_DSI
  FILES:=$(LINUX_DIR)/drivers/gpu/drm/sun4i/sun6i_mipi_dsi.ko
  AUTOLOAD:=$(call AutoProbe,sun6i_mipi_dsi,1)
endef

define KernelPackage/drm-sun6i-dsi/description
  MIPI DSI transmitter of the Allwinner A31, A64 and A100.
endef

$(eval $(call KernelPackage,drm-sun6i-dsi))

define KernelPackage/drm-sun8i-tcon-top
  SUBMENU:=$(VIDEO_MENU)
  TITLE:=Allwinner TCON TOP support
  HIDDEN:=1
  DEPENDS:=@TARGET_sunxi
  KCONFIG:=CONFIG_DRM_SUN8I_TCON_TOP
  FILES:=$(LINUX_DIR)/drivers/gpu/drm/sun4i/sun8i_tcon_top.ko
  AUTOLOAD:=$(call AutoProbe,sun8i_tcon_top,1)
endef

define KernelPackage/drm-sun8i-tcon-top/description
  Allwinner TCON TOP, which routes the mixers, TCONs and HDMI of the
  R40, H6 and H616 display pipelines.
endef

$(eval $(call KernelPackage,drm-sun8i-tcon-top))

define KernelPackage/drm-sun8i-mixer
  SUBMENU:=$(VIDEO_MENU)
  TITLE:=Allwinner Display Engine 2.0 and 3.x mixer support
  DEPENDS:=@TARGET_sunxi +kmod-drm-sun4i +kmod-drm-sun8i-tcon-top
  KCONFIG:=CONFIG_DRM_SUN8I_MIXER
  FILES:=$(LINUX_DIR)/drivers/gpu/drm/sun4i/sun8i-mixer.ko
  AUTOLOAD:=$(call AutoProbe,sun8i-mixer,1)
endef

define KernelPackage/drm-sun8i-mixer/description
  Mixer and planes of the Allwinner Display Engine 2.0, 3.0, 3.3 and
  3.52, which blend the layers and feed a TCON.
endef

$(eval $(call KernelPackage,drm-sun8i-mixer))

define KernelPackage/drm-sun8i-dw-hdmi
  SUBMENU:=$(VIDEO_MENU)
  TITLE:=Allwinner DesignWare HDMI support
  DEPENDS:=@TARGET_sunxi +kmod-drm-sun4i +kmod-drm-dw-hdmi \
	+PACKAGE_kmod-drm-sun8i-mixer:kmod-drm-sun8i-tcon-top
  KCONFIG:=CONFIG_DRM_SUN8I_DW_HDMI
  FILES:=$(LINUX_DIR)/drivers/gpu/drm/sun4i/sun8i-drm-hdmi.ko
  AUTOLOAD:=$(call AutoProbe,sun8i-drm-hdmi,1)
endef

define KernelPackage/drm-sun8i-dw-hdmi/description
  Allwinner glue and HDMI PHY drivers for the Synopsys DesignWare HDMI
  transmitter of SoCs with a Display Engine 2.0 or later.
endef

$(eval $(call KernelPackage,drm-sun8i-dw-hdmi))

define KernelPackage/sound-soc-sunxi-i2s
  TITLE:=Allwinner I2S Support
  KCONFIG:=CONFIG_SND_SUN4I_I2S
  FILES:=$(LINUX_DIR)/sound/soc/sunxi/sun4i-i2s.ko
  AUTOLOAD:=$(call AutoLoad,65,sun4i-i2s)
  DEPENDS:=@TARGET_sunxi +kmod-sound-soc-core
  $(call AddDepends/sound)
endef

define KernelPackage/sound-soc-sunxi-i2s/description
  Kernel support for Allwinner I2S controllers
endef

$(eval $(call KernelPackage,sound-soc-sunxi-i2s))

define KernelPackage/sound-sun55i-a523-codec
  TITLE:=Allwinner A523 On-chip Audio Codec
  KCONFIG:=CONFIG_SND_SUN55I_A523_CODEC
  FILES:=$(LINUX_DIR)/sound/soc/sunxi/sun55i-a523-codec.ko
  AUTOLOAD:=$(call AutoLoad,66,sun55i-a523-codec,1)
  DEPENDS:=@TARGET_sunxi +kmod-sound-soc-core
  $(call AddDepends/sound)
endef

define KernelPackage/sound-sun55i-a523-codec/description
  Allwinner A523 (sun55i) on-chip analog audio codec support
endef

$(eval $(call KernelPackage,sound-sun55i-a523-codec))

define KernelPackage/sound-sun50i-dmic
  TITLE:=Allwinner Digital Microphone (DMIC)
  KCONFIG:=CONFIG_SND_SUN50I_DMIC
  FILES:=$(LINUX_DIR)/sound/soc/sunxi/sun50i-dmic.ko
  AUTOLOAD:=$(call AutoLoad,66,sun50i-dmic,1)
  DEPENDS:=@TARGET_sunxi +kmod-sound-soc-core
  $(call AddDepends/sound)
endef

define KernelPackage/sound-sun50i-dmic/description
  Allwinner DMIC support (incl. A523 compatible)
endef

$(eval $(call KernelPackage,sound-sun50i-dmic))

define KernelPackage/crypto-sun55i-ce
  TITLE:=Allwinner A523/T527 Crypto Engine
  KCONFIG:=CONFIG_CRYPTO_DEV_SUN55I_CE
  FILES:=$(LINUX_DIR)/drivers/crypto/allwinner/sun8i-ce/sun55i-ce.ko
  AUTOLOAD:=$(call AutoLoad,55,sun55i-ce,1)
  DEPENDS:=@TARGET_sunxi +kmod-crypto-hash
endef

define KernelPackage/crypto-sun55i-ce/description
  Allwinner A523 crypto engine (hash + sym cipher) support
endef

$(eval $(call KernelPackage,crypto-sun55i-ce))

define KernelPackage/mailbox-sun55i
  TITLE:=Allwinner sun55i Message Box
  KCONFIG:=CONFIG_MAILBOX_SUN55I
  FILES:=$(LINUX_DIR)/drivers/mailbox/sun55i-msgbox.ko
  AUTOLOAD:=$(call AutoLoad,55,sun55i-msgbox,1)
  DEPENDS:=@TARGET_sunxi
endef

define KernelPackage/mailbox-sun55i/description
  Allwinner sun55i (A523) message box driver
endef

$(eval $(call KernelPackage,mailbox-sun55i))

define KernelPackage/typec-axp717
  TITLE:=AXP717 USB Type-C Port Controller
  KCONFIG:=CONFIG_TYPEC_AXP717
  FILES:=$(LINUX_DIR)/drivers/usb/typec/axp717-typec.ko
  AUTOLOAD:=$(call AutoLoad,55,axp717-typec,1)
  DEPENDS:=@TARGET_sunxi
endef

define KernelPackage/typec-axp717/description
  X-Powers AXP717 USB Type-C port controller (Cubie A5E CC port)
endef

$(eval $(call KernelPackage,typec-axp717))

define KernelPackage/devfreq-sunxi-dmcfreq
  TITLE:=Allwinner A523 DDR devfreq
  KCONFIG:=CONFIG_DEVFREQ_SUNXI_DMCFREQ
  FILES:=$(LINUX_DIR)/drivers/devfreq/sunxi-dmcfreq.ko
  AUTOLOAD:=$(call AutoLoad,55,sunxi-dmcfreq,1)
  DEPENDS:=@TARGET_sunxi
endef

define KernelPackage/devfreq-sunxi-dmcfreq/description
  Allwinner A523 (sun55iw3) DDR devfreq driver
endef

$(eval $(call KernelPackage,devfreq-sunxi-dmcfreq))

define KernelPackage/clk-sun55i-ddr
  TITLE:=Allwinner sun55i DDR Clock Provider
  KCONFIG:=CONFIG_SUN55I_DDR_CCU
  FILES:=$(LINUX_DIR)/drivers/clk/sunxi-ng/ccu-sun55i-ddr.ko
  AUTOLOAD:=$(call AutoLoad,45,ccu-sun55i-ddr,1)
  DEPENDS:=@TARGET_sunxi
endef

define KernelPackage/clk-sun55i-ddr/description
  Allwinner sun55i (A523) DDR clock provider (allwinner,clock_ddr)
endef

$(eval $(call KernelPackage,clk-sun55i-ddr))

define KernelPackage/video-sun8i-di
  TITLE:=Allwinner sun8i/sun55i deinterlace driver
  KCONFIG:=CONFIG_VIDEO_SUN8I_DEINTERLACE
  FILES:=$(LINUX_DIR)/drivers/media/platform/sunxi/sun8i-di/sun8i-di.ko
  AUTOLOAD:=$(call AutoLoad,66,sun8i-di)
  DEPENDS:=@TARGET_sunxi +kmod-video-videobuf2 +kmod-video-dma-contig +kmod-video-mem2mem
endef

define KernelPackage/video-sun8i-di/description
  Allwinner deinterlace engine (sun8i-di, A523 compatible)
endef

$(eval $(call KernelPackage,video-sun8i-di))

define KernelPackage/drm-client
  SUBMENU:=$(VIDEO_MENU)
  TITLE:=DRM client library (fbdev client)
  DEPENDS:=@TARGET_sunxi +kmod-drm +kmod-drm-kms-helper
  KCONFIG:=CONFIG_DRM_CLIENT_LIB
  FILES:=$(LINUX_DIR)/drivers/gpu/drm/clients/drm_client_lib.ko
  AUTOLOAD:=$(call AutoLoad,06,drm_client_lib)
endef

define KernelPackage/drm-client/description
  DRM client library used by fbdev emulation on sunxi DRM drivers.
endef

$(eval $(call KernelPackage,drm-client))
