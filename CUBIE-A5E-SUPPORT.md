# Radxa Cubie A5E — OpenWrt Support

OpenWrt fork for the Radxa Cubie A5E (Allwinner A523/A527, sun55i, 4×Cortex-A53 ×2 clusters), based on current OpenWrt main and Linux 6.18.

## Boot / base platform

- Device tree, clock/reset, pinctrl, PMIC (AXP717 + AXP323), regulators, CPU DVFS (both clusters; Cluster 1 hardware-validated across all nine OPPs with the coupled AXP323 phases tracking within 10 mV), PSCI 1.0 + CPU idle states, thermal zones/cooling, watchdog, RTC, hwmon/GPADC, IOMMU, hwspinlock.
- SPI-NOR boot flash, SD card (incl. UHS-I `vqmmc` switching), eMMC on the MMC0 DT node (4020000.mmc; runtime host index varies; hardware-validated HS200 at 200 MHz on the 4-bit bus, DDR52 fallback, zero controller error counters), optional MMC2 eMMC footprint (8-bit HS200/HS400 wiring, disabled by default on unpopulated E0 SKUs), PCIe Gen2 (M.2 NVMe), USB3, GMAC1 (with AXI/MTL tuning), M.2/USB3 shared-lane DT variant.
- GPU: Panfrost with A523 OPP table (150–792 MHz).
- Output image: `openwrt-sunxi-cortexa53-radxa_cubie-a5e-squashfs-sdcard.img.gz`.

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
- **eMMC CQE:** mainline CQHCI support is wired in `sunxi-mmc` behind `CONFIG_MMC_CQHCI`, but disabled in the Cubie A5E image. The live eMMC reports `CQHCI version 5.10`; enabling CQE on 4020000.mmc timed out on tag 0 and stalled boot during CQE recovery, so the validated image keeps CQE off while HS200 operates normally.
- **G2D:** vendor 2D blitter/rotator driver (`/dev/g2d`) as out-of-tree package.
- **NPU:** Allwinner `aw_nna_vip` driver (`vipcore.ko`) as out-of-tree package + NPU OPP table.
- **Camera:** VIN/CSI/ISP/scaler vendor stack (`sunxi-vin.ko`) with sensor drivers, out-of-tree package.
- **Video:** mainline Cedrus stateless decoder for A523/T527 (H264, HEVC 8-bit/Main10, MPEG2, VP8, VP9; JPEG decode support in patches 987, 991, 996–998, 9991, 9994, 9996) and `sunxi-venc` H264 V4L2 M2M encoder (CBR/VBR/FIXEDQP RC, persistent controls; JPEG/MJPEG sibling framework in patch 986), sharing VE clocks/power/IRQ through a semaphore; hardware-validated 4K H264/HEVC decode, 4K H264 encode, 1080p encode, hardware roundtrip and concurrent decode+encode. A523 DE3.5 UI plane VSU8 scaling is wired in patch 988. JPEG decode is hardware-validated at 320×240 4:2:0 → NV12 (PSNR 72.3 dB) on the classic MACC engine. VP9 decode is hardware-validated with exact NV12 output against software decode for single-tile, multi-tile, multi-reference, and 10-bit streams.
- **Display:** DSI host/combo-D-PHY support present; no panel configured.
- **HDMI:** A523 HDMI pipeline working on hardware — TCON-TV0 (TV0 routing from DE port 1, BSP register programming), DE35 mixer in direct-AHB mode, DW-HDMI, and Innosilicon PHY (A523 PLL table + revision-dependent LDO-current/electrical configuration). Verified with a forced 1920×1080 DRM modeset; boot-time EDID-less/automatic modeset is still being finalized.

## Video Engine support matrix

Hardware capabilities are from the A523 User Manual chapter 5 (pp. 726–728)
and the A523 product page; driver status is for the local tree. "Verified" means
run on the Cubie A5E board with this image (GStreamer `v4l2sl*dec` or FFmpeg
`h264_v4l2m2m`; the host-side decoder checked the encoded output).

