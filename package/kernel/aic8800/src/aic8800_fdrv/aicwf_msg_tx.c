// SPDX-License-Identifier: GPL-2.0
/*
 ******************************************************************************
 *
 * Copyright (C) 2020 AIC semiconductor.
 *
 * @brief TX function definitions
 *
 ******************************************************************************
 */

#include "aicwf_msg_tx.h"
#include "aicwf_mod_params.h"
#ifdef CONFIG_AICWF_BFMER
#include "aicwf_bfmer.h"
#endif //(CONFIG_AICWF_BFMER)
#include "aicwf_txrxif.h"
#include "aicwf_cmds.h"
#include "aicwf_main.h"
#include "aicwf_strs.h"
#include <linux/pm.h>
#include "aicwf_sdio.h"
#include "aicwf_chip_ops.h"

static const struct mac_addr mac_addr_bcst = {{0xFFFF, 0xFFFF, 0xFFFF}};

const int bw2chnl[] = {
	[NL80211_CHAN_WIDTH_20_NOHT] = PHY_CHNL_BW_20,
	[NL80211_CHAN_WIDTH_20] = PHY_CHNL_BW_20,
	[NL80211_CHAN_WIDTH_40] = PHY_CHNL_BW_40,
	[NL80211_CHAN_WIDTH_80] = PHY_CHNL_BW_80,
	[NL80211_CHAN_WIDTH_160] = PHY_CHNL_BW_160,
	[NL80211_CHAN_WIDTH_80P80] = PHY_CHNL_BW_80P80,
};

const int chnl2bw[] = {
	[PHY_CHNL_BW_20] = NL80211_CHAN_WIDTH_20,
	[PHY_CHNL_BW_40] = NL80211_CHAN_WIDTH_40,
	[PHY_CHNL_BW_80] = NL80211_CHAN_WIDTH_80,
	[PHY_CHNL_BW_160] = NL80211_CHAN_WIDTH_160,
	[PHY_CHNL_BW_80P80] = NL80211_CHAN_WIDTH_80P80,
};

/*****************************************************************************/

static inline bool use_pairwise_key(struct cfg80211_crypto_settings *crypto)
{
	if (crypto->cipher_group == WLAN_CIPHER_SUITE_WEP40 ||
	    crypto->cipher_group == WLAN_CIPHER_SUITE_WEP104)
		return false;

	return true;
}

static inline u8 get_chan_flags(uint32_t flags)
{
	u8 chan_flags = 0;

	if (flags & IEEE80211_CHAN_DISABLED)
		chan_flags |= CHAN_DISABLED;

	if (flags & IEEE80211_CHAN_NO_IR)
		chan_flags |= CHAN_NO_IR;

	if (flags & IEEE80211_CHAN_RADAR)
		chan_flags |= CHAN_RADAR;
	return chan_flags;
}

static inline s8 chan_to_fw_pwr(struct aicwf_hw *aicwf_hw, int power)
{
	power = min(power, READ_ONCE(aicwf_hw->tx_power_limit));
	return clamp_t(int, power, S8_MIN, S8_MAX);
}

static inline void limit_chan_bw(u8 *bw, u16 primary, u16 *center1)
{
	int oft, new_oft = 10;

	if (*bw <= PHY_CHNL_BW_40)
		return;

	oft = *center1 - primary;
	*bw = PHY_CHNL_BW_40;

	if (oft < 0)
		new_oft = new_oft * -1;
	if (abs(oft) == 10 || abs(oft) == 50)
		new_oft = new_oft * -1;

	*center1 = primary + new_oft;
}

/*
 ******************************************************************************
 * @brief Allocate memory for a message
 *
 * This primitive allocates memory for a message that has to be sent. The memory
 * is allocated dynamically on the heap and the length of the variable parameter
 * structure has to be provided in order to allocate the correct size.
 *
 * Several additional parameters are provided which will be preset in the
 *message and which may be used internally to choose the kind of memory to
 *allocate.
 *
 * The memory allocated will be automatically freed by the kernel, after the
 * pointer has been sent to ke_msg_send(). If the message is not sent, it must
 * be freed explicitly with ke_msg_free().
 *
 * Allocation failure is considered critical and should not happen.
 *
 * @param[in] id        Message identifier
 * @param[in] dest_id   Destination Task Identifier
 * @param[in] src_id    Source Task Identifier
 * @param[in] param_len Size of the message parameters to be allocated
 *
 * @return Pointer to the parameter member of the ke_msg. If the parameter
 *         structure is empty, the pointer will point to the end of the message
 *         and should not be used (except to retrieve the message pointer or to
 *         send the message)
 ******************************************************************************
 */
static inline void *aicwf_msg_zalloc(struct aicwf_hw *aicwf_hw, lmac_msg_id_t const id,
				     lmac_task_id_t const dest_id,
				     lmac_task_id_t const src_id,
				     uint16_t const param_len)
{
	struct lmac_msg *msg;
	gfp_t flags;

	//  if (is_non_blocking_msg(id) && (in_softirq()||in_atomic()))
	flags = GFP_ATOMIC;
	//  else
	//      flags = GFP_KERNEL;

	// msg = (struct lmac_msg *)kzalloc(sizeof(struct lmac_msg) + param_len, flags);
	msg = kzalloc(sizeof(*msg) + param_len, flags);
	if (!msg)
		return NULL;
	msg->id = id;
	msg->dest_id = dest_id;
	msg->src_id = src_id;
	msg->param_len = param_len;

	return msg->param;
}

static void aicwf_msg_free(struct aicwf_hw *aicwf_hw, const void *msg_params)
{
	struct lmac_msg *msg = container_of((void *)msg_params, struct lmac_msg, param);

	/* Free the message */
	kfree(msg);
}

// void aicwf_pm_relax(struct aic_sdio_dev *sdiodev);
// void aicwf_pm_stay_awake(struct aic_sdio_dev *sdiodev);

static int aicwf_send_msg(struct aicwf_hw *aicwf_hw, const void *msg_params,
			  int reqcfm, lmac_msg_id_t reqid, void *cfm,
			  size_t cfm_len)
{
	struct lmac_msg *msg;
	struct aicwf_cmd *cmd;
	bool nonblock;
	int ret = 0;
	u8 empty = 0;

	dev_dbg(aicwf_hw->dev, "%d%s reqcfm:%d in_hardirq:%d in_softirq:%d irqs_disabled:%d\n",
		reqid, AICWF_ID2STR(reqid), reqcfm, (int)in_hardirq(),
		(int)in_softirq(), (int)irqs_disabled());

	ret = aicwf_cmd_mgr_get(aicwf_hw->cmd_mgr);
	if (ret) {
		aicwf_msg_free(aicwf_hw, msg_params);
		return ret;
	}
	if (!aicwf_sdio_activity_get(aicwf_hw, aicwf_hw->ws_tx)) {
		aicwf_msg_free(aicwf_hw, msg_params);
		aicwf_cmd_mgr_put(aicwf_hw->cmd_mgr);
		return -EBUSY;
	}
	if (aicwf_hw->sdiodev->bus_if->state == BUS_DOWN_ST) {
		aicwf_msg_free(aicwf_hw, msg_params);
		dev_err(aicwf_hw->dev, "bus is down\n");
		aicwf_sdio_activity_put(aicwf_hw, aicwf_hw->ws_tx);
		aicwf_cmd_mgr_put(aicwf_hw->cmd_mgr);
		return -ENODEV;
	}

	msg = container_of((void *)msg_params, struct lmac_msg, param);

	nonblock = 0;
	cmd = aicwf_cmd_malloc(aicwf_hw->cmd_mgr);
	if (!cmd) {
		aicwf_msg_free(aicwf_hw, msg_params);
		aicwf_sdio_activity_put(aicwf_hw, aicwf_hw->ws_tx);
		aicwf_cmd_mgr_put(aicwf_hw->cmd_mgr);
		return -ENOMEM;
	}
	cmd->result = -EINTR;
	cmd->id = msg->id;
	cmd->reqid = reqid;
	cmd->a2e_msg = msg;
	cmd->e2a_msg = cfm;
	cmd->e2a_msg_len = cfm_len;
	if (nonblock)
		cmd->flags = AICWF_CMD_FLAG_NONBLOCK;
	if (reqcfm)
		cmd->flags |= AICWF_CMD_FLAG_REQ_CFM;

	if (cfm) {
		do {
			if (READ_ONCE(aicwf_hw->cmd_mgr->state) != AICWF_CMD_MGR_STATE_INITED)
				break;
			spin_lock_bh(&aicwf_hw->cmd_mgr->lock);
			empty = list_empty(&aicwf_hw->cmd_mgr->cmds);
			spin_unlock_bh(&aicwf_hw->cmd_mgr->lock);
			if (!empty) {
				if (in_softirq()) {
					dev_dbg(aicwf_hw->dev, "in_softirq:check cmdqueue empty\n");
					mdelay(10);
				} else {
					dev_dbg(aicwf_hw->dev, "check cmdqueue empty\n");
					msleep(50);
				}
			}
		} while (!empty); // wait for cmd queue empty
	}

	if (reqcfm) {
		cmd->flags &= ~AICWF_CMD_FLAG_WAIT_ACK; // we don't need ack any more
		ret = aicwf_hw->cmd_mgr->queue(aicwf_hw->cmd_mgr, cmd);
	} else {
		aicwf_set_cmd_tx((void *)(aicwf_hw->sdiodev), cmd->a2e_msg,
				 sizeof(struct lmac_msg) + cmd->a2e_msg->param_len);
	}

	/* The queue owns both the request and command, also on rejection. */
	if (!reqcfm) {
		aicwf_msg_free(aicwf_hw, msg_params);
		aicwf_cmd_free(aicwf_hw->cmd_mgr, cmd);
	}

	aicwf_sdio_activity_put(aicwf_hw, aicwf_hw->ws_tx);
	aicwf_cmd_mgr_put(aicwf_hw->cmd_mgr);
	return ret;
}

static int aicwf_send_msg1(struct aicwf_hw *aicwf_hw, const void *msg_params,
			   int reqcfm, lmac_msg_id_t reqid, void *cfm,
			   size_t cfm_len, bool defer)
{
	struct lmac_msg *msg;
	struct aicwf_cmd *cmd;
	bool nonblock;
	int ret = 0;

	dev_dbg(aicwf_hw->dev, "%d%s reqcfm:%d in_hardirq:%d in_softirq:%d irqs_disabled:%d\n",
		reqid, AICWF_ID2STR(reqid), reqcfm, (int)in_hardirq(),
		(int)in_softirq(), (int)irqs_disabled());

	ret = aicwf_cmd_mgr_get(aicwf_hw->cmd_mgr);
	if (ret) {
		aicwf_msg_free(aicwf_hw, msg_params);
		return ret;
	}
	if (!aicwf_sdio_activity_get(aicwf_hw, aicwf_hw->ws_tx)) {
		aicwf_msg_free(aicwf_hw, msg_params);
		aicwf_cmd_mgr_put(aicwf_hw->cmd_mgr);
		return -EBUSY;
	}
	msg = container_of((void *)msg_params, struct lmac_msg, param);

	nonblock = 0;
	cmd = aicwf_cmd_malloc(aicwf_hw->cmd_mgr);
	if (!cmd) {
		aicwf_msg_free(aicwf_hw, msg_params);
		aicwf_sdio_activity_put(aicwf_hw, aicwf_hw->ws_tx);
		aicwf_cmd_mgr_put(aicwf_hw->cmd_mgr);
		return -ENOMEM;
	}
	cmd->result = -EINTR;
	cmd->id = msg->id;
	cmd->reqid = reqid;
	cmd->a2e_msg = msg;
	cmd->e2a_msg = cfm;
	cmd->e2a_msg_len = cfm_len;
	if (nonblock)
		cmd->flags = AICWF_CMD_FLAG_NONBLOCK;
	if (reqcfm)
		cmd->flags |= AICWF_CMD_FLAG_REQ_CFM;

	if (reqcfm) {
		cmd->flags &= ~AICWF_CMD_FLAG_WAIT_ACK; // we don't need ack any more
		if (!defer)
			ret = aicwf_hw->cmd_mgr->queue(aicwf_hw->cmd_mgr, cmd);
		else
			ret = cmd_mgr_queue_force_defer(aicwf_hw->cmd_mgr, cmd);
	}

	/* Do not read cmd after queue(): it may already be back in the pool. */
	if (!reqcfm) {
		aicwf_msg_free(aicwf_hw, msg_params);
		aicwf_cmd_free(aicwf_hw->cmd_mgr, cmd);
	}

	aicwf_sdio_activity_put(aicwf_hw, aicwf_hw->ws_tx);
	aicwf_cmd_mgr_put(aicwf_hw->cmd_mgr);
	return ret;
}

/******************************************************************************
 *    Control messages handling functions (FULLMAC)
 *****************************************************************************/
int aicwf_send_reset(struct aicwf_hw *aicwf_hw)
{
	void *void_param;

	/* RESET REQ has no parameter */
	void_param = aicwf_msg_zalloc(aicwf_hw, MM_RESET_REQ, TASK_MM, DRV_TASK_ID, 0);
	if (!void_param)
		return -ENOMEM;

	return aicwf_send_msg(aicwf_hw, void_param, 1, MM_RESET_CFM, NULL, 0);
}

