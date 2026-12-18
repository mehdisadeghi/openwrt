// SPDX-License-Identifier: GPL-2.0
/*
 ******************************************************************************
 *
 * Copyright (C) 2020 AIC semiconductor.
 *
 * @file aicwf_tx.c
 *
 * @brief tx handle
 *
 ******************************************************************************
 */

#include <linux/dma-mapping.h>
#include <linux/etherdevice.h>
#include <net/sock.h>

#include "aicwf_txrxif.h"
#include "aicwf_config.h"
#include "aicwf_defs.h"
#include "aicwf_events.h"
#include "aicwf_mesh.h"
#include "aicwf_msg_tx.h"
#include "aicwf_tx.h"

/******************************************************************************
 * Power Save functions
 *****************************************************************************/
/**
 * aicwf_set_traffic_status - Inform FW if traffic is available for STA in PS
 *
 * @aicwf_hw: Driver main data
 * @sta: Sta in PS mode
 * @available: whether traffic is buffered for the STA
 * @ps_id: type of PS data requested (@LEGACY_PS_ID or @UAPSD_ID)
 */
void aicwf_set_traffic_status(struct aicwf_hw *aicwf_hw, struct aicwf_sta *sta,
			      bool available, u8 ps_id)
{
	if (sta->tdls.active) {
		aicwf_send_tdls_peer_traffic_ind_req(aicwf_hw,
						     aicwf_hw->vif_table[sta->vif_idx]);
	} else {
		bool uapsd = (ps_id != LEGACY_PS_ID);

		aicwf_send_me_traffic_ind(aicwf_hw, sta->sta_idx, uapsd, available);
#ifdef AIC8800_CREATE_TRACE_POINTS
		trace_ps_traffic_update(sta->sta_idx, available, uapsd);
#endif
	}
}

/**
 * aicwf_ps_bh_enable - Enable/disable PS mode for one STA
 *
 * @aicwf_hw: Driver main data
 * @sta: Sta which enters/leaves PS mode
 * @enable: PS mode status
 *
 * This function will enable/disable PS mode for one STA.
 * When enabling PS mode:
 *  - Stop all STA's txq for AICWF_TXQ_STOP_STA_PS reason
 *  - Count how many buffers are already ready for this STA
 *  - For BC/MC sta, update all queued SKB to use hw_queue BCMC
 *  - Update TIM if some packet are ready
 *
 * When disabling PS mode:
 *  - Start all STA's txq for AICWF_TXQ_STOP_STA_PS reason
 *  - For BC/MC sta, update all queued SKB to use hw_queue AC_BE
 *  - Update TIM if some packet are ready (otherwise fw will not update TIM
 *    in beacon for this STA)
 *
 * All counter/skb updates are protected from TX path by taking tx_lock
 *
 * NOTE: _bh_ in function name indicates that this function is called
 * from a bottom_half tasklet.
 */
void aicwf_ps_bh_enable(struct aicwf_hw *aicwf_hw, struct aicwf_sta *sta,
			bool enable)
{
	struct aicwf_txq *txq;

	if (enable) {
#ifdef AIC8800_CREATE_TRACE_POINTS
		trace_ps_enable(sta);
#endif
		spin_lock_bh(&aicwf_hw->tx_lock);
		sta->ps.active = true;
		sta->ps.sp_cnt[LEGACY_PS_ID] = 0;
		sta->ps.sp_cnt[UAPSD_ID] = 0;
		aicwf_txq_sta_stop(sta, AICWF_TXQ_STOP_STA_PS, aicwf_hw);

		if (is_multicast_sta(aicwf_hw, sta->sta_idx)) {
			txq = aicwf_txq_sta_get(sta, 0, aicwf_hw);
			sta->ps.pkt_ready[LEGACY_PS_ID] = skb_queue_len(&txq->sk_list);
			sta->ps.pkt_ready[UAPSD_ID] = 0;
			// txq->hwq = &aicwf_hw->hwq[AICWF_HWQ_BCMC];
		} else {
			int i;

			sta->ps.pkt_ready[LEGACY_PS_ID] = 0;
			sta->ps.pkt_ready[UAPSD_ID] = 0;

#ifdef CONFIG_MAC80211_TXQ
			for (i = 0, txq = aicwf_txq_sta_get(sta, 0);
			     i < NX_NB_TXQ_PER_STA;
			     i++, txq = aicwf_txq_sta_get(sta, i))
#elif defined(CONFIG_AICWF_FULLMAC)
			for (i = 0, txq = aicwf_txq_sta_get(sta,
							    0, aicwf_hw);
			     i < (is_multicast_sta(aicwf_hw, sta->sta_idx) ? 1 : NX_NB_TXQ_PER_STA);
			     i++, txq++)
#endif
			{
				sta->ps.pkt_ready[txq->ps_id] += skb_queue_len(&txq->sk_list);
			}
		}

		spin_unlock_bh(&aicwf_hw->tx_lock);
	} else {
#ifdef AIC8800_CREATE_TRACE_POINTS
		trace_ps_disable(sta->sta_idx);
#endif
		spin_lock_bh(&aicwf_hw->tx_lock);
		sta->ps.active = false;

		if (is_multicast_sta(aicwf_hw, sta->sta_idx)) {
			txq = aicwf_txq_sta_get(sta, 0, aicwf_hw);
			txq->hwq = &aicwf_hw->hwq[AICWF_HWQ_BE];
			txq->push_limit = 0;
		} else {
			int i;

#ifdef CONFIG_MAC80211_TXQ
			for (i = 0, txq = aicwf_txq_sta_get(sta, 0);
			     i < NX_NB_TXQ_PER_STA;
			     i++, txq = aicwf_txq_sta_get(sta, i))
#elif defined(CONFIG_AICWF_FULLMAC)
			for (i = 0, txq = aicwf_txq_sta_get(sta,
							    0, aicwf_hw);
			     i < (is_multicast_sta(aicwf_hw, sta->sta_idx) ? 1 : NX_NB_TXQ_PER_STA);
			     i++, txq++)
#endif
			{
				txq->push_limit = 0;
			}
		}

		aicwf_txq_sta_start(sta, AICWF_TXQ_STOP_STA_PS, aicwf_hw);
		spin_unlock_bh(&aicwf_hw->tx_lock);
		tasklet_schedule(&aicwf_hw->task);
	}
}

/**
 * aicwf_ps_bh_traffic_req - Handle traffic request for STA in PS mode
 *
 * @aicwf_hw: Driver main data
 * @sta: Sta which enters/leaves PS mode
 * @pkt_req: number of pkt to push
 * @ps_id: type of PS data requested (@LEGACY_PS_ID or @UAPSD_ID)
 *
 * This function will make sure that @pkt_req are pushed to fw
 * whereas the STA is in PS mode.
 * If request is 0, send all traffic
 * If request is greater than available pkt, reduce request
 * Note: request will also be reduce if txq credits are not available
 *
 * All counter updates are protected from TX path by taking tx_lock
 *
 * NOTE: _bh_ in function name indicates that this function is called
 * from the bottom_half tasklet.
 */
