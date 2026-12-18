# SPDX-License-Identifier: GPL-2.0

obj-m += aic8800_fdrv.o

aic8800_fdrv-y := \
	aicwf_msg_tx.o \
	aicwf_msg_rx.o \
	aicwf_utils.o \
	aicwf_cmds.o \
	aicwf_strs.o \
	aicwf_rx.o \
	aicwf_tx.o \
	aicwf_txq.o \
	aicwf_main.o \
	aicwf_mod_params.o \
	aicwf_platform.o \
	aicwf_chip_8800d80.o \
	aicwf_chip_8800d80n.o \
	aicwf_chip_ops.o \
	aicwf_compat_8800d80.o \
	aicwf_compat_8800d80n.o \
	sdio_host.o \
	aicwf_txrxif.o \
	aicwf_sdio.o \
	aicwf_rx_prealloc.o \
	aicwf_bt.o

# Feature set of the SDIO station baseline (was the def_bool y set of the
# in-tree AIC8800 Kconfig before the driver moved out of the kernel tree).
ccflags-y += \
	-DCONFIG_AIC8800_SDIO_SUPPORT \
	-DCONFIG_AIC8800_SDIO_PWRCTRL \
	-DCONFIG_AIC8800_AUTO_POWERSAVE \
	-DCONFIG_AIC8800_USE_5G \
	-DCONFIG_AICWF_FULLMAC \
	-DCONFIG_AIC8800_RX_REORDER \
	-DCONFIG_AIC8800_ARP_OFFLOAD \
	-DCONFIG_AIC8800_RX_NETIF_RECV_SKB \
	-DCONFIG_AIC8800_BT_SUPPORT

ccflags-y += -I$(srctree)
ccflags-y += -I$(src)
ccflags-y += -DAIC_TRACE_INCLUDE_PATH=$(src)