int aicwf_send_start(struct aicwf_hw *aicwf_hw)
{
	struct mm_start_req *start_req_param;

	/* Build the START REQ message */
	start_req_param = aicwf_msg_zalloc(aicwf_hw, MM_START_REQ, TASK_MM, DRV_TASK_ID,
					   sizeof(struct mm_start_req));
	if (!start_req_param)
		return -ENOMEM;

	/* Set parameters for the START message */
	memcpy(&start_req_param->phy_cfg, &aicwf_hw->phy.cfg,
	       sizeof(aicwf_hw->phy.cfg));
	start_req_param->uapsd_timeout = (u32)aicwf_hw->mod_params->uapsd_timeout;
	start_req_param->lp_clk_accuracy = (u16)aicwf_hw->mod_params->lp_clk_ppm;

	/* Send the START REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, start_req_param, 1, MM_START_CFM, NULL, 0);
}

int aicwf_send_version_req(struct aicwf_hw *aicwf_hw, struct mm_version_cfm *cfm)
{
	void *void_param;

	/* VERSION REQ has no parameter */
	void_param = aicwf_msg_zalloc(aicwf_hw, MM_VERSION_REQ, TASK_MM, DRV_TASK_ID, 0);
	if (!void_param)
		return -ENOMEM;

	return aicwf_send_msg(aicwf_hw, void_param, 1, MM_VERSION_CFM, cfm, sizeof(*cfm));
}

int aicwf_send_add_if(struct aicwf_hw *aicwf_hw, const unsigned char *mac,
		      enum nl80211_iftype iftype, bool p2p,
		      struct mm_add_if_cfm *cfm)
{
	struct mm_add_if_req *add_if_req_param;

	/* Build the ADD_IF_REQ message */
	add_if_req_param = aicwf_msg_zalloc(aicwf_hw, MM_ADD_IF_REQ, TASK_MM, DRV_TASK_ID,
					    sizeof(struct mm_add_if_req));
	if (!add_if_req_param)
		return -ENOMEM;

	/* Set parameters for the ADD_IF_REQ message */
	memcpy(&add_if_req_param->addr.array[0], mac, ETH_ALEN);
	switch (iftype) {
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
#ifdef CONFIG_AICWF_FULLMAC
		// case NL80211_IFTYPE_P2P_DEVICE:
	case NL80211_IFTYPE_P2P_CLIENT:
		add_if_req_param->p2p = true;
		fallthrough;
		// no break
#endif /* CONFIG_AICWF_FULLMAC */
#endif
	case NL80211_IFTYPE_STATION:
		add_if_req_param->type = MM_STA;
		break;

#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	case NL80211_IFTYPE_ADHOC:
		add_if_req_param->type = MM_IBSS;
		break;

#ifdef CONFIG_AICWF_FULLMAC
	case NL80211_IFTYPE_P2P_GO:
		add_if_req_param->p2p = true;
		fallthrough;
		// no break
#endif /* CONFIG_AICWF_FULLMAC */
	case NL80211_IFTYPE_AP:
		add_if_req_param->type = MM_AP;
		break;
	case NL80211_IFTYPE_MESH_POINT:
		add_if_req_param->type = MM_MESH_POINT;
		break;
	case NL80211_IFTYPE_AP_VLAN:
		return -1;
	case NL80211_IFTYPE_MONITOR:
		add_if_req_param->type = MM_MONITOR;
		break;
#endif
	default:
		aicwf_msg_free(aicwf_hw, add_if_req_param);
		return -EOPNOTSUPP;
	}

	/* Send the ADD_IF_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, add_if_req_param, 1, MM_ADD_IF_CFM, cfm, sizeof(*cfm));
}

int aicwf_send_remove_if(struct aicwf_hw *aicwf_hw, u8 vif_index, bool defer)
{
	struct mm_remove_if_req *remove_if_req;

	/* Build the MM_REMOVE_IF_REQ message */
	remove_if_req = aicwf_msg_zalloc(aicwf_hw, MM_REMOVE_IF_REQ, TASK_MM, DRV_TASK_ID,
					 sizeof(struct mm_remove_if_req));
	if (!remove_if_req)
		return -ENOMEM;

	/* Set parameters for the MM_REMOVE_IF_REQ message */
	remove_if_req->inst_nbr = vif_index;

	/* Send the MM_REMOVE_IF_REQ message to LMAC FW */
	return aicwf_send_msg1(aicwf_hw, remove_if_req, 1, MM_REMOVE_IF_CFM, NULL, 0,
						  defer);
}

int aicwf_send_key_add(struct aicwf_hw *aicwf_hw, u8 vif_idx, u8 sta_idx,
		       bool pairwise, u8 *key, u8 key_len, u8 key_idx,
		       u8 cipher_suite, struct mm_key_add_cfm *cfm)
{
	struct mm_key_add_req *key_add_req;

	/* Build the MM_KEY_ADD_REQ message */
	key_add_req = aicwf_msg_zalloc(aicwf_hw, MM_KEY_ADD_REQ, TASK_MM, DRV_TASK_ID,
				       sizeof(struct mm_key_add_req));
	if (!key_add_req)
		return -ENOMEM;

	/* Set parameters for the MM_KEY_ADD_REQ message */
	if (sta_idx != 0xFF) {
		/* Pairwise key */
		key_add_req->sta_idx = sta_idx;
	} else {
		/* Default key */
		key_add_req->sta_idx = sta_idx;
		key_add_req->key_idx = (u8)key_idx; /* only useful for default keys */
	}
	key_add_req->pairwise = pairwise;
	key_add_req->inst_nbr = vif_idx;
	key_add_req->key.length = key_len;
	memcpy(&key_add_req->key.array[0], key, key_len);

	key_add_req->cipher_suite = cipher_suite;

	dev_dbg(aicwf_hw->dev, "sta_idx:%d key_idx:%d inst_nbr:%d cipher:%d key_len:%d\n",
		key_add_req->sta_idx, key_add_req->key_idx,
		key_add_req->inst_nbr, key_add_req->cipher_suite,
		key_add_req->key.length);
#if defined(CONFIG_AICWF_DBG) || defined(CONFIG_DYNAMIC_DEBUG)
	print_hex_dump_bytes("key: ", DUMP_PREFIX_OFFSET, key_add_req->key.array,
			     key_add_req->key.length);
#endif

	/* Send the MM_KEY_ADD_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, key_add_req, 1, MM_KEY_ADD_CFM, cfm, sizeof(*cfm));
}

int aicwf_send_key_del(struct aicwf_hw *aicwf_hw, uint8_t hw_key_idx)
{
	struct mm_key_del_req *key_del_req;

	/* Build the MM_KEY_DEL_REQ message */
	key_del_req = aicwf_msg_zalloc(aicwf_hw, MM_KEY_DEL_REQ, TASK_MM, DRV_TASK_ID,
				       sizeof(struct mm_key_del_req));
	if (!key_del_req)
		return -ENOMEM;

	/* Set parameters for the MM_KEY_DEL_REQ message */
	key_del_req->hw_key_idx = hw_key_idx;

	/* Send the MM_KEY_DEL_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, key_del_req, 1, MM_KEY_DEL_CFM, NULL, 0);
}

int aicwf_send_bcn(struct aicwf_hw *aicwf_hw, u8 *buf, u8 vif_idx, u16 bcn_len)
{
	struct apm_set_bcn_ie_req *bcn_ie_req;

	bcn_ie_req = aicwf_msg_zalloc(aicwf_hw, APM_SET_BEACON_IE_REQ, TASK_APM, DRV_TASK_ID,
				      sizeof(struct apm_set_bcn_ie_req));
	if (!bcn_ie_req)
		return -ENOMEM;

	bcn_ie_req->vif_idx = vif_idx;
	bcn_ie_req->bcn_ie_len = bcn_len;
	memcpy(bcn_ie_req->bcn_ie, (u8 *)buf, bcn_len);
	kfree(buf);

	return aicwf_send_msg(aicwf_hw, bcn_ie_req, 1, APM_SET_BEACON_IE_CFM, NULL, 0);
}

int aicwf_send_bcn_change(struct aicwf_hw *aicwf_hw, u8 vif_idx, u32 bcn_addr,
			  u16 bcn_len, u16 tim_oft, u16 tim_len, u16 *csa_oft)
{
	struct mm_bcn_change_req *req;

	/* Build the MM_BCN_CHANGE_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, MM_BCN_CHANGE_REQ, TASK_MM, DRV_TASK_ID,
			       sizeof(struct mm_bcn_change_req));
	if (!req)
		return -ENOMEM;

	/* Set parameters for the MM_BCN_CHANGE_REQ message */
	req->bcn_ptr = bcn_addr;
	req->bcn_len = bcn_len;
	req->tim_oft = tim_oft;
	req->tim_len = tim_len;
	req->inst_nbr = vif_idx;

	if (csa_oft) {
		int i;

		for (i = 0; i < BCN_MAX_CSA_CPT; i++)
			req->csa_oft[i] = csa_oft[i];
	}

	/* Send the MM_BCN_CHANGE_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, MM_BCN_CHANGE_CFM, NULL, 0);
}

int aicwf_send_roc(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif,
		   struct ieee80211_channel *chan, unsigned int duration,
		   struct mm_remain_on_channel_cfm *roc_cfm)
{
	struct mm_remain_on_channel_req *req;
	struct cfg80211_chan_def chandef;

	if (READ_ONCE(aicwf_hw->regdom_failed))
		return -EIO;

	/* Create channel definition structure */
	cfg80211_chandef_create(&chandef, chan, NL80211_CHAN_NO_HT);

	/* Build the MM_REMAIN_ON_CHANNEL_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, MM_REMAIN_ON_CHANNEL_REQ, TASK_MM, DRV_TASK_ID,
			       sizeof(struct mm_remain_on_channel_req));
	if (!req)
		return -ENOMEM;

	/* Set parameters for the MM_REMAIN_ON_CHANNEL_REQ message */
	req->op_code = MM_ROC_OP_START;
	req->vif_index = vif->vif_index;
	req->duration_ms = duration;
	req->band = chan->band;
	req->type = bw2chnl[chandef.width];
	req->prim20_freq = chan->center_freq;
	req->center1_freq = chandef.center_freq1;
	req->center2_freq = chandef.center_freq2;
	req->tx_power = chan_to_fw_pwr(aicwf_hw, chan->max_power);

	/* Send the MM_REMAIN_ON_CHANNEL_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, MM_REMAIN_ON_CHANNEL_CFM, roc_cfm, sizeof(*roc_cfm));
}

int aicwf_send_cancel_roc(struct aicwf_hw *aicwf_hw)
{
	struct mm_remain_on_channel_req *req;

	/* Build the MM_REMAIN_ON_CHANNEL_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, MM_REMAIN_ON_CHANNEL_REQ, TASK_MM, DRV_TASK_ID,
			       sizeof(struct mm_remain_on_channel_req));
	if (!req)
		return -ENOMEM;

	/* Set parameters for the MM_REMAIN_ON_CHANNEL_REQ message */
	req->op_code = MM_ROC_OP_CANCEL;

	/* Send the MM_REMAIN_ON_CHANNEL_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, MM_REMAIN_ON_CHANNEL_CFM, NULL, 0);
}

int aicwf_send_set_edca(struct aicwf_hw *aicwf_hw, u8 hw_queue, u32 param,
			bool uapsd, u8 inst_nbr)
{
	struct mm_set_edca_req *set_edca_req;

	/* Build the MM_SET_EDCA_REQ message */
	set_edca_req = aicwf_msg_zalloc(aicwf_hw, MM_SET_EDCA_REQ, TASK_MM, DRV_TASK_ID,
					sizeof(struct mm_set_edca_req));
	if (!set_edca_req)
		return -ENOMEM;

	/* Set parameters for the MM_SET_EDCA_REQ message */
	set_edca_req->ac_param = param;
	set_edca_req->uapsd = uapsd;
	set_edca_req->hw_queue = hw_queue;
	set_edca_req->inst_nbr = inst_nbr;

	/* Send the MM_SET_EDCA_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, set_edca_req, 1, MM_SET_EDCA_CFM, NULL, 0);
}

#ifdef CONFIG_AIC8800_ARP_OFFLOAD
int aicwf_send_arpoffload_en_req(struct aicwf_hw *aicwf_hw,
				 struct aicwf_vif *aicwf_vif, u32 ipaddr,
				 u8 enable)
{
	struct mm_set_arpoffload_en_req *arp_offload_req;
	int error;

	/* Build the MM_SET_P2P_NOA_REQ message */
	arp_offload_req =
		aicwf_msg_zalloc(aicwf_hw, MM_SET_ARPOFFLOAD_REQ, TASK_MM, DRV_TASK_ID,
				 sizeof(struct mm_set_arpoffload_en_req));

	if (!arp_offload_req)
		return -ENOMEM;

	/* Fill the message parameters */
	arp_offload_req->enable = enable;
	arp_offload_req->vif_idx = aicwf_vif->vif_index;
	arp_offload_req->ipaddr = ipaddr;

	/* Send the MM_ARPOFFLOAD_EN_REQ message to UMAC FW */
	error =
		aicwf_send_msg(aicwf_hw, arp_offload_req, 1, MM_SET_ARPOFFLOAD_CFM, NULL, 0);

	return error;
}
#endif

int aicwf_send_rf_calib_req(struct aicwf_hw *aicwf_hw,
			    struct mm_set_rf_calib_cfm *cfm)
{
	struct mm_set_rf_calib_req *rf_calib_req;
	struct xtal_cap_conf xtal_cap = {
		0,
	};
	int error;

	/* Build the MM_SET_P2P_NOA_REQ message */
	rf_calib_req = aicwf_msg_zalloc(aicwf_hw, MM_SET_RF_CALIB_REQ, TASK_MM, DRV_TASK_ID,
					sizeof(struct mm_set_rf_calib_req));

	if (!rf_calib_req)
		return -ENOMEM;

	aic_chip_set_rf_calib_cfg(aicwf_hw, rf_calib_req);