void aicwf_ps_bh_traffic_req(struct aicwf_hw *aicwf_hw, struct aicwf_sta *sta,
			     u16 pkt_req, u8 ps_id)
{
	int pkt_ready_all;
	struct aicwf_txq *txq;
	int schedule = 0;

	if (!sta->ps.active) {
		dev_dbg(aicwf_hw->dev, "sta %pM is not in Power Save mode", sta->mac_addr);
		return;
	}
#ifdef AIC8800_CREATE_TRACE_POINTS
	trace_ps_traffic_req(sta, pkt_req, ps_id);
#endif
	spin_lock_bh(&aicwf_hw->tx_lock);

	/*
	 * Fw may ask to stop a service period with PS_SP_INTERRUPTED. This only
	 * happens for p2p-go interface if NOA starts during a service period
	 */
	if (pkt_req == PS_SP_INTERRUPTED && ps_id == UAPSD_ID) {
		int tid;

		sta->ps.sp_cnt[ps_id] = 0;
#ifdef CONFIG_MAC80211_TXQ
		for (tid = 0, txq = aicwf_txq_sta_get(sta, 0); tid < NX_NB_TXQ_PER_STA;
		     tid++, txq = aicwf_txq_sta_get(sta, tid))
#elif defined(CONFIG_AICWF_FULLMAC)
		for (tid = 0, txq = aicwf_txq_sta_get(sta, 0, aicwf_hw);
		     tid < (is_multicast_sta(aicwf_hw, sta->sta_idx) ? 1 : NX_NB_TXQ_PER_STA);
		     tid++, txq++)
#endif
		{
			txq->push_limit = 0;
		}

		goto done;
	}

	pkt_ready_all = (sta->ps.pkt_ready[ps_id] - sta->ps.sp_cnt[ps_id]);

	/*
	 * Don't start SP until previous one is finished or we don't have
	 * packet ready (which must not happen for U-APSD)
	 */
	if (sta->ps.sp_cnt[ps_id] || pkt_ready_all <= 0)
		goto done;

	/* Adapt request to what is available. */
	if (pkt_req == 0 || pkt_req > pkt_ready_all)
		pkt_req = pkt_ready_all;

	/* Reset the SP counter */
	sta->ps.sp_cnt[ps_id] = 0;
	schedule = 1;

	/* "dispatch" the request between txq */
	if (is_multicast_sta(aicwf_hw, sta->sta_idx)) {
		txq = aicwf_txq_sta_get(sta, 0, aicwf_hw);
		// if (txq->credits <= 0)
		//     goto done;
		if (pkt_req > txq->credits)
			pkt_req = txq->credits;
		txq->push_limit = pkt_req;
		sta->ps.sp_cnt[ps_id] = pkt_req;
		aicwf_txq_add_to_hw_list(txq);
	} else {
		int i, tid;
#ifdef CONFIG_AICWF_FULLMAC
		for (i = 0, tid = nx_tid_prio[0],
		     txq = aicwf_txq_sta_get(sta, tid, aicwf_hw);
		     i < NX_NB_TID_PER_STA;
		     i++, tid = nx_tid_prio[i], txq = aicwf_txq_sta_get(sta, tid, aicwf_hw))
#endif
		{
			u16 txq_len = skb_queue_len(&txq->sk_list);

			if (txq->ps_id != ps_id)
				continue;

			if (txq_len > txq->credits)
				txq_len = txq->credits;

			if (txq_len == 0)
				continue;

			if (txq_len < pkt_req) {
				/*
				 * Not enough pkt queued in this txq, add this
				 * txq to hwq list and process next txq
				 */
				pkt_req -= txq_len;
				txq->push_limit = txq_len;
				sta->ps.sp_cnt[ps_id] += txq_len;
				aicwf_txq_add_to_hw_list(txq);
			} else {
				/*
				 * Enough pkt in this txq to comlete the request
				 * add this txq to hwq list and stop processing txq
				 */
				txq->push_limit = pkt_req;
				sta->ps.sp_cnt[ps_id] += pkt_req;
				aicwf_txq_add_to_hw_list(txq);
				break;
			}
		}
	}

done:
	spin_unlock_bh(&aicwf_hw->tx_lock);
	if (schedule)
		tasklet_schedule(&aicwf_hw->task);
}

/******************************************************************************
 * TX functions
 *****************************************************************************/
#define PRIO_STA_NULL 0xAA

static const int aicwf_down_hwq2tid[3] = {
	[AICWF_HWQ_BK] = 2,
	[AICWF_HWQ_BE] = 3,
	[AICWF_HWQ_VI] = 5,
};

static void aicwf_downgrade_ac(struct aicwf_sta *sta, struct sk_buff *skb)
{
	s8 ac = aicwf_tid2hwq[skb->priority];

	if (WARN(ac > AICWF_HWQ_VO, "Unexepcted ac %d for skb before downgrade", ac))
		ac = AICWF_HWQ_VO;

	while (sta->acm & BIT(ac)) {
		if (ac == AICWF_HWQ_BK) {
			skb->priority = 1;
			return;
		}
		ac--;
		skb->priority = aicwf_down_hwq2tid[ac];
	}
}

