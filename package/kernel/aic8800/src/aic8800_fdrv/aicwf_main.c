// SPDX-License-Identifier: GPL-2.0
/*
 ******************************************************************************
 *
 * Copyright (C) 2020 AIC semiconductor.
 *
 * @brief Entry point of the driver
 *
 ******************************************************************************
 */

#include "hal_desc.h"
#include "aicwf_defs.h"
#include "aicwf_msg_tx.h"
#include "aicwf_radar.h"
#include <linux/ctype.h>
#include <linux/etherdevice.h>
#include <linux/if_arp.h>
#include <linux/inetdevice.h>
#include <linux/module.h>
#include <linux/netdevice.h>
#include <linux/pm.h>
#include <linux/vmalloc.h>
#include <generated/utsrelease.h>
#include <net/cfg80211.h>
#include <net/ip.h>
#include <net/netlink.h>
#ifdef CONFIG_AICWF_BFMER
#include "aicwf_bfmer.h"
#endif //(CONFIG_AICWF_BFMER)
#include "aicwf_txrxif.h"
#include "aicwf_config.h"
#include "aicwf_events.h"
#include "aicwf_main.h"
#include "aicwf_sdio.h"
#include "aicwf_compat_8800d80.h"
#include "aicwf_chip_ops.h"

#define RW_DRV_DESCRIPTION "RivieraWaves 11nac driver for Linux cfg80211"
#define RW_DRV_COPYRIGHT   "Copyright(c) 2015-2017 RivieraWaves"
#define RW_DRV_AUTHOR      "RivieraWaves S.A.S"

#define AICWF_HT_CAPABILITIES								\
	{										\
		.ht_supported = true,							\
		.cap = 0,								\
		.ampdu_factor = IEEE80211_HT_MAX_AMPDU_64K,				\
		.ampdu_density = IEEE80211_HT_MPDU_DENSITY_16,				\
		.mcs =									\
		{									\
			.rx_mask =							\
				{							\
					0xff,						\
					0,						\
					0,						\
					0,						\
					0,						\
					0,						\
					0,						\
					0,						\
					0,						\
					0,						\
				},							\
			.rx_highest = cpu_to_le16(65),					\
			.tx_params = IEEE80211_HT_MCS_TX_DEFINED,			\
		},									\
	}

#define AICWF_VHT_CAPABILITIES									\
	{											\
		.vht_supported = false,								\
		.cap = (7 << IEEE80211_VHT_CAP_MAX_A_MPDU_LENGTH_EXPONENT_SHIFT),		\
		.vht_mcs = {									\
			.rx_mcs_map = cpu_to_le16(IEEE80211_VHT_MCS_SUPPORT_0_9 << 0 |		\
						  IEEE80211_VHT_MCS_NOT_SUPPORTED << 2 |	\
						  IEEE80211_VHT_MCS_NOT_SUPPORTED << 4 |	\
						  IEEE80211_VHT_MCS_NOT_SUPPORTED << 6 |	\
						  IEEE80211_VHT_MCS_NOT_SUPPORTED << 8 |	\
						  IEEE80211_VHT_MCS_NOT_SUPPORTED << 10 |	\
						  IEEE80211_VHT_MCS_NOT_SUPPORTED << 12 |	\
						  IEEE80211_VHT_MCS_NOT_SUPPORTED << 14),	\
			.tx_mcs_map = cpu_to_le16(IEEE80211_VHT_MCS_SUPPORT_0_9 << 0 |		\
						  IEEE80211_VHT_MCS_NOT_SUPPORTED << 2 |	\
						  IEEE80211_VHT_MCS_NOT_SUPPORTED << 4 |	\
						  IEEE80211_VHT_MCS_NOT_SUPPORTED << 6 |	\
						  IEEE80211_VHT_MCS_NOT_SUPPORTED << 8 |	\
						  IEEE80211_VHT_MCS_NOT_SUPPORTED << 10 |	\
						  IEEE80211_VHT_MCS_NOT_SUPPORTED << 12 |	\
						  IEEE80211_VHT_MCS_NOT_SUPPORTED << 14),	\
		}										\
	}

#define AICWF_HE_CAPABILITIES									\
	{											\
		.has_he = true,								\
		.he_cap_elem = {								\
				.mac_cap_info[0] = 0,						\
				.mac_cap_info[1] = 0,						\
				.mac_cap_info[2] = 0,						\
				.mac_cap_info[3] = 0,						\
				.mac_cap_info[4] = 0,						\
				.mac_cap_info[5] = 0,						\
				.phy_cap_info[0] = 0,						\
				.phy_cap_info[1] = 0,						\
				.phy_cap_info[2] = 0,						\
				.phy_cap_info[3] = 0,						\
				.phy_cap_info[4] = 0,						\
				.phy_cap_info[5] = 0,						\
				.phy_cap_info[6] = 0,						\
				.phy_cap_info[7] = 0,						\
				.phy_cap_info[8] = 0,						\
				.phy_cap_info[9] = 0,						\
				.phy_cap_info[10] = 0,						\
			},									\
		.he_mcs_nss_supp = {								\
				.rx_mcs_80 = cpu_to_le16(0xfffa),				\
				.tx_mcs_80 = cpu_to_le16(0xfffa),				\
				.rx_mcs_160 = cpu_to_le16(0xffff),				\
				.tx_mcs_160 = cpu_to_le16(0xffff),				\
				.rx_mcs_80p80 = cpu_to_le16(0xffff),				\
				.tx_mcs_80p80 = cpu_to_le16(0xffff),				\
			},									\
		.ppe_thres = {0x08, 0x1c, 0x07},						\
	}

#define RATE(_bitrate, _hw_rate, _flags)							\
	{											\
		.bitrate = (_bitrate),								\
		.flags = (_flags),								\
		.hw_value = (_hw_rate),								\
	}

#define CHAN(_freq)										\
	{											\
		.center_freq = (_freq), .max_power = 30, /* FIXME */				\
	}

static struct ieee80211_rate aicwf_ratetable[] = {
	RATE(10, 0x00, 0),
	RATE(20, 0x01, IEEE80211_RATE_SHORT_PREAMBLE),
	RATE(55, 0x02, IEEE80211_RATE_SHORT_PREAMBLE),
	RATE(110, 0x03, IEEE80211_RATE_SHORT_PREAMBLE),
	RATE(60, 0x04, 0),
	RATE(90, 0x05, 0),
	RATE(120, 0x06, 0),
	RATE(180, 0x07, 0),
	RATE(240, 0x08, 0),
	RATE(360, 0x09, 0),
	RATE(480, 0x0A, 0),
	RATE(540, 0x0B, 0),
};

/* The channels indexes here are not used anymore */
static struct ieee80211_channel aicwf_2ghz_channels[] = {
	CHAN(2412),
	CHAN(2417),
	CHAN(2422),
	CHAN(2427),
	CHAN(2432),
	CHAN(2437),
	CHAN(2442),
	CHAN(2447),
	CHAN(2452),
	CHAN(2457),
	CHAN(2462),
	CHAN(2467),
	CHAN(2472),
	CHAN(2484),
};

static struct ieee80211_channel aicwf_5ghz_channels[] = {
	CHAN(5180), // 36 -   20MHz
	CHAN(5200), // 40 -   20MHz
	CHAN(5220), // 44 -   20MHz
	CHAN(5240), // 48 -   20MHz
	CHAN(5260), // 52 -   20MHz
	CHAN(5280), // 56 -   20MHz
	CHAN(5300), // 60 -   20MHz
	CHAN(5320), // 64 -   20MHz
	CHAN(5500), // 100 -  20MHz
	CHAN(5520), // 104 -  20MHz
	CHAN(5540), // 108 -  20MHz
	CHAN(5560), // 112 -  20MHz
	CHAN(5580), // 116 -  20MHz
	CHAN(5600), // 120 -  20MHz
	CHAN(5620), // 124 -  20MHz
	CHAN(5640), // 128 -  20MHz
	CHAN(5660), // 132 -  20MHz
	CHAN(5680), // 136 -  20MHz
	CHAN(5700), // 140 -  20MHz
	CHAN(5720), // 144 -  20MHz
	CHAN(5745), // 149 -  20MHz
	CHAN(5765), // 153 -  20MHz
	CHAN(5785), // 157 -  20MHz
	CHAN(5805), // 161 -  20MHz
	CHAN(5825), // 165 -  20MHz
};

static const struct ieee80211_sband_iftype_data aicwf_he_capa[1] = {
	{
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
		.types_mask = BIT(NL80211_IFTYPE_STATION) | BIT(NL80211_IFTYPE_AP),
#else
		.types_mask = BIT(NL80211_IFTYPE_STATION),
#endif
		.he_cap = AICWF_HE_CAPABILITIES,
	},
};

static const struct ieee80211_supported_band aicwf_band_2ghz = {
	.channels = aicwf_2ghz_channels,
	.n_channels = ARRAY_SIZE(aicwf_2ghz_channels),
	.bitrates = aicwf_ratetable,
	.n_bitrates = ARRAY_SIZE(aicwf_ratetable),
	.ht_cap = AICWF_HT_CAPABILITIES,
	.vht_cap = AICWF_VHT_CAPABILITIES,
};

static const struct ieee80211_supported_band aicwf_band_5ghz = {
	.channels = aicwf_5ghz_channels,
	.n_channels = ARRAY_SIZE(aicwf_5ghz_channels),
	.bitrates = &aicwf_ratetable[4],
	.n_bitrates = ARRAY_SIZE(aicwf_ratetable) - 4,
	.ht_cap = AICWF_HT_CAPABILITIES,
	.vht_cap = AICWF_VHT_CAPABILITIES,
};

static const struct cfg80211_pmsr_capabilities aicwf_pmsr_capa = {
	.ftm = {
		.supported = 1,
		.asap = 1,
		.preambles = BIT(NL80211_PREAMBLE_LEGACY) |
			     BIT(NL80211_PREAMBLE_HE),
		.bandwidths = BIT(NL80211_CHAN_WIDTH_20_NOHT) |
			      BIT(NL80211_CHAN_WIDTH_20) |
			      BIT(NL80211_CHAN_WIDTH_40) |
			      BIT(NL80211_CHAN_WIDTH_80) |
			      BIT(NL80211_CHAN_WIDTH_160),
		.max_bursts_exponent = -1,
	},
};

#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
static struct ieee80211_iface_limit aicwf_limits[] = {
	{.max = 1, .types = BIT(NL80211_IFTYPE_STATION)},
	{.max = 1, .types = BIT(NL80211_IFTYPE_AP)},
#ifdef CONFIG_AIC8800_USE_P2P0
	{.max = 2,
#else
	{.max = 1,
#endif
	 .types = BIT(NL80211_IFTYPE_P2P_CLIENT) | BIT(NL80211_IFTYPE_P2P_GO)},
#ifndef CONFIG_AIC8800_USE_P2P0
	{
		.max = 1,
		.types = BIT(NL80211_IFTYPE_P2P_DEVICE),
	}
#endif
};

static struct ieee80211_iface_limit aicwf_limits_dfs[] = {
	{.max = NX_VIRT_DEV_MAX, .types = BIT(NL80211_IFTYPE_AP)}};

static const struct ieee80211_iface_combination aicwf_combinations[] = {
	{
		.limits = aicwf_limits,
		.n_limits = ARRAY_SIZE(aicwf_limits),
#ifdef CONFIG_AIC8800_MCC
		.num_different_channels = NX_CHAN_CTXT_CNT,
#else
		.num_different_channels = 1,
#endif
		.max_interfaces = NX_VIRT_DEV_MAX,
	},
	/* Keep this combination as the last one */
	{
		.limits = aicwf_limits_dfs,
		.n_limits = ARRAY_SIZE(aicwf_limits_dfs),
		.num_different_channels = 1,
		.max_interfaces = NX_VIRT_DEV_MAX,
	}};
#endif

/* There isn't a lot of sense in it, but you can transmit anything you like */
static const struct ieee80211_txrx_stypes
	aicwf_default_mgmt_stypes[NUM_NL80211_IFTYPES] = {
		[NL80211_IFTYPE_STATION] = {
			.tx = 0xffff,
			.rx = (BIT(IEEE80211_STYPE_ACTION >> 4) |
			       BIT(IEEE80211_STYPE_PROBE_REQ >> 4) |
			       BIT(IEEE80211_STYPE_AUTH >> 4)),
		},
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
		[NL80211_IFTYPE_AP] = {
			.tx = 0xffff,
			.rx = (BIT(IEEE80211_STYPE_ASSOC_REQ >> 4) |
			       BIT(IEEE80211_STYPE_REASSOC_REQ >> 4) |
			       BIT(IEEE80211_STYPE_PROBE_REQ >> 4) |
			       BIT(IEEE80211_STYPE_DISASSOC >> 4) |
			       BIT(IEEE80211_STYPE_AUTH >> 4) |
			       BIT(IEEE80211_STYPE_DEAUTH >> 4) |
			       BIT(IEEE80211_STYPE_ACTION >> 4)),
		},
		[NL80211_IFTYPE_AP_VLAN] = {
			/* copy AP */
			.tx = 0xffff,
			.rx = (BIT(IEEE80211_STYPE_ASSOC_REQ >> 4) |
			       BIT(IEEE80211_STYPE_REASSOC_REQ >> 4) |
			       BIT(IEEE80211_STYPE_PROBE_REQ >> 4) |
			       BIT(IEEE80211_STYPE_DISASSOC >> 4) |
			       BIT(IEEE80211_STYPE_AUTH >> 4) |
			       BIT(IEEE80211_STYPE_DEAUTH >> 4) |
			       BIT(IEEE80211_STYPE_ACTION >> 4)),
		},
		[NL80211_IFTYPE_P2P_CLIENT] = {
			.tx = 0xffff,
			.rx = (BIT(IEEE80211_STYPE_ACTION >> 4) |
			       BIT(IEEE80211_STYPE_PROBE_REQ >> 4)),
		},
		[NL80211_IFTYPE_P2P_GO] = {
			.tx = 0xffff,
			.rx = (BIT(IEEE80211_STYPE_ASSOC_REQ >> 4) |
			       BIT(IEEE80211_STYPE_REASSOC_REQ >> 4) |
			       BIT(IEEE80211_STYPE_PROBE_REQ >> 4) |
			       BIT(IEEE80211_STYPE_DISASSOC >> 4) |
			       BIT(IEEE80211_STYPE_AUTH >> 4) |
			       BIT(IEEE80211_STYPE_DEAUTH >> 4) |
			       BIT(IEEE80211_STYPE_ACTION >> 4)),
		},
		[NL80211_IFTYPE_P2P_DEVICE] = {
			.tx = 0xffff,
			.rx = (BIT(IEEE80211_STYPE_ACTION >> 4) |
			       BIT(IEEE80211_STYPE_PROBE_REQ >> 4)),
		},
		[NL80211_IFTYPE_MESH_POINT] = {
			.tx = 0xffff,
			.rx = (BIT(IEEE80211_STYPE_ACTION >> 4) |
			       BIT(IEEE80211_STYPE_AUTH >> 4) |
			       BIT(IEEE80211_STYPE_DEAUTH >> 4)),
		},
#endif
};

static const u32 aicwf_cipher_suites[] = {
	WLAN_CIPHER_SUITE_WEP40,
	WLAN_CIPHER_SUITE_WEP104,
	WLAN_CIPHER_SUITE_TKIP,
	WLAN_CIPHER_SUITE_CCMP,
	WLAN_CIPHER_SUITE_AES_CMAC,
	WLAN_CIPHER_SUITE_SMS4,
};

static const int aicwf_ac2hwq[1][NL80211_NUM_ACS] = {
	{[NL80211_TXQ_Q_VO] = AICWF_HWQ_VO,
	 [NL80211_TXQ_Q_VI] = AICWF_HWQ_VI,
	 [NL80211_TXQ_Q_BE] = AICWF_HWQ_BE,
	 [NL80211_TXQ_Q_BK] = AICWF_HWQ_BK}};

const int aicwf_tid2hwq[IEEE80211_NUM_TIDS] = {
	AICWF_HWQ_BE,
	AICWF_HWQ_BK,
	AICWF_HWQ_BK,
	AICWF_HWQ_BE,
	AICWF_HWQ_VI,
	AICWF_HWQ_VI,
	AICWF_HWQ_VO,
	AICWF_HWQ_VO,
	/* TID_8 is used for management frames */
	AICWF_HWQ_VO,
	/* At the moment, all others TID are mapped to BE */
	AICWF_HWQ_BE,
	AICWF_HWQ_BE,
	AICWF_HWQ_BE,
	AICWF_HWQ_BE,
	AICWF_HWQ_BE,
	AICWF_HWQ_BE,
	AICWF_HWQ_BE,
};

static const int aicwf_hwq2uapsd[NL80211_NUM_ACS] = {
	[AICWF_HWQ_VO] = IEEE80211_WMM_IE_STA_QOSINFO_AC_VO,
	[AICWF_HWQ_VI] = IEEE80211_WMM_IE_STA_QOSINFO_AC_VI,
	[AICWF_HWQ_BE] = IEEE80211_WMM_IE_STA_QOSINFO_AC_BE,
	[AICWF_HWQ_BK] = IEEE80211_WMM_IE_STA_QOSINFO_AC_BK,
};

#define P2P_ALIVE_TIME_MS    (1 * 1000)
#define P2P_ALIVE_TIME_COUNT 200

/*********************************************************************
 * helper
 *********************************************************************/
struct aicwf_sta *aicwf_get_sta(struct aicwf_hw *aicwf_hw, const u8 *mac_addr)
{
	int i;

	for (i = 0; i < NX_REMOTE_STA_MAX; i++) {
		struct aicwf_sta *sta = &aicwf_hw->sta_table[i];

		if (sta->valid && memcmp(mac_addr, &sta->mac_addr, 6) == 0)
			return sta;
	}
	return NULL;
}

void aicwf_enable_wapi(struct aicwf_hw *aicwf_hw)
{
	aicwf_hw->wiphy->n_cipher_suites++;
	aicwf_hw->wiphy->flags |= WIPHY_FLAG_CONTROL_PORT_PROTOCOL;
}

u8 *aicwf_build_bcn(struct aicwf_bcn *bcn, struct cfg80211_beacon_data *new)
{
	u8 *buf, *pos;

	if (new->head) {
		u8 *head = kmalloc(new->head_len, GFP_KERNEL);

		if (!head)
			return NULL;

		kfree(bcn->head);

		bcn->head = head;
		bcn->head_len = new->head_len;
		memcpy(bcn->head, new->head, new->head_len);
	}
	if (new->tail) {
		u8 *tail = kmalloc(new->tail_len, GFP_KERNEL);

		if (!tail)
			return NULL;

		kfree(bcn->tail);

		bcn->tail = tail;
		bcn->tail_len = new->tail_len;
		memcpy(bcn->tail, new->tail, new->tail_len);
	}

	if (!bcn->head)
		return NULL;

	bcn->tim_len = 6;
	bcn->len = bcn->head_len + bcn->tail_len + bcn->ies_len + bcn->tim_len;

	buf = kmalloc(bcn->len, GFP_KERNEL);
	if (!buf)
		return NULL;

	// Build the beacon buffer
	pos = buf;
	memcpy(pos, bcn->head, bcn->head_len);
	pos += bcn->head_len;
	*pos++ = WLAN_EID_TIM;
	*pos++ = 4;
	*pos++ = 0;
	*pos++ = bcn->dtim;
	*pos++ = 0;
	*pos++ = 0;

	if (bcn->tail) {
		memcpy(pos, bcn->tail, bcn->tail_len);
		pos += bcn->tail_len;
	}
	if (bcn->ies)
		memcpy(pos, bcn->ies, bcn->ies_len);

	return buf;
}

static void aicwf_del_bcn(struct aicwf_bcn *bcn)
{
	kfree(bcn->head);
	bcn->head = NULL;
	bcn->head_len = 0;

	kfree(bcn->tail);
	bcn->tail = NULL;

	bcn->tail_len = 0;

	kfree(bcn->ies);
	bcn->ies = NULL;
	bcn->ies_len = 0;
	bcn->tim_len = 0;
	bcn->dtim = 0;
	bcn->len = 0;
}

/*
 * Link channel ctxt to a vif and thus increments count for this context.
 */
void aicwf_chanctx_link(struct aicwf_vif *vif, u8 ch_idx,
			struct cfg80211_chan_def *chandef)
{
	struct aicwf_chanctx *ctxt;

	if (ch_idx >= NX_CHAN_CTXT_CNT) {
		WARN(1, "Invalid channel ctxt id %d", ch_idx);
		return;
	}

	vif->ch_index = ch_idx;
	ctxt = &vif->aicwf_hw->chanctx_table[ch_idx];
	ctxt->count++;