	rf_calib_req->param_alpha = 0x0c34c008;
	rf_calib_req->bt_calib_en = 0;
	rf_calib_req->bt_calib_param = 0x264203;

	get_userconfig_xtal_cap(aicwf_hw, &xtal_cap);

	if (xtal_cap.enable) {
		dev_dbg(aicwf_hw->dev, "user xtal cap: %d, cap_fine: %d\n", xtal_cap.xtal_cap,
			xtal_cap.xtal_cap_fine);
		rf_calib_req->xtal_cap = xtal_cap.xtal_cap;
		rf_calib_req->xtal_cap_fine = xtal_cap.xtal_cap_fine;
	} else {
		rf_calib_req->xtal_cap = 0;
		rf_calib_req->xtal_cap_fine = 0;
	}

	/* Send the MM_SET_RF_CALIB_REQ message to UMAC FW */
	error = aicwf_send_msg(aicwf_hw, rf_calib_req, 1, MM_SET_RF_CALIB_CFM, cfm, sizeof(*cfm));

	return error;
};

int aicwf_send_get_macaddr_req(struct aicwf_hw *aicwf_hw,
			       struct mm_get_mac_addr_cfm *cfm)
{
	struct mm_get_mac_addr_req *get_macaddr_req;
	int error;

	/* Build the MM_GET_MAC_ADDR_REQ message */
	get_macaddr_req = aicwf_msg_zalloc(aicwf_hw, MM_GET_MAC_ADDR_REQ, TASK_MM, DRV_TASK_ID,
					   sizeof(struct mm_get_mac_addr_req));

	if (!get_macaddr_req)
		return -ENOMEM;

	get_macaddr_req->get = 1;

	/* Send the MM_GET_MAC_ADDR_REQ  message to UMAC FW */
	error =
		aicwf_send_msg(aicwf_hw, get_macaddr_req, 1, MM_GET_MAC_ADDR_CFM, cfm, sizeof(*cfm));

	return error;
};

int aicwf_send_get_sta_info_req(struct aicwf_hw *aicwf_hw, u8 sta_idx,
				struct mm_get_sta_info_cfm *cfm)
{
	struct mm_get_sta_info_req *get_info_req;
	int error;

	/* Build the MM_GET_STA_INFO_REQ message */
	get_info_req = aicwf_msg_zalloc(aicwf_hw, MM_GET_STA_INFO_REQ, TASK_MM, DRV_TASK_ID,
					sizeof(struct mm_get_sta_info_req));

	if (!get_info_req)
		return -ENOMEM;

	get_info_req->sta_idx = sta_idx;

	/* Send the MM_GET_STA_INFO_REQ  message to UMAC FW */
	error = aicwf_send_msg(aicwf_hw, get_info_req, 1, MM_GET_STA_INFO_CFM, cfm, sizeof(*cfm));

	return error;
};

int aicwf_send_set_stack_start_req(struct aicwf_hw *aicwf_hw, u8 on,
				   u8 efuse_valid, u8 set_vendor_info,
				   u8 fwtrace_redir_en,
				   struct mm_set_stack_start_cfm *cfm)
{
	struct mm_set_stack_start_req *req;
	int error;

	/* Build the MM_SET_STACK_START_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, MM_SET_STACK_START_REQ, TASK_MM, DRV_TASK_ID,
			       sizeof(struct mm_set_stack_start_req));

	if (!req)
		return -ENOMEM;

	req->is_stack_start = on;
	req->efuse_valid = efuse_valid;
	req->set_vendor_info = set_vendor_info;
	req->fwtrace_redir = fwtrace_redir_en;
	/* Send the MM_SET_STACK_START_REQ  message to UMAC FW */
	error = aicwf_send_msg(aicwf_hw, req, 1, MM_SET_STACK_START_CFM, cfm, sizeof(*cfm));

	return error;
}

int aicwf_send_get_temp_req(struct aicwf_hw *aicwf_hw,
			    struct mm_set_vendor_swconfig_cfm *cfm)
{
	struct mm_set_vendor_swconfig_req *req;
	int ret;

	/* Build the TEMP_COMP_GET_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, MM_SET_VENDOR_SWCONFIG_REQ, TASK_MM, DRV_TASK_ID,
			       sizeof(struct mm_set_vendor_swconfig_req));
	if (!req) {
		dev_dbg(aicwf_hw->dev, "msg_alloc fail\n");
		return -ENOMEM;
	}
	req->swconfig_id = TEMP_COMP_GET_REQ;

	ret = aicwf_send_msg(aicwf_hw, req, 1, MM_SET_VENDOR_SWCONFIG_CFM, cfm, sizeof(*cfm));
	if (!ret) {
		dev_dbg(aicwf_hw->dev, "status=%d, temp=%d\n", cfm->temp_comp_get_cfm.status,
			cfm->temp_comp_get_cfm.degree);
	} else {
		dev_dbg(aicwf_hw->dev, "msg_fail\n");
		return ret;
	}
#ifdef CONFIG_AIC8800_TEMP_CONTROL
	// aicwf_hw->started_jiffies = jiffies;
	aicwf_hw->temp = cfm->temp_comp_get_cfm.degree;
#endif

	return ret;
}

int aicwf_send_set_temp_comp_req(struct aicwf_hw *aicwf_hw,
				 struct mm_set_vendor_swconfig_cfm *cfm)
{
	struct mm_set_vendor_swconfig_req *req;
	int ret;

	/* Build the TEMP_COMP_SET_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, MM_SET_VENDOR_SWCONFIG_REQ, TASK_MM, DRV_TASK_ID,
			       sizeof(struct mm_set_vendor_swconfig_req));
	if (!req) {
		dev_err(aicwf_hw->dev, "msg_alloc fail\n");
		return -ENOMEM;
	}
	req->swconfig_id = TEMP_COMP_SET_REQ;
	req->temp_comp_set_req.enable = 1;
#ifdef CONFIG_AIC8800_TEMP_CONTROL
	req->temp_comp_set_req.tmr_period_ms = TEMP_GET_INTERVAL;
#else
	req->temp_comp_set_req.tmr_period_ms = 15 * 1000;
#endif

	ret = aicwf_send_msg(aicwf_hw, req, 1, MM_SET_VENDOR_SWCONFIG_CFM, cfm, sizeof(*cfm));
	if (!ret) {
		dev_dbg(aicwf_hw->dev, "temp_comp status: %d\n", cfm->temp_comp_set_cfm.status);
	} else {
		dev_dbg(aicwf_hw->dev, "msg_fail\n");
		return ret;
	}
	return ret;
}

int aicwf_send_get_fw_version_req(struct aicwf_hw *aicwf_hw,
				  struct mm_get_fw_version_cfm *cfm)
{
	void *req;
	int error;

	/* Build the MM_GET_FW_VERSION_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, MM_GET_FW_VERSION_REQ, TASK_MM, DRV_TASK_ID,
			       sizeof(u8));

	if (!req)
		return -ENOMEM;

	/* Send the MM_GET_FW_VERSION_REQ  message to UMAC FW */
	error = aicwf_send_msg(aicwf_hw, req, 1, MM_GET_FW_VERSION_CFM, cfm, sizeof(*cfm));

	return error;
}

int aicwf_send_txpwr_lvl_v3_req(struct aicwf_hw *aicwf_hw, int index_reg)
{
	struct mm_set_txpwr_lvl_req *txpwr_lvl_req;
	struct txpwr_lvl_conf_v3 txpwr_lvl_v3_tmp;
	struct txpwr_lvl_conf_v3 *txpwr_lvl_v3;
	struct txpwr_loss_conf txpwr_loss_tmp;
	struct txpwr_loss_conf *txpwr_loss;
	int error;
	int i;

	/* Build the MM_SET_TXPWR_LVL_REQ message */
	txpwr_lvl_req =
		aicwf_msg_zalloc(aicwf_hw, MM_SET_TXPWR_IDX_LVL_REQ, TASK_MM, DRV_TASK_ID,
				 sizeof(struct mm_set_txpwr_lvl_req));

	if (!txpwr_lvl_req)
		return -ENOMEM;

	txpwr_lvl_v3 = &txpwr_lvl_v3_tmp;
	txpwr_loss = &txpwr_loss_tmp;
	txpwr_loss->loss_enable_2g4 = 0;
	txpwr_loss->loss_enable_5g = 0;

	//get_userconfig_txpwr_lvl_v3_in_fdrv(txpwr_lvl_v3);
	get_userconfig_txpwr_lvl_group_in_fdrv(aicwf_hw, txpwr_lvl_v3, index_reg);
	get_userconfig_txpwr_loss(aicwf_hw, txpwr_loss);

	if (txpwr_loss->loss_enable_2g4 == 1) {
		dev_dbg(aicwf_hw->dev, "loss_value_2g4: %d\n",
			txpwr_loss->loss_value_2g4);

		for (i = 0; i <= 11; i++)
			txpwr_lvl_v3->pwrlvl_11b_11ag_2g4[i] -= txpwr_loss->loss_value_2g4;
		for (i = 0; i <= 9; i++)
			txpwr_lvl_v3->pwrlvl_11n_11ac_2g4[i] -= txpwr_loss->loss_value_2g4;
		for (i = 0; i <= 11; i++)
			txpwr_lvl_v3->pwrlvl_11ax_2g4[i] -= txpwr_loss->loss_value_2g4;
	}

	if (txpwr_loss->loss_enable_5g == 1) {
		dev_dbg(aicwf_hw->dev, "loss_value_5g: %d\n",
			txpwr_loss->loss_value_5g);

		for (i = 0; i <= 11; i++)
			txpwr_lvl_v3->pwrlvl_11a_5g[i] -= txpwr_loss->loss_value_5g;
		for (i = 0; i <= 9; i++)
			txpwr_lvl_v3->pwrlvl_11n_11ac_5g[i] -= txpwr_loss->loss_value_5g;
		for (i = 0; i <= 11; i++)
			txpwr_lvl_v3->pwrlvl_11ax_5g[i] -= txpwr_loss->loss_value_5g;
	}

	if (txpwr_lvl_v3->enable == 0) {
		aicwf_msg_free(aicwf_hw, txpwr_lvl_req);
		return 0;
	}

	dev_dbg(aicwf_hw->dev, "dump\n");
	dev_dbg(aicwf_hw->dev, "txpwr_lvl_v3->enable: %d\n", txpwr_lvl_v3->enable);
	dev_dbg(aicwf_hw->dev, "lvl_11b_11ag_1m_2g4:%d\n",
		txpwr_lvl_v3->pwrlvl_11b_11ag_2g4[0]);

	txpwr_lvl_req->txpwr_lvl_v3 = *txpwr_lvl_v3;

	/* Send the MM_SET_TXPWR_LVL_REQ message to UMAC FW */
	error = aicwf_send_msg(aicwf_hw, txpwr_lvl_req, 1,
			       MM_SET_TXPWR_IDX_LVL_CFM, NULL, 0);

	return error;
}

int aicwf_send_txpwr_lvl_adj_req(struct aicwf_hw *aicwf_hw)
{
	struct mm_set_txpwr_lvl_adj_req *txpwr_lvl_adj_req;
	struct txpwr_lvl_adj_conf txpwr_lvl_adj_tmp;
	struct txpwr_lvl_adj_conf *txpwr_lvl_adj;
	int error;

	/* Build the MM_SET_TXPWR_LVL_REQ message */
	txpwr_lvl_adj_req =
		aicwf_msg_zalloc(aicwf_hw, MM_SET_TXPWR_LVL_ADJ_REQ, TASK_MM, DRV_TASK_ID,
				 sizeof(struct mm_set_txpwr_lvl_adj_req));

	if (!txpwr_lvl_adj_req)
		return -ENOMEM;

	txpwr_lvl_adj = &txpwr_lvl_adj_tmp;

	get_userconfig_txpwr_lvl_adj_in_fdrv(aicwf_hw, txpwr_lvl_adj);

	if (txpwr_lvl_adj->enable == 0) {
		aicwf_msg_free(aicwf_hw, txpwr_lvl_adj_req);
		return 0;
	}

	dev_dbg(aicwf_hw->dev, "enable:%d\n", txpwr_lvl_adj->enable);
	dev_dbg(aicwf_hw->dev, "lvl_adj_2g4_chan_1_4:%d\n",
		txpwr_lvl_adj->pwrlvl_adj_tbl_2g4[0]);
	dev_dbg(aicwf_hw->dev, "lvl_adj_2g4_chan_5_9:%d\n",
		txpwr_lvl_adj->pwrlvl_adj_tbl_2g4[1]);
	dev_dbg(aicwf_hw->dev, "lvl_adj_2g4_chan_10_13:%d\n",
		txpwr_lvl_adj->pwrlvl_adj_tbl_2g4[2]);
	dev_dbg(aicwf_hw->dev, "lvl_adj_5g_chan_42:%d\n",
		txpwr_lvl_adj->pwrlvl_adj_tbl_5g[0]);
	dev_dbg(aicwf_hw->dev, "lvl_adj_5g_chan_58:%d\n",
		txpwr_lvl_adj->pwrlvl_adj_tbl_5g[1]);
	dev_dbg(aicwf_hw->dev, "lvl_adj_5g_chan_106:%d\n",
		txpwr_lvl_adj->pwrlvl_adj_tbl_5g[2]);
	dev_dbg(aicwf_hw->dev, "lvl_adj_5g_chan_122:%d\n",
		txpwr_lvl_adj->pwrlvl_adj_tbl_5g[3]);
	dev_dbg(aicwf_hw->dev, "lvl_adj_5g_chan_138:%d\n",
		txpwr_lvl_adj->pwrlvl_adj_tbl_5g[4]);
	dev_dbg(aicwf_hw->dev, "lvl_adj_5g_chan_155:%d\n",
		txpwr_lvl_adj->pwrlvl_adj_tbl_5g[5]);

	txpwr_lvl_adj_req->txpwr_lvl_adj = *txpwr_lvl_adj;

	/* Send the MM_SET_TXPWR_LVL_REQ message to UMAC FW */
	error = aicwf_send_msg(aicwf_hw, txpwr_lvl_adj_req, 1,
			       MM_SET_TXPWR_LVL_ADJ_CFM, NULL, 0);

	return error;
}

