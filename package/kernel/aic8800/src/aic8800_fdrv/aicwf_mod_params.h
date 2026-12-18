/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (C) 2020 AIC semiconductor.
 */

#ifndef _AICWF_MOD_PARAM_H_
#define _AICWF_MOD_PARAM_H_

struct aicwf_mod_params {
	bool ht_on;
	bool vht_on;
	bool he_on;
	int mcs_map;
	int he_mcs_map;
	bool he_ul_on;
	bool ldpc_on;
	bool stbc_on;
	bool gf_rx_on;
	int phy_cfg;
	int uapsd_timeout;
	bool ap_uapsd_on;
	bool sgi;
	bool sgi80;
	bool use_2040;
	bool use_80;
	int nss;
	int amsdu_rx_max;
	bool bfmee;
	bool bfmer;
	bool mesh;
	bool murx;
	bool mutx;
	bool mutx_on;
	unsigned int roc_dur_max;
	int listen_itv;
	bool listen_bcmc;
	int lp_clk_ppm;
	bool ps_on;
	int tx_lft;
	int amsdu_maxnb;
	int uapsd_queues;
	bool tdls;
	bool uf;
	bool auto_reply;
	char *ftl;
	bool dpsm;
#ifdef CONFIG_AICWF_FULLMAC
	bool ant_div;
#endif /* CONFIG_AICWF_FULLMAC */
};

extern struct aicwf_mod_params aicwf_mod_params;

struct aicwf_hw;
struct wiphy;
int aicwf_handle_dynparams(struct aicwf_hw *aicwf_hw, struct wiphy *wiphy);
void aicwf_enable_wapi(struct aicwf_hw *aicwf_hw);

#endif /* _AICWF_MOD_PARAM_H_ */
