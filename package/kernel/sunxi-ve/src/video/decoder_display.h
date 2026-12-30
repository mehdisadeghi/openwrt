/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Stub for BSP-local <video/decoder_display.h> (absent from the vendor
 * snapshot). Provides the writeback info struct used by afbd_wb/drv_dec.
 */
#ifndef _VIDEO_DECODER_DISPLAY_H
#define _VIDEO_DECODER_DISPLAY_H

#include <linux/types.h>

struct afbd_wb_info {
	int ch_id;
	u32 width;
	u32 height;
	int dmafd;
};

struct overscan_window {
	u32 h_start;
	u32 h_size;
	u32 v_start;
	u32 v_size;
};

struct overscan_info {
	u32 display_top_offset;
	u32 display_bottom_offset;
	u32 display_left_offset;
	u32 display_right_offset;
	struct overscan_window source_win;
};

#endif