	// For now chandef is NULL for STATION interface
	if (chandef && !ctxt->chan_def.chan)
		ctxt->chan_def = *chandef;
}

/*
 * Unlink channel ctxt from a vif and thus decrements count for this context
 */
void aicwf_chanctx_unlink(struct aicwf_vif *vif)
{
	struct aicwf_chanctx *ctxt;

	if (vif->ch_index == AICWF_CH_NOT_SET)
		return;

	ctxt = &vif->aicwf_hw->chanctx_table[vif->ch_index];

	if (ctxt->count == 0)
		WARN(1, "Chan ctxt ref count is already 0");
	else
		ctxt->count--;

	if (ctxt->count == 0) {
		if (vif->ch_index == vif->aicwf_hw->cur_chanctx) {
			/* If current chan ctxt is no longer linked to a vif
			 * disable radar detection (no need to check if it was activated)
			 */
			aicwf_radar_detection_enable(&vif->aicwf_hw->radar,
						     AICWF_RADAR_DETECT_DISABLE,
						     AICWF_RADAR_RIU);
		}
		/* set chan to null, so that if this ctxt is relinked to a vif that
		 * don't have channel information, don't use wrong information
		 */
		ctxt->chan_def.chan = NULL;
	}
	vif->ch_index = AICWF_CH_NOT_SET;
}

int aicwf_chanctx_valid(struct aicwf_hw *aicwf_hw, u8 ch_idx)
{
	if (ch_idx >= NX_CHAN_CTXT_CNT ||
	    !aicwf_hw->chanctx_table[ch_idx].chan_def.chan) {
		return 0;
	}

	return 1;
}

static void aicwf_del_csa(struct aicwf_vif *vif)
{
	struct aicwf_csa *csa = vif->ap.csa;

	if (!csa)
		return;

	aicwf_del_bcn(&csa->bcn);
	kfree(csa);
	vif->ap.csa = NULL;
}

static void aicwf_csa_finish(struct work_struct *ws)
{
	struct aicwf_csa *csa = container_of(ws, struct aicwf_csa, work);
	struct aicwf_vif *vif = csa->vif;
	struct aicwf_hw *aicwf_hw = vif->aicwf_hw;
	int error = csa->status;
	u8 *buf, *pos;

	buf = kmalloc(csa->bcn.len, GFP_KERNEL);
	if (!buf)
		return;
	pos = buf;

	memcpy(pos, csa->bcn.head, csa->bcn.head_len);
	pos += csa->bcn.head_len;
	*pos++ = WLAN_EID_TIM;
	*pos++ = 4;
	*pos++ = 0;
	*pos++ = csa->bcn.dtim;
	*pos++ = 0;
	*pos++ = 0;
	if (csa->bcn.tail) {
		memcpy(pos, csa->bcn.tail, csa->bcn.tail_len);
		pos += csa->bcn.tail_len;
	}
	if (csa->bcn.ies)
		memcpy(pos, csa->bcn.ies, csa->bcn.ies_len);

	if (!error) {
		error = aicwf_send_bcn(aicwf_hw, buf, vif->vif_index, csa->bcn.len);
		if (error)
			return;
		error = aicwf_send_bcn_change(aicwf_hw, vif->vif_index, 0, csa->bcn.len,
					      csa->bcn.head_len, csa->bcn.tim_len, NULL);
	}

	if (error) {
		/* cfg80211_stop_iface() is not available on 6.18: skip. */
	} else {
		wiphy_lock(aicwf_hw->wiphy);
		spin_lock_bh(&aicwf_hw->cb_lock);
		aicwf_chanctx_unlink(vif);
		aicwf_chanctx_link(vif, csa->ch_idx, &csa->chandef);
		if (aicwf_hw->cur_chanctx == csa->ch_idx) {
			aicwf_radar_detection_enable_on_cur_channel(aicwf_hw);
			aicwf_txq_vif_start(vif, AICWF_TXQ_STOP_CHAN, aicwf_hw);
		} else {
			aicwf_txq_vif_stop(vif, AICWF_TXQ_STOP_CHAN, aicwf_hw);
		}
		spin_unlock_bh(&aicwf_hw->cb_lock);
		cfg80211_ch_switch_notify(vif->ndev, &csa->chandef, 0);
		wiphy_unlock(aicwf_hw->wiphy);
	}

	aicwf_del_csa(vif);
}

/**
 * aicwf_external_auth_enable - Enable external authentication on a vif
 *
 * @vif: VIF on which external authentication must be enabled
 *
 * External authentication requires to start TXQ for unknown STA in
 * order to send auth frame pusehd by user space.
 * Note: It is assumed that fw is on the correct channel.
 */
void aicwf_external_auth_enable(struct aicwf_vif *vif)
{
	vif->sta.external_auth = true;
	aicwf_txq_unk_vif_init(vif);
	aicwf_txq_start(aicwf_txq_vif_get(vif, NX_UNK_TXQ_TYPE), 0);
}

/**
 * aicwf_external_auth_disable - Disable external authentication on a vif
 *
 * @vif: VIF on which external authentication must be disabled
 */
void aicwf_external_auth_disable(struct aicwf_vif *vif)
{
	if (!vif->sta.external_auth)
		return;

	vif->sta.external_auth = false;
	aicwf_txq_unk_vif_deinit(vif);
}

/**
 * aicwf_update_mesh_power_mode - Recompute the power mode of a mesh VIF
 *
 * @vif: mesh VIF  for which power mode is updated
 *
 * Does nothing if vif is not a mesh point interface.
 * Since firmware doesn't support one power save mode per link select the
 * most "active" power mode among all mesh links.
 * Indeed as soon as we have to be active on one link we might as well be
 * active on all links.
 *
 * If there is no link then the power mode for next peer is used;
 */
void aicwf_update_mesh_power_mode(struct aicwf_vif *vif)
{
	enum nl80211_mesh_power_mode mesh_pm;
	struct aicwf_sta *sta;
	struct mesh_config mesh_conf;
	struct mesh_update_cfm cfm;
	u32 mask;

	if (AICWF_VIF_TYPE(vif) != NL80211_IFTYPE_MESH_POINT)
		return;

	if (list_empty(&vif->ap.sta_list)) {
		mesh_pm = vif->ap.next_mesh_pm;
	} else {
		mesh_pm = NL80211_MESH_POWER_DEEP_SLEEP;
		list_for_each_entry(sta, &vif->ap.sta_list, list) {
			if (sta->valid && sta->mesh_pm < mesh_pm)
				mesh_pm = sta->mesh_pm;
		}
	}

	if (mesh_pm == vif->ap.mesh_pm)
		return;

	mask = BIT(NL80211_MESHCONF_POWER_MODE - 1);
	mesh_conf.power_mode = mesh_pm;
	if (aicwf_send_mesh_update_req(vif->aicwf_hw, vif, mask, &mesh_conf, &cfm) ||
	    cfm.status)
		return;

	vif->ap.mesh_pm = mesh_pm;
}

static const char *const s_conn_state[] = {
	"AICWF_DRV_STATUS_DISCONNECTED",
	"AICWF_DRV_STATUS_DISCONNECTING",
	"AICWF_DRV_STATUS_CONNECTING",
	"AICWF_DRV_STATUS_CONNECTED",
	"AICWF_DRV_STATUS_ROAMING",
};

void aicwf_set_conn_state(atomic_t *drv_conn_state, int state)
{
	if ((int)atomic_read(drv_conn_state) != state) {
		pr_debug("drv_conn_state:%p %s --> %s\n",
			 drv_conn_state,
			 s_conn_state[(int)atomic_read(drv_conn_state)],
			 s_conn_state[state]);
		atomic_set(drv_conn_state, state);
	}
}

/*********************************************************************
 * netdev callbacks
 ********************************************************************/
/*
 * int (*ndo_open)(struct net_device *dev);
 *     This function is called when network device transistions to the up
 *     state.
 *
 * - Start FW if this is the first interface opened
 * - Add interface at fw level
 */
static int aicwf_open(struct net_device *dev)
{
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct aicwf_hw *aicwf_hw = aicwf_vif->aicwf_hw;
	struct mm_add_if_cfm add_if_cfm;
	int error = 0;
	u8 aicwf_rx_gain = 0x0E;
	int err = 0;
	int waiting_counter = 10;

	while (test_bit(AICWF_DEV_STARTED, &aicwf_vif->drv_flags)) {
		msleep(100);
		dev_dbg(&dev->dev, "waiting for aicwf_close\n");
		waiting_counter--;
		if (waiting_counter == 0) {
			dev_err(aicwf_hw->dev, "error waiting for close time out\n");
			break;
		}
	}

	if (READ_ONCE(aicwf_hw->regdom_failed))
		return -EIO;

	// Check if it is the first opened VIF
	if (aicwf_hw->vif_started == 0) {
		error = aicwf_send_me_chan_config_req(aicwf_hw);
		if (error)
			return error;

		// Start the FW
		error = aicwf_send_start(aicwf_hw);
		if (error)
			return error;

		error = aic_chip_set_rx_gain(aicwf_hw, aicwf_rx_gain);
		if (error)
			return error;

		/* Device is now started */
	}

	set_bit(AICWF_DEV_STARTED, &aicwf_vif->drv_flags);
	aicwf_set_conn_state(&aicwf_vif->drv_conn_state, AICWF_DRV_STATUS_DISCONNECTED);
	dev_dbg(&dev->dev, "aicwf_vif->drv_flags:%d\n",
		(int)aicwf_vif->drv_flags);

	if (AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_P2P_CLIENT ||
	    AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_P2P_GO) {
		if (!aicwf_hw->is_p2p_alive &&
		    (aicwf_hw->p2p_dev_vif && !aicwf_hw->p2p_dev_vif->up)) {
			err = aicwf_send_add_if(aicwf_hw,
						aicwf_hw->p2p_dev_vif->wdev.address,
						AICWF_VIF_TYPE(aicwf_hw->p2p_dev_vif),
						false, &add_if_cfm);
			if (err)
				return -EIO;

			if (add_if_cfm.status != 0)
				return -EIO;

			/* Save the index retrieved from LMAC */
			spin_lock_bh(&aicwf_hw->cb_lock);
			aicwf_hw->p2p_dev_vif->vif_index = add_if_cfm.inst_nbr;
			aicwf_hw->p2p_dev_vif->up = true;
			aicwf_hw->vif_started++;
			aicwf_hw->vif_table[add_if_cfm.inst_nbr] = aicwf_hw->p2p_dev_vif;
			spin_unlock_bh(&aicwf_hw->cb_lock);
			aicwf_hw->is_p2p_alive = 1;
#ifndef CONFIG_AIC8800_USE_P2P0
			mod_timer(&aicwf_hw->p2p_alive_timer,
				  jiffies + msecs_to_jiffies(1000));
			atomic_set(&aicwf_hw->p2p_alive_timer_count, 0);
#endif
		}
	}

	if (AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_AP_VLAN) {
		/* For AP_vlan use same fw and drv indexes. We ensure that this index
		 * will not be used by fw for another vif by taking index >=
		 * NX_VIRT_DEV_MAX
		 */
		add_if_cfm.inst_nbr = aicwf_vif->drv_vif_index;
		netif_tx_stop_all_queues(dev);

		/* Save the index retrieved from LMAC */
		spin_lock_bh(&aicwf_hw->cb_lock);
		aicwf_vif->vif_index = add_if_cfm.inst_nbr;
		aicwf_vif->up = true;
		aicwf_hw->vif_started++;
		aicwf_hw->vif_table[add_if_cfm.inst_nbr] = aicwf_vif;
		dev_dbg(&dev->dev, "ap create vif in aicwf_hw->vif_table[%d]\n", aicwf_vif->vif_index);
		spin_unlock_bh(&aicwf_hw->cb_lock);
	} else {
		/* Forward the information to the LMAC,
		 * p2p value not used in FMAC configuration, iftype is sufficient
		 */
		error = aicwf_send_add_if(aicwf_hw, aicwf_vif->wdev.address,
					  AICWF_VIF_TYPE(aicwf_vif), false, &add_if_cfm);
		if (error) {
			dev_dbg(&dev->dev, "add if fail\n");
			return error;
		}

		if (add_if_cfm.status != 0) {
			dev_err(aicwf_hw->dev, "add_if: Status Error(%d)\n", add_if_cfm.status);
			return -EIO;
		}

		/* Save the index retrieved from LMAC */
		spin_lock_bh(&aicwf_hw->cb_lock);
		aicwf_vif->vif_index = add_if_cfm.inst_nbr;
		aicwf_vif->up = true;
		aicwf_hw->vif_started++;
		aicwf_hw->vif_table[add_if_cfm.inst_nbr] = aicwf_vif;
		dev_dbg(&dev->dev, "sta create vif in aicwf_hw->vif_table[%d]\n", aicwf_vif->vif_index);
		spin_unlock_bh(&aicwf_hw->cb_lock);

#ifdef CONFIG_AIC8800_USE_P2P0
		if (aicwf_vif->is_p2p_vif) {
			aicwf_hw->p2p_dev_vif = aicwf_vif;
			aicwf_hw->is_p2p_alive = 1;
		}
#endif
	}

	if (AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_MONITOR) {
		aicwf_hw->monitor_vif = aicwf_vif->vif_index;
		if (aicwf_vif->ch_index != AICWF_CH_NOT_SET) {
			// Configure the monitor channel
			error = aicwf_send_config_monitor_req
				(aicwf_hw,
				 &aicwf_hw->chanctx_table[aicwf_vif->ch_index].chan_def,
				 NULL);
		}
	}

	netif_start_queue(dev);

	return error;
}

bool aicwf_scan_complete(struct aicwf_hw *aicwf_hw, struct wireless_dev *wdev,
			 bool aborted)
{
	struct cfg80211_scan_info info = { .aborted = aborted };
	struct cfg80211_scan_request *request;

	spin_lock_bh(&aicwf_hw->scan_lock);
	request = aicwf_hw->scan_request;
	if (!request || (wdev && request->wdev != wdev)) {
		spin_unlock_bh(&aicwf_hw->scan_lock);
		return false;
	}

	aicwf_hw->scan_request = NULL;
	WRITE_ONCE(aicwf_hw->scanning, 0);
	/* Serialize notification with ndo_stop and release PM before a new scan. */
#ifdef CONFIG_AIC8800_SCHED_SCAN
	if (aicwf_hw->is_sched_scan) {
		if (!aborted)
			cfg80211_sched_scan_results(aicwf_hw->wiphy,
						    aicwf_hw->sched_scan_req->reqid);
		kfree(request);
		aicwf_hw->is_sched_scan = false;
	} else {
#endif
		cfg80211_scan_done(request, &info);
#ifdef CONFIG_AIC8800_SCHED_SCAN
	}
#endif
	aicwf_sdio_scan_activity_put(aicwf_hw);
	spin_unlock_bh(&aicwf_hw->scan_lock);

	return true;
}

static bool aicwf_scan_pending(struct aicwf_hw *aicwf_hw,
			       struct wireless_dev *wdev)
{
	bool pending;

	spin_lock_bh(&aicwf_hw->scan_lock);
	pending = aicwf_hw->scan_request &&
		  aicwf_hw->scan_request->wdev == wdev;
	spin_unlock_bh(&aicwf_hw->scan_lock);

	return pending;
}

/*
 * int (*ndo_stop)(struct net_device *dev);
 *     This function is called when network device transistions to the down
 *     state.
 *
 * - Remove interface at fw level
 * - Reset FW if this is the last interface opened
 */
static int aicwf_close(struct net_device *dev)
{
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct aicwf_hw *aicwf_hw = aicwf_vif->aicwf_hw;
	int ret;
	struct aicwf_bus *bus_if = NULL;
	struct aic_sdio_dev *sdiodev = NULL;
	int waiting_counter = 20;
	int test_counter = 0;

	test_counter = waiting_counter;
	while (atomic_read(&aicwf_vif->drv_conn_state) == (int)AICWF_DRV_STATUS_DISCONNECTING ||
	       atomic_read(&aicwf_vif->drv_conn_state) == (int)AICWF_DRV_STATUS_CONNECTING) {
		dev_dbg(&dev->dev, "wifi is connecting or disconnecting, waiting 200ms for state to stable\n");
		msleep(200);
		test_counter--;
		if (test_counter == 0) {
			dev_err(aicwf_hw->dev, "connecting or disconnecting, not finish\n");
			//WARN_ON(1);
			break;
		}
	}

	netdev_info(dev, "close\n");

	aicwf_radar_cancel_cac(&aicwf_hw->radar);

	/* Abort scan request on the vif */
	if (aicwf_scan_complete(aicwf_hw, &aicwf_vif->wdev, true)) {
		ret = aicwf_send_scanu_cancel_req(aicwf_hw, NULL);
		mdelay(35); // make sure firmware take affect
		if (ret)
			netdev_warn(dev, "scan cancel failed during close: %d\n", ret);
	}

	if (aicwf_hw->roc_elem && aicwf_hw->roc_elem->wdev == &aicwf_vif->wdev) {
		dev_dbg(&dev->dev, "clear roc\n");
		/* Initialize RoC element pointer to NULL, indicate that RoC can be
		 * started
		 */
		kfree(aicwf_hw->roc_elem);
		aicwf_hw->roc_elem = NULL;
	}

	aicwf_vif->up = false;
	dev_dbg(&dev->dev, "aicwf_vif[%d] down\n",
		aicwf_vif->vif_index);

	if (netif_carrier_ok(dev)) {
		if (AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_STATION ||
		    AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_P2P_CLIENT) {
			cfg80211_disconnected(dev, WLAN_REASON_DEAUTH_LEAVING, NULL, 0,
					      true, GFP_ATOMIC);
			netif_tx_stop_all_queues(dev);
			netif_carrier_off(dev);
			usleep_range(1000, 2000);
		} else if (AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_AP_VLAN) {
			netif_carrier_off(dev);
		} else {
			netdev_warn(dev, "ap not stopped when disabling interface\n");
		}
	}

	bus_if = dev_get_drvdata(aicwf_hw->dev);
	if (bus_if)
		sdiodev = bus_if->sdiodev;
	if (sdiodev && sdiodev->bus_if->state != BUS_DOWN_ST) {
		if (AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_STATION ||
		    AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_P2P_CLIENT) {
			test_counter = waiting_counter;
			if (atomic_read(&aicwf_vif->drv_conn_state) ==
			    (int)AICWF_DRV_STATUS_CONNECTED) {
				aicwf_set_conn_state(&aicwf_vif->drv_conn_state,
						     AICWF_DRV_STATUS_DISCONNECTING);
				aicwf_send_sm_disconnect_req(aicwf_hw, aicwf_vif, 3);
				while (atomic_read(&aicwf_vif->drv_conn_state) ==
				       (int)AICWF_DRV_STATUS_DISCONNECTING) {
					dev_dbg(&dev->dev, "wifi is disconnecting, waiting 100ms for state to stable\n");
					msleep(100);
					test_counter--;
					if (test_counter == 0)
						break;
				}
			}
		}
#ifdef CONFIG_AIC8800_USE_P2P0
		if (!aicwf_vif->is_p2p_vif ||
		    (aicwf_vif->is_p2p_vif && aicwf_hw->is_p2p_alive)) {
			if (aicwf_vif->is_p2p_vif)
				aicwf_hw->is_p2p_alive = 0;
#endif
			aicwf_send_remove_if(aicwf_hw, aicwf_vif->vif_index, false);
#ifdef CONFIG_AIC8800_USE_P2P0
		}
#endif
	}
	/* Ensure that we won't process disconnect ind */
	spin_lock_bh(&aicwf_hw->cb_lock);

	aicwf_hw->vif_table[aicwf_vif->vif_index] = NULL;

	aicwf_chanctx_unlink(aicwf_vif);

	if (AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_MONITOR)
		aicwf_hw->monitor_vif = AICWF_INVALID_VIF;

	aicwf_hw->vif_started--;
	spin_unlock_bh(&aicwf_hw->cb_lock);

	if (aicwf_hw->vif_started == 0) {
		/* This also lets both ipc sides remain in sync before resetting */
		if (sdiodev->bus_if->state != BUS_DOWN_ST) {
			ret = aicwf_send_reset(aicwf_hw);
			if (!ret && aicwf_hw->testmode == 0)
				ret = aicwf_send_me_config_req(aicwf_hw);
			if (!ret && !READ_ONCE(aicwf_hw->regdom_failed))
				ret = aicwf_send_me_chan_config_req(aicwf_hw);
			if (ret) {
				WRITE_ONCE(aicwf_hw->regdom_failed, true);
				wiphy_err(aicwf_hw->wiphy,
					  "Failed to restore firmware configuration: %d\n",
					  ret);
			}
		}
	}

	clear_bit(AICWF_DEV_STARTED, &aicwf_vif->drv_flags);
	dev_dbg(&dev->dev, "aicwf_vif->drv_flags:%d\n",
		(int)aicwf_vif->drv_flags);

	return 0;
}

/*
 * struct net_device_stats* (*ndo_get_stats)(struct net_device *dev);
 *	Called when a user wants to get the network device usage
 *	statistics. Drivers must do one of the following:
 *	1. Define @ndo_get_stats64 to fill in a zero-initialised
 *	rtnl_link_stats64 structure passed by the caller.
 *	2. Define @ndo_get_stats to update a net_device_stats structure
 *	(which should normally be dev->stats) and return a pointer to
 *	it. The structure may be changed asynchronously only if each
 *	field is written atomically.
 *	3. Update dev->stats asynchronously and atomically, and define
 *	neither operation.
 */
static struct net_device_stats *aicwf_get_stats(struct net_device *dev)
{
	struct aicwf_vif *vif = netdev_priv(dev);

	return &vif->net_stats;
}

/*
 * u16 (*ndo_select_queue)(struct net_device *dev, struct sk_buff *skb,
 *                         struct net_device *sb_dev);
 *	Called to decide which queue to when device supports multiple
 *	transmit queues.
 */

#ifndef CONFIG_AIC8800_ONE_TXQ
static u16 aicwf_select_queue(struct net_device *dev,
			      struct sk_buff *skb,
			      struct net_device *sb_dev)
{
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);

	return aicwf_select_txq(aicwf_vif, skb);
}
#endif

/*
 * int (*ndo_set_mac_address)(struct net_device *dev, void *addr);
 *	This function  is called when the Media Access Control address
 *	needs to be changed. If this interface is not defined, the
 *	mac address can not be changed.
 */
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY) || defined(CONFIG_AIC8800_SUPPORT_REALTIME_CHANGE_MAC)
static int aicwf_set_mac_address(struct net_device *dev, void *addr)
{
	struct sockaddr *sa = addr;
	int ret = 0;
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);

	dev_dbg(&dev->dev, "enter\n");

	ret = eth_mac_addr(dev, sa);
	dev_dbg(&dev->dev, "set %02X:%02X:%02X:%02X:%02X:%02X\n",
		dev->dev_addr[0], dev->dev_addr[1], dev->dev_addr[2],
		dev->dev_addr[3], dev->dev_addr[4], dev->dev_addr[5]);
	memcpy(aicwf_vif->wdev.address, dev->dev_addr, 6);

	return ret;
}
#endif

static const struct net_device_ops aicwf_netdev_ops = {
	.ndo_open = aicwf_open,
	.ndo_stop = aicwf_close,
	.ndo_start_xmit = aicwf_start_xmit,
	.ndo_get_stats = aicwf_get_stats,
#ifndef CONFIG_AIC8800_ONE_TXQ
	.ndo_select_queue = aicwf_select_queue,
#endif
#ifdef CONFIG_AIC8800_SUPPORT_REALTIME_CHANGE_MAC
	.ndo_set_mac_address = aicwf_set_mac_address
#endif
	/* unused interface */
	//    .ndo_set_features = aicwf_set_features,
	//    .ndo_set_rx_mode != aicwf_set_multicast_list,
};

#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
static const struct net_device_ops aicwf_netdev_monitor_ops = {
	.ndo_open = aicwf_open,
	.ndo_stop = aicwf_close,
	.ndo_get_stats = aicwf_get_stats,
	.ndo_set_mac_address = aicwf_set_mac_address,
};
#endif

static void aicwf_netdev_setup(struct net_device *dev)
{
	ether_setup(dev);
	dev->priv_flags &= ~IFF_TX_SKB_SHARING;
	dev->netdev_ops = &aicwf_netdev_ops;
	dev->needs_free_netdev = true;
	dev->watchdog_timeo = AICWF_TX_LIFETIME_MS;

	dev->needed_headroom = sizeof(struct aicwf_txhdr) + AICWF_SWTXHDR_ALIGN_SZ;
#ifdef CONFIG_AICWF_AMSDUS_TX
	dev->needed_headroom =
		max(dev->needed_headroom,
		    (unsigned short)(sizeof(struct aicwf_amsdu_txhdr) +
				     sizeof(struct ethhdr) + 4 +
				     sizeof(rfc1042_header) + 2));
#endif /* CONFIG_AICWF_AMSDUS_TX */

	dev->hw_features = 0;
}

/*********************************************************************
 * Cfg80211 callbacks (and helper)
 *********************************************************************/
static struct aicwf_vif *aicwf_interface_add(struct aicwf_hw *aicwf_hw,
					     const char *name,
					     unsigned char name_assign_type,
					     enum nl80211_iftype type,
					     struct vif_params *params)
{
	struct net_device *ndev;
	struct aicwf_vif *vif;
	int min_idx, max_idx;
	int vif_idx = -1;
	int i;

	if (IS_ENABLED(CONFIG_AIC8800_STA_ONLY) &&
	    type != NL80211_IFTYPE_STATION)
		return NULL;

#ifndef CONFIG_AIC8800_ONE_TXQ
	int nx_nb_ndev_txq = NX_NB_NDEV_TXQ;

	if (aicwf_hw->chip_ops->is_old_ic)
		nx_nb_ndev_txq = NX_NB_NDEV_TXQ_FOR_OLD_IC;
#endif

	dev_dbg(aicwf_hw->dev, "%s, %d\n", name, type);
	// Look for an available VIF

#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	if (type == NL80211_IFTYPE_AP_VLAN) {
		min_idx = NX_VIRT_DEV_MAX;
		max_idx = NX_VIRT_DEV_MAX + NX_REMOTE_STA_MAX;
	} else {
#endif
		min_idx = 0;
		max_idx = NX_VIRT_DEV_MAX;

#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	}
#endif

	for (i = min_idx; i < max_idx; i++) {
		if (aicwf_hw->avail_idx_map & BIT(i)) {
			vif_idx = i;
			break;
		}
	}
	if (vif_idx < 0)
		return NULL;

#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY) && !defined(CONFIG_AICWF_MON_DATA)
	list_for_each_entry(vif, &aicwf_hw->vifs, list) {
		// Check if monitor interface already exists or type is monitor
		if (AICWF_VIF_TYPE(vif) == NL80211_IFTYPE_MONITOR ||
		    type == NL80211_IFTYPE_MONITOR) {
			wiphy_err(aicwf_hw->wiphy,
				  "Monitor+Data interface support (MON_DATA) disabled\n");
			return NULL;
		}
	}
#endif

#ifndef CONFIG_AIC8800_ONE_TXQ
	ndev = alloc_netdev_mqs(sizeof(*vif), name, name_assign_type,
				aicwf_netdev_setup, nx_nb_ndev_txq, 1);
#else
	ndev = alloc_netdev_mqs(sizeof(*vif), name, name_assign_type,
				aicwf_netdev_setup, 1, 1);
#endif

	if (!ndev)
		return NULL;

	vif = netdev_priv(ndev);
	vif->key_has_add = 0;
	ndev->ieee80211_ptr = &vif->wdev;
	vif->wdev.wiphy = aicwf_hw->wiphy;
	vif->aicwf_hw = aicwf_hw;
	vif->ndev = ndev;
	vif->drv_vif_index = vif_idx;
	SET_NETDEV_DEV(ndev, wiphy_dev(vif->wdev.wiphy));
	vif->wdev.netdev = ndev;
	vif->wdev.iftype = type;
	vif->up = false;
	vif->ch_index = AICWF_CH_NOT_SET;
	memset(&vif->net_stats, 0, sizeof(vif->net_stats));
	vif->is_p2p_vif = 0;

	switch (type) {
	case NL80211_IFTYPE_STATION:
		vif->sta.ap = NULL;
		vif->sta.tdls_sta = NULL;
		vif->sta.external_auth = false;
		break;
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	case NL80211_IFTYPE_P2P_CLIENT:
		vif->sta.ap = NULL;
		vif->sta.tdls_sta = NULL;
		vif->sta.external_auth = false;
		vif->is_p2p_vif = 1;
		break;
	case NL80211_IFTYPE_MESH_POINT:
		INIT_LIST_HEAD(&vif->ap.mpath_list);
		INIT_LIST_HEAD(&vif->ap.proxy_list);
		vif->ap.create_path = false;
		vif->ap.generation = 0;
		vif->ap.mesh_pm = NL80211_MESH_POWER_ACTIVE;
		vif->ap.next_mesh_pm = NL80211_MESH_POWER_ACTIVE;
		fallthrough;
		// no break
	case NL80211_IFTYPE_AP:
		INIT_LIST_HEAD(&vif->ap.sta_list);
		memset(&vif->ap.bcn, 0, sizeof(vif->ap.bcn));
		break;
	case NL80211_IFTYPE_P2P_GO:
		INIT_LIST_HEAD(&vif->ap.sta_list);
		memset(&vif->ap.bcn, 0, sizeof(vif->ap.bcn));
		vif->is_p2p_vif = 1;
		break;
	case NL80211_IFTYPE_AP_VLAN: {
		struct aicwf_vif *master_vif;
		bool found = false;

		list_for_each_entry(master_vif, &aicwf_hw->vifs, list) {
			if (AICWF_VIF_TYPE(master_vif) == NL80211_IFTYPE_AP &&
			    !(!memcmp(master_vif->ndev->dev_addr, params->macaddr,
				      ETH_ALEN))) {
				found = true;
				break;
			}
		}

		if (!found)
			goto err;

		vif->ap_vlan.master = master_vif;
		vif->ap_vlan.sta_4a = NULL;
		break;
	}
	case NL80211_IFTYPE_MONITOR:
		ndev->type = ARPHRD_IEEE80211_RADIOTAP;
		ndev->netdev_ops = &aicwf_netdev_monitor_ops;
		break;
#endif
	default:
		break;
	}

#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	if (type == NL80211_IFTYPE_AP_VLAN) {
		memcpy((void *)ndev->dev_addr, (const void *)params->macaddr, ETH_ALEN);
		memcpy((void *)vif->wdev.address, (const void *)params->macaddr,
		       ETH_ALEN);
	} else {
#endif
		unsigned char mac_addr[6];

		memcpy(mac_addr, aicwf_hw->wiphy->perm_addr, ETH_ALEN);
		mac_addr[5] ^= vif_idx;
		eth_hw_addr_set(ndev, mac_addr);
		memcpy(vif->wdev.address, mac_addr, ETH_ALEN);

#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	}
#endif

	dev_dbg(aicwf_hw->dev, "interface add:%x %x %x %x %x %x\n", vif->wdev.address[0],
		vif->wdev.address[1], vif->wdev.address[2], vif->wdev.address[3],
		vif->wdev.address[4], vif->wdev.address[5]);

	if (params) {
		vif->use_4addr = params->use_4addr;
		ndev->ieee80211_ptr->use_4addr = params->use_4addr;
	} else {
		vif->use_4addr = false;
	}
	if (cfg80211_register_netdevice(ndev))
		goto err;

	spin_lock_bh(&aicwf_hw->cb_lock);
	list_add_tail(&vif->list, &aicwf_hw->vifs);
	spin_unlock_bh(&aicwf_hw->cb_lock);
	aicwf_hw->avail_idx_map &= ~BIT(vif_idx);

	return vif;

err:
	free_netdev(ndev);
	return NULL;
}

