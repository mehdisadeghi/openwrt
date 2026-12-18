# SPDX-License-Identifier: GPL-2.0-only
obj-m += decd.o

decd-objs := drv_dec.o dec.o dec_reg.o dma_buf.o \
	dec_video_info.o frame_manager/dec_frame_manager.o video_buffer.o \
	dec_debug.o afbd_wb.o dec_fence.o sunxi-iommu-stub.o
ccflags-y += -I$(src) -Wno-missing-prototypes -Wno-missing-declarations