u16 aicwf_select_txq(struct aicwf_vif *aicwf_vif, struct sk_buff *skb)
{
	struct aicwf_hw *aicwf_hw = aicwf_vif->aicwf_hw;
	struct wireless_dev *wdev = &aicwf_vif->wdev;
	struct aicwf_sta *sta = NULL;
	struct aicwf_txq *txq;
	u16 netdev_queue;
	bool tdls_mgmgt_frame = false;
	int nx_bcmc_txq_ndev_idx = NX_BCMC_TXQ_NDEV_IDX;

	if (aicwf_hw->chip_ops->is_old_ic)
		nx_bcmc_txq_ndev_idx = NX_BCMC_TXQ_NDEV_IDX_FOR_OLD_IC;

	switch (wdev->iftype) {
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	case NL80211_IFTYPE_P2P_CLIENT:
#endif
	case NL80211_IFTYPE_STATION: {
		struct ethhdr *eth;

		eth = (struct ethhdr *)skb->data;
		if (eth->h_proto == cpu_to_be16(ETH_P_TDLS))
			tdls_mgmgt_frame = true;

		if (aicwf_vif->tdls_status == TDLS_LINK_ACTIVE &&
		    aicwf_vif->sta.tdls_sta &&
		    memcmp(eth->h_dest, aicwf_vif->sta.tdls_sta->mac_addr, ETH_ALEN) == 0)
			sta = aicwf_vif->sta.tdls_sta;
		else
			sta = aicwf_vif->sta.ap;
		break;
	}
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	case NL80211_IFTYPE_AP_VLAN:
		if (aicwf_vif->ap_vlan.sta_4a) {
			sta = aicwf_vif->ap_vlan.sta_4a;
			break;
		}

		/*
		 * AP_VLAN interface is not used for a 4A STA,
		 * fallback searching sta amongs all AP's clients
		 */
		aicwf_vif = aicwf_vif->ap_vlan.master;
		fallthrough;
	case NL80211_IFTYPE_AP:
	case NL80211_IFTYPE_P2P_GO: {
		struct aicwf_sta *cur;
		struct ethhdr *eth = (struct ethhdr *)skb->data;

		if (is_multicast_ether_addr(eth->h_dest)) {
			sta = &aicwf_hw->sta_table[aicwf_vif->ap.bcmc_index];
		} else {
			spin_lock_bh(&aicwf_vif->aicwf_hw->cb_lock);
			list_for_each_entry(cur, &aicwf_vif->ap.sta_list, list) {
				if (!memcmp(cur->mac_addr, eth->h_dest, ETH_ALEN)) {
					sta = cur;
					break;
				}
			}
			spin_unlock_bh(&aicwf_vif->aicwf_hw->cb_lock);
		}

		break;
	}
#if IS_ENABLED(CONFIG_AIC8800_NONSTA_SUPPORT)
	case NL80211_IFTYPE_MESH_POINT: {
		struct ethhdr *eth = (struct ethhdr *)skb->data;

		if (!aicwf_vif->is_resending) {
			/*
			 * If ethernet source address is not the address of a mesh wireless
			 * interface, we are proxy for this address and have to inform the
			 * HW
			 */
			if (memcmp(&eth->h_source[0], &aicwf_vif->ndev->perm_addr[0],
				   ETH_ALEN)) {
				/* Check if LMAC is already informed */
				if (!aicwf_get_mesh_proxy_info(aicwf_vif, (u8 *)&eth->h_source,
							       true)) {
					aicwf_send_mesh_proxy_add_req(aicwf_hw, aicwf_vif,
								      (u8 *)&eth->h_source);
				}
			}
		}

		if (is_multicast_ether_addr(eth->h_dest)) {
			sta = &aicwf_hw->sta_table[aicwf_vif->ap.bcmc_index];
		} else {
			/* Path to be used */
			struct aicwf_mesh_path *p_mesh_path = NULL;
			struct aicwf_mesh_path *p_cur_path;
			/* Check if destination is proxied by a peer Mesh STA */
			struct aicwf_mesh_proxy *p_mesh_proxy =
				aicwf_get_mesh_proxy_info(aicwf_vif, (u8 *)&eth->h_dest, false);
			/* Mesh Target address */
			struct mac_addr *p_tgt_mac_addr;

			if (p_mesh_proxy)
				p_tgt_mac_addr = &p_mesh_proxy->proxy_addr;
			else
				p_tgt_mac_addr = (struct mac_addr *)&eth->h_dest;

			/* Look for path with provided target address */
			list_for_each_entry(p_cur_path, &aicwf_vif->ap.mpath_list, list)	{
				if (!memcmp(&p_cur_path->tgt_mac_addr, p_tgt_mac_addr,
					    ETH_ALEN)) {
					p_mesh_path = p_cur_path;
					break;
				}
			}

			if (p_mesh_path) {
				sta = p_mesh_path->p_nhop_sta;
			} else {
				aicwf_send_mesh_path_create_req(aicwf_hw, aicwf_vif,
								(u8 *)p_tgt_mac_addr);
			}
		}

		break;
	}
#endif
#endif
	default:
		break;
	}

	if (sta && sta->qos) {
		if (tdls_mgmgt_frame) {
			skb_set_queue_mapping(skb,
					      NX_STA_NDEV_IDX(skb->priority, sta->sta_idx));
		} else {
			/* cfg80211_classify8021d() is not available on 6.18:
			 * skip the 802.1d classification and keep the existing
			 * priority mapping.
			 */
		}
		if (sta->acm)
			aicwf_downgrade_ac(sta, skb);

		txq = aicwf_txq_sta_get(sta, skb->priority, aicwf_hw);
		netdev_queue = txq->ndev_idx;
	} else if (sta) {
		skb->priority = 0xFF;
		txq = aicwf_txq_sta_get(sta, 0, aicwf_hw);
		netdev_queue = txq->ndev_idx;
	} else {
		/*
		 * This packet will be dropped in xmit function, still need to select
		 * an active queue for xmit to be called. As it most likely to happen
		 * for AP interface, select BCMC queue
		 * (TODO: select another queue if BCMC queue is stopped)
		 */
		skb->priority = PRIO_STA_NULL;
		netdev_queue = nx_bcmc_txq_ndev_idx;
	}

#ifndef CONFIG_AIC8800_ONE_TXQ
	WARN_ON_ONCE(netdev_queue >= NX_NB_NDEV_TXQ);
#endif

	return netdev_queue;
}

/**
 * aicwf_set_more_data_flag - Update MORE_DATA flag in tx sw desc
 *
 * @aicwf_hw: Driver main data
 * @sw_txhdr: Header for pkt to be pushed
 *
 * If STA is in PS mode
 *  - Set EOSP in case the packet is the last of the UAPSD service period
 *  - Set MORE_DATA flag if more pkt are ready for this sta
 *  - Update TIM if this is the last pkt buffered for this sta
 *
 * note: tx_lock already taken.
 */
static inline void aicwf_set_more_data_flag(struct aicwf_hw *aicwf_hw,
					    struct aicwf_sw_txhdr *sw_txhdr)
{
	struct aicwf_sta *sta = sw_txhdr->aicwf_sta;
	struct aicwf_vif *vif = sw_txhdr->aicwf_vif;
	struct aicwf_txq *txq = sw_txhdr->txq;

	if (unlikely(sta->ps.active)) {
		sta->ps.pkt_ready[txq->ps_id]--;
		sta->ps.sp_cnt[txq->ps_id]--;
#ifdef AIC8800_CREATE_TRACE_POINTS
		trace_ps_push(sta);
#endif
		if ((txq->ps_id == UAPSD_ID ||
		     vif->wdev.iftype == NL80211_IFTYPE_MESH_POINT ||
		     sta->tdls.active) &&
		    !sta->ps.sp_cnt[txq->ps_id]) {
			sw_txhdr->desc.host.flags |= TXU_CNTRL_EOSP;
		}

		if (sta->ps.pkt_ready[txq->ps_id])
			sw_txhdr->desc.host.flags |= TXU_CNTRL_MORE_DATA;
		else
			aicwf_set_traffic_status(aicwf_hw, sta, false, txq->ps_id);
	}
}

/**
 * aicwf_get_tx_priv - Get STA and tid for one skb
 *
 * @aicwf_vif: vif ptr
 * @skb: skb
 * @tid: pointer updated with the tid to use for this skb
 *
 * @return: pointer on the destination STA (may be NULL)
 *
 * skb has already been parsed in aicwf_select_queue function
 * simply re-read information form skb.
 */
static struct aicwf_sta *aicwf_get_tx_priv(struct aicwf_vif *aicwf_vif,
					   struct sk_buff *skb, u8 *tid)
{
	struct aicwf_hw *aicwf_hw = aicwf_vif->aicwf_hw;
	struct aicwf_sta *sta;
	int sta_idx;
	int nx_remote_sta_max = NX_REMOTE_STA_MAX;
	int nx_bcmc_txq_ndev_idx = NX_BCMC_TXQ_NDEV_IDX;

	if (aicwf_hw->chip_ops->is_old_ic) {
		nx_remote_sta_max = NX_REMOTE_STA_MAX_FOR_OLD_IC;
		nx_bcmc_txq_ndev_idx = NX_BCMC_TXQ_NDEV_IDX_FOR_OLD_IC;
	}

	*tid = skb->priority;
	if (unlikely(skb->priority == PRIO_STA_NULL))
		return NULL;

	int ndev_idx = skb_get_queue_mapping(skb);

	if (ndev_idx == nx_bcmc_txq_ndev_idx)
		sta_idx = nx_remote_sta_max + master_vif_idx(aicwf_vif);
	else
		sta_idx = ndev_idx / NX_NB_TID_PER_STA;
	sta = &aicwf_hw->sta_table[sta_idx];

	return sta;
}

