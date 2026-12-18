/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (C) 2020 AIC semiconductor.
 *
 * Driver configuration and firmware resource limits.
 */

#ifndef _AICWF_CONFIG_H_
#define _AICWF_CONFIG_H_

#ifdef CONFIG_AICWF_MUMIMO_TX
#define NX_USER_MAX 2
#else
#define NX_USER_MAX 1
#endif

#define NX_VIRT_DEV_MAX 4

#define NX_REMOTE_STA_MAX_FOR_OLD_IC 10
#define NX_REMOTE_STA_MAX 32

#define NX_MU_GROUP_MAX 62
#define NX_TXDESC_CNT 64
#define NX_TX_MAX_RATES 4
#define NX_CHAN_CTXT_CNT 3

#ifdef CONFIG_AICWF_BCMC
#define NX_TXQ_CNT 5
#else
#define NX_TXQ_CNT 4
#endif

#endif /* _AICWF_CONFIG_H_ */