void aicwf_p2p_alive_timeout(struct timer_list *t)
{
	struct aicwf_hw *aicwf_hw;
	struct aicwf_vif *aicwf_vif;
	struct aicwf_vif *aicwf_vif1, *tmp;
	u8 p2p = 0;

	//aicwf_hw = from_timer(aicwf_hw, t, p2p_alive_timer);
	aicwf_hw = timer_container_of(aicwf_hw, t, p2p_alive_timer);
	aicwf_vif = aicwf_hw->p2p_dev_vif;

	list_for_each_entry_safe(aicwf_vif1, tmp, &aicwf_hw->vifs, list) {
		if ((aicwf_hw->avail_idx_map & BIT(aicwf_vif1->drv_vif_index)) == 0) {
			switch (AICWF_VIF_TYPE(aicwf_vif1)) {
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
			case NL80211_IFTYPE_P2P_CLIENT:
			case NL80211_IFTYPE_P2P_GO:
				aicwf_hw->is_p2p_alive = 1;
				p2p = 1;
				break;
#endif
			default:
				break;
			}
		}
	}

	if (p2p)
		atomic_set(&aicwf_hw->p2p_alive_timer_count, 0);
	else
		atomic_inc(&aicwf_hw->p2p_alive_timer_count);

	if (atomic_read(&aicwf_hw->p2p_alive_timer_count) < P2P_ALIVE_TIME_COUNT) {
		mod_timer(&aicwf_hw->p2p_alive_timer,
			  jiffies + msecs_to_jiffies(P2P_ALIVE_TIME_MS));
		return;
	}
	atomic_set(&aicwf_hw->p2p_alive_timer_count, 0);

	aicwf_hw->is_p2p_alive = 0;
	if (aicwf_vif->up) {
		aicwf_send_remove_if(aicwf_hw, aicwf_vif->vif_index, true);

		/* Ensure that we won't process disconnect ind */
		spin_lock_bh(&aicwf_hw->cb_lock);

		aicwf_vif->up = false;
		aicwf_hw->vif_table[aicwf_vif->vif_index] = NULL;
		pr_debug("aicwf_vif[%d] down\n",
			 aicwf_vif->vif_index);
		aicwf_hw->vif_started--;
		spin_unlock_bh(&aicwf_hw->cb_lock);
	}
}

/*********************************************************************
 * Cfg80211 callbacks (and helper)
 *********************************************************************/
static struct wireless_dev *
aicwf_virtual_interface_add(struct aicwf_hw *aicwf_hw, const char *name,
			    unsigned char name_assign_type,
			    enum nl80211_iftype type, struct vif_params *params)
{
	struct wireless_dev *wdev = NULL;
	struct aicwf_vif *vif;
	int min_idx, max_idx;
	int vif_idx = -1;
	int i;

	pr_debug("%d, %s\n", type, name);

	if (type == NL80211_IFTYPE_AP_VLAN) {
		min_idx = NX_VIRT_DEV_MAX;
		max_idx = NX_VIRT_DEV_MAX + NX_REMOTE_STA_MAX;
	} else {
		min_idx = 0;
		max_idx = NX_VIRT_DEV_MAX;
	}

	for (i = min_idx; i < max_idx; i++) {
		if (aicwf_hw->avail_idx_map & BIT(i)) {
			vif_idx = i;
			break;
		}
	}

	if (vif_idx < 0) {
		pr_debug("virtual_interface_add %s fail\n", name);
		return NULL;
	}

	vif = kzalloc_obj(*vif, GFP_KERNEL);
	if (unlikely(!vif)) {
		pr_debug("could not allocate wireless device\n");
		return NULL;
	}
	wdev = &vif->wdev;
	wdev->wiphy = aicwf_hw->wiphy;
	wdev->iftype = type;

	pr_debug("ifname=%s, wdev=%p, vif_idx=%d\n", name,
		 wdev, vif_idx);

#ifndef CONFIG_AIC8800_USE_P2P0
	vif->is_p2p_vif = 1;
	vif->aicwf_hw = aicwf_hw;
	vif->vif_index = vif_idx;
	vif->wdev.wiphy = aicwf_hw->wiphy;
	vif->drv_vif_index = vif_idx;
	vif->up = false;
	vif->ch_index = AICWF_CH_NOT_SET;
	memset(&vif->net_stats, 0, sizeof(vif->net_stats));
	vif->use_4addr = false;

	spin_lock_bh(&aicwf_hw->cb_lock);
	list_add_tail(&vif->list, &aicwf_hw->vifs);
	spin_unlock_bh(&aicwf_hw->cb_lock);

	if (aicwf_hw->is_p2p_alive == 0) {
		aicwf_hw->is_p2p_alive = 0;
		aicwf_hw->is_p2p_connected = 0;
		aicwf_hw->p2p_dev_vif = vif;
		atomic_set(&aicwf_hw->p2p_alive_timer_count, 0);
	}
#endif
	aicwf_hw->avail_idx_map &= ~BIT(vif_idx);

	memcpy(vif->wdev.address, aicwf_hw->wiphy->perm_addr, ETH_ALEN);
	vif->wdev.address[5] ^= vif_idx;
	pr_debug("p2p dev addr=%x %x %x %x %x %x\n", vif->wdev.address[0],
		 vif->wdev.address[1], vif->wdev.address[2], vif->wdev.address[3],
		 vif->wdev.address[4], vif->wdev.address[5]);

	return wdev;
}

/*
 * @brief Retrieve the aicwf_sta object allocated for a given MAC address
 * and a given role.
 */
static struct aicwf_sta *aicwf_retrieve_sta(struct aicwf_hw *aicwf_hw,
					    struct aicwf_vif *aicwf_vif, u8 *addr,
					    __le16 fc, bool ap)
{
	if (ap) {
		/* only deauth, disassoc and action are bufferable MMPDUs */
		bool bufferable = ieee80211_is_deauth(fc) ||
				  ieee80211_is_disassoc(fc) ||
				  ieee80211_is_action(fc);

		/* Check if the packet is bufferable or not */
		if (bufferable) {
			/* Check if address is a broadcast or a multicast address */
			if (is_broadcast_ether_addr(addr) ||
			    is_multicast_ether_addr(addr)) {
				/* Returned STA pointer */
				struct aicwf_sta *aicwf_sta =
					&aicwf_hw->sta_table[aicwf_vif->ap.bcmc_index];

				if (aicwf_sta->valid)
					return aicwf_sta;
			} else {
				/* Returned STA pointer */
				struct aicwf_sta *aicwf_sta;

				/* Go through list of STAs linked with the provided VIF */
				spin_lock_bh(&aicwf_vif->aicwf_hw->cb_lock);
				list_for_each_entry(aicwf_sta, &aicwf_vif->ap.sta_list, list) {
					if (aicwf_sta->valid &&
					    ether_addr_equal(aicwf_sta->mac_addr, addr)) {
						/* Return the found STA */
						spin_unlock_bh(&aicwf_vif->aicwf_hw->cb_lock);
						return aicwf_sta;
					}
				}
				spin_unlock_bh(&aicwf_vif->aicwf_hw->cb_lock);
			}
		}
	} else {
		return aicwf_vif->sta.ap;
	}

	return NULL;
}

/*
 * @add_virtual_intf: create a new virtual interface with the given name,
 *	must set the struct wireless_dev's iftype. Beware: You must create
 *	the new netdev in the wiphy's network namespace! Returns the struct
 *	wireless_dev, or an ERR_PTR. For P2P device wdevs, the driver must
 *	also set the address member in the wdev.
 */
static struct wireless_dev *
aicwf_cfg80211_add_iface(struct wiphy *wiphy, const char *name,
			 unsigned char name_assign_type,
			 enum nl80211_iftype type, struct vif_params *params)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct wireless_dev *wdev;

	if (IS_ENABLED(CONFIG_AIC8800_STA_ONLY) &&
	    type != NL80211_IFTYPE_STATION)
		return ERR_PTR(-EOPNOTSUPP);

	if (type != NL80211_IFTYPE_P2P_DEVICE) {
		struct aicwf_vif *vif =
			aicwf_interface_add(aicwf_hw, name, name_assign_type, type, params);
		if (!vif)
			return ERR_PTR(-EINVAL);
		return &vif->wdev;
	}
	wdev = aicwf_virtual_interface_add(aicwf_hw, name, name_assign_type, type,
					   params);
	if (!wdev)
		return ERR_PTR(-EINVAL);
	return wdev;
}

/*
 * @del_virtual_intf: remove the virtual interface
 */
static int aicwf_cfg80211_del_iface(struct wiphy *wiphy,
				    struct wireless_dev *wdev)
{
	struct net_device *dev = wdev->netdev;
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = container_of(wdev, struct aicwf_vif, wdev);

	dev_dbg(&wiphy->dev, "del_iface: %p, %x\n", wdev, wdev->address[5]);

	if (!dev || !aicwf_vif->ndev) {
		cfg80211_unregister_wdev(wdev);
		spin_lock_bh(&aicwf_hw->cb_lock);
		list_del(&aicwf_vif->list);
		spin_unlock_bh(&aicwf_hw->cb_lock);
		aicwf_hw->avail_idx_map |= BIT(aicwf_vif->drv_vif_index);
		aicwf_vif->ndev = NULL;
		kfree(aicwf_vif);
		return 0;
	}

	netdev_info(dev, "remove interface\n");

	if (dev->reg_state == NETREG_REGISTERED) {
		/* Will call aicwf_close if interface is UP */
		cfg80211_unregister_netdevice(dev);
	}

	spin_lock_bh(&aicwf_hw->cb_lock);
	list_del(&aicwf_vif->list);
	spin_unlock_bh(&aicwf_hw->cb_lock);
	aicwf_hw->avail_idx_map |= BIT(aicwf_vif->drv_vif_index);
	aicwf_vif->ndev = NULL;

	/* Clear the priv in adapter */
	dev->ieee80211_ptr = NULL;

	return 0;
}

/*
 * @change_virtual_intf: change type/configuration of virtual interface,
 *	keep the struct wireless_dev's iftype updated.
 */
static int aicwf_cfg80211_change_iface(struct wiphy *wiphy,
				       struct net_device *dev,
				       enum nl80211_iftype type,
				       struct vif_params *params)
{
#ifndef CONFIG_AICWF_MON_DATA
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
#endif
	struct aicwf_vif *vif = netdev_priv(dev);
	struct mm_add_if_cfm add_if_cfm;
	bool p2p = false;
	int ret;

	dev_dbg(&wiphy->dev, "change_if: %d to %d, %d, %d", vif->wdev.iftype, type,
		NL80211_IFTYPE_P2P_CLIENT, NL80211_IFTYPE_STATION);

	if (IS_ENABLED(CONFIG_AIC8800_STA_ONLY) &&
	    type != NL80211_IFTYPE_STATION)
		return -EOPNOTSUPP;

#ifndef CONFIG_AICWF_MON_DATA
	if (type == NL80211_IFTYPE_MONITOR &&
	    AICWF_VIF_TYPE(vif) != NL80211_IFTYPE_MONITOR) {
		struct aicwf_vif *vif_el;

		list_for_each_entry(vif_el, &aicwf_hw->vifs, list) {
			// Check if data interface already exists
			if (vif_el != vif &&
			    AICWF_VIF_TYPE(vif) != NL80211_IFTYPE_MONITOR) {
				wiphy_err(aicwf_hw->wiphy,
					  "Monitor+Data interface support (MON_DATA) disabled\n");
				return -EIO;
			}
		}
	}
#endif

	// Reset to default case (i.e. not monitor)
	dev->type = ARPHRD_ETHER;
	dev->netdev_ops = &aicwf_netdev_ops;

	switch (type) {
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	case NL80211_IFTYPE_P2P_CLIENT:
#endif
	case NL80211_IFTYPE_STATION:
		vif->sta.ap = NULL;
		vif->sta.tdls_sta = NULL;
		vif->sta.external_auth = false;
		break;
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	case NL80211_IFTYPE_MESH_POINT:
		INIT_LIST_HEAD(&vif->ap.mpath_list);
		INIT_LIST_HEAD(&vif->ap.proxy_list);
		vif->ap.create_path = false;
		vif->ap.generation = 0;
		fallthrough;
		// no break
	case NL80211_IFTYPE_AP:
	case NL80211_IFTYPE_P2P_GO:
		INIT_LIST_HEAD(&vif->ap.sta_list);
		memset(&vif->ap.bcn, 0, sizeof(vif->ap.bcn));
		break;
	case NL80211_IFTYPE_AP_VLAN:
		return -EPERM;
	case NL80211_IFTYPE_MONITOR:
		dev->type = ARPHRD_IEEE80211_RADIOTAP;
		dev->netdev_ops = &aicwf_netdev_monitor_ops;
		break;
#endif
	default:
		break;
	}

	vif->wdev.iftype = type;
	if (params->use_4addr != -1)
		vif->use_4addr = params->use_4addr;
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	if (type == NL80211_IFTYPE_P2P_CLIENT || type == NL80211_IFTYPE_P2P_GO)
		p2p = true;
#endif

	if (vif->up) {
		/* Abort scan request on the vif */
		if (aicwf_scan_pending(vif->aicwf_hw, &vif->wdev)) {
			ret = aicwf_send_scanu_cancel_req(vif->aicwf_hw, NULL);
			if (ret) {
				dev_err(&wiphy->dev, "scanu_cancel fail\n");
				return ret;
			}
		}
		ret = aicwf_send_remove_if(vif->aicwf_hw, vif->vif_index, false);
		if (ret) {
			dev_dbg(&wiphy->dev, "remove_if fail\n");
			return ret;
		}
		vif->aicwf_hw->vif_table[vif->vif_index] = NULL;
		dev_dbg(&wiphy->dev, "change_if from %d\n", vif->vif_index);
		ret = aicwf_send_add_if(vif->aicwf_hw, vif->wdev.address,
					AICWF_VIF_TYPE(vif), p2p, &add_if_cfm);
		if (ret) {
			dev_dbg(&wiphy->dev, "add if fail\n");
			return ret;
		}
		if (add_if_cfm.status != 0) {
			dev_dbg(&wiphy->dev, "add if status fail\n");
			return -EIO;
		}

		dev_dbg(&wiphy->dev, "change_if to %d\n", add_if_cfm.inst_nbr);
		/* Save the index retrieved from LMAC */
		spin_lock_bh(&vif->aicwf_hw->cb_lock);
		vif->vif_index = add_if_cfm.inst_nbr;
		vif->aicwf_hw->vif_table[add_if_cfm.inst_nbr] = vif;
		spin_unlock_bh(&vif->aicwf_hw->cb_lock);
	}

	return 0;
}

static int __maybe_unused aicwf_cfgp2p_start_p2p_device(struct wiphy *wiphy,
							struct wireless_dev *wdev)
{
	int ret = 0;

	// do nothing
	dev_dbg(&wiphy->dev, "p2P interface started\n");

	return ret;
}

static void __maybe_unused aicwf_cfgp2p_stop_p2p_device(struct wiphy *wiphy,
							struct wireless_dev *wdev)
{
	int ret = 0;
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = container_of(wdev, struct aicwf_vif, wdev);
	/* Abort scan request on the vif */
	if (aicwf_scan_complete(aicwf_hw, &aicwf_vif->wdev, true)) {
		ret = aicwf_send_scanu_cancel_req(aicwf_hw, NULL);
		if (ret)
			dev_dbg(&wiphy->dev, "scanu_cancel fail\n");
	}

	if (aicwf_vif == aicwf_hw->p2p_dev_vif) {
		aicwf_hw->is_p2p_alive = 0;
		if (timer_pending(&aicwf_hw->p2p_alive_timer))
			//del_timer_sync(&aicwf_hw->p2p_alive_timer);
			timer_delete_sync(&aicwf_hw->p2p_alive_timer);

		if (aicwf_vif->up) {
			aicwf_send_remove_if(aicwf_hw, aicwf_vif->vif_index, true);
			/* Ensure that we won't process disconnect ind */
			spin_lock_bh(&aicwf_hw->cb_lock);
			aicwf_vif->up = false;
			aicwf_hw->vif_table[aicwf_vif->vif_index] = NULL;
			dev_dbg(&wiphy->dev, "aicwf_vif[%d] down\n",
				aicwf_vif->vif_index);
			aicwf_hw->vif_started--;
			spin_unlock_bh(&aicwf_hw->cb_lock);
		}
	}
	dev_dbg(&wiphy->dev, "exit. P2P interface stopped\n");
}

/*
 * @scan: Request to do a scan. If returning zero, the scan request is given
 *	the driver, and will be valid until passed to cfg80211_scan_done().
 *	For scan results, call cfg80211_inform_bss(); you can call this outside
 *	the scan/scan_done bracket too.
 */
static int aicwf_scan(struct wiphy *wiphy,
		      struct cfg80211_scan_request *request, bool sched_scan)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif =
		container_of(request->wdev, struct aicwf_vif, wdev);
	int error;

	if (aicwf_hw->testmode)
		return -EBUSY;

	if ((int)atomic_read(&aicwf_vif->drv_conn_state) == (int)AICWF_DRV_STATUS_CONNECTING) {
		dev_err(&wiphy->dev, "wifi is connecting, return it\n");
		return -EBUSY;
	}

	if ((AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_STATION ||
	     AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_P2P_CLIENT) &&
	    aicwf_vif->sta.external_auth) {
		dev_err(&wiphy->dev, "scan about: external auth\n");
		return -EBUSY;
	}

	spin_lock_bh(&aicwf_hw->scan_lock);
	if (aicwf_hw->scan_request || !aicwf_sdio_scan_activity_get(aicwf_hw)) {
		spin_unlock_bh(&aicwf_hw->scan_lock);
		return -EBUSY;
	}

	aicwf_hw->scan_request = request;
	WRITE_ONCE(aicwf_hw->scanning, 1);
#ifdef CONFIG_AIC8800_SCHED_SCAN
	aicwf_hw->is_sched_scan = sched_scan;
#endif
	spin_unlock_bh(&aicwf_hw->scan_lock);

	error = aicwf_send_scanu_req(aicwf_hw, aicwf_vif, request);
	if (error) {
		spin_lock_bh(&aicwf_hw->scan_lock);
		if (aicwf_hw->scan_request == request) {
			aicwf_hw->scan_request = NULL;
			WRITE_ONCE(aicwf_hw->scanning, 0);
#ifdef CONFIG_AIC8800_SCHED_SCAN
			aicwf_hw->is_sched_scan = false;
#endif
			aicwf_sdio_scan_activity_put(aicwf_hw);
		} else {
			/* A completion already accepted this request; do not reject it. */
			error = 0;
		}
		spin_unlock_bh(&aicwf_hw->scan_lock);
		return error;
	}

	return 0;
}

static int aicwf_cfg80211_scan(struct wiphy *wiphy,
			       struct cfg80211_scan_request *request)
{
	return aicwf_scan(wiphy, request, false);
}

/*
 * @add_key: add a key with the given parameters. @mac_addr will be %NULL
 *	when adding a group key.
 */
static int aicwf_cfg80211_add_key(struct wiphy *wiphy, struct wireless_dev *wdev,
				  int link_id,
				  u8 key_index, enum nl80211_key_type type,
				  const u8 *mac_addr, struct key_params *params)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *vif = container_of(wdev, struct aicwf_vif, wdev);
	int i, error = 0;
	struct mm_key_add_cfm key_add_cfm;
	u8 cipher = 0;
	struct aicwf_sta *sta = NULL;
	struct aicwf_key *aicwf_key;

	if (mac_addr) {
		sta = aicwf_get_sta(aicwf_hw, mac_addr);
		if (!sta)
			return -EINVAL;
		aicwf_key = &sta->key;
		if (vif->wdev.iftype == NL80211_IFTYPE_STATION ||
		    vif->wdev.iftype == NL80211_IFTYPE_P2P_CLIENT)
			vif->sta.paired_cipher_type = params->cipher;
	} else {
		aicwf_key = &vif->key[key_index];
		vif->key_has_add = 1;
		if (vif->wdev.iftype == NL80211_IFTYPE_STATION ||
		    vif->wdev.iftype == NL80211_IFTYPE_P2P_CLIENT)
			vif->sta.group_cipher_type = params->cipher;
	}

	/* Retrieve the cipher suite selector */
	switch (params->cipher) {
	case WLAN_CIPHER_SUITE_WEP40:
		cipher = MAC_CIPHER_WEP40;
		break;
	case WLAN_CIPHER_SUITE_WEP104:
		cipher = MAC_CIPHER_WEP104;
		break;
	case WLAN_CIPHER_SUITE_TKIP:
		cipher = MAC_CIPHER_TKIP;
		break;
	case WLAN_CIPHER_SUITE_CCMP:
		cipher = MAC_CIPHER_CCMP;
		break;
	case WLAN_CIPHER_SUITE_AES_CMAC:
		cipher = MAC_CIPHER_BIP_CMAC_128;
		break;
	case WLAN_CIPHER_SUITE_SMS4: {
		// Need to reverse key order
		u8 tmp, *key = (u8 *)params->key;

		cipher = MAC_CIPHER_WPI_SMS4;
		for (i = 0; i < WPI_SUBKEY_LEN / 2; i++) {
			tmp = key[i];
			key[i] = key[WPI_SUBKEY_LEN - 1 - i];
			key[WPI_SUBKEY_LEN - 1 - i] = tmp;
		}
		for (i = 0; i < WPI_SUBKEY_LEN / 2; i++) {
			tmp = key[i + WPI_SUBKEY_LEN];
			key[i + WPI_SUBKEY_LEN] = key[WPI_KEY_LEN - 1 - i];
			key[WPI_KEY_LEN - 1 - i] = tmp;
		}
		break;
	}
	default:
		return -EINVAL;
	}

	vif->key_flag = false;
	error = aicwf_send_key_add(aicwf_hw, vif->vif_index,
				   (sta ? sta->sta_idx : 0xFF),
				   type == NL80211_KEYTYPE_PAIRWISE,
				   (u8 *)params->key, params->key_len,
				   key_index, cipher, &key_add_cfm);
	if (error)
		return error;

	if (key_add_cfm.status != 0) {
		dev_err(&wiphy->dev, "key_add: Status Error(%d)\n", key_add_cfm.status);
		return -EIO;
	}

	/* Save the index retrieved from LMAC */
	aicwf_key->hw_idx = key_add_cfm.hw_key_idx;

	return 0;
}

/*
 * @get_key: get information about the key with the given parameters.
 *	@mac_addr will be %NULL when requesting information for a group
 *	key. All pointers given to the @callback function need not be valid
 *	after it returns. This function should return an error if it is
 *	not possible to retrieve the key, -ENOENT if it doesn't exist.
 *
 */
static int aicwf_cfg80211_get_key(struct wiphy *wiphy, struct wireless_dev *wdev,
				  int link_id,
				  u8 key_index, enum nl80211_key_type type,
				  const u8 *mac_addr, void *cookie,
				  void (*callback)(void *cookie, struct key_params *))
{
	return -1;
}

/*
 * @del_key: remove a key given the @mac_addr (%NULL for a group key)
 *	and @key_index, return -ENOENT if the key doesn't exist.
 */