int aicwf_send_txpwr_ofst2x_req(struct aicwf_hw *aicwf_hw)
{
	struct mm_set_txpwr_ofst_req *txpwr_ofst_req;
	struct txpwr_ofst2x_conf *txpwr_ofst2x;
	int error = 0;
	int type, ch_grp;

	/* Build the MM_SET_TXPWR_OFST_REQ message */
	txpwr_ofst_req =
		aicwf_msg_zalloc(aicwf_hw, MM_SET_TXPWR_OFST_REQ, TASK_MM, DRV_TASK_ID,
				 sizeof(struct mm_set_txpwr_ofst_req));

	if (!txpwr_ofst_req)
		return -ENOMEM;

	txpwr_ofst2x = &txpwr_ofst_req->txpwr_ofst2x;
	txpwr_ofst2x->enable = 0;
	for (type = 0; type < 3; type++) {
		for (ch_grp = 0; ch_grp < 6; ch_grp++) {
			if (ch_grp < 3)
				txpwr_ofst2x->pwrofst2x_tbl_2g4[type][ch_grp] = 0;
			txpwr_ofst2x->pwrofst2x_tbl_5g[type][ch_grp] = 0;
		}
	}

	aic_chip_get_userconfig_txpwr_ofst2x(aicwf_hw, txpwr_ofst2x);

	if (txpwr_ofst2x->enable) {
		dev_dbg(aicwf_hw->dev, "enable:%d\n", txpwr_ofst2x->enable);
		dev_dbg(aicwf_hw->dev, "pwrofst2x 2.4g: [0]:11b, [1]:ofdm_highrate, [2]:ofdm_lowrate\n  chan=\t1-4\t5-9\t10-13");
		for (type = 0; type < 3; type++) {
			dev_dbg(aicwf_hw->dev, "\n  [%d] =", type);
			for (ch_grp = 0; ch_grp < 3; ch_grp++) {
				dev_dbg(aicwf_hw->dev, "\t%d",
					txpwr_ofst2x->pwrofst2x_tbl_2g4[type][ch_grp]);
			}
		}
		dev_dbg(aicwf_hw->dev, "\npwrofst2x 5g: [0]:ofdm_lowrate, [1]:ofdm_highrate, [2]:ofdm_midrate\n  chan=\t36-50\t51-64\t98-114\t115-130\t131-146\t147-166");
		for (type = 0; type < 3; type++) {
			dev_dbg(aicwf_hw->dev, "\n  [%d] =", type);
			for (ch_grp = 0; ch_grp < 6; ch_grp++)
				dev_dbg(aicwf_hw->dev, "\t%d",
					txpwr_ofst2x->pwrofst2x_tbl_5g[type][ch_grp]);
		}
		dev_dbg(aicwf_hw->dev, "\n");

		/* Send the MM_SET_TXPWR_OFST_REQ message to UMAC FW */
		error = aicwf_send_msg(aicwf_hw, txpwr_ofst_req, 1, MM_SET_TXPWR_OFST_CFM,
				       NULL, 0);
	} else {
		dev_dbg(aicwf_hw->dev, "do not use txpwr_ofst2x\n");
		aicwf_msg_free(aicwf_hw, txpwr_ofst_req);
	}

	return error;
}

/******************************************************************************
 *    Control messages handling functions (FULLMAC only)
 *****************************************************************************/
#ifdef CONFIG_AICWF_FULLMAC
int aicwf_send_me_config_req(struct aicwf_hw *aicwf_hw)
{
	struct me_config_req *req;
	struct wiphy *wiphy = aicwf_hw->wiphy;
	struct ieee80211_supported_band *band_2ghz =
		wiphy->bands[NL80211_BAND_2GHZ];
	struct ieee80211_sta_ht_cap *ht_cap;
	struct ieee80211_sta_vht_cap *vht_cap;
	struct ieee80211_sta_he_cap const *he_cap = NULL;

	u8 *ht_mcs;
	int i;

	if (aicwf_hw->chip_ops->use_80_bandwidth)
		aicwf_hw->mod_params->use_80 = true;

	if (aicwf_hw->band_5g_support) {
		ht_cap = &wiphy->bands[NL80211_BAND_5GHZ]->ht_cap;
		vht_cap = &wiphy->bands[NL80211_BAND_5GHZ]->vht_cap;
	} else {
		ht_cap = &wiphy->bands[NL80211_BAND_2GHZ]->ht_cap;
		vht_cap = &wiphy->bands[NL80211_BAND_2GHZ]->vht_cap;
	}

	ht_mcs = (u8 *)&ht_cap->mcs;

	/* Build the ME_CONFIG_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, ME_CONFIG_REQ, TASK_ME, DRV_TASK_ID,
			       sizeof(struct me_config_req));
	if (!req)
		return -ENOMEM;

	/* Set parameters for the ME_CONFIG_REQ message */
	req->ht_supp = ht_cap->ht_supported;
	req->vht_supp = vht_cap->vht_supported;
	req->ht_cap.ht_capa_info =
		cpu_to_le16(ht_cap->cap | IEEE80211_HT_CAP_LDPC_CODING);
	req->ht_cap.a_mpdu_param =
		ht_cap->ampdu_factor |
		(ht_cap->ampdu_density << IEEE80211_HT_AMPDU_PARM_DENSITY_SHIFT);
	for (i = 0; i < sizeof(ht_cap->mcs); i++)
		req->ht_cap.mcs_rate[i] = ht_mcs[i];
	req->ht_cap.ht_extended_capa = 0;
	req->ht_cap.tx_beamforming_capa = 0;
	req->ht_cap.asel_capa = 0;

	if (req->vht_supp) {
		req->vht_cap.vht_capa_info = cpu_to_le32(vht_cap->cap);
		req->vht_cap.rx_highest = vht_cap->vht_mcs.rx_highest;
		req->vht_cap.rx_mcs_map = vht_cap->vht_mcs.rx_mcs_map;
		req->vht_cap.tx_highest = vht_cap->vht_mcs.tx_highest;
		req->vht_cap.tx_mcs_map = vht_cap->vht_mcs.tx_mcs_map;
	}

	he_cap = ieee80211_get_he_iftype_cap(band_2ghz, NL80211_IFTYPE_STATION);
	if (he_cap) {
		req->he_supp = he_cap->has_he;
		for (i = 0; i < ARRAY_SIZE(he_cap->he_cap_elem.mac_cap_info); i++)
			req->he_cap.mac_cap_info[i] = he_cap->he_cap_elem.mac_cap_info[i];

		for (i = 0; i < ARRAY_SIZE(he_cap->he_cap_elem.phy_cap_info); i++)
			req->he_cap.phy_cap_info[i] = he_cap->he_cap_elem.phy_cap_info[i];

		req->he_cap.mcs_supp.rx_mcs_80 = he_cap->he_mcs_nss_supp.rx_mcs_80;
		req->he_cap.mcs_supp.tx_mcs_80 = he_cap->he_mcs_nss_supp.tx_mcs_80;
		req->he_cap.mcs_supp.rx_mcs_160 = he_cap->he_mcs_nss_supp.rx_mcs_160;
		req->he_cap.mcs_supp.tx_mcs_160 = he_cap->he_mcs_nss_supp.tx_mcs_160;
		req->he_cap.mcs_supp.rx_mcs_80p80 =
			he_cap->he_mcs_nss_supp.rx_mcs_80p80;
		req->he_cap.mcs_supp.tx_mcs_80p80 =
			he_cap->he_mcs_nss_supp.tx_mcs_80p80;
		for (i = 0; i < MAC_HE_PPE_THRES_MAX_LEN; i++)
			req->he_cap.ppe_thres[i] = he_cap->ppe_thres[i];

		req->he_ul_on = aicwf_hw->mod_params->he_ul_on;
	}
	req->ps_on = aicwf_hw->mod_params->ps_on;
	req->dpsm = aicwf_hw->mod_params->dpsm;
	req->tx_lft = aicwf_hw->mod_params->tx_lft;
	req->ant_div_on = aicwf_hw->mod_params->ant_div;
	if (aicwf_hw->mod_params->use_80)
		req->phy_bw_max = PHY_CHNL_BW_80;
	else if (aicwf_hw->mod_params->use_2040)
		req->phy_bw_max = PHY_CHNL_BW_40;
	else
		req->phy_bw_max = PHY_CHNL_BW_20;

	wiphy_info(wiphy, "HT supp %d, VHT supp %d, HE supp %d\n", req->ht_supp,
		   req->vht_supp, req->he_supp);
	/* Send the ME_CONFIG_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, ME_CONFIG_CFM, NULL, 0);
}

static int aicwf_send_me_chan_config(struct aicwf_hw *aicwf_hw)
{
	struct me_chan_config_req *req;
	struct wiphy *wiphy = aicwf_hw->wiphy;
	enum nl80211_band band;
	int i;

	for (band = NL80211_BAND_2GHZ; band <= NL80211_BAND_5GHZ; band++) {
		struct ieee80211_supported_band *b = wiphy->bands[band];

		if (!b)
			continue;
		for (i = 0; i < b->n_channels; i++) {
			if (!(b->channels[i].flags & IEEE80211_CHAN_DISABLED) &&
			    b->channels[i].max_power < S8_MIN)
				return -ERANGE;
		}
	}

	/* Build the ME_CHAN_CONFIG_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, ME_CHAN_CONFIG_REQ, TASK_ME, DRV_TASK_ID,
			       sizeof(struct me_chan_config_req));
	if (!req)
		return -ENOMEM;

	req->chan2G4_cnt = 0;
	if (wiphy->bands[NL80211_BAND_2GHZ]) {
		struct ieee80211_supported_band *b = wiphy->bands[NL80211_BAND_2GHZ];

		for (i = 0; i < b->n_channels; i++) {
			req->chan2G4[req->chan2G4_cnt].flags =
				get_chan_flags(b->channels[i].flags);
			req->chan2G4[req->chan2G4_cnt].band = NL80211_BAND_2GHZ;
			req->chan2G4[req->chan2G4_cnt].freq = b->channels[i].center_freq;
			req->chan2G4[req->chan2G4_cnt].tx_power =
				chan_to_fw_pwr(aicwf_hw, b->channels[i].max_power);
			req->chan2G4_cnt++;
			if (req->chan2G4_cnt == MAC_DOMAINCHANNEL_24G_MAX)
				break;
		}
	}

	req->chan5G_cnt = 0;
	if (wiphy->bands[NL80211_BAND_5GHZ]) {
		struct ieee80211_supported_band *b = wiphy->bands[NL80211_BAND_5GHZ];

		for (i = 0; i < b->n_channels; i++) {
			req->chan5G[req->chan5G_cnt].flags =
				get_chan_flags(b->channels[i].flags);
			req->chan5G[req->chan5G_cnt].band = NL80211_BAND_5GHZ;
			req->chan5G[req->chan5G_cnt].freq = b->channels[i].center_freq;
			req->chan5G[req->chan5G_cnt].tx_power =
				chan_to_fw_pwr(aicwf_hw, b->channels[i].max_power);
			req->chan5G_cnt++;
			if (req->chan5G_cnt == MAC_DOMAINCHANNEL_5G_MAX)
				break;
		}
	}

	/* Send the ME_CHAN_CONFIG_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, ME_CHAN_CONFIG_CFM, NULL, 0);
}

int aicwf_send_me_chan_config_req(struct aicwf_hw *aicwf_hw)
{
	int ret;

	mutex_lock(&aicwf_hw->reg_lock);
	if (READ_ONCE(aicwf_hw->regdom_failed)) {
		ret = -EIO;
		goto out;
	}

	/* The command queue can defer a request without waiting for its CFM. */
	reinit_completion(&aicwf_hw->chan_config_complete);
	ret = aicwf_send_me_chan_config(aicwf_hw);
	if (!ret &&
	    !wait_for_completion_timeout(&aicwf_hw->chan_config_complete,
					 msecs_to_jiffies(AICWF_80211_CMD_TIMEOUT_MS)))
		ret = -ETIMEDOUT;
	if (ret) {
		WRITE_ONCE(aicwf_hw->regdom_failed, true);
		wiphy_err(aicwf_hw->wiphy,
			  "Failed to apply channel limits: %d; reprobe required\n",
			  ret);
	}
out:
	mutex_unlock(&aicwf_hw->reg_lock);
	return ret;
}

