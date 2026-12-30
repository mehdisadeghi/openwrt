// SPDX-License-Identifier: GPL-2.0
/*
 ******************************************************************************
 *
 * Copyright (C) 2020 AIC semiconductor.
 *
 * @brief txq prealloc mem
 *
 ******************************************************************************
 */
#include <linux/bug.h>
#include <linux/printk.h>
#include <linux/slab.h>

#include "aicwf_txq_prealloc.h"

#define MAX_TXQ_SIZE (100 * 1024)

/**
 * aicwf_prealloc_txq_alloc - Allocate or reuse the preallocated TX queue
 * @prealloc: Queue holder owned by the SDIO device
 * @size: Required queue size in bytes
 *
 * Return: Pointer to the queue buffer, or %NULL if allocation failed.
 */
void *aicwf_prealloc_txq_alloc(struct aicwf_prealloc_txq *prealloc,
			       size_t size)
{
	WARN_ON_ONCE(size > MAX_TXQ_SIZE);

	if (prealloc->txq && prealloc->size != size) {
		pr_debug("size is diff will to be kzalloc\n");
		kfree(prealloc->txq);
		prealloc->txq = NULL;
	}

	if (!prealloc->txq) {
		prealloc->txq = kzalloc(size, GFP_KERNEL);
		prealloc->size = size;
	} else {
		pr_debug("txq not need to kzalloc\n");
	}

	return prealloc->txq;
}

/**
 * aicwf_prealloc_txq_free - Free the preallocated TX queue
 * @prealloc: Queue holder owned by the SDIO device
 */
void aicwf_prealloc_txq_free(struct aicwf_prealloc_txq *prealloc)
{
	kfree(prealloc->txq);
	prealloc->txq = NULL;
}