static int aicwf_cfg80211_del_key(struct wiphy *wiphy, struct wireless_dev *wdev,
				  int link_id,
				  u8 key_index, enum nl80211_key_type type,
				  const u8 *mac_addr)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *vif = container_of(wdev, struct aicwf_vif, wdev);
	int error;
	struct aicwf_sta *sta = NULL;
	struct aicwf_key *aicwf_key;

	if (!vif->key_flag && vif->wdev.iftype == NL80211_IFTYPE_STATION)
		return 0;

	if (mac_addr) {
		sta = aicwf_get_sta(aicwf_hw, mac_addr);
		if (!sta)
			return -EINVAL;
		aicwf_key = &sta->key;
		if (vif->wdev.iftype == NL80211_IFTYPE_STATION ||
		    vif->wdev.iftype == NL80211_IFTYPE_P2P_CLIENT)
			vif->sta.paired_cipher_type = 0xff;
	} else {
		aicwf_key = &vif->key[key_index];
		vif->key_has_add = 0;
		if (vif->wdev.iftype == NL80211_IFTYPE_STATION ||
		    vif->wdev.iftype == NL80211_IFTYPE_P2P_CLIENT)
			vif->sta.group_cipher_type = 0xff;
	}

	error = aicwf_send_key_del(aicwf_hw, aicwf_key->hw_idx);

	aicwf_key->hw_idx = 0;
	return error;
}

/*
 * @set_default_key: set the default key on an interface
 */
static int aicwf_cfg80211_set_default_key(struct wiphy *wiphy,
					  struct net_device *netdev,
					  int link_id,
					  u8 key_index, bool unicast,
					  bool multicast)
{
	return 0;
}

/*
 * @set_default_mgmt_key: set the default management frame key on an interface
 */
static int aicwf_cfg80211_set_default_mgmt_key(struct wiphy *wiphy,
					       struct wireless_dev *wdev,
					       int link_id,
					       u8 key_index)
{
	return 0;
}

/*
 * @connect: Connect to the ESS with the specified parameters. When connected,
 *	call cfg80211_connect_result() with status code %WLAN_STATUS_SUCCESS.
 *	If the connection fails for some reason, call cfg80211_connect_result()
 *	with the status from the AP.
 *	(invoked with the wireless_dev mutex held)
 */
static int aicwf_cfg80211_connect(struct wiphy *wiphy, struct net_device *dev,
				  struct cfg80211_connect_params *sme)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct sm_connect_cfm sm_connect_cfm;
	int error = 0;
	int is_wep = (sme->crypto.cipher_group == WLAN_CIPHER_SUITE_WEP40 ||
		      sme->crypto.cipher_group == WLAN_CIPHER_SUITE_WEP104 ||
		      sme->crypto.ciphers_pairwise[0] == WLAN_CIPHER_SUITE_WEP40 ||
		      sme->crypto.ciphers_pairwise[0] == WLAN_CIPHER_SUITE_WEP104);

	if ((int)atomic_read(&aicwf_vif->drv_conn_state) == (int)AICWF_DRV_STATUS_CONNECTED) {
		dev_dbg(&wiphy->dev, "this connection is roam\n");
		aicwf_vif->sta.is_roam = true;
	} else {
		aicwf_vif->sta.is_roam = false;
	}

	if ((int)atomic_read(&aicwf_vif->drv_conn_state) == (int)AICWF_DRV_STATUS_DISCONNECTING ||
	    (int)atomic_read(&aicwf_vif->drv_conn_state) == (int)AICWF_DRV_STATUS_CONNECTING) {
		dev_err(&wiphy->dev, "driver is disconnecting or connecting ,return it\n");
		return 0;
	}

	if (aicwf_vif->sta.is_roam)
		aicwf_set_conn_state(&aicwf_vif->drv_conn_state, (int)AICWF_DRV_STATUS_ROAMING);
	else
		aicwf_set_conn_state(&aicwf_vif->drv_conn_state, (int)AICWF_DRV_STATUS_CONNECTING);

	if (is_wep) {
		if (sme->auth_type == NL80211_AUTHTYPE_AUTOMATIC) {
			if (aicwf_vif->wep_enabled && aicwf_vif->wep_auth_err) {
				if (aicwf_vif->last_auth_type == NL80211_AUTHTYPE_SHARED_KEY)
					sme->auth_type = NL80211_AUTHTYPE_OPEN_SYSTEM;
				else
					sme->auth_type = NL80211_AUTHTYPE_SHARED_KEY;
			} else {
				if (aicwf_vif->wep_enabled && !aicwf_vif->wep_auth_err)
					sme->auth_type = aicwf_vif->last_auth_type;
				else
					sme->auth_type = NL80211_AUTHTYPE_SHARED_KEY;
			}
			dev_dbg(&wiphy->dev, "auto: use sme->auth_type = %d\n",
				sme->auth_type);
		} else {
			if (aicwf_vif->wep_enabled && aicwf_vif->wep_auth_err &&
			    sme->auth_type == aicwf_vif->last_auth_type) {
				if (sme->auth_type == NL80211_AUTHTYPE_SHARED_KEY) {
					sme->auth_type = NL80211_AUTHTYPE_OPEN_SYSTEM;
					dev_dbg(&wiphy->dev, "start connect, auth_type changed, shared --> open\n");
				} else if (sme->auth_type == NL80211_AUTHTYPE_OPEN_SYSTEM) {
					sme->auth_type = NL80211_AUTHTYPE_SHARED_KEY;
					dev_dbg(&wiphy->dev, "start connect, auth_type changed, open --> shared\n");
				}
			}
		}
	}

	/* For SHARED-KEY authentication, must install key first */
	if (sme->auth_type == NL80211_AUTHTYPE_SHARED_KEY && sme->key) {
		struct key_params key_params;

		key_params.key = (u8 *)sme->key;
		key_params.seq = NULL;
		key_params.key_len = sme->key_len;
		key_params.seq_len = 0;
		key_params.cipher = sme->crypto.cipher_group;
		aicwf_cfg80211_add_key(wiphy, &aicwf_vif->wdev, 0,
				       sme->key_idx, NL80211_KEYTYPE_GROUP,
				       NULL, &key_params);
	} else if (sme->auth_type == NL80211_AUTHTYPE_SAE &&
		  !(sme->flags & CONNECT_REQ_EXTERNAL_AUTH_SUPPORT)) {
		netdev_err(dev,
			   "does not support sae without external authentication\n");
		return -EINVAL;
	}

	if (aicwf_vif->wdev.iftype == NL80211_IFTYPE_P2P_CLIENT)
		aicwf_hw->is_p2p_connected = 1;

	if (aicwf_vif->wdev.iftype == NL80211_IFTYPE_STATION ||
	    aicwf_vif->wdev.iftype == NL80211_IFTYPE_P2P_CLIENT) {
		aicwf_vif->sta.paired_cipher_type = 0xff;
		aicwf_vif->sta.group_cipher_type = 0xff;
	}

	/* Forward the information to the LMAC */
	error = aicwf_send_sm_connect_req(aicwf_hw, aicwf_vif, sme, &sm_connect_cfm);
	if (error)
		return error;

	// Check the status
	switch (sm_connect_cfm.status) {
	case CO_OK:
		error = 0;
		break;
	case CO_BUSY:
		error = -EINPROGRESS;
		break;
	case CO_OP_IN_PROGRESS:
		error = -EALREADY;
		break;
	default:
		error = -EIO;
		break;
	}

	return error;
}

/*
 * @disconnect: Disconnect from the BSS/ESS.
 *	(invoked with the wireless_dev mutex held)
 */
static int aicwf_cfg80211_disconnect(struct wiphy *wiphy, struct net_device *dev,
				     u16 reason_code)
{
	int ret = 0;
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);

	dev_dbg(&wiphy->dev, "drv_vif_index:%d disconnect reason:%d\n",
		aicwf_vif->drv_vif_index, reason_code);

	if (atomic_read(&aicwf_vif->drv_conn_state) == AICWF_DRV_STATUS_DISCONNECTED) {
		dev_err(&wiphy->dev, "this\n");
		WARN_ON(1);
		return -EBUSY;
	}

	if (atomic_read(&aicwf_vif->drv_conn_state) == AICWF_DRV_STATUS_DISCONNECTING) {
		dev_err(&wiphy->dev, "wifi is disconnecting, return it:%d\n", reason_code);
		return -EBUSY;
	}

	if (atomic_read(&aicwf_vif->drv_conn_state) == AICWF_DRV_STATUS_CONNECTED ||
	    atomic_read(&aicwf_vif->drv_conn_state) == AICWF_DRV_STATUS_CONNECTING ||
	    atomic_read(&aicwf_vif->drv_conn_state) == AICWF_DRV_STATUS_ROAMING) {
		aicwf_set_conn_state(&aicwf_vif->drv_conn_state, AICWF_DRV_STATUS_DISCONNECTING);
		aicwf_vif->key_flag = true;
		ret = aicwf_send_sm_disconnect_req(aicwf_hw, aicwf_vif, reason_code);
		if (aicwf_hw->sdiodev->bus_if->state == BUS_DOWN_ST) {
			dev_dbg(&wiphy->dev, "bus is down %d\n", ret);
			aicwf_set_conn_state(&aicwf_vif->drv_conn_state,
					     AICWF_DRV_STATUS_DISCONNECTED);
		}
		return ret;
	}

	return 0;
}

#ifdef CONFIG_AIC8800_SCHED_SCAN
static int aicwf_cfg80211_sched_scan_stop(struct wiphy *wiphy,
					  struct net_device *ndev,
					  u64 reqid)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	// struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	dev_dbg(&wiphy->dev, "enter wiphy:%p\n", wiphy);

	if (aicwf_scan_pending(aicwf_hw, ndev->ieee80211_ptr)) {
		dev_dbg(&wiphy->dev, "aicwf_send_scanu_cancel_req\n");
		return aicwf_send_scanu_cancel_req(aicwf_hw, NULL);
	} else {
		return 0;
	}
}

static int
aicwf_cfg80211_sched_scan_start(struct wiphy *wiphy, struct net_device *dev,
				struct cfg80211_sched_scan_request *request)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct cfg80211_scan_request *scan_request = NULL;

	int ret = 0;
	int index = 0;

	dev_dbg(&wiphy->dev, "enter wiphy:%p\n", wiphy);

	if (aicwf_hw->is_sched_scan || aicwf_hw->scanning) {
		dev_err(&wiphy->dev, "is_sched_scanning and scanning, busy");
		return -EBUSY;
	}

	scan_request = (struct cfg80211_scan_request *)
			kmalloc_obj(struct cfg80211_scan_request, GFP_KERNEL);

	scan_request->ssids = request->ssids;
	scan_request->n_channels = request->n_channels;
	scan_request->n_ssids = request->n_match_sets;
	scan_request->no_cck = false;
	scan_request->ie = request->ie;
	scan_request->ie_len = request->ie_len;
	scan_request->flags = request->flags;

	scan_request->wiphy = wiphy;
	scan_request->scan_start = request->scan_start;
	memcpy(scan_request->mac_addr, request->mac_addr, ETH_ALEN);
	memcpy(scan_request->mac_addr_mask, request->mac_addr_mask, ETH_ALEN);
	aicwf_hw->sched_scan_req = request;
	scan_request->wdev = &aicwf_vif->wdev;
	dev_dbg(&wiphy->dev, "scan_request->n_channels:%d\n",
		scan_request->n_channels);
	dev_dbg(&wiphy->dev, "scan_request->n_ssids:%d\n",
		scan_request->n_ssids);

	for (index = 0; index < scan_request->n_ssids; index++) {
		memset(scan_request->ssids[index].ssid, 0, IEEE80211_MAX_SSID_LEN);

		memcpy(scan_request->ssids[index].ssid,
		       request->match_sets[index].ssid.ssid, IEEE80211_MAX_SSID_LEN);

		scan_request->ssids[index].ssid_len = request->match_sets[index].ssid.ssid_len;

		dev_dbg(&wiphy->dev, "request ssid:%s len:%d\n",
			scan_request->ssids[index].ssid,
			scan_request->ssids[index].ssid_len);
	}

	for (index = 0; index < scan_request->n_channels; index++) {
		scan_request->channels[index] = request->channels[index];

		dev_dbg(&wiphy->dev, "scan_request->channels[%d]:%d\n",
			index, scan_request->channels[index]->center_freq);

		if (!scan_request->channels[index]) {
			dev_err(&wiphy->dev, "channels is null!\n");
			continue;
		}
	}

	if (aicwf_hw->scanning) {
		dev_err(&wiphy->dev, "scanning, about it");
		kfree(scan_request);
		return -EBUSY;
	}
	ret = aicwf_scan(wiphy, scan_request, true);
	if (ret)
		kfree(scan_request);
	return ret;
}
#endif // CONFIG_AIC8800_SCHED_SCAN

/*
 * @external_auth: indicates result of offloaded authentication processing from
 *     user space
 */
static int
aicwf_cfg80211_external_auth(struct wiphy *wiphy, struct net_device *dev,
			     struct cfg80211_external_auth_params *params)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);

	if (!aicwf_vif->sta.external_auth)
		return -EINVAL;

	aicwf_external_auth_disable(aicwf_vif);
	return aicwf_send_sm_external_auth_required_rsp(aicwf_hw, aicwf_vif,
						       params->status);
}

/*
 * @add_station: Add a new station.
 */
static int __maybe_unused aicwf_cfg80211_add_station(struct wiphy *wiphy,
						     struct wireless_dev *wdev,
						     const u8 *mac,
						     struct station_parameters *params)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = container_of(wdev, struct aicwf_vif, wdev);
	struct net_device *dev = wdev->netdev;
	struct me_sta_add_cfm me_sta_add_cfm;
	int error = 0;

	WARN_ON(AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_AP_VLAN);

	/* Do not add TDLS station */
	if (params->sta_flags_set & BIT(NL80211_STA_FLAG_TDLS_PEER))
		return 0;

	/* Indicate we are in a STA addition process - This will allow handling
	 * potential PS mode change indications correctly
	 */
	aicwf_hw->adding_sta = true;

	/* Forward the information to the LMAC */
	error = aicwf_send_me_sta_add(aicwf_hw, params, mac, aicwf_vif->vif_index,
				      &me_sta_add_cfm);
	if (error)
		return error;

	// Check the status
	switch (me_sta_add_cfm.status) {
	case CO_OK: {
		struct aicwf_sta *sta = &aicwf_hw->sta_table[me_sta_add_cfm.sta_idx];
		int tid;

		sta->aid = params->aid;
		sta->sta_idx = me_sta_add_cfm.sta_idx;
		sta->ch_idx = aicwf_vif->ch_index;
		sta->vif_idx = aicwf_vif->vif_index;
		sta->vlan_idx = sta->vif_idx;
		sta->qos = (params->sta_flags_set & BIT(NL80211_STA_FLAG_WME)) != 0;
		sta->ht = params->link_sta_params.ht_capa ? 1 : 0;
		sta->vht = params->link_sta_params.vht_capa ? 1 : 0;
		sta->acm = 0;
		sta->key.hw_idx = 0;

		if (params->local_pm != NL80211_MESH_POWER_UNKNOWN)
			sta->mesh_pm = params->local_pm;
		else
			sta->mesh_pm = aicwf_vif->ap.next_mesh_pm;
		aicwf_update_mesh_power_mode(aicwf_vif);

		for (tid = 0; tid < NX_NB_TXQ_PER_STA; tid++) {
			int uapsd_bit = aicwf_hwq2uapsd[aicwf_tid2hwq[tid]];

			if (params->uapsd_queues & uapsd_bit)
				sta->uapsd_tids |= 1 << tid;
			else
				sta->uapsd_tids &= ~(1 << tid);
		}
		memcpy(sta->mac_addr, mac, ETH_ALEN);

		/* Ensure that we won't process PS change or channel switch ind */
		spin_lock_bh(&aicwf_hw->cb_lock);
		aicwf_txq_sta_init(aicwf_hw, sta, aicwf_txq_vif_get_status(aicwf_vif));
		list_add_tail(&sta->list, &aicwf_vif->ap.sta_list);
		sta->valid = true;
		aicwf_ps_bh_enable(aicwf_hw, sta,
				   sta->ps.active || me_sta_add_cfm.pm_state);
		spin_unlock_bh(&aicwf_hw->cb_lock);

		error = 0;

		if (aicwf_vif->wdev.iftype == NL80211_IFTYPE_AP ||
		    aicwf_vif->wdev.iftype == NL80211_IFTYPE_P2P_GO) {
			struct station_info sinfo;

			memset(&sinfo, 0, sizeof(struct station_info));
			sinfo.assoc_req_ies = NULL;
			sinfo.assoc_req_ies_len = 0;
			cfg80211_new_sta(dev->ieee80211_ptr, sta->mac_addr, &sinfo,
					 GFP_KERNEL);
		}
#ifdef CONFIG_AICWF_BFMER
		if (aicwf_hw->mod_params->bfmer)
			aicwf_send_bfmer_enable(aicwf_hw, sta,
						params->link_sta_params.vht_capa);

		aicwf_mu_group_sta_init(sta, params->link_sta_params.vht_capa);
#endif /* CONFIG_AICWF_BFMER */

#define PRINT_STA_FLAG(f)                                                      \
	(params->sta_flags_set & BIT(NL80211_STA_FLAG_##f) ? "[" #f "]" : "")

		netdev_info(dev, "add sta %d %pM flags=%s%s%s%s%s%s%s\n", sta->sta_idx,
			    mac, PRINT_STA_FLAG(AUTHORIZED),
			    PRINT_STA_FLAG(SHORT_PREAMBLE), PRINT_STA_FLAG(WME),
			    PRINT_STA_FLAG(MFP), PRINT_STA_FLAG(AUTHENTICATED),
			    PRINT_STA_FLAG(TDLS_PEER), PRINT_STA_FLAG(ASSOCIATED));
#undef PRINT_STA_FLAG
		break;
	}
	default:
		error = -EBUSY;
		break;
	}

	aicwf_hw->adding_sta = false;

	return error;
}

/*
 * @del_station: Remove a station
 */
static int aicwf_cfg80211_del_station(struct wiphy *wiphy,
				      struct wireless_dev *wdev,
				      struct station_del_parameters *params)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = container_of(wdev, struct aicwf_vif, wdev);
	struct net_device *dev = wdev->netdev;
	struct aicwf_sta *cur, *tmp;
	int error = 0, found = 0;
	const u8 *mac = NULL;
#ifdef CONFIG_AIC8800_RX_REORDER
	struct reord_ctrl_info *reord_info, *reord_tmp;
	u8 *macaddr;
	struct aicwf_rx_priv *rx_priv;
#endif
	dev_dbg(&wiphy->dev, "%pM\n", mac);

	if (params)
		mac = params->mac;

	do {
		spin_lock_bh(&aicwf_hw->cb_lock);
		if (list_empty(&aicwf_vif->ap.sta_list)) {
			spin_unlock_bh(&aicwf_hw->cb_lock);
			break;
		}

		list_for_each_entry_safe(cur, tmp, &aicwf_vif->ap.sta_list, list) {
			if (!mac || !memcmp(cur->mac_addr, mac, ETH_ALEN)) {
				found = 1;
				break;
			}
		}

		if (found) {
			cur->ps.active = false;
			cur->valid = false;
			list_del(&cur->list);
		}
		spin_unlock_bh(&aicwf_hw->cb_lock);

		if (found) {
			netdev_info(dev, "del sta %d %pM\n", cur->sta_idx, cur->mac_addr);
			if (cur->vif_idx != cur->vlan_idx) {
				struct aicwf_vif *vlan_vif;

				vlan_vif = aicwf_hw->vif_table[cur->vlan_idx];
				if (vlan_vif->up) {
					if (AICWF_VIF_TYPE(vlan_vif) == NL80211_IFTYPE_AP_VLAN &&
					    vlan_vif->use_4addr) {
						vlan_vif->ap_vlan.sta_4a = NULL;
					} else {
						WARN(1,
						     "Deleting sta belonging to VLAN other than AP_VLAN 4A");
					}
				}
			}
			if (aicwf_vif->wdev.iftype == NL80211_IFTYPE_AP ||
			    aicwf_vif->wdev.iftype == NL80211_IFTYPE_P2P_GO) {
				cfg80211_del_sta(dev->ieee80211_ptr, cur->mac_addr,
						 GFP_KERNEL);
			}

#ifdef CONFIG_AIC8800_RX_REORDER
			rx_priv = aicwf_hw->sdiodev->rx_priv;
			if (aicwf_vif->wdev.iftype == NL80211_IFTYPE_STATION ||
			    aicwf_vif->wdev.iftype == NL80211_IFTYPE_P2P_CLIENT) {
				//WARN_ON_ONCE(); // should be other function
			} else if (aicwf_vif->wdev.iftype == NL80211_IFTYPE_AP ||
				   aicwf_vif->wdev.iftype == NL80211_IFTYPE_P2P_GO) {
				macaddr = cur->mac_addr;
				dev_dbg(&wiphy->dev, "deinit:macaddr:%x,%x,%x,%x,%x,%x\n",
					macaddr[0], macaddr[1], macaddr[2],
					macaddr[3], macaddr[4], macaddr[5]);
				spin_lock_bh(&rx_priv->stas_reord_lock);
				list_for_each_entry_safe(reord_info, reord_tmp,
							 &rx_priv->stas_reord_list, list) {
					dev_dbg(&wiphy->dev, "reord_mac:%x,%x,%x,%x,%x,%x\n",
						reord_info->mac_addr[0], reord_info->mac_addr[1],
						reord_info->mac_addr[2], reord_info->mac_addr[3],
						reord_info->mac_addr[4], reord_info->mac_addr[5]);
					if (!memcmp(reord_info->mac_addr, macaddr, 6)) {
						reord_deinit_sta(rx_priv, reord_info);
						break;
					}
				}
				spin_unlock_bh(&rx_priv->stas_reord_lock);
			}
#endif
			aicwf_txq_sta_deinit(aicwf_hw, cur);
			error = aicwf_send_me_sta_del(aicwf_hw, cur->sta_idx, false);
			if (error != 0 && error != -EPIPE)
				return error;

#ifdef CONFIG_AICWF_BFMER
			// Disable Beamformer if supported
			aicwf_bfmer_report_del(aicwf_hw, cur);
			aicwf_mu_group_sta_del(aicwf_hw, cur);
#endif /* CONFIG_AICWF_BFMER */
		}

		if (mac)
			break;
	} while (1);

	aicwf_update_mesh_power_mode(aicwf_vif);

	if (!found && mac)
		return -ENOENT;
	else
		return 0;
}

void apm_staloss_work_process(struct work_struct *work)
{
	struct aicwf_hw *aicwf_hw = container_of(work, struct aicwf_hw, apm_staloss_work);
	struct aicwf_sta *cur, *tmp;
	int error = 0;

#ifdef CONFIG_AIC8800_RX_REORDER
	struct reord_ctrl_info *reord_info, *reord_tmp;
	u8 *macaddr;
	struct aicwf_rx_priv *rx_priv;
#endif
	struct aicwf_vif *aicwf_vif;
	bool found = false;
	const u8 *mac = aicwf_hw->sta_mac_addr;

	// Look for VIF entry
	list_for_each_entry(aicwf_vif, &aicwf_hw->vifs, list) {
		if (aicwf_vif->vif_index == aicwf_hw->apm_vif_idx) {
			found = true;
			break;
		}
	}

	pr_debug("apm vif idx=%d, found=%d, mac addr=%pM\n",
		 aicwf_hw->apm_vif_idx, found, mac);
	if (!found || !aicwf_vif ||
	    (AICWF_VIF_TYPE(aicwf_vif) != NL80211_IFTYPE_AP &&
	     AICWF_VIF_TYPE(aicwf_vif) != NL80211_IFTYPE_P2P_GO)) {
		return;
	}

	found = false;
	spin_lock_bh(&aicwf_hw->cb_lock);
	list_for_each_entry_safe(cur, tmp, &aicwf_vif->ap.sta_list, list) {
		if (mac && !memcmp(cur->mac_addr, mac, ETH_ALEN)) {
			found = true;
			break;
		}
	}
	if (found) {
		cur->ps.active = false;
		cur->valid = false;
		list_del(&cur->list);
	}
	spin_unlock_bh(&aicwf_hw->cb_lock);

	if (found) {
		netdev_info(aicwf_vif->ndev, "del sta %d %pM\n", cur->sta_idx,
			    cur->mac_addr);
		if (cur->vif_idx != cur->vlan_idx) {
			struct aicwf_vif *vlan_vif;

			vlan_vif = aicwf_hw->vif_table[cur->vlan_idx];
			if (vlan_vif->up) {
				if (AICWF_VIF_TYPE(vlan_vif) == NL80211_IFTYPE_AP_VLAN &&
				    vlan_vif->use_4addr)
					vlan_vif->ap_vlan.sta_4a = NULL;
				WARN(1, "Deleting sta belonging to VLAN other than AP_VLAN 4A");
			}
		}

#ifdef CONFIG_AIC8800_RX_REORDER
		rx_priv = aicwf_hw->sdiodev->rx_priv;
		if (aicwf_vif->wdev.iftype == NL80211_IFTYPE_STATION ||
		    aicwf_vif->wdev.iftype == NL80211_IFTYPE_P2P_CLIENT) {
			//WARN_ON_ONCE(); // should be other function
		} else if (aicwf_vif->wdev.iftype == NL80211_IFTYPE_AP ||
			   aicwf_vif->wdev.iftype == NL80211_IFTYPE_P2P_GO) {
			macaddr = cur->mac_addr;
			pr_debug("deinit:macaddr:%x,%x,%x,%x,%x,%x\n",
				 macaddr[0], macaddr[1], macaddr[2],
				 macaddr[3], macaddr[4], macaddr[5]);
			spin_lock_bh(&rx_priv->stas_reord_lock);
			list_for_each_entry_safe(reord_info, reord_tmp,
						 &rx_priv->stas_reord_list, list) {
				pr_debug("reord_mac:%x,%x,%x,%x,%x,%x\n",
					 reord_info->mac_addr[0], reord_info->mac_addr[1],
					 reord_info->mac_addr[2], reord_info->mac_addr[3],
					 reord_info->mac_addr[4], reord_info->mac_addr[5]);
				if (!memcmp(reord_info->mac_addr, macaddr, 6)) {
					reord_deinit_sta(rx_priv, reord_info);
					break;
				}
			}
			spin_unlock_bh(&rx_priv->stas_reord_lock);
		}
#endif
		aicwf_txq_sta_deinit(aicwf_hw, cur);
		error = aicwf_send_me_sta_del(aicwf_hw, cur->sta_idx, false);
		if (error != 0 && error != -EPIPE)
			return;
#ifdef CONFIG_AICWF_BFMER
		// Disable Beamformer if supported
		aicwf_bfmer_report_del(aicwf_hw, cur);
		aicwf_mu_group_sta_del(aicwf_hw, cur);
#endif /* CONFIG_AICWF_BFMER */

	} else {
		pr_debug("sta not found: %pM\n", mac);
		return;
	}

	aicwf_update_mesh_power_mode(aicwf_vif);
}