int aicwf_send_me_set_control_port_req(struct aicwf_hw *aicwf_hw, bool opened,
				       u8 sta_idx)
{
	struct me_set_control_port_req *req;

	/* Build the ME_SET_CONTROL_PORT_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, ME_SET_CONTROL_PORT_REQ, TASK_ME, DRV_TASK_ID,
			       sizeof(struct me_set_control_port_req));
	if (!req)
		return -ENOMEM;

	/* Set parameters for the ME_SET_CONTROL_PORT_REQ message */
	req->sta_idx = sta_idx;
	req->control_port_open = opened;

	/* Send the ME_SET_CONTROL_PORT_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, ME_SET_CONTROL_PORT_CFM, NULL, 0);
}

int aicwf_send_me_sta_add(struct aicwf_hw *aicwf_hw,
			  struct station_parameters *params, const u8 *mac,
			  u8 inst_nbr, struct me_sta_add_cfm *cfm)
{
	struct me_sta_add_req *req;
	struct link_station_parameters *link_sta_params = &params->link_sta_params;
	struct aicwf_vif *aicwf_vif = aicwf_hw->vif_table[inst_nbr];

	u8 *ht_mcs = (u8 *)&link_sta_params->ht_capa->mcs;

	int i;

	/* Build the MM_STA_ADD_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, ME_STA_ADD_REQ, TASK_ME, DRV_TASK_ID,
			       sizeof(struct me_sta_add_req));
	if (!req)
		return -ENOMEM;

	/* Set parameters for the MM_STA_ADD_REQ message */
	memcpy(&req->mac_addr.array[0], mac, ETH_ALEN);

	req->rate_set.length = link_sta_params->supported_rates_len;
	for (i = 0; i < link_sta_params->supported_rates_len; i++)
		req->rate_set.array[i] = link_sta_params->supported_rates[i];

	req->flags = 0;
	if (link_sta_params->ht_capa) {
		const struct ieee80211_ht_cap *ht_capa = link_sta_params->ht_capa;

		req->flags |= STA_HT_CAPA;
		req->ht_cap.ht_capa_info = ht_capa->cap_info;
		req->ht_cap.a_mpdu_param = ht_capa->ampdu_params_info;
		for (i = 0; i < sizeof(ht_capa->mcs); i++)
			req->ht_cap.mcs_rate[i] = ht_mcs[i];
		req->ht_cap.ht_extended_capa = ht_capa->extended_ht_cap_info;
		req->ht_cap.tx_beamforming_capa = ht_capa->tx_BF_cap_info;
		req->ht_cap.asel_capa = ht_capa->antenna_selection_info;
	}

	if (link_sta_params->vht_capa) {
		const struct ieee80211_vht_cap *vht_capa = link_sta_params->vht_capa;

		req->flags |= STA_VHT_CAPA;
		req->vht_cap.vht_capa_info = vht_capa->vht_cap_info;
		req->vht_cap.rx_highest = vht_capa->supp_mcs.rx_highest;
		req->vht_cap.rx_mcs_map = vht_capa->supp_mcs.rx_mcs_map;
		req->vht_cap.tx_highest = vht_capa->supp_mcs.tx_highest;
		req->vht_cap.tx_mcs_map = vht_capa->supp_mcs.tx_mcs_map;
	}

	if (link_sta_params->he_capa) {
		const struct ieee80211_he_cap_elem *he_capa = link_sta_params->he_capa;
		struct ieee80211_he_mcs_nss_supp *mcs_nss_supp =
			(struct ieee80211_he_mcs_nss_supp *)(he_capa + 1);

		req->flags |= STA_HE_CAPA;
		for (i = 0; i < ARRAY_SIZE(he_capa->mac_cap_info); i++)
			req->he_cap.mac_cap_info[i] = he_capa->mac_cap_info[i];
		for (i = 0; i < ARRAY_SIZE(he_capa->phy_cap_info); i++)
			req->he_cap.phy_cap_info[i] = he_capa->phy_cap_info[i];
		req->he_cap.mcs_supp.rx_mcs_80 = mcs_nss_supp->rx_mcs_80;
		req->he_cap.mcs_supp.tx_mcs_80 = mcs_nss_supp->tx_mcs_80;
		req->he_cap.mcs_supp.rx_mcs_160 = mcs_nss_supp->rx_mcs_160;
		req->he_cap.mcs_supp.tx_mcs_160 = mcs_nss_supp->tx_mcs_160;
		req->he_cap.mcs_supp.rx_mcs_80p80 = mcs_nss_supp->rx_mcs_80p80;
		req->he_cap.mcs_supp.tx_mcs_80p80 = mcs_nss_supp->tx_mcs_80p80;
	}

	if (params->sta_flags_set & BIT(NL80211_STA_FLAG_WME))
		req->flags |= STA_QOS_CAPA;

	if (params->sta_flags_set & BIT(NL80211_STA_FLAG_MFP))
		req->flags |= STA_MFP_CAPA;

	if (link_sta_params->opmode_notif_used) {
		req->flags |= STA_OPMOD_NOTIF;
		req->opmode = link_sta_params->opmode_notif_used;
	}

	req->aid = cpu_to_le16(params->aid);
	req->uapsd_queues = params->uapsd_queues;
	req->max_sp_len = params->max_sp * 2;
	req->vif_idx = inst_nbr;

	if (params->sta_flags_set & BIT(NL80211_STA_FLAG_TDLS_PEER)) {
		req->tdls_sta = true;
		if ((params->ext_capab[3] & WLAN_EXT_CAPA4_TDLS_CHAN_SWITCH) &&
		    !aicwf_vif->tdls_chsw_prohibited)
			req->tdls_chsw_allowed = true;
		if (aicwf_vif->tdls_status == TDLS_SETUP_RSP_TX)
			req->tdls_sta_initiator = true;
	}

	/* Send the ME_STA_ADD_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, ME_STA_ADD_CFM, cfm, sizeof(*cfm));
}

int aicwf_send_me_sta_del(struct aicwf_hw *aicwf_hw, u8 sta_idx, bool tdls_sta)
{
	struct me_sta_del_req *req;

	/* Build the MM_STA_DEL_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, ME_STA_DEL_REQ, TASK_ME, DRV_TASK_ID,
			       sizeof(struct me_sta_del_req));
	if (!req)
		return -ENOMEM;

	/* Set parameters for the MM_STA_DEL_REQ message */
	req->sta_idx = sta_idx;
	req->tdls_sta = tdls_sta;

	/* Send the ME_STA_DEL_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, ME_STA_DEL_CFM, NULL, 0);
}

int aicwf_send_me_traffic_ind(struct aicwf_hw *aicwf_hw, u8 sta_idx, bool uapsd,
			      u8 tx_status)
{
	struct me_traffic_ind_req *req;

	/* Build the ME_UTRAFFIC_IND_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, ME_TRAFFIC_IND_REQ, TASK_ME, DRV_TASK_ID,
			       sizeof(struct me_traffic_ind_req));
	if (!req)
		return -ENOMEM;

	/* Set parameters for the ME_TRAFFIC_IND_REQ message */
	req->sta_idx = sta_idx;
	req->tx_avail = tx_status;
	req->uapsd = uapsd;

	/* Send the ME_TRAFFIC_IND_REQ to UMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, ME_TRAFFIC_IND_CFM, NULL, 0);
}

int aicwf_send_me_set_lp_level(struct aicwf_hw *aicwf_hw, u8 lp_level, u8 disable_filter)
{
	struct me_set_lp_level_req *req;

	dev_dbg(aicwf_hw->dev, "lp_lvl: %d %d\n", lp_level, disable_filter);
	/* Build the ME_SET_LP_LEVEL_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, ME_SET_LP_LEVEL_REQ, TASK_ME, DRV_TASK_ID,
			       sizeof(struct me_set_lp_level_req));
	if (!req)
		return -ENOMEM;

	/* Set parameters for the ME_SET_LP_LEVEL_REQ message */
	req->lp_level = lp_level;
	req->disable_filter = disable_filter;

	/* Send the ME_SET_LP_LEVEL_REQ message to FW */
	return aicwf_send_msg(aicwf_hw, req, 1, ME_SET_LP_LEVEL_CFM, NULL, 0);
}

int aicwf_send_sm_connect_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *aicwf_vif,
			      struct cfg80211_connect_params *sme,
			      struct sm_connect_cfm *cfm)
{
	struct sm_connect_req *req;
	int i;
	u32 flags = 0;
	bool gval = false;
	bool pval = false;

	if (READ_ONCE(aicwf_hw->regdom_failed))
		return -EIO;

	aicwf_vif->wep_enabled = false;
	aicwf_vif->wep_auth_err = false;
	aicwf_vif->last_auth_type = 0;

	/* Build the SM_CONNECT_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, SM_CONNECT_REQ, TASK_SM, DRV_TASK_ID,
			       sizeof(struct sm_connect_req));
	if (!req)
		return -ENOMEM;

	if (sme->crypto.cipher_group == WLAN_CIPHER_SUITE_WEP40 ||
	    sme->crypto.cipher_group == WLAN_CIPHER_SUITE_WEP104)
		gval = true;

	if (sme->crypto.n_ciphers_pairwise &&
	    (sme->crypto.ciphers_pairwise[0] == WLAN_CIPHER_SUITE_WEP40 ||
	     sme->crypto.ciphers_pairwise[0] == WLAN_CIPHER_SUITE_WEP104))
		pval = true;

	/* Set parameters for the SM_CONNECT_REQ message */
	if (sme->crypto.n_ciphers_pairwise &&
	    (sme->crypto.ciphers_pairwise[0] == WLAN_CIPHER_SUITE_WEP40 ||
	     sme->crypto.ciphers_pairwise[0] == WLAN_CIPHER_SUITE_TKIP ||
	     sme->crypto.ciphers_pairwise[0] == WLAN_CIPHER_SUITE_WEP104))
		flags |= DISABLE_HT;

	if (sme->crypto.control_port)
		flags |= CONTROL_PORT_HOST;

	if (sme->crypto.control_port_no_encrypt)
		flags |= CONTROL_PORT_NO_ENC;

	if (use_pairwise_key(&sme->crypto))
		flags |= WPA_WPA2_IN_USE;

	if (sme->mfp == NL80211_MFP_REQUIRED)
		flags |= MFP_IN_USE;

	if (aicwf_vif->sta.ap)
		flags |= REASSOCIATION;

	req->ctrl_port_ethertype = sme->crypto.control_port_ethertype;

	if (sme->bssid)
		memcpy(&req->bssid, sme->bssid, ETH_ALEN);
	else
		req->bssid = mac_addr_bcst;
	req->vif_idx = aicwf_vif->vif_index;
	if (sme->channel) {
		req->chan.band = sme->channel->band;
		req->chan.freq = sme->channel->center_freq;
		req->chan.flags = get_chan_flags(sme->channel->flags);
	} else {
		req->chan.freq = (u16)-1;
	}
	if (sme->ssid_len > sizeof(aicwf_vif->sta.ssid))
		goto invalid_param;

	for (i = 0; i < sme->ssid_len; i++)
		req->ssid.array[i] = sme->ssid[i];
	req->ssid.length = sme->ssid_len;
	req->flags = flags;
	if (WARN_ON(sme->ie_len > sizeof(req->ie_buf)))
		goto invalid_param;
	if (sme->ie_len)
		memcpy(req->ie_buf, sme->ie, sme->ie_len);
	req->ie_len = sme->ie_len;
	req->listen_interval = aicwf_mod_params.listen_itv;
	req->dont_wait_bcmc = !aicwf_mod_params.listen_bcmc;

	/* Set auth_type */
	if (sme->auth_type == NL80211_AUTHTYPE_AUTOMATIC)
		req->auth_type = WLAN_AUTH_OPEN;
	else if (sme->auth_type == NL80211_AUTHTYPE_OPEN_SYSTEM)
		req->auth_type = WLAN_AUTH_OPEN;
	else if (sme->auth_type == NL80211_AUTHTYPE_SHARED_KEY)
		req->auth_type = WLAN_AUTH_SHARED_KEY;
	else if (sme->auth_type == NL80211_AUTHTYPE_FT)
		req->auth_type = WLAN_AUTH_FT;
	else if (sme->auth_type == NL80211_AUTHTYPE_SAE)
		req->auth_type = WLAN_AUTH_SAE;
	else
		goto invalid_param;

	aicwf_vif->sta.auth_type = sme->auth_type;

	/* Set UAPSD queues */
	req->uapsd_queues = aicwf_mod_params.uapsd_queues;

	aicwf_vif->wep_enabled = pval & gval;

	if (aicwf_vif->wep_enabled)
		aicwf_vif->last_auth_type = sme->auth_type;

	memset(aicwf_vif->sta.ssid, 0, sizeof(aicwf_vif->sta.ssid));
	memcpy(aicwf_vif->sta.ssid, sme->ssid, sme->ssid_len);
	aicwf_vif->sta.ssid_len = sme->ssid_len;
	if (sme->bssid)
		memcpy(aicwf_vif->sta.bssid, sme->bssid, ETH_ALEN);

	dev_dbg(aicwf_hw->dev,
		"vif %d connect to %*pE channel %d auth_type %d\n",
		aicwf_vif->drv_vif_index, aicwf_vif->sta.ssid_len,
		aicwf_vif->sta.ssid, req->chan.freq, req->auth_type);

	/* Send the SM_CONNECT_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, SM_CONNECT_CFM, cfm, sizeof(*cfm));

invalid_param:
	aicwf_msg_free(aicwf_hw, req);
	return -EINVAL;
}

int aicwf_send_sm_disconnect_req(struct aicwf_hw *aicwf_hw,
				 struct aicwf_vif *aicwf_vif, u16 reason)
{
	struct sm_disconnect_req *req;

	/* Build the SM_DISCONNECT_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, SM_DISCONNECT_REQ, TASK_SM, DRV_TASK_ID,
			       sizeof(struct sm_disconnect_req));
	if (!req)
		return -ENOMEM;

	/* Set parameters for the SM_DISCONNECT_REQ message */
	req->reason_code = reason;
	req->vif_idx = aicwf_vif->vif_index;

	/* Send the SM_DISCONNECT_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, SM_DISCONNECT_CFM, NULL, 0);
}

int aicwf_send_sm_external_auth_required_rsp(struct aicwf_hw *aicwf_hw,
					     struct aicwf_vif *aicwf_vif,
					     u16 status)
{
	struct sm_external_auth_required_rsp *rsp;

	/* Build the SM_EXTERNAL_AUTH_CFM message */
	rsp = aicwf_msg_zalloc(aicwf_hw, SM_EXTERNAL_AUTH_REQUIRED_RSP, TASK_SM, DRV_TASK_ID,
			       sizeof(struct sm_external_auth_required_rsp));
	if (!rsp)
		return -ENOMEM;