/**
 * aicwf_prep_tx - Prepare buffer for DMA transmission
 *
 * @aicwf_hw: Driver main data
 * @txhdr: Tx descriptor
 *
 * Maps hw_txhdr and buffer data for transmission via DMA.
 * - Data buffer with be downloaded by embebded side.
 * - hw_txhdr will be uploaded by embedded side when buffer has been
 *   transmitted over the air.
 *
 * Return: 0 on success, or a negative error code.
 */
static int aicwf_prep_tx(struct aicwf_hw *aicwf_hw, struct aicwf_txhdr *txhdr)
{
	return 0;
}

/**
 *  aicwf_tx_push - Push one packet to fw
 *
 * @aicwf_hw: Driver main data
 * @txhdr: tx desc of the buffer to push
 * @flags: push flags (see @aicwf_push_flags)
 *
 * Push one packet to fw. Sw desc of the packet has already been updated.
 * Only MORE_DATA flag will be set if needed.
 */
void aicwf_tx_push(struct aicwf_hw *aicwf_hw, struct aicwf_txhdr *txhdr, int flags)
{
	struct aicwf_sw_txhdr *sw_txhdr = txhdr->sw_hdr;
	struct sk_buff *skb = sw_txhdr->skb;
	struct aicwf_txq *txq = sw_txhdr->txq;
	u16 hw_queue = txq->hwq->id;
	int user = 0;

	lockdep_assert_held(&aicwf_hw->tx_lock);

	/* RETRY flag is not always set so retest here */
	if (txq->nb_retry) {
		flags |= AICWF_PUSH_RETRY;
		txq->nb_retry--;
		if (txq->nb_retry == 0) {
			WARN(skb != txq->last_retry_skb,
			     "last retry buffer is not the expected one");
			txq->last_retry_skb = NULL;
		}
	} else if (!(flags & AICWF_PUSH_RETRY)) {
		txq->pkt_sent++;
	}
#ifdef CONFIG_AICWF_AMSDUS_TX
	if (txq->amsdu == sw_txhdr) {
		WARN((flags & AICWF_PUSH_RETRY), "End A-MSDU on a retry");
		aicwf_hw->stats.amsdus[sw_txhdr->amsdu.nb - 1].done++;
		txq->amsdu = NULL;
	} else if (!(flags & AICWF_PUSH_RETRY) &&
			   !(sw_txhdr->desc.host.flags & TXU_CNTRL_AMSDU)) {
		aicwf_hw->stats.amsdus[0].done++;
	}
#endif /* CONFIG_AICWF_AMSDUS_TX */

	/*
	 * Wait here to update hw_queue, as for multicast STA hwq may change
	 * between queue and push (because of PS)
	 */
	sw_txhdr->hw_queue = hw_queue;

	// sw_txhdr->desc.host.packet_addr = hw_queue; //use packet_addr field for
	// hw_txq
	sw_txhdr->desc.host.ac = hw_queue; // use ac field for hw_txq
#ifdef CONFIG_AICWF_MUMIMO_TX
	/* MU group is only selected during hwq processing */
	sw_txhdr->desc.host.mumimo_info = txq->mumimo_info;
	user = AICWF_TXQ_POS_ID(txq);
#endif /* CONFIG_AICWF_MUMIMO_TX */

	if (sw_txhdr->aicwf_sta) {
		/* only for AP mode */
		aicwf_set_more_data_flag(aicwf_hw, sw_txhdr);
	}
#ifdef AIC8800_CREATE_TRACE_POINTS
	trace_push_desc(skb, sw_txhdr, flags);
#endif

	txq->pkt_pushed[user]++;

	if (txq->push_limit)
		txq->push_limit--;

	if (((sw_txhdr->desc.host.flags & TXU_CNTRL_MGMT) &&
	     (*(skb->data + sw_txhdr->headroom) == 0xd0 ||
	      *(skb->data + sw_txhdr->headroom) == 0x10 ||
	      *(skb->data + sw_txhdr->headroom) == 0x30)) ||
		    sw_txhdr->desc.host.ethertype == cpu_to_be16(ETH_P_PAE) ||
		    sw_txhdr->desc.host.ethertype == cpu_to_be16(0x88b4)) {
		sw_txhdr->need_cfm = 1;
		sw_txhdr->desc.host.hostid =
			((1 << 31) | aicwf_hw->sdio_env.txdesc_free_idx[0]);
		aicwf_sdio_host_txdesc_push(&aicwf_hw->sdio_env, 0, (long)skb);
		dev_dbg(aicwf_hw->dev, "need cfm ethertype:%8x,user_idx=%d, skb=%p\n",
			sw_txhdr->desc.host.ethertype,
			aicwf_hw->sdio_env.txdesc_free_idx[0], skb);
	} else {
		sw_txhdr->need_cfm = 0;
		sw_txhdr->desc.host.hostid = 0;

		sw_txhdr->aicwf_vif->net_stats.tx_packets++;
		sw_txhdr->aicwf_vif->net_stats.tx_bytes += sw_txhdr->frame_len;
		aicwf_hw->stats.last_tx = jiffies;
	}
	aicwf_frame_tx((void *)(aicwf_hw->sdiodev), skb);
	aicwf_hw->stats.cfm_balance[hw_queue]++;
}

/**
 * aicwf_tx_retry - Push an AMPDU pkt that need to be retried
 *
 * @aicwf_hw: Driver main data
 * @skb: pkt to re-push
 * @txhdr: tx desc of the pkt to re-push
 * @sw_retry: Indicates if fw decide to retry this buffer
 *            (i.e. it has never been transmitted over the air)
 *
 * Called when a packet needs to be repushed to the firmware.
 * First update sw descriptor and then queue it in the retry list.
 */
static void aicwf_tx_retry(struct aicwf_hw *aicwf_hw, struct sk_buff *skb,
			   struct aicwf_txhdr *txhdr, bool sw_retry)
{
	struct aicwf_sw_txhdr *sw_txhdr = txhdr->sw_hdr;
	struct tx_cfm_tag *cfm = &txhdr->hw_hdr.cfm;
	struct aicwf_txq *txq = sw_txhdr->txq;

	if (!sw_retry) {
		/* update sw desc */
		sw_txhdr->desc.host.flags |= TXU_CNTRL_RETRY;

#ifdef CONFIG_AICWF_AMSDUS_TX
		if (sw_txhdr->desc.host.flags & TXU_CNTRL_AMSDU)
			aicwf_hw->stats.amsdus[sw_txhdr->amsdu.nb - 1].failed++;
#endif
	}

	/* MORE_DATA will be re-set if needed when pkt will be repushed */
	sw_txhdr->desc.host.flags &= ~TXU_CNTRL_MORE_DATA;

	cfm->status.value = 0;

	txq->credits++;
	if (txq->credits > 0)
		aicwf_txq_start(txq, AICWF_TXQ_STOP_FULL);

	/* Queue the buffer */
	aicwf_txq_queue_skb(skb, txq, aicwf_hw, true);
}

#ifdef CONFIG_AICWF_AMSDUS_TX
/* return size of subframe (including header) */
static inline int aicwf_amsdu_subframe_length(struct ethhdr *eth, int eth_len)
{
	/*
	 * ethernet header is replaced with amdsu header that have the same size
	 * Only need to check if LLC/SNAP header will be added
	 */
	int len = eth_len;

	if (ntohs(eth->h_proto) >= ETH_P_802_3_MIN)
		len += sizeof(rfc1042_header) + 2;
	return len;
}

static inline bool aicwf_amsdu_is_aggregable(struct sk_buff *skb)
{
	/* need to add some check on buffer to see if it can be aggregated ? */
	return true;
}

