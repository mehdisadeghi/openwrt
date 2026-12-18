/* SPDX-License-Identifier: GPL-2.0 */
/*
 ****************************************************************************************
 *
 * Copyright (C) 2020 AIC semiconductor.
 *
 * @file aicwf_utils.h
 *
 * @brief IPC utility function declarations
 *
 ****************************************************************************************
 */

#ifndef _AICWF_IPC_UTILS_H_
#define _AICWF_IPC_UTILS_H_

#include <linux/dma-mapping.h>
#include <linux/skbuff.h>
#include "lmac_msg.h"
#include "aicwf_config.h"

/*
 * Maximum Length of Radiotap header vendor specific data(in bytes)
 */
#define RADIOTAP_HDR_VEND_MAX_LEN 16

/*
 * Maximum Radiotap Header Length without vendor specific data (in bytes)
 */
#define RADIOTAP_HDR_MAX_LEN 80

/*
 * Unsupported HT Frame data length (in bytes)
 */
#define UNSUP_RX_VEC_DATA_LEN 2

struct aicwf_hw;
struct aicwf_sta;

enum aicwf_dev_flag {
	AICWF_DEV_RESTARTING,
	AICWF_DEV_STACK_RESTARTING,
	AICWF_DEV_STARTED,
};

/**
 * struct aicwf_ipc_elem_var - Generic IPC buffer of variable size
 *
 * @addr: Host address of the buffer.
 * @dma_addr: DMA address of the buffer.
 * @size: Size, in bytes, of the buffer
 */
struct aicwf_ipc_elem_var {
	void *addr;
	dma_addr_t dma_addr;
	size_t size;
};

int aicwf_init_aic(struct aicwf_hw *aicwf_hw);

#endif /* _AICWF_IPC_UTILS_H_ */