	rsp->status = status;
	rsp->vif_idx = aicwf_vif->vif_index;

	/* send the SM_EXTERNAL_AUTH_REQUIRED_RSP message UMAC FW */
	return aicwf_send_msg(aicwf_hw, rsp, 1, SM_EXTERNAL_AUTH_REQUIRED_RSP_CFM,
			     NULL, 0);
}

int aicwf_send_apm_start_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif,
			     struct cfg80211_ap_settings *settings,
			     struct apm_start_cfm *cfm,
			     struct aicwf_ipc_elem_var *elem)
{
	struct apm_start_req *req;
	struct aicwf_bcn *bcn = &vif->ap.bcn;
	u8 *buf;
	u32 flags = 0;
	const u8 *rate_ie;
	u8 rate_len = 0;
	int var_offset = offsetof(struct ieee80211_mgmt, u.beacon.variable);
	const u8 *var_pos;
	int len, i;

	/* Build the APM_START_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, APM_START_REQ, TASK_APM, DRV_TASK_ID,
			       sizeof(struct apm_start_req));
	if (!req)
		return -ENOMEM;

	// Build the beacon
	bcn->dtim = (u8)settings->dtim_period;
	buf = aicwf_build_bcn(bcn, &settings->beacon);
	if (!buf) {
		aicwf_msg_free(aicwf_hw, req);
		return -ENOMEM;
	}

	// Retrieve the basic rate set from the beacon buffer
	len = bcn->len - var_offset;
	var_pos = buf + var_offset;

// Assume that rate higher that 54 Mbps are BSS membership

	rate_ie = cfg80211_find_ie(WLAN_EID_SUPP_RATES, var_pos, len);
	if (rate_ie) {
		const u8 *rates = rate_ie + 2;
		u8 rate1 = 0;
		bool is_basic1;

		for (i = 0; i < rate_ie[1] && rate_len < MAC_RATESET_LEN; i++) {
			rate1 = rates[i];
			is_basic1 = ((rate1 & 0x80) && ((rate1 & ~0x80) <= (54 * 2)));
			if (is_basic1)
				req->basic_rates.array[rate_len++] = rate1;
		}
	}
	rate_ie = cfg80211_find_ie(WLAN_EID_EXT_SUPP_RATES, var_pos, len);
	if (rate_ie) {
		const u8 *rates = rate_ie + 2;
		u8 rate2 = 0;
		bool is_basic2;

		for (i = 0; i < rate_ie[1] && rate_len < MAC_RATESET_LEN; i++) {
			rate2 = rates[i];
			is_basic2 = ((rate2 & 0x80) && ((rate2 & ~0x80) <= (54 * 2)));
			if (is_basic2)
				req->basic_rates.array[rate_len++] = rate2;
		}
	}
	req->basic_rates.length = rate_len;

	aicwf_send_bcn(aicwf_hw, buf, vif->vif_index, bcn->len);

	/* Set parameters for the APM_START_REQ message */
	req->vif_idx = vif->vif_index;
	req->bcn_addr = elem->dma_addr;
	req->bcn_len = bcn->len;
	req->tim_oft = bcn->head_len;
	req->tim_len = bcn->tim_len;
	req->chan.band = settings->chandef.chan->band;
	req->chan.freq = settings->chandef.chan->center_freq;
	req->chan.flags = 0;
	req->chan.tx_power = chan_to_fw_pwr(aicwf_hw, settings->chandef.chan->max_power);
	req->center_freq1 = settings->chandef.center_freq1;
	req->center_freq2 = settings->chandef.center_freq2;
	req->ch_width = bw2chnl[settings->chandef.width];
	req->bcn_int = settings->beacon_interval;

	if (settings->crypto.control_port)
		flags |= CONTROL_PORT_HOST;

	if (settings->crypto.control_port_no_encrypt)
		flags |= CONTROL_PORT_NO_ENC;

	if (use_pairwise_key(&settings->crypto))
		flags |= WPA_WPA2_IN_USE;

	if (settings->crypto.control_port_ethertype)
		req->ctrl_port_ethertype = settings->crypto.control_port_ethertype;
	else
		req->ctrl_port_ethertype = cpu_to_be16(ETH_P_PAE);
	req->flags = flags;

	/* Send the APM_START_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, APM_START_CFM, cfm, sizeof(*cfm));
}

int aicwf_send_apm_stop_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif)
{
	struct apm_stop_req *req;

	/* Build the APM_STOP_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, APM_STOP_REQ, TASK_APM, DRV_TASK_ID,
			       sizeof(struct apm_stop_req));
	if (!req)
		return -ENOMEM;

	/* Set parameters for the APM_STOP_REQ message */
	req->vif_idx = vif->vif_index;

	/* Send the APM_STOP_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, APM_STOP_CFM, NULL, 0);
}

#define P2P_WILDCARD_SSID     "DIRECT-"
#define P2P_WILDCARD_SSID_LEN (sizeof(P2P_WILDCARD_SSID) - 1)

#ifdef CONFIG_AIC8800_SET_VENDOR_EXTENSION_IE
u8 vendor_extension_data[256];
u8 vendor_extension_len;

static void aicwf_insert_vendor_extension_data(struct scanu_vendor_ie_req *ie_req)
{
	u8 temp_ie[256];
	u8 vendor_extension_subelement[3] = {0x00, 0x37, 0x2A};
	u8 vendor_extension_id[2] = {0x10, 0x49};
	int index = 0;
	int vendor_extension_subelement_len = 0;

	memset(temp_ie, 0, 256);

	// find vendor_extension_subelement
	for (index = 0; index < ie_req->add_ie_len; index++) {
		if (ie_req->ie[index] == vendor_extension_id[0]) {
			index++;
			if (index == ie_req->add_ie_len)
				return;

			if (ie_req->ie[index] == vendor_extension_id[1] &&
			    ie_req->ie[index + 3] == vendor_extension_subelement[0] &&
			    ie_req->ie[index + 4] == vendor_extension_subelement[1] &&
			    ie_req->ie[index + 5] == vendor_extension_subelement[2]) {
				index = index + 2;
				vendor_extension_subelement_len = ie_req->ie[index];
				pr_debug("find vendor_extension_subelement,index:%d len:%d\n",
					 index, ie_req->ie[index]);
				break;
			}
		}
	}
	index = index + vendor_extension_subelement_len;

	// insert vendor extension
	memcpy(&temp_ie[0], ie_req->ie, index + 1);
	memcpy(&temp_ie[index + 1], vendor_extension_data,
	       vendor_extension_len /*sizeof(vendor_extension_data) */);
	memcpy(&temp_ie[index + 1 +
	       vendor_extension_len /*sizeof(vendor_extension_data) */],
	       &ie_req->ie[index + 1], ie_req->add_ie_len - index);

	memcpy(ie_req->ie, temp_ie,
	       ie_req->add_ie_len +
	       vendor_extension_len /*sizeof(vendor_extension_data) */);
	ie_req->add_ie_len =
		ie_req->add_ie_len +
		vendor_extension_len /*sizeof(vendor_extension_data) */;
	ie_req->ie[1] =
		ie_req->ie[1] + vendor_extension_len /*sizeof(vendor_extension_data) */;

	// ie_req->add_ie_len);
}
#endif // CONFIG_AIC8800_SET_VENDOR_EXTENSION_IE

int aicwf_send_scanu_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *aicwf_vif,
			 struct cfg80211_scan_request *param)
{
	struct scanu_start_req *req = NULL;
	struct scanu_vendor_ie_req *ie_req = NULL;
	struct mm_add_if_cfm add_if_cfm;
	int i;
	u8 chan_flags = 0;
	int err;

	if (READ_ONCE(aicwf_hw->regdom_failed))
		return -EIO;

	/* Build the SCANU_START_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, SCANU_START_REQ, TASK_SCANU, DRV_TASK_ID,
			       sizeof(struct scanu_start_req));
	if (!req)
		return -ENOMEM;

	/* Set parameters */
	req->vif_idx = aicwf_vif->vif_index;
	req->chan_cnt = (u8)min_t(int, SCAN_CHANNEL_MAX, param->n_channels);

	req->ssid_cnt = (u8)min_t(int, SCAN_SSID_MAX, param->n_ssids);

	req->bssid = mac_addr_bcst;
	req->no_cck = param->no_cck;
	if (param->duration_mandatory)
		// req->duration = ieee80211_tu_to_usec(param->duration);
		req->duration = 0;

	if (req->ssid_cnt == 0)
		chan_flags |= CHAN_NO_IR;
	for (i = 0; i < req->ssid_cnt; i++) {
		int j;

		for (j = 0; j < param->ssids[i].ssid_len; j++)
			req->ssid[i].array[j] = param->ssids[i].ssid[j];
		req->ssid[i].length = param->ssids[i].ssid_len;

		if (!memcmp(P2P_WILDCARD_SSID, param->ssids[i].ssid,
			    P2P_WILDCARD_SSID_LEN)) {
			dev_dbg(aicwf_hw->dev, "p2p scanu:%d,%d,%d\n", aicwf_vif->vif_index,
				aicwf_vif->is_p2p_vif, aicwf_hw->is_p2p_alive);
#ifdef CONFIG_AIC8800_USE_P2P0
			if (aicwf_vif->is_p2p_vif && !aicwf_hw->is_p2p_alive) {
#else
			if (aicwf_vif == aicwf_hw->p2p_dev_vif && !aicwf_vif->up) {
#endif
				err = aicwf_send_add_if(aicwf_hw, aicwf_vif->wdev.address,
							AICWF_VIF_TYPE(aicwf_vif), false,
							&add_if_cfm);
				if (err)
					goto error;

				if (add_if_cfm.status != 0) {
					err = -EIO;
					goto error;
				}

				/* Save the index retrieved from LMAC */
				spin_lock_bh(&aicwf_hw->cb_lock);
				aicwf_vif->vif_index = add_if_cfm.inst_nbr;
				aicwf_vif->up = true;
				aicwf_hw->vif_started++;
				aicwf_hw->vif_table[add_if_cfm.inst_nbr] = aicwf_vif;
				spin_unlock_bh(&aicwf_hw->cb_lock);
			}
			aicwf_hw->is_p2p_alive = 1;
#ifndef CONFIG_AIC8800_USE_P2P0
			mod_timer(&aicwf_hw->p2p_alive_timer,
				  jiffies + msecs_to_jiffies(1000));
			atomic_set(&aicwf_hw->p2p_alive_timer_count, 0);
#endif
			dev_dbg(aicwf_hw->dev, "p2p scan start\n");
		}
	}

	if (param->ie) {
		ie_req = aicwf_msg_zalloc(aicwf_hw, SCANU_VENDOR_IE_REQ, TASK_SCANU, DRV_TASK_ID,
					  sizeof(struct scanu_vendor_ie_req));
		if (!ie_req) {
			err = -ENOMEM;
			goto error;
		}

		ie_req->add_ie_len = param->ie_len;
		ie_req->vif_idx = aicwf_vif->vif_index;
		memcpy(ie_req->ie, param->ie, param->ie_len);
#ifdef CONFIG_AIC8800_SET_VENDOR_EXTENSION_IE
		aicwf_insert_vendor_extension_data(ie_req);
#endif // CONFIG_AIC8800_SET_VENDOR_EXTENSION_IE
		req->add_ie_len = 0;
		req->add_ies = 0;

		err = aicwf_send_msg(aicwf_hw, ie_req, 1, SCANU_VENDOR_IE_CFM, NULL, 0);
		ie_req = NULL;
		if (err)
			goto error;
	} else {
		req->add_ie_len = 0;
		req->add_ies = 0;
	}

	for (i = 0; i < req->chan_cnt; i++) {
		struct ieee80211_channel *chan = param->channels[i];

		dev_dbg(aicwf_hw->dev, "scan channel:%d%d\n",
			ieee80211_frequency_to_channel(chan->center_freq),
			chan->center_freq);
		req->chan[i].band = chan->band;
		req->chan[i].freq = chan->center_freq;
		req->chan[i].flags = chan_flags | get_chan_flags(chan->flags);
		req->chan[i].tx_power = chan_to_fw_pwr(aicwf_hw, chan->max_power);
	}

	/* Send the SCANU_START_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, SCANU_START_CFM_ADDTIONAL, NULL, 0);
error:
	if (req)
		aicwf_msg_free(aicwf_hw, req);
	if (ie_req)
		aicwf_msg_free(aicwf_hw, ie_req);
	return err;
}

int aicwf_send_scanu_cancel_req(struct aicwf_hw *aicwf_hw,
				struct scan_cancel_cfm *cfm)
{
	struct scan_cancel_req *req;

	/* Build the SCAN_CANCEL_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, SCANU_CANCEL_REQ, TASK_SCANU, DRV_TASK_ID,
			       sizeof(struct scan_cancel_req));
	if (!req)
		return -ENOMEM;

	/* Send the SCAN_CANCEL_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, SCANU_CANCEL_CFM, cfm, sizeof(*cfm));
}

int aicwf_send_apm_start_cac_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif,
				 struct cfg80211_chan_def *chandef,
				 struct apm_start_cac_cfm *cfm)
{
	struct apm_start_cac_req *req;

	/* Build the APM_START_CAC_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, APM_START_CAC_REQ, TASK_APM, DRV_TASK_ID,
			       sizeof(struct apm_start_cac_req));
	if (!req)
		return -ENOMEM;

	/* Set parameters for the APM_START_CAC_REQ message */
	req->vif_idx = vif->vif_index;
	req->chan.band = chandef->chan->band;
	req->chan.freq = chandef->chan->center_freq;
	req->chan.flags = 0;
	req->center_freq1 = chandef->center_freq1;
	req->center_freq2 = chandef->center_freq2;
	req->ch_width = bw2chnl[chandef->width];

	/* Send the APM_START_CAC_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, APM_START_CAC_CFM, cfm, sizeof(*cfm));
}

int aicwf_send_apm_stop_cac_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif)
{
	struct apm_stop_cac_req *req;

	/* Build the APM_STOP_CAC_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, APM_STOP_CAC_REQ, TASK_APM, DRV_TASK_ID,
			       sizeof(struct apm_stop_cac_req));
	if (!req)
		return -ENOMEM;

	/* Set parameters for the APM_STOP_CAC_REQ message */
	req->vif_idx = vif->vif_index;

	/* Send the APM_STOP_CAC_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, APM_STOP_CAC_CFM, NULL, 0);
}

int aicwf_send_mesh_start_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif,
			      const struct mesh_config *conf,
			      const struct mesh_setup *setup,
			      struct mesh_start_cfm *cfm)
{
	// Message to send
	struct mesh_start_req *req;
	// Supported basic rates
	struct ieee80211_supported_band *band_2ghz =
		aicwf_hw->wiphy->bands[NL80211_BAND_2GHZ];
	/* Counter */
	int i;
	/* Return status */
	int status;
	/* DMA Address to be unmapped after confirmation reception */
	u32 dma_addr = 0;

	/* Build the MESH_START_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, MESH_START_REQ, TASK_MESH, DRV_TASK_ID,
			       sizeof(struct mesh_start_req));
	if (!req)
		return -ENOMEM;

	req->vif_index = vif->vif_index;
	req->bcn_int = setup->beacon_interval;
	req->dtim_period = setup->dtim_period;
	req->mesh_id_len = setup->mesh_id_len;

	for (i = 0; i < setup->mesh_id_len; i++)
		req->mesh_id[i] = *(setup->mesh_id + i);

	req->user_mpm = setup->user_mpm;
	req->is_auth = setup->is_authenticated;
	req->auth_id = setup->auth_id;
	req->ie_len = setup->ie_len;

	if (setup->ie_len) {
		/*
		 * Need to provide a Virtual Address to the MAC so that it can
		 * download the additional information elements.
		 */
		req->ie_addr = dma_map_single(aicwf_hw->dev, (void *)setup->ie,
					      setup->ie_len, DMA_FROM_DEVICE);

		/* Check DMA mapping result */
		if (dma_mapping_error(aicwf_hw->dev, req->ie_addr)) {
			dev_dbg(aicwf_hw->dev, "- DMA Mapping error on additional IEs\n");

			/* Consider there is no Additional IEs */
			req->ie_len = 0;
		} else {
			/* Store DMA Address so that we can unmap the memory section
			 * once MESH_START_CFM is received
			 */
			dma_addr = req->ie_addr;
		}
	}