| Feature | Hardware | Driver | Verified | Notes |
|---|---|---|---|---|
| H.264 decode BP/MP/HP, 4K@30 8-bit | Yes | `cedrus` | 320×240, 720p, 4K | `v4l2slh264dec` rc=0 |
| HEVC decode Main, L6.1, 8-bit | Yes | `cedrus` | 320×240, 720p, 4K | `v4l2slh265dec` rc=0 |
| HEVC decode Main10 | Yes | `cedrus` (patch 985) | 320×240, 4K Main10 | 4K 2-frame TS rc=0; capture is 8-bit NV12/ST12 (10-bit LSB plane not exposed by V4L2 format), so output is truncated |
| VP8 decode | Yes | `cedrus` | 320×240 | `v4l2slvp8dec` rc=0 |
| MPEG-2 decode MP@HL | Yes | `cedrus` | 320×240 | `v4l2slmpeg2dec` rc=0 |
| MPEG-1/4 ASP, H.263, AVS/AVS+ decode | Yes | None | — | Not implemented |
| VP9 decode P0/P2, L6.1, 4K@60 | Yes | `cedrus` (patch 999-media) | 320×240 10 frames and 1280×720 multi-tile frame are byte-exact NV12 vs software decode; 10-bit 10-frame stream also passes | Register group 5 at `VE+0x500`; vendor-derived probability/dequantization/SRAM/tile setup, reference buffers, and two-stage trigger 7→8 |
| JPEG decode | Yes | `cedrus` (patches 987, 991, 996–998, 9991, 9994, 9996) | 320×240 4:2:0 → NV12, PSNR 72.3 dB; solid-color exact; status 0xc001, errreg 0 | Classic MACC engine at `VE+0x100` (libVE group 1), not DEC/JPEG `0xe00`; trigger byte3 (codec/format) programmed before QTBL/HUFF FIFOs; `VLD_LEN` is remaining bytes from SOS to end of buffer incl. EOI; DQT FIFO fed in stream/zigzag order; DHT parser handles multiple tables per marker segment and builds the 512-word vendor Huffman FIFO |
| AV1 decode/encode | **No** | None | — | No A523 hardware AV1; measured software dav1d single-core: 720p 58–84 fps, 1080p 27–36 fps, 4K 8–9 fps vs VE H.264/HEVC ~330–400 fps; board ffmpeg has no software AV1 decoder |
| H.264 encode BP/MP/HP, ≤4096×4096, 4K@25 | Yes | `sunxi-venc` | 320×240, 720p, 1080p, 4K (5 frames, default buffers) | MPEG-TS/Annex-B; FFmpeg `h264_v4l2m2m` lacks extradata for MKV/MP4. 4K requires CMA raised to 512 MiB (patch 986 config) |
| HEVC encode | **No** | None | — | The A527 datasheet lists H.264 + JPEG encoding only; the vendor `H265EncOpen` rejects IC 12011 as unsupported. The experimental HEVC encoder patches were removed; HEVC decode remains supported. |
| HDMI CEC | Native DW-HDMI CEC | `dw-hdmi-cec` + `CONFIG_MEDIA_CEC_RC`, `RC_CORE`, `kmod-rc-core` | `/dev/cec0`, caps `0x31e` (incl. Remote Control Support), `rc-cec` keymap; forced EDID 1.0.0.0 → LA4 allocated, `IMAGE_VIEW_ON` transmitted (Not Acknowledged: no CEC peer on bench) | DTS already had CEC clock; PHY sets CEC pin HW control; full RC passthrough enabled; real TV supplies EDID physical address and ACK |
| On-chip audio / DI / G2D | A523 codec, DMIC, SPDIF, DI, G2D | patches 9992 + existing kmods | Boots: ALSA `Cubie A5E Codec` card registered, DMIC/SPDIF/DI/G2D drivers loaded, `/dev/video3` DI | Codec/DMIC/SPDIF/DI/G2D nodes were disabled in dtsi; now enabled in board DTS |
| JPEG/MJPEG encode, baseline, 4K@15 | Yes | `sunxi-venc` JPEG sibling (patches 986, 990, 992–995) | 320×240 JPEG + MJPEG, host decode clean; quality 10/50/90 sizes 3700/7613/15705 B; MJPEG omits JFIF; H264 still passes | Uses ENC group 10 (`0xb00`), ENCPP `0xa00`, quant FIFO `0xbe4`; 4K not yet timed |
| Scaling / rotation / post-processing | In Display Engine, not VE | DE3.5 UI VSU8 plane scaler (patch 988) | Driver builds/boots; hardware plane-scale test pending; GStreamer software scale pass | VE 0xF00 block has no usable register map; DE VSU8 offsets/tables BSP-derived |
| Rate control | CBR/VBR/FIXEDQP/QVBR/AVBR + ROI≤8 | CBR/VBR/FIXEDQP + QP window + dynamic framerate, persistent controls | Bitrate scaling, CBR mode set/get, fixed-QP 0 path, control round-trip tested | QVBR/AVBR/ROI/OSD need register map; not wired |
| Concurrent decode+encode | Shared VE | `sunxi-venc`/cedrus hooks | Yes (3 iterations) | No encode timeouts or IRQ storms |

## Implementation layout