/*
 * aicwf_amsdu_del_subframe_header - remove AMSDU header
 *
 * amsdu_txhdr: amsdu tx descriptor
 *
 * Move back the ethernet header at the "beginning" of the data buffer.
 * (which has been moved in @aicwf_amsdu_add_subframe_header)
 */
static void aicwf_amsdu_del_subframe_header(struct aicwf_amsdu_txhdr *amsdu_txhdr)
{
	struct sk_buff *skb = amsdu_txhdr->skb;
	struct ethhdr *eth;
	u8 *pos;

	pos = skb->data;
	pos += sizeof(struct aicwf_amsdu_txhdr);
	eth = (struct ethhdr *)pos;
	pos += amsdu_txhdr->pad + sizeof(struct ethhdr);

	if (ntohs(eth->h_proto) >= ETH_P_802_3_MIN)
		pos += sizeof(rfc1042_header) + 2;

	memmove(pos, eth, sizeof(*eth));
	skb_pull(skb, (pos - skb->data));
}

/*
 * aicwf_amsdu_add_subframe_header - Add AMSDU header and link subframe
 *
 * @aicwf_hw Driver main data
 * @skb Buffer to aggregate
 * @sw_txhdr Tx descriptor for the first A-MSDU subframe
 *
 * return 0 on success, -1 otherwise
 *
 * This functions Add A-MSDU header and LLC/SNAP header in the buffer
 * and update sw_txhdr of the first subframe to link this buffer.
 * If an error happens, the buffer will be queued as a normal buffer.
 *
 *
 *            Before           After
 *         +-------------+  +-------------+
 *         | HEADROOM    |  | HEADROOM    |
 *         |             |  +-------------+ <- data
 *         |             |  | amsdu_txhdr |
 *         |             |  | * pad size  |
 *         |             |  +-------------+
 *         |             |  | ETH hdr     | keep original eth hdr
 *         |             |  |             | to restore it once transmitted
 *         |             |  +-------------+ <- packet_addr[x]
 *         |             |  | Pad         |
 *         |             |  +-------------+
 * data -> +-------------+  | AMSDU HDR   |
 *         | ETH hdr     |  +-------------+
 *         |             |  | LLC/SNAP    |
 *         +-------------+  +-------------+
 *         | DATA        |  | DATA        |
 *         |             |  |             |
 *         +-------------+  +-------------+
 *
 * Called with tx_lock hold
 */
static int aicwf_amsdu_add_subframe_header(struct aicwf_hw *aicwf_hw,
					   struct sk_buff *skb,
					   struct aicwf_sw_txhdr *sw_txhdr)
{
	struct aicwf_amsdu *amsdu = &sw_txhdr->amsdu;
	struct aicwf_amsdu_txhdr *amsdu_txhdr;
	struct ethhdr *amsdu_hdr, *eth = (struct ethhdr *)skb->data;
	int headroom_need, map_len, msdu_len;
	dma_addr_t dma_addr;
	u8 *pos, *map_start;

	msdu_len = skb->len - sizeof(*eth);
	headroom_need = sizeof(*amsdu_txhdr) + amsdu->pad + sizeof(*amsdu_hdr);
	if (ntohs(eth->h_proto) >= ETH_P_802_3_MIN) {
		headroom_need += sizeof(rfc1042_header) + 2;
		msdu_len += sizeof(rfc1042_header) + 2;
	}

	/* we should have enough headroom (checked in xmit) */
	if (WARN_ON(skb_headroom(skb) < headroom_need))
		return -1;

	/* allocate headroom */
	pos = skb_push(skb, headroom_need);
	amsdu_txhdr = (struct aicwf_amsdu_txhdr *)pos;
	pos += sizeof(*amsdu_txhdr);

	/* move eth header */
	memmove(pos, eth, sizeof(*eth));
	eth = (struct ethhdr *)pos;
	pos += sizeof(*eth);

	/* Add padding from previous subframe */
	map_start = pos;
	memset(pos, 0, amsdu->pad);
	pos += amsdu->pad;

	/* Add AMSDU hdr */
	amsdu_hdr = (struct ethhdr *)pos;
	memcpy(amsdu_hdr->h_dest, eth->h_dest, ETH_ALEN);
	memcpy(amsdu_hdr->h_source, eth->h_source, ETH_ALEN);
	amsdu_hdr->h_proto = htons(msdu_len);
	pos += sizeof(*amsdu_hdr);

	if (ntohs(eth->h_proto) >= ETH_P_802_3_MIN) {
		memcpy(pos, rfc1042_header, sizeof(rfc1042_header));
		pos += sizeof(rfc1042_header);
	}

	/* MAP (and sync) memory for DMA */
	map_len = msdu_len + amsdu->pad + sizeof(*amsdu_hdr);
	dma_addr =
		dma_map_single(aicwf_hw->dev, map_start, map_len, DMA_BIDIRECTIONAL);
	if (WARN_ON(dma_mapping_error(aicwf_hw->dev, dma_addr))) {
		pos -= sizeof(*eth);
		memmove(pos, eth, sizeof(*eth));
		skb_pull(skb, headroom_need);
		return -1;
	}

	/* update amdsu_txhdr */
	amsdu_txhdr->map_len = map_len;
	amsdu_txhdr->dma_addr = dma_addr;
	amsdu_txhdr->skb = skb;
	amsdu_txhdr->pad = amsdu->pad;
	amsdu_txhdr->msdu_len = msdu_len;

	/* update aicwf_sw_txhdr (of the first subframe) */
	WARN_ON_ONCE(amsdu->nb != sw_txhdr->desc.host.packet_cnt);

	sw_txhdr->desc.host.packet_addr[amsdu->nb] = dma_addr;
	sw_txhdr->desc.host.packet_len[amsdu->nb] = map_len;
	sw_txhdr->desc.host.packet_cnt++;
	amsdu->nb++;

	amsdu->pad = AMSDU_PADDING(map_len - amsdu->pad);
	list_add_tail(&amsdu_txhdr->list, &amsdu->hdrs);
	amsdu->len += map_len;

	trace_amsdu_subframe(sw_txhdr);
	return 0;
}

/*
 * aicwf_amsdu_add_subframe - Add this buffer as an A-MSDU subframe if possible
 *
 * @aicwf_hw Driver main data
 * @skb Buffer to aggregate if possible
 * @sta Destination STA
 * @txq sta's txq used for this buffer
 *
 * Tyr to aggregate the buffer in an A-MSDU. If it succeed then the
 * buffer is added as a new A-MSDU subframe with AMSDU and LLC/SNAP
 * headers added (so FW won't have to modify this subframe).
 *
 * To be added as subframe :
 * - sta must allow amsdu
 * - buffer must be aggregable (to be defined)
 * - at least one other aggregable buffer is pending in the queue
 *  or an a-msdu (with enough free space) is currently in progress
 *
 * returns true if buffer has been added as A-MDSP subframe, false otherwise
 *
 */
static bool aicwf_amsdu_add_subframe(struct aicwf_hw *aicwf_hw,
				     struct sk_buff *skb, struct aicwf_sta *sta,
				     struct aicwf_txq *txq)
{
	bool res = false;
	struct ethhdr *eth;

	/* immediately return if amsdu are not allowed for this sta */
	if (!txq->amsdu_len || aicwf_hw->mod_params->amsdu_maxnb < 2 ||
	    !aicwf_amsdu_is_aggregable(skb))
		return false;

