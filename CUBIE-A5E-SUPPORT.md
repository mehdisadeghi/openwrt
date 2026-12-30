# Radxa Cubie A5E — OpenWrt Support

OpenWrt fork for the Radxa Cubie A5E (Allwinner A523/A527, sun55i, 4×Cortex-A53 ×2 clusters), based on current OpenWrt main and Linux 6.18.

## Boot / base platform

- Device tree, clock/reset, pinctrl, PMIC (AXP717 + AXP323), regulators, CPU DVFS (both clusters), PSCI 1.0 + CPU idle states, thermal zones/cooling, watchdog, RTC, hwmon/GPADC, IOMMU, hwspinlock.
- SPI-NOR boot flash, SD card (incl. UHS-I `vqmmc` switching), optional eMMC footprint (HS200/HS400 wiring, disabled by default; unpopulated on standard E0 SKUs), PCIe Gen2 (M.2 NVMe), USB3, GMAC1 (with AXI/MTL tuning), M.2/USB3 shared-lane DT variant.
- GPU: Panfrost with A523 OPP table (150–792 MHz).
- Output image: `openwrt-sunxi-cortexa53-radxa_cubie-a5e-squashfs-sdcard.img.gz`, with WAN SSH auto-enabled via `files/` init script / uci-defaults.

## Wireless

- **Wi-Fi:** AIC8800D80 FullMAC over SDIO as an external `package/kernel/aic8800` module built against OpenWrt mac80211 cfg80211 backports (`kmod-cfg80211`, `compat.ko`), with wiphy capability and SDIO host-claim fixes.
- **Bluetooth:** AIC8800D80 combo flow — `aicwf_sdio` downloads BT firmware over SDIO function 1, external `btaic` serdev UART exposes HCI; 1.5 Mbaud, 4-wire flow control, reset/wake on r_pio.

## Audio

- I2S and SPDIF controllers, HDMI audio.
- A523 on-chip analog codec (`sun55i-a523-codec`) with real register map/DAPM/mixer/TLV tables.
- Digital microphone controller (`sun50i-dmic`, A523 compatible).

## Input / low-speed I/O

- IR receiver (sunxi-cir).
- LRADC volume keys (VOL+/VOL−), PWM (PD22/pwm0), heartbeat LED, GPIO keys.

## USB / power

- USB-C Type-C/OTG role and VBUS control via AXP717 CC/BC1.2 driver (`axp717-typec`), mainline Typec class + `usb_role_switch`.
- USB gadget/host, USB2/USB3 PHYs, M.2 lane sharing.

## Media / accelerators

- **Crypto:** A523 crypto engine CE (`sun55i-ce`) — MD5/SHA-1/SHA-224/SHA-256 + AES ECB/CBC/CTR.
- **Mailbox:** sun55i msgbox (4 processor regions, 12 channels).
- **DDR devfreq:** `sunxi-dmcfreq` + standalone `ccu-sun55i-ddr` provider (SMC-based frequency changes); CPU `dsufreq` via `cpufreq-dt`.
- **eMMC CQE:** optional CQE module for `sunxi-mmc` (self-disables if no CQHCI capability).
- **G2D:** vendor 2D blitter/rotator driver (`/dev/g2d`) as out-of-tree package.
- **NPU:** Allwinner `aw_nna_vip` driver (`vipcore.ko`) as out-of-tree package + NPU OPP table.
- **Camera:** VIN/CSI/ISP/scaler vendor stack (`sunxi-vin.ko`) with sensor drivers, out-of-tree package.
- **Video:** deinterlacer variant for A523 + vendor VE/CedarX driver (`decd.ko`) out-of-tree package.
- **Display:** DSI host/combo-D-PHY support present; no panel configured.
- **HDMI:** A523 HDMI pipeline working on hardware — TCON-TV0 (TV0 routing from DE port 1, BSP register programming), DE35 mixer in direct-AHB mode, DW-HDMI, and Innosilicon PHY (A523 PLL table + revision-dependent LDO-current/electrical configuration). Verified with a forced 1920×1080 DRM modeset; boot-time EDID-less/automatic modeset is still being finalized.

## Implementation layout

- Kernel patches: `target/linux/sunxi/patches-6.18/` (base bring-up + parity ranges `935–943`, `950–973`; HDMI bring-up fixes in `974`).
- OpenWrt kmods: `target/linux/sunxi/modules.mk`, `target/linux/sunxi/image/cortexa53.mk`.
- Out-of-tree kernel packages: `package/kernel/aic8800/` and `package/kernel/sunxi-{npu,g2d,vin,ve}/` — kept separate so kernel rebases remain clean.
- Config fragments: `target/linux/sunxi/config-6.18`, `target/linux/sunxi/cortexa53/config-6.18`.

## Known gaps

- **AXP717 GPO:** not exposed because `CLDO3/GPO0` and `CLDO4/GPO1` are used as active SD/GMAC PHY LDO rails.
- **DSI panel:** controller/PHY ready; panel-specific DT/init not provided.
- **DDR devfreq:** depends on SCP/SMC `/dram` firmware support; driver no-ops safely when absent.
- **NPU/VE/VIN/G2D:** kernel drivers present; full use requires Allwinner userspace/cedarx/libnpu stacks and (for camera) a connected sensor.

## Status

Pre-parity baseline `cubie-a5e-wifi-bt-hdmi` carries Wi-Fi/BT/HDMI-init + stability fixes. Parity features are integrated on `cubie-a5e-parity`; HDMI output has been validated live on hardware (1920×1080 modeset reaching the monitor). Runtime validation of the remaining hardware test plan is the next step.
