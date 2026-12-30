/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * dec ioctl numbers. The vendor snapshot ships no uapi header for these;
 * values are placeholders ('D' magic, sequential nr) and must be kept in
 * sync with the CedarX userspace library that consumes /dev/decd.
 */
#ifndef _DEC_IOCTL_H
#define _DEC_IOCTL_H

#include <linux/ioctl.h>
#include <linux/types.h>

#define DEC_FRMAE_SUBMIT		_IOWR('D', 0, u64)
#define DEC_INTERLACE_SETUP		_IOWR('D', 1, u64)
#define DEC_STREAM_STOP		_IOWR('D', 2, u64)
#define DEC_BYPASS_EN			_IOWR('D', 3, u64)
#define DEC_GET_VSYNC_TIMESTAMP		_IOWR('D', 4, u64)
#define DEC_ENABLE			_IOWR('D', 5, u64)
#define DEC_QUERY_VBI_BUFFER		_IOWR('D', 6, u64)
#define DEC_MAP_VIDEO_BUFFER		_IOWR('D', 7, u64)
#define DEC_UNMAP_VIDEO_BUFFER		_IOWR('D', 8, u64)
#define DEC_ALLOC_VIDEO_BUFFER		_IOWR('D', 9, u64)
#define DEC_FREE_VIDEO_BUFFER		_IOWR('D', 10, u64)
#define DEC_SET_OVERSCAN		_IOWR('D', 11, u64)
#define DEC_START_WRITEBACK		_IOWR('D', 12, u64)
#define DEC_WAIT_WB_FINISH		_IOWR('D', 13, u64)

#endif