	spin_lock_bh(&aicwf_hw->tx_lock);
	if (txq->amsdu) {
		/*
		 * aggreagation already in progress, add this buffer if enough space
		 * available, otherwise end the current amsdu
		 */
		struct aicwf_sw_txhdr *sw_txhdr = txq->amsdu;

		eth = (struct ethhdr *)(skb->data);

		if (((sw_txhdr->amsdu.len + sw_txhdr->amsdu.pad +
			  aicwf_amsdu_subframe_length(eth, skb->len)) > txq->amsdu_len) ||
			aicwf_amsdu_add_subframe_header(aicwf_hw, skb, sw_txhdr)) {
			txq->amsdu = NULL;
			goto end;
		}

		if (sw_txhdr->amsdu.nb >= aicwf_hw->mod_params->amsdu_maxnb) {
			aicwf_hw->stats.amsdus[sw_txhdr->amsdu.nb - 1].done++;
			/* max number of subframes reached */
			txq->amsdu = NULL;
		}
	} else {
		/*
		 * Check if a new amsdu can be started with the previous buffer
		 * (if any) and this one
		 */
		struct sk_buff *skb_prev = skb_peek_tail(&txq->sk_list);
		struct aicwf_txhdr *txhdr;
		struct aicwf_sw_txhdr *sw_txhdr;
		int len1, len2;

		if (!skb_prev || !aicwf_amsdu_is_aggregable(skb_prev))
			goto end;

		txhdr = (struct aicwf_txhdr *)skb_prev->data;
		sw_txhdr = txhdr->sw_hdr;
		if (sw_txhdr->amsdu.len ||
		    (sw_txhdr->desc.host.flags & TXU_CNTRL_RETRY))
			/* previous buffer is already a complete amsdu or a retry */
			goto end;

		eth = (struct ethhdr *)(skb_prev->data + sw_txhdr->headroom);
		len1 = aicwf_amsdu_subframe_length(eth,
						   (sw_txhdr->frame_len + sizeof(struct ethhdr)));

		eth = (struct ethhdr *)(skb->data);
		len2 = aicwf_amsdu_subframe_length(eth, skb->len);

		if (len1 + AMSDU_PADDING(len1) + len2 > txq->amsdu_len)
			/* not enough space to aggregate those two buffers */
			goto end;

		/*
		 * Add subframe header.
		 * Note: Fw will take care of adding AMDSU header for the first
		 * subframe while generating 802.11 MAC header
		 */
		INIT_LIST_HEAD(&sw_txhdr->amsdu.hdrs);
		sw_txhdr->amsdu.len = len1;
		sw_txhdr->amsdu.nb = 1;
		sw_txhdr->amsdu.pad = AMSDU_PADDING(len1);
		if (aicwf_amsdu_add_subframe_header(aicwf_hw, skb, sw_txhdr))
			goto end;

		sw_txhdr->desc.host.flags |= TXU_CNTRL_AMSDU;

		if (sw_txhdr->amsdu.nb < aicwf_hw->mod_params->amsdu_maxnb)
			txq->amsdu = sw_txhdr;
		else
			aicwf_hw->stats.amsdus[sw_txhdr->amsdu.nb - 1].done++;
	}

	res = true;

end:
	spin_unlock_bh(&aicwf_hw->tx_lock);
	return res;
}
#endif /* CONFIG_AICWF_AMSDUS_TX */

/*
 * netdev_tx_t (*ndo_start_xmit)(struct sk_buff *skb,
 *                               struct net_device *dev);
 *	Called when a packet needs to be transmitted.
 *	Must return NETDEV_TX_OK , NETDEV_TX_BUSY.
 *        (can also return NETDEV_TX_LOCKED if NETIF_F_LLTX)
 *
 *  - Initialize the descriptor for this pkt (stored in skb before data)
 *  - Push the pkt in the corresponding Txq
 *  - If possible (i.e. credit available and not in PS) the pkt is pushed
 *    to fw
 */
netdev_tx_t aicwf_start_xmit(struct sk_buff *skb, struct net_device *dev)
{
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct aicwf_hw *aicwf_hw = aicwf_vif->aicwf_hw;
	struct aicwf_txhdr *txhdr;
	struct aicwf_sw_txhdr *sw_txhdr;
	struct txdesc_api *desc;
	struct aicwf_sta *sta;
	struct aicwf_txq *txq;
	int headroom;
	int max_headroom;
	int hdr_pads;

	u16 frame_len;
	u8 tid;

	struct ethhdr eth_t;

#ifdef CONFIG_AIC8800_ONE_TXQ
	skb->queue_mapping = aicwf_select_txq(aicwf_vif, skb);
#endif

	if (unlikely(READ_ONCE(aicwf_hw->regdom_failed)))
		goto free;

	sk_pacing_shift_update(skb->sk, aicwf_hw->tcp_pacing_shift);
	max_headroom = sizeof(struct aicwf_txhdr);

	/* check whether the current skb can be used */
	if (skb_shared(skb) || (skb_headroom(skb) < max_headroom) ||
	    (skb_cloned(skb) && (dev->priv_flags & IFF_BRIDGE_PORT))) {
		struct sk_buff *newskb =
			skb_copy_expand(skb, max_headroom, 0, GFP_ATOMIC);
		if (unlikely(!newskb))
			goto free;

		dev_kfree_skb_any(skb);

		skb = newskb;
	}

	//if (skb->priority < 3)
	//	skb->priority = 0;

	memcpy(&eth_t, skb->data, sizeof(struct ethhdr));

	/* Get the STA id and TID information */
	sta = aicwf_get_tx_priv(aicwf_vif, skb, &tid);
	if (!sta)
		goto free;

	txq = aicwf_txq_sta_get(sta, tid, aicwf_hw);
	if (txq->idx == TXQ_INACTIVE)
		goto free;

#ifdef CONFIG_AICWF_AMSDUS_TX
	if (aicwf_amsdu_add_subframe(aicwf_hw, skb, sta, txq))
		return NETDEV_TX_OK;
#endif

	/* Retrieve the pointer to the Ethernet data */
	// eth = (struct ethhdr *)skb->data;

	skb_pull(skb, 14);
	// hdr_pads  = AICWF_SWTXHDR_ALIGN_PADS((long)eth);
	hdr_pads = AICWF_SWTXHDR_ALIGN_PADS((long)skb->data);
	headroom = sizeof(struct aicwf_txhdr) + hdr_pads;

	skb_push(skb, headroom);

	txhdr = (struct aicwf_txhdr *)skb->data;
	sw_txhdr = kmem_cache_alloc(aicwf_hw->sw_txhdr_cache, GFP_ATOMIC);
	if (unlikely(!sw_txhdr))
		goto free;
	txhdr->sw_hdr = sw_txhdr;
	desc = &sw_txhdr->desc;

	frame_len = (u16)skb->len - headroom; // - sizeof(*eth);

	sw_txhdr->txq = txq;
	sw_txhdr->frame_len = frame_len;
	sw_txhdr->aicwf_sta = sta;
	sw_txhdr->aicwf_vif = aicwf_vif;
	sw_txhdr->skb = skb;
	sw_txhdr->headroom = headroom;

#ifdef CONFIG_AICWF_AMSDUS_TX
	sw_txhdr->amsdu.len = 0;
	sw_txhdr->amsdu.nb = 0;
#endif
	// Fill-in the descriptor
	memcpy(&desc->host.eth_dest_addr, eth_t.h_dest, ETH_ALEN);
	memcpy(&desc->host.eth_src_addr, eth_t.h_source, ETH_ALEN);
	desc->host.ethertype = eth_t.h_proto;
	desc->host.staid = sta->sta_idx;
	desc->host.tid = tid;
	desc->host.vif_idx = aicwf_vif->vif_index;
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	if (unlikely(aicwf_vif->wdev.iftype == NL80211_IFTYPE_AP_VLAN))
		desc->host.vif_idx = aicwf_vif->ap_vlan.master->vif_index;
#endif

	if (aicwf_vif->use_4addr && sta->sta_idx < NX_REMOTE_STA_MAX)
		desc->host.flags = TXU_CNTRL_USE_4ADDR;
	else
		desc->host.flags = 0;

	if (aicwf_vif->tdls_status == TDLS_LINK_ACTIVE && aicwf_vif->sta.tdls_sta &&
	    (memcmp(desc->host.eth_dest_addr.array,
		    aicwf_vif->sta.tdls_sta->mac_addr, ETH_ALEN) == 0)) {
		desc->host.flags |= TXU_CNTRL_TDLS;
		aicwf_vif->sta.tdls_sta->tdls.last_tid = desc->host.tid;
		// aicwf_vif->sta.tdls_sta->tdls.last_sn = desc->host.sn;
	}

#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	if (aicwf_vif->wdev.iftype == NL80211_IFTYPE_MESH_POINT) {
		if (aicwf_vif->is_resending)
			desc->host.flags |= TXU_CNTRL_MESH_FWD;
	}