- Kernel patches: `target/linux/sunxi/patches-6.18/` (base bring-up + parity ranges `935–943`, `950–973`; HDMI bring-up fixes in `974`; mainline VE support in `975–985`; encoder RC/JPEG, JPEG decoder and DE scaling drivers in `986–988`; vendor-derived JPEG encoder/decoder fixes in `989–998`; VP9 decoder in `999-media-*`; follow-up `9990–9996` for CEC logging, JPEG vendor ordering/top reset, board DTS audio/DI/G2D enablement, vendor TOP init and the classic-MACC JPEG decode fix). HEVC encode is intentionally not advertised: the A527 hardware/vendor encoder supports H.264 and JPEG only.
- OpenWrt kmods: `target/linux/sunxi/modules.mk`, `target/linux/sunxi/image/cortexa53.mk`.
- Out-of-tree kernel packages: `package/kernel/aic8800/` and `package/kernel/sunxi-{npu,g2d,vin}/` — kept separate so kernel rebases remain clean. The legacy vendor `sunxi-ve` package remains in the tree but is not selected in the Cubie A5E image.
- Config fragments: `target/linux/sunxi/config-6.18`, `target/linux/sunxi/cortexa53/config-6.18`.

## Known gaps

- **AXP717 GPO:** not exposed because `CLDO3/GPO0` and `CLDO4/GPO1` are used as active SD/GMAC PHY LDO rails.
- **DSI panel:** controller/PHY ready; panel-specific DT/init not provided.
- **DDR devfreq:** depends on SCP/SMC `/dram` firmware support; driver no-ops safely when absent.
- **NPU/VIN/G2D:** kernel drivers present; full use requires Allwinner userspace/libnpu stacks and (for camera) a connected sensor.
- **Video Engine missing/partial codecs:** JPEG/MJPEG encode is hardware-validated; JPEG decode is hardware-validated at 320×240 4:2:0 → NV12 (classic MACC engine at `VE+0x100`, PSNR 72.3 dB); VP9 decode is hardware-validated with exact NV12 output for single-tile, multi-tile, multi-reference, and 10-bit streams; DE plane scaling is not yet exercised on a display. HEVC encode is unsupported by the A527 hardware/vendor encoder (`H265EncOpen` rejects IC 12011); the experimental driver patches were removed rather than advertising a non-working format. AV1 is absent in hardware; software AV1 is usable only up to ~720p on one core. ROI/QVBR/AVBR rate control remains unprogrammed. See the Video Engine support matrix above.

## Status

Pre-parity baseline `cubie-a5e-wifi-bt-hdmi` carries Wi-Fi/BT/HDMI-init + stability fixes. Parity features are integrated on `cubie-a5e-parity`; HDMI output has been validated live on hardware (1920×1080 modeset reaching the monitor). Runtime validation of the remaining hardware test plan is the next step.

## Fork-only travel-router profile (not for upstreaming)

The `radxa_cubie-a5e` device (and the `radxa_cubie-a5e-1gb` variant, which
inherits it) carries extra packages for use as a travel router:

- **VPN:** `kmod-wireguard`, `wireguard-tools`, `luci-proto-wireguard`.
- **Web UI:** `luci-ssl` (LuCI + uhttpd with mbedtls HTTPS; matches the
  mbedtls wpad already in the image — no second SSL provider).
- **Bluetooth:** `bluez-daemon`, `bluez-utils` for the AIC8800D80 BT.
- **USB tethering / cellular WAN:** `kmod-usb-net-rndis`,
  `kmod-usb-net-cdc-ether`, `kmod-usb-net-cdc-ncm`,
  `kmod-usb-serial-option`, `usb-modeswitch`, `uqmi`, `umbim`, `comgt`,
  `modemmanager`, `luci-proto-qmi`, `luci-proto-ncm`,
  `luci-proto-modemmanager`.
- **Diagnostics/tooling:** `curl`, `tcpdump`, `socat`, `iw`, `usbutils`
  (Wi-Fi client stack `wpad-basic-mbedtls` was already present).
- **Jellyfin/media test stack:** `podman` (no Jellyfin package exists in the
  feeds; run the official container), `ffmpeg` (built with V4L2 Request
  stateless decode and V4L2 M2M encode; `FFMPEG_V4L2_REQUEST=y`,
  `FFMPEG_V4L2_M2M=y` pinned in `configs/cubie-a5e.config`), `v4l-utils`,
  `libdrm`, `libudev-zero`. `TARGET_ROOTFS_PARTSIZE` is raised to 512 MiB so
  the container runtime and image fit on the SD card. `/dev/video0` is the
  Cedrus stateless decoder, `/dev/video1` the sunxi-venc H264 encoder.
