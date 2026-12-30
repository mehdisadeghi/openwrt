/* SPDX-License-Identifier: GPL-2.0 */
/*
 ******************************************************************************
 *
 * Copyright (C) 2020 AIC semiconductor.
 *
 * @brief Main driver structure declarations for fullmac driver
 *
 ******************************************************************************
 */

#ifndef _AICWF_DEFS_H_
#define _AICWF_DEFS_H_

#include <linux/device.h>
#include <linux/interrupt.h>
#include <linux/skbuff.h>
#include <linux/slab.h>
#include <net/cfg80211.h>

#include "aicwf_cmds.h"
#include "aicwf_mod_params.h"
#include "aicwf_mu_group.h"
#include "aicwf_platform.h"
#include "aicwf_radar.h"
#include "aicwf_rx.h"
#include "aicwf_tx.h"
#include "aicwf_utils.h"
#include "aicwf_config.h"

#include "aicwf_sdio.h"
#include "sdio_host.h"

#include "lmac_mac.h"
#include "aicwf_chip_ops.h"

#define WPI_HDR_LEN    18
#define WPI_PN_LEN     16
#define WPI_PN_OFST    2
#define WPI_MIC_LEN    16
#define WPI_KEY_LEN    32
#define WPI_SUBKEY_LEN 16 // WPI key is actually two 16bytes key

#define LEGACY_PS_ID 0
#define UAPSD_ID     1

#define PS_SP_INTERRUPTED 255
#define MAC_ADDR_LEN      6

struct wf_bss_info {
	u32 length;
	s8 rssi;
	u16 chan;
	enum nl80211_band band; /* Band */
	u8 width;             /* Channel width  0/1/2--20/40/80 */
	u16 center_freq;        /* Center frequency */
	u32 center_freq1;       /* Center frequency 1 */
	u32 center_freq2;       /* Center frequency 2 */
	bool ht;
	bool vht;
	u8 bssid[ETH_ALEN];
	u8 ssid_len;
	unsigned char ssid[33];
};

/**
 * struct aicwf_bcn - Information of the beacon in used (AP mode)
 *
 * @head: head portion of beacon (before TIM IE)
 * @tail: tail portion of beacon (after TIM IE)
 * @ies: extra IEs (not used ?)
 * @head_len: length of head data
 * @tail_len: length of tail data
 * @ies_len: length of extra IEs data
 * @tim_len: length of TIM IE
 * @len: Total beacon len (head + tim + tail + extra)
 * @dtim: dtim period
 */
struct aicwf_bcn {
	u8 *head;
	u8 *tail;
	u8 *ies;
	size_t head_len;
	size_t tail_len;
	size_t ies_len;
	size_t tim_len;
	size_t len;
	u8 dtim;
};

/**
 * struct aicwf_key - Key information
 *
 * @hw_idx: Idx of the key from hardware point of view
 */
struct aicwf_key {
	u8 hw_idx;
};

/*
 * Structure containing information about a Mesh Path
 */
struct aicwf_mesh_path {
	struct list_head list;        /* For aicwf_vif.mesh_paths */
	u8 path_idx;                  /* Path Index */
	struct mac_addr tgt_mac_addr; /* Target MAC Address */
	struct aicwf_sta *p_nhop_sta;  /* Pointer to the Next Hop STA */
};

struct aicwf_mesh_proxy {
	struct list_head list;        /* For aicwf_vif.mesh_proxy */
	struct mac_addr ext_sta_addr; /* Address of the External STA */
	struct mac_addr proxy_addr;   /* Proxy MAC Address */
	bool local; /* Indicate if interface is a proxy for the device */
};

/**
 * struct aicwf_csa - Information for CSA (Channel Switch Announcement)
 *
 * @vif: Pointer to the vif doing the CSA
 * @bcn: Beacon to use after CSA
 * @chandef: defines the channel to use after the switch
 * @count: Current csa counter
 * @status: Status of the CSA at fw level
 * @ch_idx: Index of the new channel context
 * @work: work scheduled at the end of CSA
 */
struct aicwf_csa {
	struct aicwf_vif *vif;
	struct aicwf_bcn bcn;
	struct cfg80211_chan_def chandef;
	int count;
	int status;
	int ch_idx;
	struct work_struct work;
};

struct apm_probe_sta {
	u8 sta_mac_addr[6];
	u8 vif_idx;
	u64 probe_id;
	struct work_struct apmprobesta_work;
	struct workqueue_struct *apmprobesta_wq;
};

