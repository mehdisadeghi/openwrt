/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (C) 2020 AIC semiconductor.
 */

#ifndef _AICWF_MSG_TX_H_
#define _AICWF_MSG_TX_H_

#include "lmac_types.h"
#include "aicwf_defs.h"

int aicwf_send_reset(struct aicwf_hw *aicwf_hw);

int aicwf_send_start(struct aicwf_hw *aicwf_hw);

int aicwf_send_version_req(struct aicwf_hw *aicwf_hw, struct mm_version_cfm *cfm);

int aicwf_send_add_if(struct aicwf_hw *aicwf_hw, const unsigned char *mac,
		      enum nl80211_iftype iftype, bool p2p,
		      struct mm_add_if_cfm *cfm);

int aicwf_send_remove_if(struct aicwf_hw *aicwf_hw, u8 vif_index, bool defer);

int aicwf_send_key_add(struct aicwf_hw *aicwf_hw, u8 vif_idx, u8 sta_idx,
		       bool pairwise, u8 *key, u8 key_len, u8 key_idx,
		       u8 cipher_suite, struct mm_key_add_cfm *cfm);

int aicwf_send_key_del(struct aicwf_hw *aicwf_hw, uint8_t hw_key_idx);

int aicwf_send_bcn(struct aicwf_hw *aicwf_hw, u8 *buf, u8 vif_idx, u16 bcn_len);

int aicwf_send_bcn_change(struct aicwf_hw *aicwf_hw, u8 vif_idx, u32 bcn_addr,
			  u16 bcn_len, u16 tim_oft, u16 tim_len, u16 *csa_oft);

int aicwf_send_roc(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif,
		   struct ieee80211_channel *chan, unsigned int duration,
		   struct mm_remain_on_channel_cfm *roc_cfm);

int aicwf_send_cancel_roc(struct aicwf_hw *aicwf_hw);

int aicwf_send_set_edca(struct aicwf_hw *aicwf_hw, u8 hw_queue, u32 param,
			bool uapsd, u8 inst_nbr);

int aicwf_send_tdls_chan_switch_req(struct aicwf_hw *aicwf_hw,
				    struct aicwf_vif *aicwf_vif,
				    struct aicwf_sta *aicwf_sta,
				    bool sta_initiator, u8 oper_class,
				    struct cfg80211_chan_def *chandef,
				    struct tdls_chan_switch_cfm *cfm);

int aicwf_send_tdls_cancel_chan_switch_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *aicwf_vif,
					   struct aicwf_sta *aicwf_sta,
					   struct tdls_cancel_chan_switch_cfm *cfm);

#ifdef CONFIG_AIC8800_ARP_OFFLOAD
int aicwf_send_arpoffload_en_req(struct aicwf_hw *aicwf_hw,
				 struct aicwf_vif *aicwf_vif, u32 ipaddr,
				 u8 enable);
#endif

int aicwf_send_rf_calib_req(struct aicwf_hw *aicwf_hw,
			    struct mm_set_rf_calib_cfm *cfm);

int aicwf_send_get_macaddr_req(struct aicwf_hw *aicwf_hw,
			       struct mm_get_mac_addr_cfm *cfm);

#ifdef CONFIG_AICWF_FULLMAC
int aicwf_send_me_config_req(struct aicwf_hw *aicwf_hw);

int aicwf_send_me_chan_config_req(struct aicwf_hw *aicwf_hw);

int aicwf_send_me_set_control_port_req(struct aicwf_hw *aicwf_hw, bool opened,
				       u8 sta_idx);

int aicwf_send_me_sta_add(struct aicwf_hw *aicwf_hw,
			  struct station_parameters *params, const u8 *mac,
			  u8 inst_nbr, struct me_sta_add_cfm *cfm);

int aicwf_send_me_sta_del(struct aicwf_hw *aicwf_hw, u8 sta_idx, bool tdls_sta);

int aicwf_send_me_traffic_ind(struct aicwf_hw *aicwf_hw, u8 sta_idx, bool uapsd,
			      u8 tx_status);

int aicwf_send_me_set_lp_level(struct aicwf_hw *aicwf_hw, u8 lp_level, u8 disable_filter);

int aicwf_send_sm_connect_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *aicwf_vif,
			      struct cfg80211_connect_params *sme, struct sm_connect_cfm *cfm);

int aicwf_send_sm_disconnect_req(struct aicwf_hw *aicwf_hw,
				 struct aicwf_vif *aicwf_vif, u16 reason);

int aicwf_send_sm_external_auth_required_rsp(struct aicwf_hw *aicwf_hw,
					     struct aicwf_vif *aicwf_vif, u16 status);

int aicwf_send_apm_start_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif,
			     struct cfg80211_ap_settings *settings, struct apm_start_cfm *cfm,
			     struct aicwf_ipc_elem_var *elem);

int aicwf_send_apm_stop_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif);