	/* Provide rate information */
	req->basic_rates.length = 0;
	for (i = 0; i < band_2ghz->n_bitrates; i++) {
		u16 rate = band_2ghz->bitrates[i].bitrate;

		/* Read value is in units of 100 Kbps, provided value is in units
		 * of 1Mbps, and multiplied by 2 so that 5.5 becomes 11
		 */
		rate = (rate << 1) / 10;

		if (setup->basic_rates & CO_BIT(i))
			rate |= 0x80;

		req->basic_rates.array[i] = (u8)rate;
		req->basic_rates.length++;
	}

	/* Provide channel information */
	req->chan.band = setup->chandef.chan->band;
	req->chan.freq = setup->chandef.chan->center_freq;
	req->chan.flags = 0;
	req->chan.tx_power = chan_to_fw_pwr(aicwf_hw, setup->chandef.chan->max_power);
	req->center_freq1 = setup->chandef.center_freq1;
	req->center_freq2 = setup->chandef.center_freq2;
	req->ch_width = bw2chnl[setup->chandef.width];

	/* Send the MESH_START_REQ message to UMAC FW */
	status = aicwf_send_msg(aicwf_hw, req, 1, MESH_START_CFM, cfm, sizeof(*cfm));

	/* Unmap DMA area */
	if (setup->ie_len)
		dma_unmap_single(aicwf_hw->dev, dma_addr, setup->ie_len, DMA_TO_DEVICE);

	/* Return the status */
	return status;
}

int aicwf_send_mesh_stop_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif,
			     struct mesh_stop_cfm *cfm)
{
	// Message to send
	struct mesh_stop_req *req;

	/* Build the MESH_STOP_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, MESH_STOP_REQ, TASK_MESH, DRV_TASK_ID,
			       sizeof(struct mesh_stop_req));
	if (!req)
		return -ENOMEM;

	req->vif_idx = vif->vif_index;

	/* Send the MESH_STOP_REQ message to UMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, MESH_STOP_CFM, cfm, sizeof(*cfm));
}

int aicwf_send_mesh_update_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif,
			       u32 mask, const struct mesh_config *p_mconf,
			       struct mesh_update_cfm *cfm)
{
	// Message to send
	struct mesh_update_req *req;
	// Keep only bit for fields which can be updated
	u32 supp_mask = (mask << 1) & (CO_BIT(NL80211_MESHCONF_GATE_ANNOUNCEMENTS) |
			CO_BIT(NL80211_MESHCONF_HWMP_ROOTMODE) |
			CO_BIT(NL80211_MESHCONF_FORWARDING) |
			CO_BIT(NL80211_MESHCONF_POWER_MODE));

	if (!supp_mask)
		return -ENOENT;

	/* Build the MESH_UPDATE_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, MESH_UPDATE_REQ, TASK_MESH, DRV_TASK_ID,
			       sizeof(struct mesh_update_req));

	if (!req)
		return -ENOMEM;

	req->vif_idx = vif->vif_index;

	if (supp_mask & CO_BIT(NL80211_MESHCONF_GATE_ANNOUNCEMENTS)) {
		req->flags |= CO_BIT(MESH_UPDATE_FLAGS_GATE_MODE_BIT);
		req->gate_announ = p_mconf->dot11MeshGateAnnouncementProtocol;
	}

	if (supp_mask & CO_BIT(NL80211_MESHCONF_HWMP_ROOTMODE)) {
		req->flags |= CO_BIT(MESH_UPDATE_FLAGS_ROOT_MODE_BIT);
		req->root_mode = p_mconf->dot11MeshHWMPRootMode;
	}

	if (supp_mask & CO_BIT(NL80211_MESHCONF_FORWARDING)) {
		req->flags |= CO_BIT(MESH_UPDATE_FLAGS_MESH_FWD_BIT);
		req->mesh_forward = p_mconf->dot11MeshForwarding;
	}

	if (supp_mask & CO_BIT(NL80211_MESHCONF_POWER_MODE)) {
		req->flags |= CO_BIT(MESH_UPDATE_FLAGS_LOCAL_PSM_BIT);
		req->local_ps_mode = p_mconf->power_mode;
	}

	/* Send the MESH_UPDATE_REQ message to UMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, MESH_UPDATE_CFM, cfm, sizeof(*cfm));
}

int aicwf_send_mesh_peer_info_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif,
				  u8 sta_idx, struct mesh_peer_info_cfm *cfm)
{
	// Message to send
	struct mesh_peer_info_req *req;

	/* Build the MESH_PEER_INFO_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, MESH_PEER_INFO_REQ, TASK_MESH, DRV_TASK_ID,
			       sizeof(struct mesh_peer_info_req));
	if (!req)
		return -ENOMEM;

	req->sta_idx = sta_idx;

	/* Send the MESH_PEER_INFO_REQ message to UMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, MESH_PEER_INFO_CFM, cfm, sizeof(*cfm));
}

void aicwf_send_mesh_peer_update_ntf(struct aicwf_hw *aicwf_hw,
				     struct aicwf_vif *vif, u8 sta_idx,
				     u8 mlink_state)
{
	// Message to send
	struct mesh_peer_update_ntf *ntf;

	/* Build the MESH_PEER_UPDATE_NTF message */
	ntf = aicwf_msg_zalloc(aicwf_hw, MESH_PEER_UPDATE_NTF, TASK_MESH, DRV_TASK_ID,
			       sizeof(struct mesh_peer_update_ntf));

	if (ntf) {
		ntf->vif_idx = vif->vif_index;
		ntf->sta_idx = sta_idx;
		ntf->state = mlink_state;

		/* Send the MESH_PEER_INFO_REQ message to UMAC FW */
		aicwf_send_msg(aicwf_hw, ntf, 0, 0, NULL, 0);
	}
}

void aicwf_send_mesh_path_create_req(struct aicwf_hw *aicwf_hw,
				     struct aicwf_vif *vif, u8 *tgt_addr)
{
	/* Check if we are already waiting for a confirmation */
	if (!vif->ap.create_path) {
		// Message to send
		struct mesh_path_create_req *req;

		/* Build the MESH_PATH_CREATE_REQ message */
		req = aicwf_msg_zalloc(aicwf_hw, MESH_PATH_CREATE_REQ, TASK_MESH, DRV_TASK_ID,
				       sizeof(struct mesh_path_create_req));

		if (req) {
			req->vif_idx = vif->vif_index;
			memcpy(&req->tgt_mac_addr, tgt_addr, ETH_ALEN);

			vif->ap.create_path = true;

			/* Send the MESH_PATH_CREATE_REQ message to UMAC FW */
			aicwf_send_msg(aicwf_hw, req, 0, 0, NULL, 0);
		}
	}
}

int aicwf_send_mesh_path_update_req(struct aicwf_hw *aicwf_hw,
				    struct aicwf_vif *vif, const u8 *tgt_addr,
				    const u8 *p_nhop_addr,
				    struct mesh_path_update_cfm *cfm)
{
	// Message to send
	struct mesh_path_update_req *req;

	/* Build the MESH_PATH_UPDATE_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, MESH_PATH_UPDATE_REQ, TASK_MESH, DRV_TASK_ID,
			       sizeof(struct mesh_path_update_req));
	if (!req)
		return -ENOMEM;

	req->delete = (!p_nhop_addr);
	req->vif_idx = vif->vif_index;
	memcpy(&req->tgt_mac_addr, tgt_addr, ETH_ALEN);

	if (p_nhop_addr)
		memcpy(&req->nhop_mac_addr, p_nhop_addr, ETH_ALEN);

	/* Send the MESH_PATH_UPDATE_REQ message to UMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, MESH_PATH_UPDATE_CFM, cfm, sizeof(*cfm));
}

void aicwf_send_mesh_proxy_add_req(struct aicwf_hw *aicwf_hw, struct aicwf_vif *vif,
				   u8 *ext_addr)
{
	// Message to send
	struct mesh_proxy_add_req *req;

	/* Build the MESH_PROXY_ADD_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, MESH_PROXY_ADD_REQ, TASK_MESH, DRV_TASK_ID,
			       sizeof(struct mesh_proxy_add_req));

	if (req) {
		req->vif_idx = vif->vif_index;
		memcpy(&req->ext_sta_addr, ext_addr, ETH_ALEN);

		/* Send the MESH_PROXY_ADD_REQ message to UMAC FW */
		aicwf_send_msg(aicwf_hw, req, 0, 0, NULL, 0);
	}
}

int aicwf_send_tdls_peer_traffic_ind_req(struct aicwf_hw *aicwf_hw,
					 struct aicwf_vif *aicwf_vif)
{
	struct tdls_peer_traffic_ind_req *tdls_peer_traffic_ind_req;

	if (!aicwf_vif->sta.tdls_sta)
		return -ENOLINK;

	/* Build the TDLS_PEER_TRAFFIC_IND_REQ message */
	tdls_peer_traffic_ind_req =
		aicwf_msg_zalloc(aicwf_hw, TDLS_PEER_TRAFFIC_IND_REQ, TASK_TDLS, DRV_TASK_ID,
				 sizeof(struct tdls_peer_traffic_ind_req));

	if (!tdls_peer_traffic_ind_req)
		return -ENOMEM;

	/* Set parameters for the TDLS_PEER_TRAFFIC_IND_REQ message */
	tdls_peer_traffic_ind_req->vif_index = aicwf_vif->vif_index;
	tdls_peer_traffic_ind_req->sta_idx = aicwf_vif->sta.tdls_sta->sta_idx;
	memcpy(&tdls_peer_traffic_ind_req->peer_mac_addr.array[0],
	       aicwf_vif->sta.tdls_sta->mac_addr, ETH_ALEN);
	tdls_peer_traffic_ind_req->dialog_token = 0; // check dialog token value
	tdls_peer_traffic_ind_req->last_tid = aicwf_vif->sta.tdls_sta->tdls.last_tid;
	tdls_peer_traffic_ind_req->last_sn = aicwf_vif->sta.tdls_sta->tdls.last_sn;

