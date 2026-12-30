/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (C) 2020 AIC semiconductor.
 */

#ifndef _AICWF_RESV_MEM_H_
#define _AICWF_RESV_MEM_H_

#include <linux/types.h>

struct sk_buff;

enum aicwf_resv_mem_id {
	AIC_RESV_MEM_TXDATA,
	AIC_RESV_MEM_NUM,
};

/**
 * struct aicwf_resv_mem_entry - one reserved buffer
 * @used: Whether the buffer is currently handed out
 * @skb: The reserved buffer, %NULL until it could be allocated
 */
struct aicwf_resv_mem_entry {
	bool used;
	struct sk_buff *skb;
};

/**
 * struct aicwf_resv_mem - buffers reserved for the lifetime of a device
 * @entry: One entry per &enum aicwf_resv_mem_id
 */
struct aicwf_resv_mem {
	struct aicwf_resv_mem_entry entry[AIC_RESV_MEM_NUM];
};

#ifdef CONFIG_RESV_MEM_SUPPORT
void aicwf_resv_mem_init(struct aicwf_resv_mem *pool);
void aicwf_resv_mem_deinit(struct aicwf_resv_mem *pool);
struct sk_buff *aicwf_resv_mem_alloc_skb(struct aicwf_resv_mem *pool,
					 unsigned int length,
					 enum aicwf_resv_mem_id id);
void aicwf_resv_mem_kfree_skb(struct aicwf_resv_mem *pool, struct sk_buff *skb,
			      enum aicwf_resv_mem_id id);
#else
static inline void aicwf_resv_mem_init(struct aicwf_resv_mem *pool)
{
}

static inline void aicwf_resv_mem_deinit(struct aicwf_resv_mem *pool)
{
}
#endif

#endif /* _AICWF_RESV_MEM_H_ */
