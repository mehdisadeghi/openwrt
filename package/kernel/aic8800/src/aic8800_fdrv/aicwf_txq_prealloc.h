/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (C) 2020 AIC semiconductor.
 */

#ifndef _AICWF_TXQ_PREALLOC_H_
#define _AICWF_TXQ_PREALLOC_H_

#include <linux/types.h>

/**
 * struct aicwf_prealloc_txq - TX queue array kept for the lifetime of a device
 * @txq: The array, %NULL until first requested
 * @size: Size of @txq in bytes
 */
struct aicwf_prealloc_txq {
	void *txq;
	size_t size;
};

#ifdef CONFIG_PREALLOC_TXQ
void *aicwf_prealloc_txq_alloc(struct aicwf_prealloc_txq *prealloc,
			       size_t size);
void aicwf_prealloc_txq_free(struct aicwf_prealloc_txq *prealloc);
#else
static inline void aicwf_prealloc_txq_free(struct aicwf_prealloc_txq *prealloc)
{
}
#endif

#endif /* _AICWF_TXQ_PREALLOC_H_ */