void apm_probe_sta_work_process(struct work_struct *work)
{
	struct apm_probe_sta *probe_sta =
		container_of(work, struct apm_probe_sta, apmprobesta_work);
	struct aicwf_vif *aicwf_vif =
		container_of(probe_sta, struct aicwf_vif, sta_probe);
	bool found = false;
	struct aicwf_sta *cur, *tmp;

	u8 *mac = aicwf_vif->sta_probe.sta_mac_addr;

	spin_lock_bh(&aicwf_vif->aicwf_hw->cb_lock);
	list_for_each_entry_safe(cur, tmp, &aicwf_vif->ap.sta_list, list) {
		if (!memcmp(cur->mac_addr, mac, ETH_ALEN)) {
			found = true;
			break;
		}
	}
	spin_unlock_bh(&aicwf_vif->aicwf_hw->cb_lock);

	pr_debug("sta %pM found = %d\n", mac, found);
	if (found)
		cfg80211_probe_status(aicwf_vif->ndev, mac,
				      (u64)aicwf_vif->sta_probe.probe_id,
				      true, 0, false, GFP_ATOMIC);
	else
		cfg80211_probe_status(aicwf_vif->ndev, mac,
				      (u64)aicwf_vif->sta_probe.probe_id,
				      false, 0, false, GFP_ATOMIC);
	aicwf_vif->sta_probe.probe_id++;
}

/*
 * @change_station: Modify a given station. Note that flags changes are not much
 *	validated in cfg80211, in particular the auth/assoc/authorized flags
 *	might come to the driver in invalid combinations -- make sure to check
 *	them, also against the existing state! Drivers must call
 *	cfg80211_check_station_change() to validate the information.
 */
static int __maybe_unused aicwf_cfg80211_change_station(struct wiphy *wiphy,
							struct wireless_dev *wdev,
							const u8 *mac,
							struct station_parameters *params)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *vif = container_of(wdev, struct aicwf_vif, wdev);
	struct aicwf_sta *sta;

	sta = aicwf_get_sta(aicwf_hw, mac);
	if (!sta) {
		/* Add the TDLS station */
		if (params->sta_flags_set & BIT(NL80211_STA_FLAG_TDLS_PEER)) {
			struct aicwf_vif *aicwf_vif = container_of(wdev, struct aicwf_vif, wdev);
			struct me_sta_add_cfm me_sta_add_cfm;
			int error = 0;

			/* Indicate we are in a STA addition process - This will allow
			 * handling potential PS mode change indications correctly
			 */
			aicwf_hw->adding_sta = true;

			/* Forward the information to the LMAC */
			error = aicwf_send_me_sta_add(aicwf_hw, params, mac,
						      aicwf_vif->vif_index, &me_sta_add_cfm);
			if (error)
				return error;

			// Check the status
			switch (me_sta_add_cfm.status) {
			case CO_OK: {
				int tid;

				sta = &aicwf_hw->sta_table[me_sta_add_cfm.sta_idx];
				sta->aid = params->aid;
				sta->sta_idx = me_sta_add_cfm.sta_idx;
				sta->ch_idx = aicwf_vif->ch_index;
				sta->vif_idx = aicwf_vif->vif_index;
				sta->vlan_idx = sta->vif_idx;
				sta->qos =
					(params->sta_flags_set & BIT(NL80211_STA_FLAG_WME)) != 0;
				sta->ht = params->link_sta_params.ht_capa ? 1 : 0;
				sta->vht = params->link_sta_params.vht_capa ? 1 : 0;
				sta->acm = 0;
				for (tid = 0; tid < NX_NB_TXQ_PER_STA; tid++) {
					int uapsd_bit = aicwf_hwq2uapsd[aicwf_tid2hwq[tid]];

					if (params->uapsd_queues & uapsd_bit)
						sta->uapsd_tids |= 1 << tid;
					else
						sta->uapsd_tids &= ~(1 << tid);
				}
				memcpy(sta->mac_addr, mac, ETH_ALEN);
				/* Ensure that we won't process PS change or channel switch ind
				 */
				spin_lock_bh(&aicwf_hw->cb_lock);
				aicwf_txq_sta_init(aicwf_hw, sta,
						   aicwf_txq_vif_get_status(aicwf_vif));
				if (aicwf_vif->tdls_status == TDLS_SETUP_RSP_TX) {
					aicwf_vif->tdls_status = TDLS_LINK_ACTIVE;
					sta->tdls.initiator = true;
					sta->tdls.active = true;
				}
				/* Set TDLS channel switch capability */
				if ((params->ext_capab[3] & WLAN_EXT_CAPA4_TDLS_CHAN_SWITCH) &&
				    !aicwf_vif->tdls_chsw_prohibited)
					sta->tdls.chsw_allowed = true;
				aicwf_vif->sta.tdls_sta = sta;
				sta->valid = true;
				spin_unlock_bh(&aicwf_hw->cb_lock);
#ifdef CONFIG_AICWF_BFMER
				if (aicwf_hw->mod_params->bfmer)
					aicwf_send_bfmer_enable(aicwf_hw, sta,
								params->link_sta_params.vht_capa);

				aicwf_mu_group_sta_init(sta, NULL);
#endif /* CONFIG_AICWF_BFMER */

#define PRINT_STA_FLAG(f)                                                      \
	(params->sta_flags_set & BIT(NL80211_STA_FLAG_##f) ? "[" #f "]" : "")

				netdev_info(vif->ndev, "add %s TDLS sta %d %pM flags=%s%s%s%s%s%s%s\n",
					    sta->tdls.initiator ? "initiator" : "responder",
					    sta->sta_idx, mac, PRINT_STA_FLAG(AUTHORIZED),
					    PRINT_STA_FLAG(SHORT_PREAMBLE), PRINT_STA_FLAG(WME),
					    PRINT_STA_FLAG(MFP), PRINT_STA_FLAG(AUTHENTICATED),
					    PRINT_STA_FLAG(TDLS_PEER), PRINT_STA_FLAG(ASSOCIATED));
#undef PRINT_STA_FLAG

				break;
			}
			default:
				error = -EBUSY;
				break;
			}
			aicwf_hw->adding_sta = false;
		} else {
			return -EINVAL;
		}
	}

	if (params->sta_flags_mask & BIT(NL80211_STA_FLAG_AUTHORIZED))
		aicwf_send_me_set_control_port_req
		(aicwf_hw,
		 (params->sta_flags_set & BIT(NL80211_STA_FLAG_AUTHORIZED)) != 0,
		 sta->sta_idx);

	if (AICWF_VIF_TYPE(vif) == NL80211_IFTYPE_MESH_POINT) {
		if (params->sta_modify_mask & STATION_PARAM_APPLY_PLINK_STATE) {
			if (params->plink_state < NUM_NL80211_PLINK_STATES) {
				aicwf_send_mesh_peer_update_ntf(aicwf_hw, vif, sta->sta_idx,
								params->plink_state);
			}
		}

		if (params->local_pm != NL80211_MESH_POWER_UNKNOWN) {
			sta->mesh_pm = params->local_pm;
			aicwf_update_mesh_power_mode(vif);
		}
	}

	if (params->vlan) {
		u8 vlan_idx;

		vif = netdev_priv(params->vlan);
		vlan_idx = vif->vif_index;

		if (sta->vlan_idx != vlan_idx) {
			struct aicwf_vif *old_vif;

			old_vif = aicwf_hw->vif_table[sta->vlan_idx];
			aicwf_txq_sta_switch_vif(sta, old_vif, vif);
			sta->vlan_idx = vlan_idx;

			if (AICWF_VIF_TYPE(vif) == NL80211_IFTYPE_AP_VLAN &&
			    vif->use_4addr) {
				WARN(vif->ap_vlan.sta_4a,
				     "4A AP_VLAN interface with more than one sta");
				vif->ap_vlan.sta_4a = sta;
			}

			if (AICWF_VIF_TYPE(old_vif) == NL80211_IFTYPE_AP_VLAN &&
			    old_vif->use_4addr) {
				old_vif->ap_vlan.sta_4a = NULL;
			}
		}
	}
	return 0;
}

/*
 * @start_ap: Start acting in AP mode defined by the parameters.
 */
static int __maybe_unused aicwf_cfg80211_start_ap(struct wiphy *wiphy,
						  struct net_device *dev,
						  struct cfg80211_ap_settings *settings)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct apm_start_cfm apm_start_cfm;
	struct aicwf_ipc_elem_var elem;
	struct aicwf_sta *sta;
	int error = 0;

	INIT_WORK(&aicwf_vif->sta_probe.apmprobesta_work, apm_probe_sta_work_process);
	aicwf_vif->sta_probe.apmprobesta_wq =
		create_singlethread_workqueue("apmprobe_wq");
	if (!aicwf_vif->sta_probe.apmprobesta_wq) {
		dev_err(&wiphy->dev, "insufficient memory to create apmprobe_wq\n");
		return -ENOBUFS;
	}

	if (aicwf_vif->wdev.iftype == NL80211_IFTYPE_P2P_GO)
		aicwf_hw->is_p2p_connected = 1;
	/* Forward the information to the LMAC */
	error = aicwf_send_apm_start_req(aicwf_hw, aicwf_vif, settings,
					 &apm_start_cfm, &elem);
	if (error)
		goto end;

	// Check the status
	switch (apm_start_cfm.status) {
	case CO_OK: {
		u8 txq_status = 0;

		aicwf_vif->ap.bcmc_index = apm_start_cfm.bcmc_idx;
		aicwf_vif->ap.flags = 0;
		aicwf_vif->ap.csa = NULL;
		sta = &aicwf_hw->sta_table[apm_start_cfm.bcmc_idx];
		sta->valid = true;
		sta->aid = 0;
		sta->sta_idx = apm_start_cfm.bcmc_idx;
		sta->ch_idx = apm_start_cfm.ch_idx;
		sta->vif_idx = aicwf_vif->vif_index;
		sta->qos = false;
		sta->acm = 0;
		sta->ps.active = false;
		aicwf_mu_group_sta_init(sta, NULL);
		spin_lock_bh(&aicwf_hw->cb_lock);
		aicwf_chanctx_link(aicwf_vif, apm_start_cfm.ch_idx, &settings->chandef);
		if (aicwf_hw->cur_chanctx != apm_start_cfm.ch_idx)
			txq_status = AICWF_TXQ_STOP_CHAN;

		aicwf_txq_vif_init(aicwf_hw, aicwf_vif, txq_status);
		spin_unlock_bh(&aicwf_hw->cb_lock);

		netif_tx_start_all_queues(dev);
		netif_carrier_on(dev);
		error = 0;
		/* If the AP channel is already the active, we probably skip radar
		 * activation on MM_CHANNEL_SWITCH_IND (unless another vif use this
		 * ctxt). In anycase retest if radar detection must be activated
		 */
		if (txq_status == 0)
			aicwf_radar_detection_enable_on_cur_channel(aicwf_hw);
		break;
	}
	case CO_BUSY:
		error = -EINPROGRESS;
		break;
	case CO_OP_IN_PROGRESS:
		error = -EALREADY;
		break;
	default:
		error = -EIO;
		break;
	}

	if (error)
		netdev_info(dev, "failed to start AP %d\n", error);
	else
		netdev_info(dev, "ap started: ch=%d, bcmc_idx=%d channel=%d bw=%d\n",
			    aicwf_vif->ch_index, aicwf_vif->ap.bcmc_index,
			    ((settings->chandef).chan)->center_freq,
			    ((settings->chandef).width));

end:
	return error;
}

/*
 * @change_beacon: Change the beacon parameters for an access point mode
 *	interface. This should reject the call when AP mode wasn't started.
 */

static int __maybe_unused aicwf_cfg80211_change_beacon(struct wiphy *wiphy,
						       struct net_device *dev,
						       struct cfg80211_ap_update *info)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *vif = netdev_priv(dev);
	struct aicwf_bcn *bcn = &vif->ap.bcn;
	u8 *buf;
	int error = 0;

	// Build the beacon
	buf = aicwf_build_bcn(bcn, &info->beacon);
	if (!buf)
		return -ENOMEM;

	aicwf_send_bcn(aicwf_hw, buf, vif->vif_index, bcn->len);

	// Forward the information to the LMAC
	error = aicwf_send_bcn_change(aicwf_hw, vif->vif_index, 0, bcn->len,
				      bcn->head_len, bcn->tim_len, NULL);

	return error;
}

/*
 * * @stop_ap: Stop being an AP, including stopping beaconing.
 */
static int __maybe_unused aicwf_cfg80211_stop_ap(struct wiphy *wiphy,
						 struct net_device *dev,
						 unsigned int link_id)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);

	netif_tx_stop_all_queues(dev);
	netif_carrier_off(dev);

	if (aicwf_vif->wdev.iftype == NL80211_IFTYPE_P2P_GO)
		aicwf_hw->is_p2p_connected = 0;
	aicwf_radar_cancel_cac(&aicwf_hw->radar);
	aicwf_send_apm_stop_req(aicwf_hw, aicwf_vif);
	spin_lock_bh(&aicwf_hw->cb_lock);
	aicwf_chanctx_unlink(aicwf_vif);
	spin_unlock_bh(&aicwf_hw->cb_lock);

	/* delete any remaining STA */
	while (!list_empty(&aicwf_vif->ap.sta_list))
		aicwf_cfg80211_del_station(wiphy, &aicwf_vif->wdev, NULL);

	/* delete BC/MC STA */
	aicwf_txq_vif_deinit(aicwf_hw, aicwf_vif);
	aicwf_del_bcn(&aicwf_vif->ap.bcn);
	aicwf_del_csa(aicwf_vif);

	flush_workqueue(aicwf_vif->sta_probe.apmprobesta_wq);
	destroy_workqueue(aicwf_vif->sta_probe.apmprobesta_wq);

	netdev_info(dev, "ap stopped\n");

	return 0;
}

/*
 * @set_monitor_channel: Set the monitor mode channel for the device. If other
 *	interfaces are active this callback should reject the configuration.
 *	If no interfaces are active or the device is down, the channel should
 *	be stored for when a monitor interface becomes active.
 *
 * Also called internaly with chandef set to NULL simply to retrieve the channel
 * configured at firmware level.
 */
static int aicwf_cfg80211_set_monitor_channel(struct wiphy *wiphy, struct net_device *dev,
					      struct cfg80211_chan_def *chandef)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif;
	struct me_config_monitor_cfm cfm;

	if (aicwf_hw->monitor_vif == AICWF_INVALID_VIF)
		return -EINVAL;

	aicwf_vif = aicwf_hw->vif_table[aicwf_hw->monitor_vif];

	// Do nothing if monitor interface is already configured with the requested
	// channel
	if (aicwf_chanctx_valid(aicwf_hw, aicwf_vif->ch_index)) {
		struct aicwf_chanctx *ctxt;

		ctxt = &aicwf_vif->aicwf_hw->chanctx_table[aicwf_vif->ch_index];
		if (chandef && cfg80211_chandef_identical(&ctxt->chan_def, chandef))
			return 0;
	}

	// Always send command to firmware. It allows to retrieve channel context
	// index and its configuration.
	if (aicwf_send_config_monitor_req(aicwf_hw, chandef, &cfm))
		return -EIO;

	// Always re-set channel context info
	aicwf_chanctx_unlink(aicwf_vif);

	// If there is also a STA interface not yet connected then monitor interface
	// will only have a channel context after the connection of the STA
	// interface.
	if (cfm.chan_index != AICWF_CH_NOT_SET) {
		struct cfg80211_chan_def mon_chandef;

		if (aicwf_hw->vif_started > 1) {
			// In this case we just want to update the channel context index not
			// the channel configuration
			aicwf_chanctx_link(aicwf_vif, cfm.chan_index, NULL);
			return -EBUSY;
		}

		mon_chandef.chan = ieee80211_get_channel(wiphy, cfm.chan.prim20_freq);
		mon_chandef.center_freq1 = cfm.chan.center1_freq;
		mon_chandef.center_freq2 = cfm.chan.center2_freq;
		mon_chandef.width = chnl2bw[cfm.chan.type];
		aicwf_chanctx_link(aicwf_vif, cfm.chan_index, &mon_chandef);
	}

	return 0;
}

/*
 * @set_wiphy_params: Notify that wiphy parameters have changed;
 *	@changed bitfield (see &enum wiphy_params_flags) describes which values
 *	have changed. The actual parameter values are available in
 *	struct wiphy. If returning an error, no value should be changed.
 */
static int aicwf_cfg80211_set_wiphy_params(struct wiphy *wiphy, int radio_idx,
					   u32 changed)
{
	return 0;
}

/*
 * @set_tx_power: set the transmit power according to the parameters,
 *	the power passed is in mBm, to get dBm use MBM_TO_DBM(). The
 *	wdev may be %NULL if power was set for the wiphy, and will
 *	always be %NULL unless the driver supports per-vif TX power
 *	(as advertised by the nl80211 feature flag.)
 */
static int aicwf_cfg80211_set_tx_power(struct wiphy *wiphy,
				       struct wireless_dev *wdev,
				       int radio_idx,
				       enum nl80211_tx_power_setting type,
				       int mbm)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	int limit, ret;

	if (READ_ONCE(aicwf_hw->regdom_failed))
		return -EIO;

	switch (type) {
	case NL80211_TX_POWER_AUTOMATIC:
		limit = S8_MAX;
		break;
	case NL80211_TX_POWER_LIMITED:
		if (mbm < DBM_TO_MBM(S8_MIN) || mbm >= DBM_TO_MBM(S8_MAX))
			return -ERANGE;
		/* Round down so the firmware never exceeds the requested limit. */
		limit = mbm < 0 ? -DIV_ROUND_UP(-mbm, 100) : MBM_TO_DBM(mbm);
		break;
	case NL80211_TX_POWER_FIXED:
		/* The per-channel firmware interface only specifies upper limits. */
		return -EOPNOTSUPP;
	default:
		return -EINVAL;
	}

	WRITE_ONCE(aicwf_hw->tx_power_limit, limit);
	ret = aicwf_send_me_chan_config_req(aicwf_hw);
	/* cfg80211_stop_iface() is not available on 6.18: skip. */
	return ret;
}

static int aicwf_cfg80211_set_txq_params(struct wiphy *wiphy,
					 struct net_device *dev,
					 struct ieee80211_txq_params *params)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	u8 hw_queue, aifs, cwmin, cwmax;
	u32 param;

	hw_queue = aicwf_ac2hwq[0][params->ac];

	aifs = params->aifs;
	cwmin = fls(params->cwmin);
	cwmax = fls(params->cwmax);

	/* Store queue information in general structure */
	param = (u32)(aifs << 0);
	param |= (u32)(cwmin << 4);
	param |= (u32)(cwmax << 8);
	param |= (u32)(params->txop) << 12;

	/* Send the MM_SET_EDCA_REQ message to the FW */
	return aicwf_send_set_edca(aicwf_hw, hw_queue, param, false,
				  aicwf_vif->vif_index);
}

/*
 * @remain_on_channel: Request the driver to remain awake on the specified
 *	channel for the specified duration to complete an off-channel
 *	operation (e.g., public action frame exchange). When the driver is
 *	ready on the requested channel, it must indicate this with an event
 *	notification by calling cfg80211_ready_on_channel().
 */
static int aicwf_cfg80211_remain_on_channel_(struct wiphy *wiphy,
					     struct wireless_dev *wdev,
					     struct ieee80211_channel *chan,
					     unsigned int duration, u64 cookie,
					     bool mgmt_roc_flag)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	// struct aicwf_vif *aicwf_vif = netdev_priv(wdev->netdev);
	struct aicwf_vif *aicwf_vif = container_of(wdev, struct aicwf_vif, wdev);
	struct aicwf_roc_elem *roc_elem;
	struct mm_add_if_cfm add_if_cfm;
	struct mm_remain_on_channel_cfm roc_cfm;
	int error;

	/* For debug purpose (use ftrace kernel option) */
#ifdef AIC8800_CREATE_TRACE_POINTS
	trace_roc(aicwf_vif->vif_index, chan->center_freq, duration);
#endif
	/* Check that no other RoC procedure has been launched */
	if (aicwf_hw->roc_elem) {
		usleep_range(2000, 4000);
		if (aicwf_hw->roc_elem) {
			dev_dbg(&wiphy->dev, "remain_on_channel fail\n");
			return -EBUSY;
		}
	}

	dev_dbg(&wiphy->dev, "remain:%d,%d,%d\n",
		aicwf_vif->vif_index, aicwf_vif->is_p2p_vif,
		aicwf_hw->is_p2p_alive);
#ifdef CONFIG_AIC8800_USE_P2P0
	if (aicwf_vif->is_p2p_vif) {
#else
	if (aicwf_vif == aicwf_hw->p2p_dev_vif && !aicwf_vif->up) {
#endif
		if (!aicwf_hw->is_p2p_alive) {
			error = aicwf_send_add_if(aicwf_hw, aicwf_vif->wdev.address,
						  // wdev->netdev->dev_addr,
						  AICWF_VIF_TYPE(aicwf_vif),
						  false, &add_if_cfm);
			if (error)
				return -EIO;

			if (add_if_cfm.status != 0)
				return -EIO;

			/* Save the index retrieved from LMAC */
			spin_lock_bh(&aicwf_hw->cb_lock);
			aicwf_vif->vif_index = add_if_cfm.inst_nbr;
			aicwf_vif->up = true;
			aicwf_hw->vif_started++;
			aicwf_hw->vif_table[add_if_cfm.inst_nbr] = aicwf_vif;
			spin_unlock_bh(&aicwf_hw->cb_lock);
			aicwf_hw->is_p2p_alive = 1;
#ifndef CONFIG_AIC8800_USE_P2P0
			mod_timer(&aicwf_hw->p2p_alive_timer,
				  jiffies + msecs_to_jiffies(1000));
			atomic_set(&aicwf_hw->p2p_alive_timer_count, 0);
#endif
		} else {
#ifndef CONFIG_AIC8800_USE_P2P0
			mod_timer(&aicwf_hw->p2p_alive_timer,
				  jiffies + msecs_to_jiffies(1000));
			atomic_set(&aicwf_hw->p2p_alive_timer_count, 0);
#endif
		}
	}
	/* Allocate a temporary RoC element */
	roc_elem = kmalloc_obj(*roc_elem, GFP_KERNEL);

	/* Verify that element has well been allocated */
	if (!roc_elem)
		return -ENOMEM;

	/* Initialize the RoC information element */
	roc_elem->wdev = wdev;
	roc_elem->chan = chan;
	roc_elem->duration = duration;
	roc_elem->cookie = cookie;
	roc_elem->mgmt_roc = mgmt_roc_flag;
	roc_elem->on_chan = false;

	/* Initialize the OFFCHAN TX queue to allow off-channel transmissions */
	aicwf_txq_offchan_init(aicwf_vif);

	/* Forward the information to the FMAC */
	aicwf_hw->roc_elem = roc_elem;
	error = aicwf_send_roc(aicwf_hw, aicwf_vif, chan, duration, &roc_cfm);

	/* If no error, keep all the information for handling of end of procedure */
	if (error == 0) {
		if (roc_cfm.status) {
			// failed to roc
			aicwf_hw->roc_elem = NULL;
			kfree(roc_elem);
			aicwf_txq_offchan_deinit(aicwf_vif);
			return -EBUSY;
		}
	} else {
		/* Free the allocated element */
		aicwf_hw->roc_elem = NULL;
		kfree(roc_elem);
		aicwf_txq_offchan_deinit(aicwf_vif);
	}

	return error;
}