/// Possible States of the TDLS link.
enum tdls_status_tag {
	/// TDLS link is not active (no TDLS peer connected)
	TDLS_LINK_IDLE,
	/// TDLS Setup Request transmitted
	TDLS_SETUP_REQ_TX,
	/// TDLS Setup Response transmitted
	TDLS_SETUP_RSP_TX,
	/// TDLS link is active (TDLS peer connected)
	TDLS_LINK_ACTIVE,
	/// TDLS Max Number of states.
	TDLS_STATE_MAX
};

/*
 * Structure used to save information relative to the TDLS peer.
 * This is also linked within the aicwf_hw vifs list.
 *
 */
struct aicwf_tdls {
	bool active;       /* Indicate if TDLS link is active */
	bool initiator;    /* Indicate if TDLS peer is the TDLS initiator */
	bool chsw_en;      /* Indicate if channel switch is enabled */
	u8 last_tid;       /* TID of the latest MPDU transmitted over the
			    * TDLS direct link to the TDLS STA
			    */
	u16 last_sn;       /* Sequence number of the latest MPDU transmitted
			    * over the TDLS direct link to the TDLS STA
			    */
	bool ps_on;        /* Indicate if the power save is enabled on the
			    * TDLS STA
			    */
	bool chsw_allowed; /* Indicate if TDLS channel switch is allowed */
};

/**
 * enum aicwf_ap_flags - AP flags
 *
 * @AICWF_AP_ISOLATE: Isolate clients (i.e. don't bridge packets transmitted by
 *                   one client for another one)
 */
enum aicwf_ap_flags {
	AICWF_AP_ISOLATE = BIT(0),
};

/*
 * Structure used to save information relative to the managed interfaces.
 * This is also linked within the aicwf_hw vifs list.
 *
 */
struct aicwf_vif {
	struct list_head list;
	struct aicwf_hw *aicwf_hw;
	struct wireless_dev wdev;
	struct net_device *ndev;
	struct net_device_stats net_stats;
	struct aicwf_key key[6];
	unsigned long drv_flags;
	atomic_t drv_conn_state;
	u8 drv_vif_index;  /* Identifier of the VIF in driver */
	u8 vif_index;      /* Identifier of the station in FW */
	u8 ch_index;       /* Channel context identifier */
	bool up;           /* Indicate if associated netdev is up
			    * (i.e. Interface is created at fw level)
			    */
	bool use_4addr;    /* Should we use 4addresses mode */
	bool is_resending; /* Indicate if a frame is being resent on this interface */
	bool user_mpm;  /* In case of Mesh Point VIF, indicate if MPM is handled by
			 * userspace
			 */
	bool roc_tdls;  /* Indicate if the ROC has been called by a
			 * TDLS station
			 */
	u8 tdls_status; /* Status of the TDLS link */
	bool tdls_chsw_prohibited; /* Indicate if TDLS Channel Switch is prohibited */
	bool wep_enabled;          /* 1 if WEP is enabled */
	bool wep_auth_err; /* 1 if auth status code is not supported auth alg when
			    * WEP enabled
			    */
	enum nl80211_auth_type
		last_auth_type; /* Authentication type (algorithm) sent in the last
				 * connection when WEP enabled
				 */
	union {
		struct {
			/* Pointer to the peer STA entry allocated for the AP */
			struct aicwf_sta *ap;
			struct aicwf_sta *tdls_sta; /* Pointer to the TDLS station */
			bool external_auth; /* Indicate if external authentication is in
					     * progress
					     */
			u32 group_cipher_type;
			u32 paired_cipher_type;
			// connected network info start
			char ssid[32];
			int ssid_len;
			u8 bssid[ETH_ALEN];
			u32 conn_owner_nlportid;
			bool is_roam;
			unsigned long link_time;
			u16 b_interval;
			u8 dtim_peroid;
			u16 capability;
			enum nl80211_auth_type auth_type;
			// connected network info end
		} sta;
		struct {
			u16 flags;                 /* see aicwf_ap_flags */
			struct list_head sta_list; /* List of STA connected to the AP */
			struct aicwf_bcn bcn;       /* beacon */
			u8 bcmc_index;             /* Index of the BCMC sta to use */
			struct aicwf_csa *csa;

			struct list_head
				mpath_list; /* List of Mesh Paths used on this interface */
			struct list_head proxy_list; /* List of Proxies Information used on
						      * this interface
						      */
			bool create_path;            /* Indicate if we are waiting for a
						      * MESH_CREATE_PATH_CFM message
						      */
			int generation; /* Increased each time the list of Mesh Paths is
					 * updated
					 */
			enum nl80211_mesh_power_mode
				mesh_pm; /* mesh power save mode currently set in firmware */
			enum nl80211_mesh_power_mode
				next_mesh_pm; /* mesh power save mode for next peer */
		} ap;
		struct {
			struct aicwf_vif *master; /* pointer on master interface */
			struct aicwf_sta *sta_4a;
		} ap_vlan;
	};