int aicwf_send_scanu_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *aicwf_vif,
			 struct cfg80211_scan_request *param);

int aicwf_send_scanu_cancel_req(struct aicwf_hw *aicwf_hw,
				struct scan_cancel_cfm *cfm);

int aicwf_send_apm_start_cac_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif,
				 struct cfg80211_chan_def *chandef,
				 struct apm_start_cac_cfm *cfm);

int aicwf_send_apm_stop_cac_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif);

int aicwf_send_tdls_peer_traffic_ind_req(struct aicwf_hw *aicwf_hw,
					 struct aicwf_vif *aicwf_vif);

int aicwf_send_config_monitor_req(struct aicwf_hw *aicwf_hw,
				  struct cfg80211_chan_def *chandef,
				  struct me_config_monitor_cfm *cfm);

int aicwf_send_mesh_start_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif,
			      const struct mesh_config *conf, const struct mesh_setup *setup,
			      struct mesh_start_cfm *cfm);

int aicwf_send_mesh_stop_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif,
			     struct mesh_stop_cfm *cfm);

int aicwf_send_mesh_update_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif,
			       u32 mask, const struct mesh_config *p_mconf,
			       struct mesh_update_cfm *cfm);

int aicwf_send_mesh_peer_info_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif,
				  u8 sta_idx, struct mesh_peer_info_cfm *cfm);

void aicwf_send_mesh_peer_update_ntf(struct aicwf_hw *aicwf_hw,
				     struct aicwf_vif *vif, u8 sta_idx,
				     u8 mlink_state);

void aicwf_send_mesh_path_create_req(struct aicwf_hw *aicwf_hw,
				     struct aicwf_vif *vif, u8 *tgt_addr);

int aicwf_send_mesh_path_update_req(struct aicwf_hw *aicwf_hw,
				    struct aicwf_vif *vif, const u8 *tgt_addr,
				    const u8 *p_nhop_addr,
				    struct mesh_path_update_cfm *cfm);

void aicwf_send_mesh_proxy_add_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif,
				   u8 *ext_addr);

#endif /* CONFIG_AICWF_FULLMAC */

#ifdef CONFIG_AICWF_BFMER
#ifdef CONFIG_AICWF_FULLMAC
void aicwf_send_bfmer_enable(struct aicwf_hw *aicwf_hw, struct aicwf_sta *aicwf_sta,
			     const struct ieee80211_vht_cap *vht_cap);

#endif /* CONFIG_AICWF_FULLMAC */
#ifdef CONFIG_AICWF_MUMIMO_TX
int aicwf_send_mu_group_update_req(struct aicwf_hw *aicwf_hw,
				   struct aicwf_sta *aicwf_sta);
#endif /* CONFIG_AICWF_MUMIMO_TX */
#endif /* CONFIG_AICWF_BFMER */

int aicwf_send_dbg_mem_read_req(struct aicwf_hw *aicwf_hw, u32 mem_addr,
				struct dbg_mem_read_cfm *cfm);

int aicwf_send_dbg_mem_write_req(struct aicwf_hw *aicwf_hw, u32 mem_addr,
				 u32 mem_data);

int aicwf_send_dbg_mem_block_write_req(struct aicwf_hw *aicwf_hw, u32 mem_addr,
				       u32 mem_size, u32 *mem_data);

int aicwf_send_dbg_start_app_req(struct aicwf_hw *aicwf_hw, u32 boot_addr,
				 u32 boot_type);

int aicwf_send_cfg_rssi_req(struct aicwf_hw *aicwf_hw, u8 vif_index,
			    int rssi_thold, u32 rssi_hyst);

int aicwf_send_get_sta_info_req(struct aicwf_hw *aicwf_hw, u8 sta_idx,
				struct mm_get_sta_info_cfm *cfm);

int aicwf_send_set_stack_start_req(struct aicwf_hw *aicwf_hw, u8 on,
				   u8 efuse_valid, u8 set_vendor_info,
				   u8 fwtrace_redir_en,
				   struct mm_set_stack_start_cfm *cfm);

int aicwf_send_get_temp_req(struct aicwf_hw *aicwf_hw,
			    struct mm_set_vendor_swconfig_cfm *cfm);

int aicwf_send_set_temp_comp_req(struct aicwf_hw *aicwf_hw,
				 struct mm_set_vendor_swconfig_cfm *cfm);

int aicwf_send_get_fw_version_req(struct aicwf_hw *aicwf_hw,
				  struct mm_get_fw_version_cfm *cfm);

int aicwf_send_txpwr_ofst2x_req(struct aicwf_hw *aicwf_hw);

int aicwf_send_txpwr_lvl_v3_req(struct aicwf_hw *aicwf_hw, int index_reg);

int aicwf_send_txpwr_lvl_adj_req(struct aicwf_hw *aicwf_hw);

#endif /* _AICWF_MSG_TX_H_ */