#endif

#ifdef CONFIG_AICWF_SPLIT_TX_BUF
	desc->host.packet_len[0] = frame_len;
#else
	desc->host.packet_len = frame_len;
#endif

	txhdr->hw_hdr.cfm.status.value = 0;

	if (unlikely(aicwf_prep_tx(aicwf_hw, txhdr))) {
		kmem_cache_free(aicwf_hw->sw_txhdr_cache, sw_txhdr);
		skb_pull(skb, headroom);
		dev_kfree_skb_any(skb);
		return NETDEV_TX_BUSY;
	}

	spin_lock_bh(&aicwf_hw->tx_lock);
	if (aicwf_txq_queue_skb(skb, txq, aicwf_hw, false))
		aicwf_hwq_process(aicwf_hw, txq->hwq);
	spin_unlock_bh(&aicwf_hw->tx_lock);

	return NETDEV_TX_OK;

free:
	dev_kfree_skb_any(skb);

	return NETDEV_TX_OK;
}

/**
 * aicwf_start_mgmt_xmit - Transmit a management frame
 *
 * @vif: Vif that send the frame
 * @sta: Destination of the frame. May be NULL if the destiantion is unknown
 *       to the AP.
 * @params: Mgmt frame parameters
 * @offchan: Indicate whether the frame must be send via the offchan TXQ.
 *           (is is redundant with params->offchan ?)
 * @cookie: identifies the frame with upper layers
 *
 * Return: 0 on success, or a negative error code.
 */

int aicwf_start_mgmt_xmit(struct aicwf_vif *vif, struct aicwf_sta *sta,
			  struct cfg80211_mgmt_tx_params *params, bool offchan,
			  u64 cookie)
{
	struct aicwf_hw *aicwf_hw = vif->aicwf_hw;
	struct aicwf_txhdr *txhdr;
	struct aicwf_sw_txhdr *sw_txhdr;
	struct txdesc_api *desc;
	struct sk_buff *skb;
	u16 frame_len, headroom;
	u8 *data;
	int nx_off_chan_txq_idx = NX_OFF_CHAN_TXQ_IDX;
	struct aicwf_txq *txq;
	bool robust;
	const u8 *buf = params->buf;
	size_t len = params->len;
	bool no_cck = params->no_cck;

	if (READ_ONCE(aicwf_hw->regdom_failed))
		return -EIO;

	dev_dbg(aicwf_hw->dev, "mgmt xmit %x %x ", buf[0], buf[1]);

	if (aicwf_hw->chip_ops->is_old_ic)
		nx_off_chan_txq_idx = NX_OFF_CHAN_TXQ_IDX_FOR_OLD_IC;

	headroom = sizeof(struct aicwf_txhdr);
	frame_len = len;

	/* Set TID and Queues indexes */
	if (sta) {
		txq = aicwf_txq_sta_get(sta, 8, aicwf_hw);
	} else {
		if (offchan)
			txq = &aicwf_hw->txq[nx_off_chan_txq_idx];
		else
			txq = aicwf_txq_vif_get(vif, NX_UNK_TXQ_TYPE);
	}

	/* Ensure that TXQ is active */
	if (txq->idx == TXQ_INACTIVE) {
		netdev_dbg(vif->ndev, "txq inactive\n");
		return -EBUSY;
	}

	/*
	 * Create a SK Buff object that will contain the provided data
	 */
	skb = dev_alloc_skb(headroom + frame_len);

	if (!skb)
		return -ENOMEM;

	/*
	 * Move skb->data pointer in order to reserve room for aicwf_txhdr
	 * headroom value will be equal to sizeof(struct aicwf_txhdr)
	 */
	skb_reserve(skb, headroom);

	/*
	 * Extend the buffer data area in order to contain the provided packet
	 * len value (for skb) will be equal to param->len
	 */
	data = skb_put(skb, frame_len);
	/* Copy the provided data */
	memcpy(data, buf, frame_len);

	robust = ieee80211_is_robust_mgmt_frame(skb);

	/* Update CSA counter if present */
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	if (unlikely(params->n_csa_offsets) &&
	    vif->wdev.iftype == NL80211_IFTYPE_AP && vif->ap.csa) {
		int i;

		data = skb->data;
		for (i = 0; i < params->n_csa_offsets; i++)
			data[params->csa_offsets[i]] = vif->ap.csa->count;
	}
#endif

	/*
	 * Go back to the beginning of the allocated data area
	 * skb->data pointer will move backward
	 */
	skb_push(skb, headroom);

	/* Fill the TX Header */
	txhdr = (struct aicwf_txhdr *)skb->data;

	txhdr->hw_hdr.cfm.status.value = 0;

	/* Fill the SW TX Header */
	sw_txhdr = kmem_cache_alloc(aicwf_hw->sw_txhdr_cache, GFP_ATOMIC);
	if (unlikely(!sw_txhdr)) {
		dev_kfree_skb(skb);
		return -ENOMEM;
	}
	txhdr->sw_hdr = sw_txhdr;

	sw_txhdr->txq = txq;
	sw_txhdr->frame_len = frame_len;
	sw_txhdr->cookie = cookie;
	sw_txhdr->aicwf_sta = sta;
	sw_txhdr->aicwf_vif = vif;
	sw_txhdr->skb = skb;
	sw_txhdr->headroom = headroom;
#ifdef CONFIG_AICWF_AMSDUS_TX
	sw_txhdr->amsdu.len = 0;
	sw_txhdr->amsdu.nb = 0;
#endif

	/* Fill the Descriptor to be provided to the MAC SW */
	desc = &sw_txhdr->desc;

	desc->host.ethertype = 0;
	desc->host.staid = (sta) ? sta->sta_idx : 0xFF;
	desc->host.vif_idx = vif->vif_index;
	desc->host.tid = 0xFF;
	desc->host.flags = TXU_CNTRL_MGMT;
	if (robust)
		desc->host.flags |= TXU_CNTRL_MGMT_ROBUST;

#ifdef CONFIG_AICWF_SPLIT_TX_BUF
	desc->host.packet_len[0] = frame_len;
#else
	desc->host.packet_len = frame_len;
#endif

	if (no_cck)
		desc->host.flags |= TXU_CNTRL_MGMT_NO_CCK;

	/* Get DMA Address */
	if (unlikely(aicwf_prep_tx(aicwf_hw, txhdr))) {
		kmem_cache_free(aicwf_hw->sw_txhdr_cache, sw_txhdr);
		dev_kfree_skb(skb);
		return -EBUSY;
	}

	spin_lock_bh(&aicwf_hw->tx_lock);
	if (aicwf_txq_queue_skb(skb, txq, aicwf_hw, false))
		aicwf_hwq_process(aicwf_hw, txq->hwq);
	spin_unlock_bh(&aicwf_hw->tx_lock);

	return 0;
}