	u8 key_has_add;
	/* Set while disconnecting so that key deletions reach the firmware */
	bool key_flag;
	u8 is_p2p_vif;
	struct apm_probe_sta sta_probe;

};

#define AICWF_VIF_TYPE(aicwf_vif) ((aicwf_vif)->wdev.iftype)

/*
 * Structure used to store information relative to PS mode.
 *
 * @active: True when the sta is in PS mode.
 *          If false, other values should be ignored
 * @pkt_ready: Number of packets buffered for the sta in drv's txq
 *             (1 counter for Legacy PS and 1 for U-APSD)
 * @sp_cnt: Number of packets that remain to be pushed in the service period.
 *          0 means that no service period is in progress
 *          (1 counter for Legacy PS and 1 for U-APSD)
 */
struct aicwf_sta_ps {
	bool active;
	u16 pkt_ready[2];
	u16 sp_cnt[2];
};

/**
 * struct aicwf_rx_rate_stats - Store statistics for RX rates
 *
 * @table: Number of received frames for each rate index
 * @size: Number of entries in @table
 * @cpt: Total number of received frames
 * @rate_cnt: Number of rate indexes with at least one received frame
 */
struct aicwf_rx_rate_stats {
	int *table;
	int size;
	int cpt;
	int rate_cnt;
};

/**
 * struct aicwf_sta_stats - Structure Used to store statistics specific to a STA
 *
 * @last_rx: Hardware vector of the last received frame
 * @rx_rate: Statistics of the received rates
 */
struct aicwf_sta_stats {
	struct hw_vect last_rx;
	struct aicwf_rx_rate_stats rx_rate;
};

/*
 * Structure used to save information relative to the managed stations.
 */
struct aicwf_sta {
	struct list_head list;
	u16 aid;                /* association ID */
	u8 sta_idx;             /* Identifier of the station */
	u8 vif_idx;             /* Identifier of the VIF (fw id) the station
				 * belongs to
				 */
	u8 vlan_idx;            /* Identifier of the VLAN VIF (fw id) the station
				 * belongs to (= vif_idx if no vlan in used)
				 */
	enum nl80211_band band; /* Band */
	enum nl80211_chan_width width; /* Channel width */
	u16 center_freq;               /* Center frequency */
	u32 center_freq1;              /* Center frequency 1 */
	u32 center_freq2;              /* Center frequency 2 */
	u8 ch_idx;                     /* Identifier of the channel
					* context the station belongs to
					*/
	bool qos;                      /* Flag indicating if the station
					* supports QoS
					*/
	u8 acm;                        /* Bitfield indicating which queues
					* have AC mandatory
					*/
	u16 uapsd_tids;        /* Bitfield indicating which tids are subject to
				* UAPSD
				*/
	u8 mac_addr[ETH_ALEN]; /* MAC address of the station */
	struct aicwf_key key;
	bool valid;            /* Flag indicating if the entry is valid */
	struct aicwf_sta_ps ps; /* Information when STA is in PS (AP only) */
#ifdef CONFIG_AICWF_BFMER
	/* Beamforming report to be used for VHT TX Beamforming */
	struct aicwf_bfmer_report *bfm_report;
#ifdef CONFIG_AICWF_MUMIMO_TX
	struct aicwf_sta_group_info
		group_info; /* MU grouping information for the STA */
#endif              /* CONFIG_AICWF_MUMIMO_TX */
#endif              /* CONFIG_AICWF_BFMER */

	bool ht;               /* Flag indicating if the station
				* supports HT
				*/
	bool vht;              /* Flag indicating if the station
				* supports VHT
				*/
	u32 ac_param[AC_MAX];  /* EDCA parameters */
	struct aicwf_tdls tdls; /* TDLS station information */
	struct aicwf_sta_stats stats;
	enum nl80211_mesh_power_mode
		mesh_pm; /*  link-specific mesh power save mode */
};

#ifdef CONFIG_AICWF_SPLIT_TX_BUF
struct aicwf_amsdu_stats {
	int done;
	int failed;
};
#endif

struct aicwf_stats {
	int cfm_balance[NX_TXQ_CNT];
	unsigned long last_rx, last_tx; /* jiffies */
	int ampdus_tx[IEEE80211_MAX_AMPDU_BUF_HE];
	int ampdus_rx[IEEE80211_MAX_AMPDU_BUF_HE];
	int ampdus_rx_map[4];
	int ampdus_rx_miss;
#ifdef CONFIG_AICWF_SPLIT_TX_BUF
	struct aicwf_amsdu_stats amsdus[NX_TX_PAYLOAD_MAX];
#endif
	int amsdus_rx[64];
};