static int aicwf_cfg80211_remain_on_channel(struct wiphy *wiphy,
					    struct wireless_dev *wdev,
					    struct ieee80211_channel *chan,
					    unsigned int duration, u64 *cookie,
					    const u8 *rx_addr)
{
	return aicwf_cfg80211_remain_on_channel_(wiphy, wdev, chan,
						duration, *cookie, false);
}

/*
 * @cancel_remain_on_channel: Cancel an on-going remain-on-channel operation.
 *	This allows the operation to be terminated prior to timeout based on
 *	the duration value.
 */
static int aicwf_cfg80211_cancel_remain_on_channel(struct wiphy *wiphy,
						   struct wireless_dev *wdev,
						   u64 cookie)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
#ifdef AIC8800_CREATE_TRACE_POINTS
	struct aicwf_vif *aicwf_vif =
		container_of(wdev, struct aicwf_vif, wdev); // netdev_priv(wdev->netdev);
#endif

	/* For debug purpose (use ftrace kernel option) */
#ifdef AIC8800_CREATE_TRACE_POINTS
	trace_cancel_roc(aicwf_vif->vif_index);
#endif
	/* Check if a RoC procedure is pending */
	if (!aicwf_hw->roc_elem)
		return 0;

	/* Forward the information to the FMAC */
	return aicwf_send_cancel_roc(aicwf_hw);
}

static inline bool IS_2P4GHZ(int freq)
{
	return (freq >= 2412 && freq <= 2484);
}

static inline bool IS_5GHZ(int freq)
{
	return (freq >= 4000 && freq <= 5895);
}

#define DEFAULT_NOISE_FLOOR_2GHZ (-89)
#define DEFAULT_NOISE_FLOOR_5GHZ (-92)

/*
 * @dump_survey: get site survey information.
 */
static int aicwf_cfg80211_dump_survey(struct wiphy *wiphy,
				      struct net_device *netdev, int idx,
				      struct survey_info *info)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct ieee80211_supported_band *sband;
	struct aicwf_survey_info *aicwf_survey;

	if (idx >= ARRAY_SIZE(aicwf_hw->survey))
		return -ENOENT;

	aicwf_survey = &aicwf_hw->survey[idx];

	// Check if provided index matches with a supported 2.4GHz channel
	sband = wiphy->bands[NL80211_BAND_2GHZ];
	if (sband && idx >= sband->n_channels) {
		idx -= sband->n_channels;
		sband = NULL;
	}

	if (aicwf_hw->band_5g_support) {
		if (!sband) {
			// Check if provided index matches with a supported 5GHz channel
			sband = wiphy->bands[NL80211_BAND_5GHZ];

			if (!sband || idx >= sband->n_channels)
				return -ENOENT;
		}
	} else {
		if (!sband || idx >= sband->n_channels)
			return -ENOENT;
	}

	// Fill the survey
	info->channel = &sband->channels[idx];
	info->filled = aicwf_survey->filled;

	if (aicwf_survey->filled != 0) {
		info->time = (u64)aicwf_survey->chan_time_ms;
		info->time_busy = (u64)aicwf_survey->chan_time_busy_ms;
		// info->noise = aicwf_survey->noise_dbm;
		info->noise =
			((IS_2P4GHZ(info->channel->center_freq)) ? DEFAULT_NOISE_FLOOR_2GHZ
			 : (IS_5GHZ(info->channel->center_freq))
				 ? DEFAULT_NOISE_FLOOR_5GHZ
				 : DEFAULT_NOISE_FLOOR_5GHZ);

		// Set the survey report as not used
		if (info->noise == 0)
			aicwf_survey->filled = 0;
		else
			aicwf_survey->filled |= SURVEY_INFO_NOISE_DBM;
	}

	return 0;
}

/*
 * @get_channel: Get the current operating channel for the virtual interface.
 *	For monitor interfaces, it should return %NULL unless there's a single
 *	current monitoring channel.
 */
static int aicwf_cfg80211_get_channel(struct wiphy *wiphy,
				      struct wireless_dev *wdev,
				      unsigned int link_id,
				      struct cfg80211_chan_def *chandef)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = container_of(wdev, struct aicwf_vif, wdev);
	struct aicwf_chanctx *ctxt;

	if (!aicwf_vif->up)
		return -ENODATA;

	if (aicwf_vif->vif_index == aicwf_hw->monitor_vif)
		// retrieve channel from firmware
		aicwf_cfg80211_set_monitor_channel(wiphy, aicwf_vif->ndev, NULL);

	// Check if channel context is valid
	if (!aicwf_chanctx_valid(aicwf_hw, aicwf_vif->ch_index))
		return -ENODATA;

	ctxt = &aicwf_hw->chanctx_table[aicwf_vif->ch_index];
	*chandef = ctxt->chan_def;
	return 0;
}

/*
 * @mgmt_tx: Transmit a management frame.
 */

static int aicwf_cfg80211_mgmt_tx(struct wiphy *wiphy, struct wireless_dev *wdev,
				  struct cfg80211_mgmt_tx_params *params,
				  u64 *cookie)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif =
		container_of(wdev, struct aicwf_vif, wdev); // netdev_priv(wdev->netdev);
	struct aicwf_sta *aicwf_sta;
	struct ieee80211_channel *channel = params->chan;
	const u8 *buf = params->buf;
	struct ieee80211_mgmt *mgmt = (void *)buf;
	bool ap = false;
	bool offchan = false;

	/* Check if provided VIF is an AP or a STA one */
	switch (AICWF_VIF_TYPE(aicwf_vif)) {
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	case NL80211_IFTYPE_AP_VLAN:
		aicwf_vif = aicwf_vif->ap_vlan.master;
		fallthrough;
	case NL80211_IFTYPE_AP:
	case NL80211_IFTYPE_P2P_GO:
	case NL80211_IFTYPE_MESH_POINT:
		ap = true;
		break;
	case NL80211_IFTYPE_P2P_CLIENT:
#endif
	case NL80211_IFTYPE_STATION:
	default:
		break;
	}

	/* Get STA on which management frame has to be sent */
	aicwf_sta =
		aicwf_retrieve_sta(aicwf_hw, aicwf_vif, mgmt->da, mgmt->frame_control, ap);
#ifdef AIC8800_CREATE_TRACE_POINTS
	trace_mgmt_tx((channel) ? channel->center_freq : 0, aicwf_vif->vif_index,
		      (aicwf_sta) ? aicwf_sta->sta_idx : 0xFF, mgmt);
#endif
	if (ap || aicwf_sta)
		goto send_frame;

	/* Not an AP interface sending frame to unknown STA:
	 * This is allowed for external authetication
	 */
	if (aicwf_vif->sta.external_auth && ieee80211_is_auth(mgmt->frame_control))
		goto send_frame;

	/* Otherwise ROC is needed */
	if (!channel) {
		dev_dbg(&wiphy->dev, "mgmt_tx fail since channel\n");
		return -EINVAL;
	}

	/* Check that a RoC is already pending */
	if (aicwf_hw->roc_elem) {
		/* Get VIF used for current ROC */
		struct aicwf_vif *aicwf_roc_vif =
			container_of(aicwf_hw->roc_elem->wdev, struct aicwf_vif,
				     wdev); // netdev_priv(aicwf_hw->roc_elem->wdev->netdev);

		/* Check if RoC channel is the same than the required one */
		if (aicwf_hw->roc_elem->chan->center_freq != channel->center_freq ||
		    aicwf_vif->vif_index != aicwf_roc_vif->vif_index) {
			dev_dbg(&wiphy->dev, "mgmt rx chan invalid: %d, %d",
				aicwf_hw->roc_elem->chan->center_freq, channel->center_freq);
			return -EINVAL;
		}
	} else {
		int error;

		dev_dbg(&wiphy->dev, "mgmt rx remain on chan\n");

		/* Start a ROC procedure for 30ms */
		error = aicwf_cfg80211_remain_on_channel_(wiphy, wdev, channel, 30,
							  *cookie, true);
		if (error) {
			dev_dbg(&wiphy->dev, "mgmt rx chan err\n");
			return error;
		}
	}
	offchan = true;

send_frame:
	return aicwf_start_mgmt_xmit(aicwf_vif, aicwf_sta, params, offchan, *cookie);
}

/*
 * @start_radar_detection: Start radar detection in the driver.
 */
static int __maybe_unused aicwf_cfg80211_start_radar_detection(struct wiphy *wiphy,
							       struct net_device *dev,
							       struct cfg80211_chan_def *chandef,
							       u32 cac_time_ms, int link_id)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct apm_start_cac_cfm cfm;

	aicwf_radar_start_cac(&aicwf_hw->radar, cac_time_ms, aicwf_vif);
	aicwf_send_apm_start_cac_req(aicwf_hw, aicwf_vif, chandef, &cfm);

	if (cfm.status == CO_OK) {
		spin_lock_bh(&aicwf_hw->cb_lock);
		aicwf_chanctx_link(aicwf_vif, cfm.ch_idx, chandef);
		if (aicwf_hw->cur_chanctx == aicwf_vif->ch_index)
			aicwf_radar_detection_enable(&aicwf_hw->radar,
						     AICWF_RADAR_DETECT_REPORT,
						     AICWF_RADAR_RIU);
		spin_unlock_bh(&aicwf_hw->cb_lock);
	} else {
		return -EIO;
	}
	return 0;
}

/*
 * @update_ft_ies: Provide updated Fast BSS Transition information to the
 *	driver. If the SME is in the driver/firmware, this information can be
 *	used in building Authentication and Reassociation Request frames.
 */
static int aicwf_cfg80211_update_ft_ies(struct wiphy *wiphy, struct net_device *dev,
					struct cfg80211_update_ft_ies_params *ftie)
{
	return 0;
}

/*
 * @set_cqm_rssi_config: Configure connection quality monitor RSSI threshold.
 */
static int aicwf_cfg80211_set_cqm_rssi_config(struct wiphy *wiphy,
					      struct net_device *dev,
					      s32 rssi_thold,
					      u32 rssi_hyst)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);

	return aicwf_send_cfg_rssi_req(aicwf_hw, aicwf_vif->vif_index, rssi_thold,
				      rssi_hyst);
}

/*
 *
 * @channel_switch: initiate channel-switch procedure (with CSA). Driver is
 *	responsible for veryfing if the switch is possible. Since this is
 *	inherently tricky driver may decide to disconnect an interface later
 *	with cfg80211_stop_iface(). This doesn't mean driver can accept
 *	everything. It should do it's best to verify requests and reject them
 *	as soon as possible.
 */
static int __maybe_unused aicwf_cfg80211_channel_switch(struct wiphy *wiphy,
							struct net_device *dev,
							struct cfg80211_csa_settings *params)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *vif = netdev_priv(dev);
	struct aicwf_bcn *bcn, *bcn_after;
	struct aicwf_csa *csa;
	u16 csa_oft[BCN_MAX_CSA_CPT];
	u8 *buf;
	int i, error = 0;

	if (vif->ap.csa)
		return -EBUSY;

	if (params->n_counter_offsets_beacon > BCN_MAX_CSA_CPT)
		return -EINVAL;

	/* Build the new beacon with CSA IE */
	bcn = &vif->ap.bcn;
	buf = aicwf_build_bcn(bcn, &params->beacon_csa);
	if (!buf)
		return -ENOMEM;

	memset(csa_oft, 0, sizeof(csa_oft));
	for (i = 0; i < params->n_counter_offsets_beacon; i++)
		csa_oft[i] =
			params->counter_offsets_beacon[i] + bcn->head_len + bcn->tim_len;

	/* If count is set to 0 (i.e anytime after this beacon) force it to 2 */
	if (params->count == 0) {
		params->count = 2;
		for (i = 0; i < params->n_counter_offsets_beacon; i++)
			buf[csa_oft[i]] = 2;
	}

	error = aicwf_send_bcn(aicwf_hw, buf, vif->vif_index, bcn->len);
	if (error)
		goto end;

	/* Build the beacon to use after CSA. It will only be sent to fw once
	 * CSA is over, but do it before sending the beacon as it must be ready
	 * when CSA is finished.
	 */
	csa = kzalloc_obj(*csa, GFP_KERNEL);
	if (!csa) {
		error = -ENOMEM;
		goto end;
	}

	bcn_after = &csa->bcn;
	buf = aicwf_build_bcn(bcn_after, &params->beacon_after);
	if (!buf) {
		error = -ENOMEM;
		aicwf_del_csa(vif);
		goto end;
	}

	error = aicwf_send_bcn(aicwf_hw, buf, vif->vif_index, bcn_after->len);
	if (error)
		goto end;

	vif->ap.csa = csa;
	csa->vif = vif;
	csa->chandef = params->chandef;

	/* Send new Beacon. FW will extract channel and count from the beacon */
	error = aicwf_send_bcn_change(aicwf_hw, vif->vif_index, 0, bcn->len,
				      bcn->head_len, bcn->tim_len, csa_oft);

	if (error) {
		aicwf_del_csa(vif);
		goto end;
	} else {
		INIT_WORK(&csa->work, aicwf_csa_finish);
		cfg80211_ch_switch_started_notify(dev, &csa->chandef, 0, params->count,
						  false);
	}
end:
	return error;
}

/*
 * @tdls_oper: execute TDLS operation
 */
static int __maybe_unused aicwf_cfg80211_tdls_oper(struct wiphy *wiphy,
						   struct net_device *dev,
						   const u8 *peer, enum nl80211_tdls_operation oper)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	int error;

	if (oper != NL80211_TDLS_DISABLE_LINK)
		return 0;

	if (!aicwf_vif->sta.tdls_sta) {
		dev_dbg(&wiphy->dev, "tdls station %pM does not exist\n", peer);
		return -ENOLINK;
	}

	if (memcmp(aicwf_vif->sta.tdls_sta->mac_addr, peer, ETH_ALEN) == 0) {
		/* Disable Channel Switch */
		if (!aicwf_send_tdls_cancel_chan_switch_req(aicwf_hw, aicwf_vif,
							    aicwf_vif->sta.tdls_sta, NULL))
			aicwf_vif->sta.tdls_sta->tdls.chsw_en = false;

		netdev_info(dev, "del TDLS sta %d %pM\n",
			    aicwf_vif->sta.tdls_sta->sta_idx,
			    aicwf_vif->sta.tdls_sta->mac_addr);
		/* Ensure that we won't process PS change ind */
		spin_lock_bh(&aicwf_hw->cb_lock);
		aicwf_vif->sta.tdls_sta->ps.active = false;
		aicwf_vif->sta.tdls_sta->valid = false;
		spin_unlock_bh(&aicwf_hw->cb_lock);
		aicwf_txq_sta_deinit(aicwf_hw, aicwf_vif->sta.tdls_sta);
		error = aicwf_send_me_sta_del(aicwf_hw,
					      aicwf_vif->sta.tdls_sta->sta_idx,
					      true);
		if (error != 0 && error != -EPIPE)
			return error;

#ifdef CONFIG_AICWF_BFMER
		// Disable Beamformer if supported
		aicwf_bfmer_report_del(aicwf_hw, aicwf_vif->sta.tdls_sta);
		aicwf_mu_group_sta_del(aicwf_hw, aicwf_vif->sta.tdls_sta);
#endif /* CONFIG_AICWF_BFMER */

		/* Set TDLS not active */
		aicwf_vif->sta.tdls_sta->tdls.active = false;
		// Remove TDLS station
		aicwf_vif->tdls_status = TDLS_LINK_IDLE;
		aicwf_vif->sta.tdls_sta = NULL;
	}

	return 0;
}

/*
 * @tdls_channel_switch: enable TDLS channel switch
 */
static int __maybe_unused aicwf_cfg80211_tdls_channel_switch(struct wiphy *wiphy,
							     struct net_device *dev,
							     const u8 *addr, u8 oper_class,
							     struct cfg80211_chan_def *chandef)
{
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_sta *aicwf_sta = aicwf_vif->sta.tdls_sta;
	struct tdls_chan_switch_cfm cfm;
	int error;

	if (!aicwf_sta || memcmp(addr, aicwf_sta->mac_addr, ETH_ALEN)) {
		dev_dbg(&wiphy->dev, "tdls station %pM doesn't exist\n", addr);
		return -ENOLINK;
	}

	if (!aicwf_sta->tdls.chsw_allowed) {
		dev_dbg(&wiphy->dev, "tdls station %pM does not support TDLS channel switch\n", addr);
		return -EOPNOTSUPP;
	}

	error = aicwf_send_tdls_chan_switch_req(aicwf_hw, aicwf_vif, aicwf_sta,
						aicwf_sta->tdls.initiator, oper_class,
						chandef, &cfm);
	if (error)
		return error;

	if (!cfm.status) {
		aicwf_sta->tdls.chsw_en = true;
		return 0;
	}
	dev_dbg(&wiphy->dev, "tdls channel switch already enabled and only one is supported\n");
	return -EALREADY;
}

/*
 * @tdls_cancel_channel_switch: disable TDLS channel switch
 */
static void __maybe_unused
aicwf_cfg80211_tdls_cancel_channel_switch(struct wiphy *wiphy,
					  struct net_device *dev,
					  const u8 *addr)
{
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_sta *aicwf_sta = aicwf_vif->sta.tdls_sta;
	struct tdls_cancel_chan_switch_cfm cfm;

	if (!aicwf_sta)
		return;

	if (!aicwf_send_tdls_cancel_chan_switch_req(aicwf_hw, aicwf_vif, aicwf_sta,
						    &cfm))
		aicwf_sta->tdls.chsw_en = false;
}

/*
 * @change_bss: Modify parameters for a given BSS (mainly for AP mode).
 */
static int __maybe_unused aicwf_cfg80211_change_bss(struct wiphy *wiphy,
						    struct net_device *dev,
						    struct bss_parameters *params)
{
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	int res = -EOPNOTSUPP;

	if ((AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_AP ||
	     AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_P2P_GO) &&
	    params->ap_isolate > -1) {
		if (params->ap_isolate)
			aicwf_vif->ap.flags |= AICWF_AP_ISOLATE;
		else
			aicwf_vif->ap.flags &= ~AICWF_AP_ISOLATE;
		res = 0;
	}
	return res;
}

static void aicwf_convert_sta_flags(u32 flags, struct station_info *sinfo)
{
	struct nl80211_sta_flag_update *sfu;

	sinfo->filled |= BIT(NL80211_STA_INFO_STA_FLAGS);
	sfu = &sinfo->sta_flags;
	sfu->mask = BIT(NL80211_STA_FLAG_WME) | BIT(NL80211_STA_FLAG_AUTHORIZED) |
		    BIT(NL80211_STA_FLAG_ASSOCIATED) |
		    BIT(NL80211_STA_FLAG_AUTHENTICATED);

	if (flags == (u32)AICWF_DRV_STATUS_CONNECTED) {
		sfu->set |= (BIT(NL80211_STA_FLAG_WME) | BIT(NL80211_STA_FLAG_AUTHORIZED) |
			     BIT(NL80211_STA_FLAG_ASSOCIATED) |
			     BIT(NL80211_STA_FLAG_AUTHENTICATED));
	}
	sfu->mask |= BIT(NL80211_STA_FLAG_TDLS_PEER);
	sfu->set &= ~BIT(NL80211_STA_FLAG_TDLS_PEER);
}

static void aicwf_fill_bss_param(struct station_info *sinfo,
				 struct aicwf_vif *vif)
{
	u16 capability = 0;

	sinfo->filled |= BIT(NL80211_STA_INFO_BSS_PARAM);
	sinfo->bss_param.beacon_interval =
		(vif->sta.b_interval > 0) ? vif->sta.b_interval : 100;
	sinfo->bss_param.dtim_period =
		(vif->sta.dtim_peroid > 0) ? vif->sta.dtim_peroid : 1;

	capability = vif->sta.capability;
	if (capability & WLAN_CAPABILITY_SHORT_PREAMBLE)
		sinfo->bss_param.flags |= BSS_PARAM_FLAGS_SHORT_PREAMBLE;
	if (capability & WLAN_CAPABILITY_SHORT_SLOT_TIME)
		sinfo->bss_param.flags |= BSS_PARAM_FLAGS_SHORT_SLOT_TIME;
}

static int aicwf_fill_station_info(struct aicwf_sta *sta, struct aicwf_vif *vif,
				   struct station_info *sinfo)
{
	struct aicwf_sta_stats *stats = &sta->stats;
	struct rx_vector_1 *rx_vect1 = &stats->last_rx.rx_vect1;
	union aicwf_rate_ctrl_info *rate_info;
	struct mm_get_sta_info_cfm cfm;

	aicwf_send_get_sta_info_req(vif->aicwf_hw, sta->sta_idx, &cfm);
	sinfo->tx_failed = cfm.txfailed;
	rate_info = (union aicwf_rate_ctrl_info *)&cfm.rate_info;

	struct aicwf_hw *aicwf_hw = vif->aicwf_hw;

	if (aicwf_hw)
		dev_dbg(aicwf_hw->dev,
			"modTx%d:%d TxIndex:%d ModRx%d:%d RxHTIndex:%d RxVHTIndex:%d RxHEIndex:%d RSSI:%d\n",
			rate_info->bw_tx, rate_info->format_mod_tx,
			rate_info->mcs_index_tx, rx_vect1->ch_bw, rx_vect1->format_mod,
			rx_vect1->ht.mcs, rx_vect1->vht.mcs, rx_vect1->he.mcs,
			(s8)cfm.rssi);

	switch (rate_info->format_mod_tx) {
	case FORMATMOD_NON_HT:
	case FORMATMOD_NON_HT_DUP_OFDM:
		sinfo->txrate.flags = 0;
		sinfo->txrate.legacy = tx_legrates_lut_rate[rate_info->mcs_index_tx];
		break;
	case FORMATMOD_HT_MF:
	case FORMATMOD_HT_GF:
		sinfo->txrate.flags = RATE_INFO_FLAGS_MCS;
		sinfo->txrate.mcs = rate_info->mcs_index_tx;
		break;
	case FORMATMOD_VHT:
		sinfo->txrate.flags = RATE_INFO_FLAGS_VHT_MCS;
		sinfo->txrate.mcs = rate_info->mcs_index_tx;
		break;
	case FORMATMOD_HE_MU:
	case FORMATMOD_HE_SU:
	case FORMATMOD_HE_ER:
		sinfo->txrate.flags = RATE_INFO_FLAGS_HE_MCS;
		sinfo->txrate.mcs = rate_info->mcs_index_tx;
		break;
	default:
		return -EINVAL;
	}
	switch (rate_info->bw_tx) {
	case PHY_CHNL_BW_20:
		sinfo->txrate.bw = RATE_INFO_BW_20;
		break;
	case PHY_CHNL_BW_40:
		sinfo->txrate.bw = RATE_INFO_BW_40;
		break;
	case PHY_CHNL_BW_80:
		sinfo->txrate.bw = RATE_INFO_BW_80;
		break;
	case PHY_CHNL_BW_160:
		sinfo->txrate.bw = RATE_INFO_BW_160;
		break;
	default:
		sinfo->txrate.bw = RATE_INFO_BW_HE_RU;
		break;
	}

	sinfo->txrate.nss = 1;
	sinfo->filled |=
		(BIT(NL80211_STA_INFO_TX_BITRATE) | BIT(NL80211_STA_INFO_TX_FAILED));

	if (AICWF_VIF_TYPE(vif) == NL80211_IFTYPE_STATION ||
	    AICWF_VIF_TYPE(vif) == NL80211_IFTYPE_P2P_CLIENT) {
		sinfo->connected_time =
			jiffies_to_msecs(jiffies - vif->sta.link_time) / 1000;
		sinfo->filled |= BIT(NL80211_STA_INFO_CONNECTED_TIME);
	}

	sinfo->inactive_time =
		jiffies_to_msecs(jiffies - vif->aicwf_hw->stats.last_tx);
	sinfo->rx_bytes = vif->net_stats.rx_bytes;
	sinfo->tx_bytes = vif->net_stats.tx_bytes;
	sinfo->tx_packets = vif->net_stats.tx_packets;
	sinfo->rx_packets = vif->net_stats.rx_packets;
	sinfo->signal = (s8)cfm.rssi;
	sinfo->rxrate.nss = 1;

	switch (rx_vect1->ch_bw) {
	case PHY_CHNL_BW_20:
		sinfo->rxrate.bw = RATE_INFO_BW_20;
		break;
	case PHY_CHNL_BW_40:
		sinfo->rxrate.bw = RATE_INFO_BW_40;
		break;
	case PHY_CHNL_BW_80:
		sinfo->rxrate.bw = RATE_INFO_BW_80;
		break;
	case PHY_CHNL_BW_160:
		sinfo->rxrate.bw = RATE_INFO_BW_160;
		break;
	default:
		sinfo->rxrate.bw = RATE_INFO_BW_HE_RU;
		break;
	}