	/* Send the TDLS_PEER_TRAFFIC_IND_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, tdls_peer_traffic_ind_req, 0, 0, NULL, 0);
}

int aicwf_send_config_monitor_req(struct aicwf_hw *aicwf_hw,
				  struct cfg80211_chan_def *chandef,
				  struct me_config_monitor_cfm *cfm)
{
	struct me_config_monitor_req *req;

	/* Build the ME_CONFIG_MONITOR_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, ME_CONFIG_MONITOR_REQ, TASK_ME, DRV_TASK_ID,
			       sizeof(struct me_config_monitor_req));
	if (!req)
		return -ENOMEM;

	if (chandef) {
		req->chan_set = true;

		req->chan.band = chandef->chan->band;
		req->chan.type = bw2chnl[chandef->width];
		req->chan.prim20_freq = chandef->chan->center_freq;
		req->chan.center1_freq = chandef->center_freq1;
		req->chan.center2_freq = chandef->center_freq2;
		req->chan.tx_power = chan_to_fw_pwr(aicwf_hw, chandef->chan->max_power);

		if (aicwf_hw->phy.limit_bw)
			limit_chan_bw(&req->chan.type, req->chan.prim20_freq,
				      &req->chan.center1_freq);
	} else {
		req->chan_set = false;
	}

	req->uf = aicwf_hw->mod_params->uf;
	req->auto_reply = aicwf_hw->mod_params->auto_reply;

	/* Send the ME_CONFIG_MONITOR_REQ message to FW */
	return aicwf_send_msg(aicwf_hw, req, 1, ME_CONFIG_MONITOR_CFM, cfm, sizeof(*cfm));
}
#endif /* CONFIG_AICWF_FULLMAC */

int aicwf_send_tdls_chan_switch_req(struct aicwf_hw *aicwf_hw,
				    struct aicwf_vif *aicwf_vif,
				    struct aicwf_sta *aicwf_sta,
				    bool sta_initiator, u8 oper_class,
				    struct cfg80211_chan_def *chandef,
				    struct tdls_chan_switch_cfm *cfm)
{
	struct tdls_chan_switch_req *tdls_chan_switch_req;

	/* Build the TDLS_CHAN_SWITCH_REQ message */
	tdls_chan_switch_req =
		aicwf_msg_zalloc(aicwf_hw, TDLS_CHAN_SWITCH_REQ, TASK_TDLS, DRV_TASK_ID,
				 sizeof(struct tdls_chan_switch_req));

	if (!tdls_chan_switch_req)
		return -ENOMEM;

	/* Set parameters for the TDLS_CHAN_SWITCH_REQ message */
	tdls_chan_switch_req->vif_index = aicwf_vif->vif_index;
	tdls_chan_switch_req->sta_idx = aicwf_sta->sta_idx;
	memcpy(&tdls_chan_switch_req->peer_mac_addr.array[0],
	       aicwf_sta_addr(aicwf_sta), ETH_ALEN);
	tdls_chan_switch_req->initiator = sta_initiator;
	tdls_chan_switch_req->band = chandef->chan->band;
	tdls_chan_switch_req->type = bw2chnl[chandef->width];
	tdls_chan_switch_req->prim20_freq = chandef->chan->center_freq;
	tdls_chan_switch_req->center1_freq = chandef->center_freq1;
	tdls_chan_switch_req->center2_freq = chandef->center_freq2;
	tdls_chan_switch_req->tx_power = chan_to_fw_pwr(aicwf_hw, chandef->chan->max_power);
	tdls_chan_switch_req->op_class = oper_class;

	/* Send the TDLS_CHAN_SWITCH_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, tdls_chan_switch_req, 1, TDLS_CHAN_SWITCH_CFM,
			     cfm, sizeof(*cfm));
}

int aicwf_send_tdls_cancel_chan_switch_req(struct aicwf_hw *aicwf_hw,
					   struct aicwf_vif *aicwf_vif,
					   struct aicwf_sta *aicwf_sta,
					   struct tdls_cancel_chan_switch_cfm *cfm)
{
	struct tdls_cancel_chan_switch_req *tdls_cancel_chan_switch_req;

	/* Build the TDLS_CHAN_SWITCH_REQ message */
	tdls_cancel_chan_switch_req =
		aicwf_msg_zalloc(aicwf_hw, TDLS_CANCEL_CHAN_SWITCH_REQ, TASK_TDLS, DRV_TASK_ID,
				 sizeof(struct tdls_cancel_chan_switch_req));
	if (!tdls_cancel_chan_switch_req)
		return -ENOMEM;

	/* Set parameters for the TDLS_CHAN_SWITCH_REQ message */
	tdls_cancel_chan_switch_req->vif_index = aicwf_vif->vif_index;
	tdls_cancel_chan_switch_req->sta_idx = aicwf_sta->sta_idx;
	memcpy(&tdls_cancel_chan_switch_req->peer_mac_addr.array[0],
	       aicwf_sta_addr(aicwf_sta), ETH_ALEN);

	/* Send the TDLS_CHAN_SWITCH_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, tdls_cancel_chan_switch_req, 1,
			     TDLS_CANCEL_CHAN_SWITCH_CFM, cfm, sizeof(*cfm));
}

#ifdef CONFIG_AICWF_BFMER
#ifdef CONFIG_AICWF_FULLMAC
void aicwf_send_bfmer_enable(struct aicwf_hw *aicwf_hw, struct aicwf_sta *aicwf_sta,
			     const struct ieee80211_vht_cap *vht_cap)
#endif /* CONFIG_AICWF_FULLMAC */
{
	struct mm_bfmer_enable_req *bfmer_en_req;
#ifdef CONFIG_AICWF_FULLMAC
	u32 vht_capability;
	u8 rx_nss = 0;
#endif /* CONFIG_AICWF_FULLMAC */

#ifdef CONFIG_AICWF_FULLMAC
	if (!vht_cap) {
#endif /* CONFIG_AICWF_FULLMAC */
		goto end;
	}

#ifdef CONFIG_AICWF_FULLMAC
	vht_capability = le32_to_cpu(vht_cap->vht_cap_info);
#endif /* CONFIG_AICWF_FULLMAC */

	if (!(vht_capability & IEEE80211_VHT_CAP_SU_BEAMFORMEE_CAPABLE))
		goto end;

#ifdef CONFIG_AICWF_FULLMAC
	rx_nss = aicwf_bfmer_get_rx_nss(vht_cap);
#endif /* CONFIG_AICWF_FULLMAC */

	/* Allocate a structure that will contain the beamforming report */
	if (aicwf_bfmer_report_add(aicwf_hw, aicwf_sta,
				   AICWF_BFMER_REPORT_SPACE_SIZE))
		goto end;

	/* Build the MM_BFMER_ENABLE_REQ message */
	bfmer_en_req = aicwf_msg_zalloc(aicwf_hw, MM_BFMER_ENABLE_REQ, TASK_MM, DRV_TASK_ID,
					sizeof(struct mm_bfmer_enable_req));

	/* Check message allocation */
	if (!bfmer_en_req) {
		/* Free memory allocated for the report */
		aicwf_bfmer_report_del(aicwf_hw, aicwf_sta);
		/* Do not use beamforming */
		goto end;
	}

	/* Provide DMA address to the MAC */
	bfmer_en_req->host_bfr_addr = aicwf_sta->bfm_report->dma_addr;
	bfmer_en_req->host_bfr_size = AICWF_BFMER_REPORT_SPACE_SIZE;
	bfmer_en_req->sta_idx = aicwf_sta->sta_idx;
#ifdef CONFIG_AICWF_FULLMAC
	bfmer_en_req->aid = aicwf_sta->aid;
	bfmer_en_req->rx_nss = rx_nss;
#endif /* CONFIG_AICWF_FULLMAC */

	if (vht_capability & IEEE80211_VHT_CAP_MU_BEAMFORMEE_CAPABLE)
		bfmer_en_req->vht_mu_bfmee = true;
	else
		bfmer_en_req->vht_mu_bfmee = false;

	/* Send the MM_BFMER_EN_REQ message to LMAC FW */
	aicwf_send_msg(aicwf_hw, bfmer_en_req, 0, 0, NULL, 0);

end:
	return;
}

#ifdef CONFIG_AICWF_MUMIMO_TX
int aicwf_send_mu_group_update_req(struct aicwf_hw *aicwf_hw,
				   struct aicwf_sta *aicwf_sta)
{
	struct mm_mu_group_update_req *req;
	int group_id, i = 0;
	u64 map;

	/* Build the MM_MU_GROUP_UPDATE_REQ message */
	req =
		aicwf_msg_zalloc(aicwf_hw, MM_MU_GROUP_UPDATE_REQ, TASK_MM, DRV_TASK_ID,
				 sizeof(struct mm_mu_group_update_req) +
				 aicwf_sta->group_info.cnt * sizeof(req->groups[0]));

	/* Check message allocation */
	if (!req)
		return -ENOMEM;

	map = aicwf_sta->group_info.map & AICWF_MU_GROUP_MASK;
	for (group_id = (fls64(map) - 1); group_id > 0;
	     map &= ~(u64)BIT_ULL(group_id), group_id = (fls64(map) - 1)) {
		int user_pos = aicwf_mu_group_sta_get_pos(aicwf_hw, aicwf_sta, group_id);

		if (WARN(i >= aicwf_sta->group_info.cnt,
			 "STA%d: Too much group %d\n", aicwf_sta->sta_idx, i + 1))
			break;

		req->groups[i].group_id = group_id;
		req->groups[i].user_pos = user_pos;

		i++;
	}

	req->group_cnt = aicwf_sta->group_info.cnt;
	req->sta_idx = aicwf_sta->sta_idx;

	/* Send the MM_MU_GROUP_UPDATE_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, MM_MU_GROUP_UPDATE_CFM, NULL, 0);
}
#endif /* CONFIG_AICWF_MUMIMO_TX */
#endif /* CONFIG_AICWF_BFMER */

int aicwf_send_dbg_mem_read_req(struct aicwf_hw *aicwf_hw, u32 mem_addr,
				struct dbg_mem_read_cfm *cfm)
{
	struct dbg_mem_read_req *mem_read_req;

	/* Build the DBG_MEM_READ_REQ message */
	mem_read_req = aicwf_msg_zalloc(aicwf_hw, DBG_MEM_READ_REQ, TASK_DBG, DRV_TASK_ID,
					sizeof(struct dbg_mem_read_req));
	if (!mem_read_req)
		return -ENOMEM;

	/* Set parameters for the DBG_MEM_READ_REQ message */
	mem_read_req->memaddr = mem_addr;

	/* Send the DBG_MEM_READ_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, mem_read_req, 1, DBG_MEM_READ_CFM, cfm, sizeof(*cfm));
}

int aicwf_send_dbg_mem_write_req(struct aicwf_hw *aicwf_hw, u32 mem_addr,
				 u32 mem_data)
{
	struct dbg_mem_write_req *mem_write_req;

	/* Build the DBG_MEM_WRITE_REQ message */
	mem_write_req = aicwf_msg_zalloc(aicwf_hw, DBG_MEM_WRITE_REQ, TASK_DBG, DRV_TASK_ID,
					 sizeof(struct dbg_mem_write_req));
	if (!mem_write_req)
		return -ENOMEM;

	/* Set parameters for the DBG_MEM_WRITE_REQ message */
	mem_write_req->memaddr = mem_addr;
	mem_write_req->memdata = mem_data;

	/* Send the DBG_MEM_WRITE_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, mem_write_req, 1, DBG_MEM_WRITE_CFM, NULL, 0);
}

int aicwf_send_dbg_mem_block_write_req(struct aicwf_hw *aicwf_hw, u32 mem_addr,
				       u32 mem_size, u32 *mem_data)
{
	struct dbg_mem_block_write_req *mem_blk_write_req;

	/* Build the DBG_MEM_BLOCK_WRITE_REQ message */
	mem_blk_write_req =
		aicwf_msg_zalloc(aicwf_hw, DBG_MEM_BLOCK_WRITE_REQ, TASK_DBG, DRV_TASK_ID,
				 sizeof(struct dbg_mem_block_write_req));
	if (!mem_blk_write_req)
		return -ENOMEM;

	/* Set parameters for the DBG_MEM_BLOCK_WRITE_REQ message */
	mem_blk_write_req->memaddr = mem_addr;
	mem_blk_write_req->memsize = mem_size;
	memcpy(mem_blk_write_req->memdata, mem_data, mem_size);

	/* Send the DBG_MEM_BLOCK_WRITE_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, mem_blk_write_req, 1, DBG_MEM_BLOCK_WRITE_CFM,
			     NULL, 0);
}

int aicwf_send_dbg_start_app_req(struct aicwf_hw *aicwf_hw, u32 boot_addr,
				 u32 boot_type)
{
	struct dbg_start_app_req *start_app_req;

	/* Build the DBG_START_APP_REQ message */
	start_app_req = aicwf_msg_zalloc(aicwf_hw, DBG_START_APP_REQ, TASK_DBG, DRV_TASK_ID,
					 sizeof(struct dbg_start_app_req));
	if (!start_app_req)
		return -ENOMEM;

	/* Set parameters for the DBG_START_APP_REQ message */
	start_app_req->bootaddr = boot_addr;
	start_app_req->boottype = boot_type;

	/* Send the DBG_START_APP_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, start_app_req, 1, DBG_START_APP_CFM, NULL, 0);
}

int aicwf_send_cfg_rssi_req(struct aicwf_hw *aicwf_hw, u8 vif_index,
			    int rssi_thold, u32 rssi_hyst)
{
	struct mm_cfg_rssi_req *req;

	/* Build the MM_CFG_RSSI_REQ message */
	req = aicwf_msg_zalloc(aicwf_hw, MM_CFG_RSSI_REQ, TASK_MM, DRV_TASK_ID,
			       sizeof(struct mm_cfg_rssi_req));
	if (!req)
		return -ENOMEM;

	if (!aicwf_hw->vif_table[vif_index])
		return 0;

	/* Set parameters for the MM_CFG_RSSI_REQ message */
	req->vif_index = vif_index;
	req->rssi_thold = (s8)rssi_thold;
	req->rssi_hyst = (u8)rssi_hyst;

	/* Send the MM_CFG_RSSI_REQ message to LMAC FW */
	return aicwf_send_msg(aicwf_hw, req, 1, MM_CFG_RSSI_CFM, NULL, 0);
}