struct aicwf_sec_phy_chan {
	u16 prim20_freq;
	u16 center_freq1;
	u16 center_freq2;
	enum nl80211_band band;
	u8 type;
};

/* Structure that will contains all RoC information received from cfg80211 */
struct aicwf_roc_elem {
	struct wireless_dev *wdev;
	struct ieee80211_channel *chan;
	unsigned int duration;
	u64 cookie;
	/* Used to avoid call of CFG80211 callback upon expiration of RoC */
	bool mgmt_roc;
	/* Indicate if we have switch on the RoC channel */
	bool on_chan;
};

/* Structure containing channel survey information received from MAC */
struct aicwf_survey_info {
	// Filled
	u32 filled;
	// Amount of time in ms the radio spent on the channel
	u32 chan_time_ms;
	// Amount of time the primary channel was sensed busy
	u32 chan_time_busy_ms;
	// Noise in dbm
	s8 noise_dbm;
};

#define AICWF_CH_NOT_SET  0xFF
#define AICWF_INVALID_VIF 0xFF
#define AICWF_INVALID_STA 0xFF

/* Structure containing channel context information */
struct aicwf_chanctx {
	struct cfg80211_chan_def chan_def; /* channel description */
	u8 count;                          /* number of vif using this ctxt */
};

/**
 * struct aicwf_phy_info - PHY information
 *
 * @cnt: Number of PHY interfaces
 * @cfg: Configuration sent to the firmware
 * @sec_chan: Channel configuration of the second PHY interface, when present
 * @limit_bw: Whether to limit the requested channel bandwidth for legacy PHYs
 */
struct aicwf_phy_info {
	u8 cnt;
	struct phy_cfg_tag cfg;
	struct aicwf_sec_phy_chan sec_chan;
	bool limit_bw;
};

struct defrag_ctrl_info {
	struct list_head list;
	u8 sta_idx;
	u8 tid;
	u16 sn;
	u8 next_fn;
	u16 frm_len;
	struct sk_buff *skb;
	struct timer_list defrag_timer;
	struct aicwf_hw *aicwf_hw;
};

struct amsdu_subframe_hdr {
	u8 da[6];
	u8 sa[6];
	u16 sublen;
};

enum aicwf_drv_connect_status {
	AICWF_DRV_STATUS_DISCONNECTED = 0,
	AICWF_DRV_STATUS_DISCONNECTING,
	AICWF_DRV_STATUS_CONNECTING,
	AICWF_DRV_STATUS_CONNECTED,
	AICWF_DRV_STATUS_ROAMING,
};

struct aicwf_hw {
	struct aicwf_mod_params *mod_params;
	struct device *dev;
	struct aic_sdio_dev *sdiodev;
	struct wiphy *wiphy;
	struct list_head vifs;
	struct aicwf_vif *
		vif_table[NX_VIRT_DEV_MAX + NX_REMOTE_STA_MAX]; /* indexed with fw id */
	struct aicwf_sta sta_table[NX_REMOTE_STA_MAX + NX_VIRT_DEV_MAX];
	struct aicwf_survey_info survey[SCAN_CHANNEL_MAX];
	/* Serializes scan ownership, completion and the scan activity reference. */
	spinlock_t scan_lock;
	struct cfg80211_scan_request *scan_request;
	/* The normal scan path owns one SDIO activity until its terminal event. */
	atomic_t scan_activity_held;
#ifdef CONFIG_AIC8800_SCHED_SCAN
	struct cfg80211_sched_scan_request *sched_scan_req;
#endif
	struct aicwf_chanctx chanctx_table[NX_CHAN_CTXT_CNT];
	u8 cur_chanctx;

	u8 monitor_vif; /* FW id of the monitor interface, AICWF_INVALID_VIF if no
			 * monitor vif at fw level
			 */

	/* RoC Management */
	/* Information provided by cfg80211 in its remain on channel request */
	struct aicwf_roc_elem *roc_elem;

	struct aicwf_cmd_mgr *cmd_mgr;

	struct aicwf_plat *plat;

	spinlock_t tx_lock; //
	spinlock_t cb_lock; //
	struct mutex mutex; /* per-device perimeter lock */

	struct tasklet_struct task;
	struct mm_version_cfm
		version_cfm; /* Lower layers versions - obtained via MM_VERSION_REQ */

	u32 tcp_pacing_shift;

	struct sdio_host_env_tag sdio_env;