	switch (rx_vect1->format_mod) {
	case FORMATMOD_NON_HT:
	case FORMATMOD_NON_HT_DUP_OFDM:
		sinfo->rxrate.flags = 0;
		sinfo->rxrate.legacy = legrates_lut[rx_vect1->leg_rate].rate;
		break;
	case FORMATMOD_HT_MF:
	case FORMATMOD_HT_GF:
		sinfo->rxrate.flags = RATE_INFO_FLAGS_MCS;
		if (rx_vect1->ht.short_gi)
			sinfo->rxrate.flags |= RATE_INFO_FLAGS_SHORT_GI;
		sinfo->rxrate.mcs = rx_vect1->ht.mcs;
		break;
	case FORMATMOD_VHT:
		sinfo->rxrate.flags = RATE_INFO_FLAGS_VHT_MCS;
		if (rx_vect1->vht.short_gi)
			sinfo->rxrate.flags |= RATE_INFO_FLAGS_SHORT_GI;
		sinfo->rxrate.mcs = rx_vect1->vht.mcs;
		break;
	case FORMATMOD_HE_MU:
		sinfo->rxrate.he_ru_alloc = rx_vect1->he.ru_size;
		fallthrough;
	case FORMATMOD_HE_SU:
	case FORMATMOD_HE_ER:
		sinfo->rxrate.flags = RATE_INFO_FLAGS_HE_MCS;
		sinfo->rxrate.mcs = rx_vect1->he.mcs;
		sinfo->rxrate.he_gi = rx_vect1->he.gi_type;
		sinfo->rxrate.he_dcm = rx_vect1->he.dcm;
		break;
	default:
		return -EINVAL;
	}
	sinfo->filled |=
		(BIT(NL80211_STA_INFO_INACTIVE_TIME) |
		 BIT(NL80211_STA_INFO_RX_BYTES64) | BIT(NL80211_STA_INFO_TX_BYTES64) |
		 BIT(NL80211_STA_INFO_RX_PACKETS) | BIT(NL80211_STA_INFO_TX_PACKETS) |
		 BIT(NL80211_STA_INFO_SIGNAL) | BIT(NL80211_STA_INFO_RX_BITRATE));
	return 0;
}

/*
 * @get_station: get station information for the station identified by @mac
 */
static int aicwf_cfg80211_get_station(struct wiphy *wiphy,
				      struct wireless_dev *wdev,
				      const u8 *mac,
				      struct station_info *sinfo)
{
	struct aicwf_vif *vif = container_of(wdev, struct aicwf_vif, wdev);
	struct aicwf_sta *sta = NULL;

	if (AICWF_VIF_TYPE(vif) == NL80211_IFTYPE_MONITOR) {
		return -EINVAL;
	} else if (AICWF_VIF_TYPE(vif) == NL80211_IFTYPE_STATION ||
		 AICWF_VIF_TYPE(vif) == NL80211_IFTYPE_P2P_CLIENT) {
		if (vif->sta.ap && ether_addr_equal(vif->sta.ap->mac_addr, mac))
			sta = vif->sta.ap;
		if (sta) {
			aicwf_convert_sta_flags((u32)atomic_read(&vif->drv_conn_state),
						sinfo);
			aicwf_fill_bss_param(sinfo, vif);
			return aicwf_fill_station_info(sta, vif, sinfo);
		}
	} else {
		struct aicwf_sta *sta_iter;

		spin_lock_bh(&vif->aicwf_hw->cb_lock);
		list_for_each_entry(sta_iter, &vif->ap.sta_list, list) {
			if (sta_iter->valid && ether_addr_equal(sta_iter->mac_addr, mac)) {
				sta = sta_iter;
				break;
			}
		}
		spin_unlock_bh(&vif->aicwf_hw->cb_lock);
		if (sta)
			return aicwf_fill_station_info(sta, vif, sinfo);
	}

	return -ENOENT;
}

/*
 * @dump_station: dump station callback -- resume dump at index @idx
 */
static int aicwf_cfg80211_dump_station(struct wiphy *wiphy,
				       struct wireless_dev *wdev, int idx, u8 *mac,
				       struct station_info *sinfo)
{
	struct aicwf_vif *aicwf_vif = container_of(wdev, struct aicwf_vif, wdev);
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_sta *sta_iter, *sta = NULL;
	struct mesh_peer_info_cfm peer_info_cfm;
	struct cfg80211_bss *bss = NULL;
	const struct cfg80211_bss_ies *ies;
	const u8 *tim = NULL;
	int i = 0;

	if (AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_STATION ||
	    AICWF_VIF_TYPE(aicwf_vif) == NL80211_IFTYPE_P2P_CLIENT) {
		if (idx == 0) {
			bss = cfg80211_get_bss(wiphy, NULL, aicwf_vif->sta.bssid,
					       aicwf_vif->sta.ssid, aicwf_vif->sta.ssid_len,
					       wdev->conn_bss_type,
					       IEEE80211_PRIVACY_ANY);
			if (bss) {
				aicwf_vif->sta.capability = bss->capability;
				aicwf_vif->sta.b_interval = bss->beacon_interval;
				rcu_read_lock();
				ies = rcu_dereference(bss->beacon_ies);
				if (ies && ies->len > 0) {
					tim = cfg80211_find_ie(WLAN_EID_TIM,
							       ies->data, ies->len);
					if (tim && tim[1] >= 2)
						aicwf_vif->sta.dtim_peroid = *(tim + 3);
				}
				rcu_read_unlock();
				cfg80211_put_bss(wiphy, bss);
			}
			memcpy(mac, aicwf_vif->sta.bssid, ETH_ALEN);
			return aicwf_cfg80211_get_station(wiphy, wdev, mac, sinfo);
		}
		return -ENOENT;
	}

	if (AICWF_VIF_TYPE(aicwf_vif) != NL80211_IFTYPE_MESH_POINT)
		return -EOPNOTSUPP;

	list_for_each_entry(sta_iter, &aicwf_vif->ap.sta_list, list) {
		if (i < idx) {
			i++;
			continue;
		}
		sta = sta_iter;
		break;
	}

	if (!sta)
		return -ENOENT;

	/* Forward the information to the UMAC */
	if (aicwf_send_mesh_peer_info_req(aicwf_hw, aicwf_vif, sta->sta_idx,
					  &peer_info_cfm))
		return -ENOMEM;

	/* Copy peer MAC address */
	memcpy(mac, &sta->mac_addr, ETH_ALEN);

	/* Fill station information */
	sinfo->llid = peer_info_cfm.local_link_id;
	sinfo->plid = peer_info_cfm.peer_link_id;
	sinfo->plink_state = peer_info_cfm.link_state;
	sinfo->local_pm = peer_info_cfm.local_ps_mode;
	sinfo->peer_pm = peer_info_cfm.peer_ps_mode;
	sinfo->nonpeer_pm = peer_info_cfm.non_peer_ps_mode;
	sinfo->filled =
		(BIT(NL80211_STA_INFO_LLID) | BIT(NL80211_STA_INFO_PLID) |
		 BIT(NL80211_STA_INFO_PLINK_STATE) | BIT(NL80211_STA_INFO_LOCAL_PM) |
		 BIT(NL80211_STA_INFO_PEER_PM) | BIT(NL80211_STA_INFO_NONPEER_PM));

	return 0;
}

/*
 * @add_mpath: add a fixed mesh path
 */
static int __maybe_unused aicwf_cfg80211_add_mpath(struct wiphy *wiphy,
						   struct net_device *dev,
						   const u8 *dst, const u8 *next_hop)
{
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct mesh_path_update_cfm cfm;

	if (AICWF_VIF_TYPE(aicwf_vif) != NL80211_IFTYPE_MESH_POINT)
		return -EOPNOTSUPP;

	return aicwf_send_mesh_path_update_req(aicwf_hw, aicwf_vif, dst, next_hop,
					      &cfm);
}

/*
 * @del_mpath: delete a given mesh path
 */
static int __maybe_unused aicwf_cfg80211_del_mpath(struct wiphy *wiphy,
						   struct net_device *dev,
						   const u8 *dst)
{
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct mesh_path_update_cfm cfm;

	if (AICWF_VIF_TYPE(aicwf_vif) != NL80211_IFTYPE_MESH_POINT)
		return -EOPNOTSUPP;

	return aicwf_send_mesh_path_update_req(aicwf_hw, aicwf_vif, dst, NULL, &cfm);
}

/*
 * @change_mpath: change a given mesh path
 */
static int __maybe_unused aicwf_cfg80211_change_mpath(struct wiphy *wiphy,
						      struct net_device *dev,
						      const u8 *dst, const u8 *next_hop)
{
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct mesh_path_update_cfm cfm;

	if (AICWF_VIF_TYPE(aicwf_vif) != NL80211_IFTYPE_MESH_POINT)
		return -EOPNOTSUPP;

	return aicwf_send_mesh_path_update_req(aicwf_hw, aicwf_vif,
					      dst, next_hop, &cfm);
}

/*
 * @get_mpath: get a mesh path for the given parameters
 */
static int __maybe_unused aicwf_cfg80211_get_mpath(struct wiphy *wiphy,
						   struct net_device *dev,
						   u8 *dst, u8 *next_hop,
						   struct mpath_info *pinfo)
{
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct aicwf_mesh_path *mesh_path = NULL;
	struct aicwf_mesh_path *cur;

	if (AICWF_VIF_TYPE(aicwf_vif) != NL80211_IFTYPE_MESH_POINT)
		return -EOPNOTSUPP;

	list_for_each_entry(cur, &aicwf_vif->ap.mpath_list, list) {
		/*
		 * Compare the path target address and the provided destination address
		 */
		if (memcmp(dst, &cur->tgt_mac_addr, ETH_ALEN))
			continue;

		mesh_path = cur;
		break;
	}

	if (!mesh_path)
		return -ENOENT;

	/* Copy next HOP MAC address */
	if (mesh_path->p_nhop_sta)
		memcpy(next_hop, &mesh_path->p_nhop_sta->mac_addr, ETH_ALEN);

	/* Fill path information */
	pinfo->filled = 0;
	pinfo->generation = aicwf_vif->ap.generation;

	return 0;
}

/*
 * @dump_mpath: dump mesh path callback -- resume dump at index @idx
 */
static int __maybe_unused aicwf_cfg80211_dump_mpath(struct wiphy *wiphy,
						    struct net_device *dev,
						    int idx, u8 *dst, u8 *next_hop,
						    struct mpath_info *pinfo)
{
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct aicwf_mesh_path *mesh_path = NULL;
	struct aicwf_mesh_path *cur;
	int i = 0;

	if (AICWF_VIF_TYPE(aicwf_vif) != NL80211_IFTYPE_MESH_POINT)
		return -EOPNOTSUPP;

	list_for_each_entry(cur, &aicwf_vif->ap.mpath_list, list) {
		if (i < idx) {
			i++;
			continue;
		}

		mesh_path = cur;
		break;
	}

	if (!mesh_path)
		return -ENOENT;

	/* Copy target and next hop MAC address */
	memcpy(dst, &mesh_path->tgt_mac_addr, ETH_ALEN);
	if (mesh_path->p_nhop_sta)
		memcpy(next_hop, &mesh_path->p_nhop_sta->mac_addr, ETH_ALEN);

	/* Fill path information */
	pinfo->filled = 0;
	pinfo->generation = aicwf_vif->ap.generation;

	return 0;
}

/*
 * @get_mpp: get a mesh proxy path for the given parameters
 */
static int __maybe_unused aicwf_cfg80211_get_mpp(struct wiphy *wiphy,
						 struct net_device *dev,
						 u8 *dst, u8 *mpp, struct mpath_info *pinfo)
{
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct aicwf_mesh_proxy *mesh_proxy = NULL;
	struct aicwf_mesh_proxy *cur;

	if (AICWF_VIF_TYPE(aicwf_vif) != NL80211_IFTYPE_MESH_POINT)
		return -EOPNOTSUPP;

	list_for_each_entry(cur, &aicwf_vif->ap.proxy_list, list) {
		if (cur->local)
			continue;

		/*
		 * Compare the path target address and the provided destination address
		 */
		if (memcmp(dst, &cur->ext_sta_addr, ETH_ALEN))
			continue;

		mesh_proxy = cur;
		break;
	}

	if (!mesh_proxy)
		return -ENOENT;

	memcpy(mpp, &mesh_proxy->proxy_addr, ETH_ALEN);

	/* Fill path information */
	pinfo->filled = 0;
	pinfo->generation = aicwf_vif->ap.generation;

	return 0;
}

/*
 * @dump_mpp: dump mesh proxy path callback -- resume dump at index @idx
 */
static int __maybe_unused aicwf_cfg80211_dump_mpp(struct wiphy *wiphy,
						  struct net_device *dev,
						  int idx, u8 *dst, u8 *mpp,
						  struct mpath_info *pinfo)
{
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct aicwf_mesh_proxy *mesh_proxy = NULL;
	struct aicwf_mesh_proxy *cur;
	int i = 0;

	if (AICWF_VIF_TYPE(aicwf_vif) != NL80211_IFTYPE_MESH_POINT)
		return -EOPNOTSUPP;

	list_for_each_entry(cur, &aicwf_vif->ap.proxy_list, list) {
		if (cur->local)
			continue;

		if (i < idx) {
			i++;
			continue;
		}

		mesh_proxy = cur;
		break;
	}

	if (!mesh_proxy)
		return -ENOENT;

	/* Copy target MAC address */
	memcpy(dst, &mesh_proxy->ext_sta_addr, ETH_ALEN);
	memcpy(mpp, &mesh_proxy->proxy_addr, ETH_ALEN);

	/* Fill path information */
	pinfo->filled = 0;
	pinfo->generation = aicwf_vif->ap.generation;

	return 0;
}

/*
 * @get_mesh_config: Get the current mesh configuration
 */
static int __maybe_unused aicwf_cfg80211_get_mesh_config(struct wiphy *wiphy,
							 struct net_device *dev,
							 struct mesh_config *conf)
{
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);

	if (AICWF_VIF_TYPE(aicwf_vif) != NL80211_IFTYPE_MESH_POINT)
		return -EOPNOTSUPP;

	return 0;
}

/*
 * @update_mesh_config: Update mesh parameters on a running mesh.
 */
static int __maybe_unused aicwf_cfg80211_update_mesh_config(struct wiphy *wiphy,
							    struct net_device *dev, u32 mask,
							    const struct mesh_config *nconf)
{
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct mesh_update_cfm cfm;
	int status;

	if (AICWF_VIF_TYPE(aicwf_vif) != NL80211_IFTYPE_MESH_POINT)
		return -EOPNOTSUPP;

	if (mask & CO_BIT(NL80211_MESHCONF_POWER_MODE - 1)) {
		aicwf_vif->ap.next_mesh_pm = nconf->power_mode;

		if (!list_empty(&aicwf_vif->ap.sta_list)) {
			// If there are mesh links we don't want to update the power mode
			// It will be updated with aicwf_update_mesh_power_mode() when the
			// ps mode of a link is updated or when a new link is added/removed
			mask &= ~BIT(NL80211_MESHCONF_POWER_MODE - 1);

			if (!mask)
				return 0;
		}
	}

	status = aicwf_send_mesh_update_req(aicwf_hw, aicwf_vif, mask, nconf, &cfm);

	if (!status && cfm.status != 0)
		status = -EINVAL;

	return status;
}

/*
 * @join_mesh: join the mesh network with the specified parameters
 * (invoked with the wireless_dev mutex held)
 */
static int __maybe_unused aicwf_cfg80211_join_mesh(struct wiphy *wiphy,
						   struct net_device *dev,
						   const struct mesh_config *conf,
						   const struct mesh_setup *setup)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct mesh_start_cfm mesh_start_cfm;
	int error = 0;
	u8 txq_status = 0;
	/* STA for BC/MC traffic */
	struct aicwf_sta *sta;

	if (AICWF_VIF_TYPE(aicwf_vif) != NL80211_IFTYPE_MESH_POINT)
		return -EOPNOTSUPP;

	/* Forward the information to the UMAC */
	error = aicwf_send_mesh_start_req(aicwf_hw, aicwf_vif, conf, setup,
					  &mesh_start_cfm);
	if (error)
		return error;

	/* Check the status */
	switch (mesh_start_cfm.status) {
	case CO_OK:
		aicwf_vif->ap.bcmc_index = mesh_start_cfm.bcmc_idx;
		aicwf_vif->ap.flags = 0;
		aicwf_vif->use_4addr = true;
		aicwf_vif->user_mpm = setup->user_mpm;

		sta = &aicwf_hw->sta_table[mesh_start_cfm.bcmc_idx];
		sta->valid = true;
		sta->aid = 0;
		sta->sta_idx = mesh_start_cfm.bcmc_idx;
		sta->ch_idx = mesh_start_cfm.ch_idx;
		sta->vif_idx = aicwf_vif->vif_index;
		sta->qos = true;
		sta->acm = 0;
		sta->ps.active = false;
		aicwf_mu_group_sta_init(sta, NULL);
		spin_lock_bh(&aicwf_hw->cb_lock);
		aicwf_chanctx_link(aicwf_vif, mesh_start_cfm.ch_idx,
				   (struct cfg80211_chan_def *)(&setup->chandef));

		if (aicwf_hw->cur_chanctx != mesh_start_cfm.ch_idx)
			txq_status = AICWF_TXQ_STOP_CHAN;

		aicwf_txq_vif_init(aicwf_hw, aicwf_vif, txq_status);
		spin_unlock_bh(&aicwf_hw->cb_lock);

		netif_tx_start_all_queues(dev);
		netif_carrier_on(dev);

		/* If the AP channel is already the active, we probably skip radar
		 * activation on MM_CHANNEL_SWITCH_IND (unless another vif use this
		 * ctxt). In anycase retest if radar detection must be activated
		 */
		if (aicwf_hw->cur_chanctx == mesh_start_cfm.ch_idx)
			aicwf_radar_detection_enable_on_cur_channel(aicwf_hw);

		break;

	case CO_BUSY:
		error = -EINPROGRESS;
		break;

	default:
		error = -EIO;
		break;
	}

	/* Print information about the operation */
	if (error)
		netdev_info(dev, "failed to start MP %d\n", error);
	else
		netdev_info(dev, "mp started: ch=%d, bcmc_idx=%d\n", aicwf_vif->ch_index,
			    aicwf_vif->ap.bcmc_index);

	return error;
}

/*
 * @leave_mesh: leave the current mesh network
 * (invoked with the wireless_dev mutex held)
 */
static int __maybe_unused aicwf_cfg80211_leave_mesh(struct wiphy *wiphy,
						    struct net_device *dev)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	struct aicwf_vif *aicwf_vif = netdev_priv(dev);
	struct mesh_stop_cfm mesh_stop_cfm;
	int error = 0;

	error = aicwf_send_mesh_stop_req(aicwf_hw, aicwf_vif, &mesh_stop_cfm);

	if (error == 0) {
		/* Check the status */
		switch (mesh_stop_cfm.status) {
		case CO_OK:
			spin_lock_bh(&aicwf_hw->cb_lock);
			aicwf_chanctx_unlink(aicwf_vif);
			aicwf_radar_cancel_cac(&aicwf_hw->radar);
			spin_unlock_bh(&aicwf_hw->cb_lock);
			/* delete BC/MC STA */
			aicwf_txq_vif_deinit(aicwf_hw, aicwf_vif);
			aicwf_del_bcn(&aicwf_vif->ap.bcn);

			netif_tx_stop_all_queues(dev);
			netif_carrier_off(dev);

			break;

		default:
			error = -EIO;
			break;
		}
	}

	if (error)
		netdev_info(dev, "failed to stop MP\n");
	else
		netdev_info(dev, "mp stopped\n");

	return 0;
}

static struct cfg80211_ops aicwf_cfg80211_ops = {
	.add_virtual_intf = aicwf_cfg80211_add_iface,
	.del_virtual_intf = aicwf_cfg80211_del_iface,
	.change_virtual_intf = aicwf_cfg80211_change_iface,
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	.start_p2p_device = aicwf_cfgp2p_start_p2p_device,
	.stop_p2p_device = aicwf_cfgp2p_stop_p2p_device,
#endif
	.scan = aicwf_cfg80211_scan,
	.connect = aicwf_cfg80211_connect,
	.disconnect = aicwf_cfg80211_disconnect,
	.add_key = aicwf_cfg80211_add_key,
	.get_key = aicwf_cfg80211_get_key,
	.del_key = aicwf_cfg80211_del_key,
	.set_default_key = aicwf_cfg80211_set_default_key,
	.set_default_mgmt_key = aicwf_cfg80211_set_default_mgmt_key,
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	.add_station = aicwf_cfg80211_add_station,
	.del_station = aicwf_cfg80211_del_station,
#endif
	.change_station = aicwf_cfg80211_change_station,
	.mgmt_tx = aicwf_cfg80211_mgmt_tx,
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	.start_ap = aicwf_cfg80211_start_ap,
	.change_beacon = aicwf_cfg80211_change_beacon,
	.stop_ap = aicwf_cfg80211_stop_ap,
	.set_monitor_channel = aicwf_cfg80211_set_monitor_channel,
#endif
	//  .mgmt_frame_register = aicwf_cfg80211_mgmt_frame_register,
	/*
	 * unused interface
	 */
	.set_wiphy_params = aicwf_cfg80211_set_wiphy_params,
	.set_txq_params = aicwf_cfg80211_set_txq_params,
	.set_tx_power = aicwf_cfg80211_set_tx_power,
	//    .get_tx_power = aicwf_cfg80211_get_tx_power,
	.get_station = aicwf_cfg80211_get_station,
	.dump_station = aicwf_cfg80211_dump_station,
	.remain_on_channel = aicwf_cfg80211_remain_on_channel,
	.cancel_remain_on_channel = aicwf_cfg80211_cancel_remain_on_channel,
	.dump_survey = aicwf_cfg80211_dump_survey,
	.get_channel = aicwf_cfg80211_get_channel,
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	.start_radar_detection = aicwf_cfg80211_start_radar_detection,
#endif
	.update_ft_ies = aicwf_cfg80211_update_ft_ies,
	.set_cqm_rssi_config = aicwf_cfg80211_set_cqm_rssi_config,
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	.channel_switch = aicwf_cfg80211_channel_switch,
	.tdls_channel_switch = aicwf_cfg80211_tdls_channel_switch,
	.tdls_cancel_channel_switch = aicwf_cfg80211_tdls_cancel_channel_switch,
	//.tdls_mgmt = aicwf_cfg80211_tdls_mgmt,
	/*
	 * unused interface
	 */
	.tdls_oper = aicwf_cfg80211_tdls_oper,
	.change_bss = aicwf_cfg80211_change_bss,
#endif
	.external_auth = aicwf_cfg80211_external_auth,
#ifdef CONFIG_AIC8800_SCHED_SCAN
	.sched_scan_start = aicwf_cfg80211_sched_scan_start,
	.sched_scan_stop = aicwf_cfg80211_sched_scan_stop,
#endif
};

/*********************************************************************
 * Init/Exit functions
 *********************************************************************/
static void aicwf_wdev_unregister(struct aicwf_hw *aicwf_hw)
{
	struct aicwf_vif *aicwf_vif, *tmp;

	/* RX must not queue APM work again while interfaces are being removed. */
	disable_work_sync(&aicwf_hw->apm_staloss_work);
	timer_shutdown_sync(&aicwf_hw->p2p_alive_timer);
	rtnl_lock();
	/* ndo_stop still needs TX, RX and firmware confirmations. */
	cfg80211_shutdown_all_interfaces(aicwf_hw->wiphy);
	wiphy_lock(aicwf_hw->wiphy);
	aicwf_sdio_quiesce(aicwf_hw->sdiodev);
	aicwf_platform_off(aicwf_hw, NULL);
	aicwf_cmd_mgr_deinit(aicwf_hw->cmd_mgr);
	list_for_each_entry_safe(aicwf_vif, tmp, &aicwf_hw->vifs, list)
		aicwf_cfg80211_del_iface(aicwf_hw->wiphy, &aicwf_vif->wdev);
	wiphy_unlock(aicwf_hw->wiphy);
	rtnl_unlock();
}

static void aicwf_set_vers(struct aicwf_hw *aicwf_hw)
{
	u32 vers = aicwf_hw->version_cfm.version_lmac;

	snprintf(aicwf_hw->wiphy->fw_version, sizeof(aicwf_hw->wiphy->fw_version),
		 "%d.%d.%d.%d", (vers & (0xff << 24)) >> 24,
		 (vers & (0xff << 16)) >> 16, (vers & (0xff << 8)) >> 8,
		 (vers & (0xff << 0)) >> 0);
}

static void aicwf_reg_notifier(struct wiphy *wiphy,
			       struct regulatory_request *request)
{
	struct aicwf_hw *aicwf_hw = wiphy_priv(wiphy);
	int ret;

	/* cfg80211 has already applied the rules to this wiphy's channels. */
	aicwf_radar_set_domain(&aicwf_hw->radar, request->dfs_region);
	ret = aicwf_send_me_chan_config_req(aicwf_hw);
	if (ret)
		cfg80211_shutdown_all_interfaces(wiphy);
}

