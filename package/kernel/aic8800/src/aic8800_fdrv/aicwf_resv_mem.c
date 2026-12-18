// SPDX-License-Identifier: GPL-2.0
/*
 ******************************************************************************
 *
 * Copyright (C) 2020 AIC semiconductor.
 *
 * @brief reserved skb memory
 *
 ******************************************************************************
 */
#include <linux/printk.h>
#include <linux/skbuff.h>

#include "aicwf_resv_mem.h"

static const u32 aicwf_resv_mem_size[AIC_RESV_MEM_NUM] = {
	[AIC_RESV_MEM_TXDATA] = 1536 * 64,
};

static const char *const aicwf_resv_mem_name[AIC_RESV_MEM_NUM] = {
	[AIC_RESV_MEM_TXDATA] = "resv_mem_txdata",
};

/**
 * aicwf_resv_mem_init - Reserve the buffers for the lifetime of a device
 * @pool: Pool to fill, owned by the SDIO device
 *
 * A buffer that cannot be allocated here is allocated on first use by
 * aicwf_resv_mem_alloc_skb().
 */
void aicwf_resv_mem_init(struct aicwf_resv_mem *pool)
{
	int i;

	for (i = 0; i < AIC_RESV_MEM_NUM; i++) {
		pool->entry[i].used = false;
		pool->entry[i].skb = dev_alloc_skb(aicwf_resv_mem_size[i]);
	}
}

/**
 * aicwf_resv_mem_deinit - Release the buffers that are not handed out
 * @pool: Pool filled by aicwf_resv_mem_init()
 */
void aicwf_resv_mem_deinit(struct aicwf_resv_mem *pool)
{
	int i;

	for (i = 0; i < AIC_RESV_MEM_NUM; i++) {
		if (!pool->entry[i].used && pool->entry[i].skb)
			dev_kfree_skb(pool->entry[i].skb);
		pool->entry[i].skb = NULL;
	}
}

/**
 * aicwf_resv_mem_alloc_skb - Acquire a reserved socket buffer
 * @pool: Pool filled by aicwf_resv_mem_init()
 * @length: Minimum required buffer size
 * @id: Reserved-buffer identifier
 *
 * Return: The reserved buffer, or %NULL if it is too small, already in use,
 * or cannot be allocated.
 */
struct sk_buff *aicwf_resv_mem_alloc_skb(struct aicwf_resv_mem *pool,
					 unsigned int length,
					 enum aicwf_resv_mem_id id)
{
	struct aicwf_resv_mem_entry *entry = &pool->entry[id];

	if (aicwf_resv_mem_size[id] < length) {
		pr_err("no enough mem\n");
		return NULL;
	}

	if (entry->used) {
		pr_err("mem in use\n");
		return NULL;
	}

	if (!entry->skb) {
		entry->skb = dev_alloc_skb(aicwf_resv_mem_size[id]);
		if (!entry->skb)
			return NULL;
	}

	pr_debug("alloc %s success, id: %d, size: %u\n",
		 aicwf_resv_mem_name[id], id, aicwf_resv_mem_size[id]);

	entry->used = true;
	return entry->skb;
}

/**
 * aicwf_resv_mem_kfree_skb - Release a reserved socket buffer for reuse
 * @pool: Pool filled by aicwf_resv_mem_init()
 * @skb: Reserved buffer returned by aicwf_resv_mem_alloc_skb()
 * @id: Reserved-buffer identifier
 */
void aicwf_resv_mem_kfree_skb(struct aicwf_resv_mem *pool, struct sk_buff *skb,
			      enum aicwf_resv_mem_id id)
{
	pool->entry[id].used = false;
	pr_debug("free %s success, id: %d, size: %u\n",
		 aicwf_resv_mem_name[id], id, aicwf_resv_mem_size[id]);
}