/**
 * aicwf_txdatacfm - FW callback for TX confirmation
 * @pthis: Main driver data
 * @host_id: Socket buffer associated with the confirmation
 *
 * Context: Called with the TX lock held.
 * Return: 0 when the confirmation was handled, or a negative error code.
 */
int aicwf_txdatacfm(void *pthis, void *host_id)
{
	struct aicwf_hw *aicwf_hw = (struct aicwf_hw *)pthis;
	struct sk_buff *skb = host_id;
	struct aicwf_txhdr *txhdr;
	union aicwf_hw_txstatus aicwf_txst;
	struct aicwf_sw_txhdr *sw_txhdr;
	struct aicwf_hwq *hwq;
	struct aicwf_txq *txq;
	int headroom;

	txhdr = (struct aicwf_txhdr *)skb->data;
	sw_txhdr = txhdr->sw_hdr;

	/* Read status in the TX control header */
	aicwf_txst = txhdr->hw_hdr.cfm.status;

	/* Check status in the header. If status is null, it means that the buffer
	 * was not transmitted and we have to return immediately
	 */
	if (aicwf_txst.value == 0)
		return -1;

	if (aicwf_hw->sdiodev->bus_if->state == BUS_DOWN_ST) {
		headroom = sw_txhdr->headroom;
		kmem_cache_free(aicwf_hw->sw_txhdr_cache, sw_txhdr);
		skb_pull(skb, headroom);
		consume_skb(skb);
		return 0;
	}

	txq = sw_txhdr->txq;
	/* don't use txq->hwq as it may have changed between push and confirm */
	hwq = &aicwf_hw->hwq[sw_txhdr->hw_queue];
	aicwf_txq_confirm_any(aicwf_hw, txq, hwq, sw_txhdr);

	/* Update txq and HW queue credits */
	if (sw_txhdr->desc.host.flags & TXU_CNTRL_MGMT) {
		pr_debug("done=%d retry_required=%d sw_retry_required=%d acknowledged=%d\n",
			 aicwf_txst.tx_done, aicwf_txst.retry_required,
			 aicwf_txst.sw_retry_required, aicwf_txst.acknowledged);
#ifdef AIC8800_CREATE_TRACE_POINTS
		trace_mgmt_cfm(sw_txhdr->aicwf_vif->vif_index,
			       (sw_txhdr->aicwf_sta) ? sw_txhdr->aicwf_sta->sta_idx : 0xFF,
			       aicwf_txst.acknowledged);
#endif
		/* Confirm transmission to CFG80211 */
		cfg80211_mgmt_tx_status(&sw_txhdr->aicwf_vif->wdev, sw_txhdr->cookie,
					(skb->data + sw_txhdr->headroom),
					sw_txhdr->frame_len, aicwf_txst.acknowledged,
					GFP_ATOMIC);
	} else if ((txq->idx != TXQ_INACTIVE) &&
			   (aicwf_txst.retry_required || aicwf_txst.sw_retry_required)) {
		bool sw_retry = (aicwf_txst.sw_retry_required) ? true : false;

		/* Reset the status */
		txhdr->hw_hdr.cfm.status.value = 0;

		/* The confirmed packet was part of an AMPDU and not acked
		 * correctly, so reinject it in the TX path to be retried
		 */
		aicwf_tx_retry(aicwf_hw, skb, txhdr, sw_retry);
		return 0;
	}
#ifdef AIC8800_CREATE_TRACE_POINTS
	trace_skb_confirm(skb, txq, hwq, &txhdr->hw_hdr.cfm);
#endif
	/* STA may have disconnect (and txq stopped) when buffers were stored
	 * in fw. In this case do nothing when they're returned
	 */
	if (txq->idx != TXQ_INACTIVE) {
		/* continue service period */
		if (unlikely(txq->push_limit && !aicwf_txq_is_full(txq)))
			aicwf_txq_add_to_hw_list(txq);
	}

	if (txhdr->hw_hdr.cfm.ampdu_size)
		aicwf_hw->stats.ampdus_tx[txhdr->hw_hdr.cfm.ampdu_size - 1]++;

#ifdef CONFIG_AICWF_AMSDUS_TX
	txq->amsdu_len = txhdr->hw_hdr.cfm.amsdu_size;
#endif

	/* Update statistics */
	sw_txhdr->aicwf_vif->net_stats.tx_packets++;
	sw_txhdr->aicwf_vif->net_stats.tx_bytes += sw_txhdr->frame_len;

	/* Release SKBs */
#ifdef CONFIG_AICWF_AMSDUS_TX
	if (sw_txhdr->desc.host.flags & TXU_CNTRL_AMSDU) {
		struct aicwf_amsdu_txhdr *amsdu_txhdr;

		list_for_each_entry(amsdu_txhdr, &sw_txhdr->amsdu.hdrs, list) {
			aicwf_amsdu_del_subframe_header(amsdu_txhdr);
			consume_skb(amsdu_txhdr->skb);
		}
	}
#endif /* CONFIG_AICWF_AMSDUS_TX */

	headroom = sw_txhdr->headroom;
	kmem_cache_free(aicwf_hw->sw_txhdr_cache, sw_txhdr);
	skb_pull(skb, headroom);
	consume_skb(skb);

	return 0;
}

/**
 * aicwf_txq_credit_update - Update credit for one txq
 *
 * @aicwf_hw: Driver main data
 * @sta_idx: STA idx
 * @tid: TID
 * @update: offset to apply in txq credits
 *
 * Called when fw send ME_TX_CREDITS_UPDATE_IND message.
 * Apply @update to txq credits, and stop/start the txq if needed
 */
void aicwf_txq_credit_update(struct aicwf_hw *aicwf_hw, int sta_idx, u8 tid,
			     s8 update)
{
	struct aicwf_sta *sta = &aicwf_hw->sta_table[sta_idx];
	struct aicwf_txq *txq;

	txq = aicwf_txq_sta_get(sta, tid, aicwf_hw);

	spin_lock_bh(&aicwf_hw->tx_lock);

	if (txq->idx != TXQ_INACTIVE) {
#ifdef AIC8800_CREATE_TRACE_POINTS
		trace_credit_update(txq, update);
#endif
		if (txq->credits <= 0)
			aicwf_txq_stop(txq, AICWF_TXQ_STOP_FULL);
		else
			aicwf_txq_start(txq, AICWF_TXQ_STOP_FULL);
	}

	spin_unlock_bh(&aicwf_hw->tx_lock);
}