#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
static void aicwf_enable_mesh(struct aicwf_hw *aicwf_hw)
{
	struct wiphy *wiphy = aicwf_hw->wiphy;

	if (!aicwf_mod_params.mesh)
		return;

	aicwf_cfg80211_ops.get_station = aicwf_cfg80211_get_station;
	aicwf_cfg80211_ops.dump_station = aicwf_cfg80211_dump_station;
	aicwf_cfg80211_ops.add_mpath = aicwf_cfg80211_add_mpath;
	aicwf_cfg80211_ops.del_mpath = aicwf_cfg80211_del_mpath;
	aicwf_cfg80211_ops.change_mpath = aicwf_cfg80211_change_mpath;
	aicwf_cfg80211_ops.get_mpath = aicwf_cfg80211_get_mpath;
	aicwf_cfg80211_ops.dump_mpath = aicwf_cfg80211_dump_mpath;
	aicwf_cfg80211_ops.get_mpp = aicwf_cfg80211_get_mpp;
	aicwf_cfg80211_ops.dump_mpp = aicwf_cfg80211_dump_mpp;
	aicwf_cfg80211_ops.get_mesh_config = aicwf_cfg80211_get_mesh_config;
	aicwf_cfg80211_ops.update_mesh_config = aicwf_cfg80211_update_mesh_config;
	aicwf_cfg80211_ops.join_mesh = aicwf_cfg80211_join_mesh;
	aicwf_cfg80211_ops.leave_mesh = aicwf_cfg80211_leave_mesh;

	wiphy->flags |= (WIPHY_FLAG_MESH_AUTH | WIPHY_FLAG_IBSS_RSN);
	wiphy->features |= NL80211_FEATURE_USERSPACE_MPM;
	wiphy->interface_modes |= BIT(NL80211_IFTYPE_MESH_POINT);

	aicwf_limits[0].types |= BIT(NL80211_IFTYPE_MESH_POINT);
	aicwf_limits_dfs[0].types |= BIT(NL80211_IFTYPE_MESH_POINT);
}
#endif

/*
 *
 */

int aicwf_ic_system_init(struct aicwf_hw *aicwf_hw)
{
	u32 mem_addr;
	struct dbg_mem_read_cfm rd_mem_addr_cfm;

	mem_addr = 0x40500000;

	if (aicwf_send_dbg_mem_read_req(aicwf_hw, mem_addr, &rd_mem_addr_cfm))
		return -1;

	aicwf_hw->chip_id = (u8)(rd_mem_addr_cfm.memdata >> 16);

	if (aicwf_send_dbg_mem_read_req(aicwf_hw, 0x00000020, &rd_mem_addr_cfm)) {
		dev_err(aicwf_hw->dev, "[0x00000020] rd fail\n");
		return -1;
	}
	aicwf_hw->chip_sub_id = (u8)(rd_mem_addr_cfm.memdata);

	dev_dbg(aicwf_hw->dev, "chip_id=%x, chip_sub_id=%x!!\n", aicwf_hw->chip_id,
		aicwf_hw->chip_sub_id);

#ifdef CONFIG_OOB
	int ret;

	ret = aic_chip_ic_system_init(aicwf_hw, &rd_mem_addr_cfm);
	if (ret) {
		dev_err(aicwf_hw->dev, "aic_chip_ic_system_init fail: %d\n", ret);
		return -1;
	}
#endif

	if (aicwf_platform_on(aicwf_hw, NULL))
		return -1;
	return 0;
}

int aicwf_ic_rf_init(struct aicwf_hw *aicwf_hw)
{
	struct mm_set_rf_calib_cfm cfm;
	int ret = 0;

	ret = aic_chip_set_rf_config(aicwf_hw, &cfm);
	if (ret)
		return -1;
	return 0;
}

/**
 * aicwf_task - Process the TX hardware queues
 * @data: Driver private data passed to the tasklet
 */
static void aicwf_task(unsigned long data)
{
	struct aicwf_hw *aicwf_hw = (struct aicwf_hw *)data;

	spin_lock_bh(&aicwf_hw->tx_lock);
	aicwf_hwq_process_all(aicwf_hw);
	spin_unlock_bh(&aicwf_hw->tx_lock);
}

static void aicwf_wakeup_sources_deinit(struct aicwf_hw *aicwf_hw)
{
	wakeup_source_unregister(aicwf_hw->ws_tx);
	wakeup_source_unregister(aicwf_hw->ws_rx);
	wakeup_source_unregister(aicwf_hw->ws_irqrx);
	wakeup_source_unregister(aicwf_hw->ws_pwrctrl);
	wakeup_source_unregister(aicwf_hw->ws_scan);
	aicwf_hw->ws_tx = NULL;
	aicwf_hw->ws_rx = NULL;
	aicwf_hw->ws_irqrx = NULL;
	aicwf_hw->ws_pwrctrl = NULL;
	aicwf_hw->ws_scan = NULL;
}

static int aicwf_wakeup_sources_init(struct aicwf_hw *aicwf_hw)
{
	if (!IS_ENABLED(CONFIG_PM_SLEEP))
		return 0;

	aicwf_hw->ws_tx = wakeup_source_register(aicwf_hw->dev, "aicwf-tx");
	if (!aicwf_hw->ws_tx)
		goto err;

	aicwf_hw->ws_rx = wakeup_source_register(aicwf_hw->dev, "aicwf-rx");
	if (!aicwf_hw->ws_rx)
		goto err;

	aicwf_hw->ws_irqrx = wakeup_source_register(aicwf_hw->dev, "aicwf-irq-rx");
	if (!aicwf_hw->ws_irqrx)
		goto err;

	aicwf_hw->ws_pwrctrl = wakeup_source_register(aicwf_hw->dev, "aicwf-pwrctrl");
	if (!aicwf_hw->ws_pwrctrl)
		goto err;

	aicwf_hw->ws_scan = wakeup_source_register(aicwf_hw->dev, "aicwf-scan");
	if (aicwf_hw->ws_scan)
		return 0;

err:
	aicwf_wakeup_sources_deinit(aicwf_hw);
	return -ENOMEM;
}

int aicwf_cfg80211_init(struct aicwf_plat *aicwf_plat, void **platform_data)
{
	struct aicwf_hw *aicwf_hw;
	int ret = 0;
	struct wiphy *wiphy;
	struct aicwf_vif *vif;
	int i;
	struct mm_get_fw_version_cfm fw_version = {};
	size_t fw_version_len;
	struct mm_get_mac_addr_cfm mac_addr_cfm __aligned(2) = {};
	struct mm_set_stack_start_cfm set_start_cfm;
#ifdef CONFIG_AIC8800_TEMP_COMP
	struct mm_set_vendor_swconfig_cfm swconfig_cfm;
#endif
	/* create a new wiphy for use with cfg80211 */
	pr_debug("sizeof(struct aicwf_hw):%d\n",
		 (int)sizeof(struct aicwf_hw));
	wiphy = wiphy_new(&aicwf_cfg80211_ops, sizeof(struct aicwf_hw));

	if (!wiphy) {
		dev_err(aicwf_platform_get_dev(aicwf_plat),
			"failed to create new wiphy\n");
		ret = -ENOMEM;
		goto err_out;
	}

	aicwf_hw = wiphy_priv(wiphy);
	aicwf_hw->wiphy = wiphy;
	aicwf_hw->plat = aicwf_plat;
	aicwf_hw->dev = aicwf_platform_get_dev(aicwf_plat);
	aicwf_hw->sdiodev = aicwf_plat->sdiodev;
	aicwf_hw->chip_ops = aic_chip_ops_select(aicwf_hw->sdiodev->chipid);
	aicwf_defrag_init(aicwf_hw);
	aicwf_plat->sdiodev->aicwf_hw = aicwf_hw;
	aicwf_hw->cmd_mgr = &aicwf_plat->sdiodev->cmd_mgr;
	aicwf_hw->mod_params = &aicwf_mod_params;
	aicwf_plat_userconfig_init(aicwf_hw);
	aicwf_hw->tcp_pacing_shift = 7;
	atomic_set(&aicwf_hw->scan_activity_held, 0);
	spin_lock_init(&aicwf_hw->scan_lock);

#ifdef CONFIG_AIC8800_SCHED_SCAN
	aicwf_hw->is_sched_scan = false;
#endif // CONFIG_AIC8800_SCHED_SCAN

	INIT_LIST_HEAD(&aicwf_hw->vifs);
	mutex_init(&aicwf_hw->reg_lock);
	init_completion(&aicwf_hw->chan_config_complete);
	aicwf_hw->tx_power_limit = S8_MAX;
	mutex_init(&aicwf_hw->mutex);
	spin_lock_init(&aicwf_hw->tx_lock);
	spin_lock_init(&aicwf_hw->cb_lock);

	tasklet_init(&aicwf_hw->task, aicwf_task, (unsigned long)aicwf_hw);
	timer_setup(&aicwf_hw->p2p_alive_timer, aicwf_p2p_alive_timeout, 0);

	INIT_WORK(&aicwf_hw->apm_staloss_work, apm_staloss_work_process);
	aicwf_hw->apm_staloss_wq = create_singlethread_workqueue("apm_staloss_wq");
	if (!aicwf_hw->apm_staloss_wq) {
		dev_err(aicwf_hw->dev, "insufficient memory to create apm_staloss workqueue\n");
		ret = -ENOMEM;
		goto err_cache;
	}

	ret = aicwf_wakeup_sources_init(aicwf_hw);
	if (ret)
		goto err_cache;
	ret = aicwf_init_aic(aicwf_hw);
	if (ret)
		goto err_cache;

	ret = aicwf_bus_start(aicwf_hw->sdiodev->bus_if);
	if (ret)
		goto err_cache;

	ret = aic_chip_fw_download(aicwf_hw);
	if (ret)
		goto err_cache;
	ret = aicwf_sdio_fw_started(aicwf_hw->sdiodev);
	if (ret)
		goto err_cache;

	/* set device pointer for wiphy */
	set_wiphy_dev(wiphy, aicwf_hw->dev);

	/* Create cache to allocate sw_txhdr */
	aicwf_hw->sw_txhdr_cache = KMEM_CACHE(aicwf_sw_txhdr, 0);
	if (!aicwf_hw->sw_txhdr_cache) {
		wiphy_err(wiphy, "Cannot allocate cache for sw TX header\n");
		ret = -ENOMEM;
		goto err_cache;
	}

	aicwf_hw->vif_started = 0;
	aicwf_hw->monitor_vif = AICWF_INVALID_VIF;
	aicwf_hw->adding_sta = false;

	for (i = 0; i < NX_VIRT_DEV_MAX + NX_REMOTE_STA_MAX; i++)
		aicwf_hw->avail_idx_map |= BIT(i);

	aicwf_hwq_init(aicwf_hw);

#ifdef CONFIG_PREALLOC_TXQ
	aicwf_hw->txq = aicwf_prealloc_txq_alloc(&aicwf_hw->sdiodev->prealloc_txq,
						 sizeof(struct aicwf_txq) * NX_NB_TXQ);
	if (!aicwf_hw->txq) {
		ret = -ENOMEM;
		goto err_cache;
	}
#endif

	for (i = 0; i < NX_NB_TXQ; i++)
		aicwf_hw->txq[i].idx = TXQ_INACTIVE;

	aicwf_mu_group_init(aicwf_hw);

	/*
	 * Initialize RoC element pointer to NULL, indicate that RoC can be started
	 */
	aicwf_hw->roc_elem = NULL;

	wiphy->mgmt_stypes = aicwf_default_mgmt_stypes;

	// init ic system
	ret = aicwf_ic_system_init(aicwf_hw);
	if (ret)
		goto err_lmac_reqs;

	ret = aic_chip_set_stack_start(aicwf_hw, &set_start_cfm);
	if (ret)
		goto err_lmac_reqs;

	pr_debug("is 5g support = %d, vendor_info = 0x%02X\n",
		 set_start_cfm.is_5g_support, set_start_cfm.vendor_info);
	aicwf_hw->band_5g_support = set_start_cfm.is_5g_support;
	aicwf_hw->vendor_info = set_start_cfm.vendor_info;

	ret = aicwf_send_get_fw_version_req(aicwf_hw, &fw_version);
	if (ret)
		goto err_lmac_reqs;
	if (fw_version.fw_version_len > sizeof(fw_version.fw_version)) {
		dev_err(aicwf_hw->dev, "invalid firmware version length: %u\n",
			fw_version.fw_version_len);
		ret = -EBADMSG;
		goto err_lmac_reqs;
	}
	dev_info(aicwf_hw->dev, "firmware version: %.*s\n",
		 (int)fw_version.fw_version_len, fw_version.fw_version);
	fw_version_len = min_t(size_t, fw_version.fw_version_len,
			       sizeof(wiphy->fw_version) - 1);
	memcpy(wiphy->fw_version, fw_version.fw_version, fw_version_len);
	wiphy->fw_version[fw_version_len] = '\0';
	fw_version_len = min_t(size_t, fw_version.fw_version_len,
			       sizeof(aicwf_hw->fw_version) - 1);
	memcpy(aicwf_hw->fw_version, fw_version.fw_version, fw_version_len);
	aicwf_hw->fw_version[fw_version_len] = '\0';

	memcpy(aicwf_hw->he_capa, aicwf_he_capa, sizeof(aicwf_he_capa));
	aicwf_hw->bands[NL80211_BAND_2GHZ] = aicwf_band_2ghz;
	memcpy(aicwf_hw->channels_2ghz, aicwf_2ghz_channels,
	       sizeof(aicwf_2ghz_channels));
	aicwf_hw->bands[NL80211_BAND_2GHZ].channels = aicwf_hw->channels_2ghz;
	ieee80211_set_sband_iftype_data(&aicwf_hw->bands[NL80211_BAND_2GHZ],
					aicwf_hw->he_capa);
	wiphy->bands[NL80211_BAND_2GHZ] = &aicwf_hw->bands[NL80211_BAND_2GHZ];
	if (aicwf_hw->band_5g_support) {
		aicwf_hw->bands[NL80211_BAND_5GHZ] = aicwf_band_5ghz;
		memcpy(aicwf_hw->channels_5ghz, aicwf_5ghz_channels,
		       sizeof(aicwf_5ghz_channels));
		aicwf_hw->bands[NL80211_BAND_5GHZ].channels = aicwf_hw->channels_5ghz;
		ieee80211_set_sband_iftype_data(&aicwf_hw->bands[NL80211_BAND_5GHZ],
						aicwf_hw->he_capa);
		wiphy->bands[NL80211_BAND_5GHZ] = &aicwf_hw->bands[NL80211_BAND_5GHZ];
	}

	wiphy->interface_modes = BIT(NL80211_IFTYPE_STATION);
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	wiphy->interface_modes |=
		BIT(NL80211_IFTYPE_AP) |
		BIT(NL80211_IFTYPE_AP_VLAN) | BIT(NL80211_IFTYPE_P2P_CLIENT) |
		BIT(NL80211_IFTYPE_P2P_GO) |
#ifndef CONFIG_AIC8800_USE_P2P0
		BIT(NL80211_IFTYPE_P2P_DEVICE) |
#endif
		BIT(NL80211_IFTYPE_MONITOR);
#endif

	/*
	 * cfg80211 wiphy_register() (net/wireless/core.c)
	 * sanity-checks every optional wiphy field and WARNs/-EINVALs on
	 * inconsistencies. Satisfy all of them in one place:
	 *  - interface modes: WDS/NAN/PD/NAN_DATA are rejected outright;
	 *  - pmsr_capa: must be NULL or carry a complete FTM capa set
	 *    (asap/non_asap, preambles, bandwidths); driver has no FTM;
	 *  - coalesce/ap_sme_capa/addresses/wowlan: must be NULL or
	 *    self-consistent; driver uses none of them;
	 *  - regulatory_flags: no REGULATORY_WIPHY_SELF_MANAGED mixed with
	 *    CUSTOM_REG/STRICT_REG/COUNTRY_IE_*; driver is not self-managed;
	 *  - max_acl_mac_addrs/bss_select_support: unused by this driver.
	 */
	wiphy->interface_modes &= ~(BIT(NL80211_IFTYPE_WDS) |
				    BIT(NL80211_IFTYPE_NAN));
	/* Driver does not implement pmsr ops; leaving a non-NULL capa
	 * trips cfg80211 sanity checks. */
	wiphy->pmsr_capa = NULL;
	wiphy->coalesce = NULL;
	wiphy->ap_sme_capa = 0;
	wiphy->addresses = NULL;
	wiphy->n_addresses = 0;
	wiphy->max_acl_mac_addrs = 0;
	wiphy->bss_select_support = 0;
	wiphy->regulatory_flags = 0;
	wiphy->wowlan = NULL;
	wiphy->flags |= WIPHY_FLAG_HAS_REMAIN_ON_CHANNEL;
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	wiphy->flags |= WIPHY_FLAG_HAS_CHANNEL_SWITCH |
			WIPHY_FLAG_4ADDR_STATION | WIPHY_FLAG_4ADDR_AP;
	wiphy->max_num_csa_counters = BCN_MAX_CSA_CPT;
#endif

	wiphy->max_remain_on_channel_duration = aicwf_hw->mod_params->roc_dur_max;
	wiphy->features |= NL80211_FEATURE_SK_TX_STATUS |
			   NL80211_FEATURE_VIF_TXPOWER;
#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	wiphy->features |= NL80211_FEATURE_NEED_OBSS_SCAN |
			   NL80211_FEATURE_ACTIVE_MONITOR |
			   NL80211_FEATURE_AP_MODE_CHAN_WIDTH_CHANGE;
#endif
	wiphy->features |= NL80211_FEATURE_SAE;

#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	if (aicwf_mod_params.tdls)
		/* TDLS support */
		wiphy->features |= NL80211_FEATURE_TDLS_CHANNEL_SWITCH;
	wiphy->iface_combinations = aicwf_combinations;
	/* -1 not to include combination with radar detection, will be re-added in
	 * aicwf_handle_dynparams if supported
	 */
	wiphy->n_iface_combinations = ARRAY_SIZE(aicwf_combinations) - 1;
#endif
	wiphy->reg_notifier = aicwf_reg_notifier;
	wiphy->signal_type = CFG80211_SIGNAL_TYPE_MBM;
	aicwf_enable_wapi(aicwf_hw);
	wiphy->cipher_suites = aicwf_cipher_suites;
	wiphy->n_cipher_suites = ARRAY_SIZE(aicwf_cipher_suites);
	aicwf_hw->ext_capa[0] = WLAN_EXT_CAPA1_EXT_CHANNEL_SWITCHING;
	aicwf_hw->ext_capa[7] = WLAN_EXT_CAPA8_OPMODE_NOTIF;
	wiphy->extended_capabilities = aicwf_hw->ext_capa;
	wiphy->extended_capabilities_mask = aicwf_hw->ext_capa;
	wiphy->extended_capabilities_len = ARRAY_SIZE(aicwf_hw->ext_capa);

#ifdef CONFIG_AIC8800_SCHED_SCAN
	wiphy->max_sched_scan_reqs = 1;
	wiphy->max_sched_scan_ssids = SCAN_SSID_MAX; // 16;
	wiphy->max_match_sets = SCAN_SSID_MAX;       // 16;
	wiphy->max_sched_scan_ie_len = 2048;
#endif // CONFIG_AIC8800_SCHED_SCAN

	// init ic rf
	ret = aicwf_ic_rf_init(aicwf_hw);
	if (ret)
		goto err_lmac_reqs;

	ret = aicwf_send_get_macaddr_req(aicwf_hw, &mac_addr_cfm);
	if (ret)
		goto err_lmac_reqs;

	if (is_valid_ether_addr(mac_addr_cfm.mac_addr)) {
		ether_addr_copy(wiphy->perm_addr, mac_addr_cfm.mac_addr);
		dev_dbg(aicwf_hw->dev, "using EFUSE MAC address %pM\n",
			wiphy->perm_addr);
	} else {
		eth_random_addr(wiphy->perm_addr);
		dev_warn(aicwf_hw->dev,
			 "invalid EFUSE MAC address, using random address %pM\n",
			 wiphy->perm_addr);
	}

	/* Reset FW */
	ret = aicwf_send_reset(aicwf_hw);
	if (ret)
		goto err_lmac_reqs;

#ifdef CONFIG_AIC8800_TEMP_COMP
	aicwf_send_set_temp_comp_req(aicwf_hw, &swconfig_cfm);
#endif

	ret = aicwf_send_version_req(aicwf_hw, &aicwf_hw->version_cfm);
	if (ret)
		goto err_lmac_reqs;
	aicwf_set_vers(aicwf_hw);

	ret = aicwf_handle_dynparams(aicwf_hw, aicwf_hw->wiphy);
	if (ret)
		goto err_lmac_reqs;

#if !IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	aicwf_enable_mesh(aicwf_hw);
#endif
	aicwf_radar_detection_init(&aicwf_hw->radar);

	/* Set parameters to firmware */
	if (!aicwf_hw->chip_ops->limit_by_testmode || !aicwf_hw->testmode) {
		ret = aicwf_send_me_config_req(aicwf_hw);
		if (ret)
			goto err_lmac_reqs;
	}

	ret = wiphy_register(wiphy);
	if (ret) {
		wiphy_err(wiphy, "Could not register wiphy device\n");
		goto err_register_wiphy;
	}

	/* Do not expose an interface until the effective limits are confirmed. */
	wiphy_lock(wiphy);
	ret = aicwf_send_me_chan_config_req(aicwf_hw);
	wiphy_unlock(wiphy);
	if (ret)
		goto err_add_interface;

	*platform_data = aicwf_hw;

	rtnl_lock();

	/* Add an initial station interface */
	vif = aicwf_interface_add(aicwf_hw, "wlan%d", NET_NAME_UNKNOWN,
				  NL80211_IFTYPE_STATION, NULL);

	rtnl_unlock();

	if (!vif) {
		wiphy_err(wiphy, "Failed to instantiate a network device\n");
		ret = -ENOMEM;
		goto err_add_interface;
	}

	pr_debug("new interface create %s\n", vif->ndev->name);

#if defined(CONFIG_AIC8800_USE_P2P0) && \
	!IS_ENABLED(CONFIG_AIC8800_STA_ONLY)

	rtnl_lock();
	/* Add an initial p2p0 interface */
	vif = aicwf_interface_add(aicwf_hw, "p2p%d", NET_NAME_UNKNOWN,
				  NL80211_IFTYPE_STATION, NULL);
	if (vif)
		vif->is_p2p_vif = 1;
	rtnl_unlock();

	if (!vif) {
		wiphy_err(wiphy, "Failed to instantiate a network device\n");
		ret = -ENOMEM;
		goto err_add_interface;
	}

	pr_debug("new interface create %s\n", vif->ndev->name);
	aicwf_hw->is_p2p_alive = 0;
	aicwf_hw->is_p2p_connected = 0;
	atomic_set(&aicwf_hw->p2p_alive_timer_count, 0);
#endif

#ifdef CONFIG_AIC8800_TEMP_CONTROL
	aicwf_hw->started_jiffies = 0;
	aicwf_hw->temp = 0;
	aicwf_tp_ctrl_init(aicwf_hw->sdiodev);
#endif

	return 0;

err_add_interface:
	aicwf_wdev_unregister(aicwf_hw);
	wiphy_unregister(aicwf_hw->wiphy);
err_register_wiphy:
err_lmac_reqs:
err_cache:
	timer_shutdown_sync(&aicwf_hw->p2p_alive_timer);
	if (aicwf_hw->apm_staloss_wq)
		disable_work_sync(&aicwf_hw->apm_staloss_work);
	aicwf_sdio_quiesce(aicwf_hw->sdiodev);
	aicwf_platform_off(aicwf_hw, NULL);
	aicwf_cmd_mgr_deinit(aicwf_hw->cmd_mgr);
	aicwf_defrag_deinit(aicwf_hw);
	if (aicwf_hw->apm_staloss_wq)
		destroy_workqueue(aicwf_hw->apm_staloss_wq);
	kmem_cache_destroy(aicwf_hw->sw_txhdr_cache);
	aicwf_wakeup_sources_deinit(aicwf_hw);
	aicwf_plat->sdiodev->aicwf_hw = NULL;
	wiphy_free(wiphy);
err_out:
	return ret;
}

void aicwf_cfg80211_deinit(struct aicwf_hw *aicwf_hw)
{
	struct mm_set_stack_start_cfm set_start_cfm;

	if (aicwf_hw->sdiodev->bus_if->state != BUS_DOWN_ST)
		aicwf_send_set_stack_start_req(aicwf_hw, 0, 0, 0, 0, &set_start_cfm);

	aicwf_hw->fwlog_en = 0;
#ifdef CONFIG_AIC8800_TEMP_CONTROL
	aicwf_tp_ctrl_deinit(aicwf_hw->sdiodev);
#endif

	aicwf_wdev_unregister(aicwf_hw);
	wiphy_unregister(aicwf_hw->wiphy);
	destroy_workqueue(aicwf_hw->apm_staloss_wq);
	aicwf_defrag_deinit(aicwf_hw);
	aicwf_radar_detection_deinit(&aicwf_hw->radar);
	kmem_cache_destroy(aicwf_hw->sw_txhdr_cache);
	aicwf_wakeup_sources_deinit(aicwf_hw);
	aicwf_hw->sdiodev->aicwf_hw = NULL;
	wiphy_free(aicwf_hw->wiphy);
}

static int __init aicwf_mod_init(void)
{
	return aicwf_sdio_register();
}

static void __exit aicwf_mod_exit(void)
{
	aicwf_sdio_exit();
}

module_init(aicwf_mod_init);
module_exit(aicwf_mod_exit);

MODULE_DESCRIPTION(RW_DRV_DESCRIPTION);
MODULE_AUTHOR(RW_DRV_COPYRIGHT " " RW_DRV_AUTHOR);
MODULE_LICENSE("GPL");