	struct kmem_cache *sw_txhdr_cache;

	struct aicwf_stats stats;

#ifdef CONFIG_PREALLOC_TXQ
	struct aicwf_txq *txq;
#else
	struct aicwf_txq txq[NX_NB_TXQ];
#endif

	struct aicwf_hwq hwq[NX_TXQ_CNT];

	u64 avail_idx_map;
	u8 vif_started;
	bool adding_sta;
	struct aicwf_phy_info phy;

	struct aicwf_radar radar;

	/* extended capabilities supported */
	u8 ext_capa[8];

#ifdef CONFIG_AICWF_MUMIMO_TX
	struct aicwf_mu_info mu;
#endif
	u8 is_p2p_alive;
	u8 is_p2p_connected;
	struct timer_list p2p_alive_timer;
	struct aicwf_vif *p2p_dev_vif;
	atomic_t p2p_alive_timer_count;
	bool band_5g_support;
	/* cfg80211 updates these per-device channel and capability copies. */
	struct ieee80211_supported_band bands[2];
	struct ieee80211_channel channels_2ghz[MAC_DOMAINCHANNEL_24G_MAX];
	struct ieee80211_channel channels_5ghz[MAC_DOMAINCHANNEL_5G_MAX];
	struct ieee80211_sband_iftype_data he_capa[1];
	/* Serialize channel configuration requests and their confirmations. */
	struct mutex reg_lock;
	struct completion chan_config_complete;
	/* A failed update requires reprobe before transmitting again. */
	bool regdom_failed;
	int tx_power_limit;
	u8 vendor_info;
	bool fwlog_en;
	int testmode;
	u8 scanning;
	const struct aic_chip_ops *chip_ops;
	u8 chip_id;
	u8 chip_sub_id;
	/* Configuration parsed from the userconfig and nvram files */
	struct userconfig_info_t userconfig;
	struct nvram_info_t nvram;

	struct list_head defrag_list;
	struct list_head defrag_expired_list;
	/* Protects both lists, their objects and defrag_stopping. */
	spinlock_t defrag_lock;
	bool defrag_stopping;

	struct work_struct apm_staloss_work;
	struct workqueue_struct *apm_staloss_wq;
	u8 apm_vif_idx;
	u8 sta_mac_addr[6];

	struct wakeup_source *ws_rx;
	struct wakeup_source *ws_irqrx;
	struct wakeup_source *ws_tx;
	struct wakeup_source *ws_pwrctrl;
	struct wakeup_source *ws_scan;

#ifdef CONFIG_AIC8800_SCHED_SCAN
	bool is_sched_scan;
#endif

#ifdef CONFIG_AIC8800_TEMP_CONTROL
	unsigned long started_jiffies;
	s8 temp;
#endif
	char fw_version[32];

};

static inline const u8 *aicwf_sta_addr(struct aicwf_sta *aicwf_sta)
{
	return aicwf_sta->mac_addr;
}

static inline bool is_multicast_sta(struct aicwf_hw *aicwf_hw, int sta_idx)
{
	if (aicwf_hw->chip_ops->is_old_ic)
		return (sta_idx >= NX_REMOTE_STA_MAX_FOR_OLD_IC);
	else
		return (sta_idx >= NX_REMOTE_STA_MAX);
}

static inline uint8_t master_vif_idx(struct aicwf_vif *vif)
{
#if IS_ENABLED(CONFIG_AIC8800_STA_ONLY)
	return vif->vif_index;
#else
	if (unlikely(vif->wdev.iftype == NL80211_IFTYPE_AP_VLAN))
		return vif->ap_vlan.master->vif_index;
	else
		return vif->vif_index;
#endif
}

u8 *aicwf_build_bcn(struct aicwf_bcn *bcn, struct cfg80211_beacon_data *new);
void aicwf_chanctx_link(struct aicwf_vif *vif, u8 idx,
			struct cfg80211_chan_def *chandef);
void aicwf_chanctx_unlink(struct aicwf_vif *vif);
int aicwf_chanctx_valid(struct aicwf_hw *aicwf_hw, u8 idx);
void aicwf_set_conn_state(atomic_t *drv_conn_state, int state);
struct aicwf_sta *aicwf_get_sta(struct aicwf_hw *aicwf_hw, const u8 *mac_addr);
void aicwf_external_auth_enable(struct aicwf_vif *vif);
void aicwf_external_auth_disable(struct aicwf_vif *vif);
bool aicwf_scan_complete(struct aicwf_hw *aicwf_hw, struct wireless_dev *wdev,
			 bool aborted);

#endif /* _AICWF_DEFS_H_ */
