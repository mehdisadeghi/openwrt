/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Missing BSP types for the dec driver (vendor snapshot ships no uapi
 * header defining them). Field sets inferred from in-tree usage.
 */
#ifndef _DEC_TYPES_H
#define _DEC_TYPES_H

#include <linux/types.h>

enum dec_pixel_format_t {
	DEC_FORMAT_YUV420P = 0,
	DEC_FORMAT_YUV422P,
	DEC_FORMAT_YUV444P,
	DEC_FORMAT_RGB888,
	DEC_FORMAT_YUV420P_10BIT,
	DEC_FORMAT_YUV422P_10BIT,
	DEC_FORMAT_YUV444P_10BIT,
	DEC_FORMAT_YUV420P_10BIT_AV1,
	DEC_FORMAT_MAX,
};

struct dec_image_size {
	u32 width;
	u32 height;
};

enum dec_field_mode {
	TOP_FIELD_FIRST = 0,
	BOTTOM_FIELD_FIRST,
};

struct dec_frame_config {
	struct dec_image_size image_size[2];
	u32 image_align[2];
	dma_addr_t image_addr[2];
	dma_addr_t metadata_addr;
	int image_fd;
	int metadata_fd;
	enum dec_pixel_format_t format;
	bool use_phy_addr;
	bool fbd_en;
	bool interlace_en;
	bool blue_en;
	int field_mode;
};

struct dec_vsync_timestamp {
	u64 timestamp;
};

struct dec_video_buffer_data {
	dma_addr_t phy_address;
	dma_addr_t device_address;
	u32 size;
};

#endif
