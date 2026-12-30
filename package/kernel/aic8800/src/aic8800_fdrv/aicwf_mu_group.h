/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (C) 2020 AIC semiconductor.
 */

#ifndef _AICWF_MU_GROUP_H_
#define _AICWF_MU_GROUP_H_

#include <linux/semaphore.h>
#include <linux/workqueue.h>

struct aicwf_hw;
struct aicwf_sta;

#ifdef CONFIG_AICWF_MUMIMO_TX

/**
 * struct aicwf_sta_group_info - Group information for a STA
 *
 * @active: Node in the active-STA list
 * @update: Node in the STA-update list
 * @last_update: Identifier of the last group update applied to the STA
 * @cnt: Number of groups the STA belongs to
 * @map: Bitfield of groups the STA belongs to
 * @traffic: Number of buffers sent since previous group selection
 * @group: Id of the group selected by previous group selection
 *         (cf @aicwf_mu_group_sta_select)
 */
struct aicwf_sta_group_info {
	struct list_head active;
	struct list_head update;
	u16 last_update;
	int cnt;
	u64 map;
	int traffic;
	u8 group;
};

/**
 * struct aicwf_mu_group - Information about the users of a group
 *
 * @list: node for mu->active_groups
 * @group_id: Group identifier
 * @user_cnt: Number of the users in the group
 * @users: Pointer to the sta, ordered by user position
 */
struct aicwf_mu_group {
	struct list_head list;
	int group_id;
	int user_cnt;
	struct aicwf_sta *users[NX_USER_MAX];
};

/**
 * struct aicwf_mu_info - Information about all MU groups
 *
 * @active_groups: List of all possible groups. Ordered from the most recently
 *                 used one to the least one (and possibly never used)
 * @active_sta: List of MU beamformee sta that have been active (since previous
 *              group update). Ordered from the most recently active.
 * @update_sta: List of sta whose group information has changed and need to be
 *              updated in the firmware
 * @groups: Table of all groups
 * @group_work: Work item used to schedule group update
 * @update_count: Counter used to identify the last group formation update.
 *                (cf aicwf_sta_group_info.last_update)
 * @lock: Lock held during group updates; TX does not use MU while it is held
 * @next_group_select: Next time the group selection should be run
 *                     (ref aicwf_mu_group_sta_select())
 * @group_cnt: Number of group created
 */
struct aicwf_mu_info {
	struct list_head active_groups;
	struct list_head active_sta;
	struct list_head update_sta;
	struct aicwf_mu_group groups[NX_MU_GROUP_MAX];
	struct delayed_work group_work;
	u16 update_count;
	struct semaphore lock;
	unsigned long next_group_select;
	u8 group_cnt;
};

#define AICWF_SU_GROUP                 BIT_ULL(0)
#define AICWF_MU_GROUP_MASK            0x7ffffffffffffffeULL
#define AICWF_MU_GROUP_INTERVAL        200 /* in ms */
#define AICWF_MU_GROUP_SELECT_INTERVAL 100 /* in ms */
// minimum traffic in a AICWF_MU_GROUP_SELECT_INTERVAL to consider the sta
#define AICWF_MU_GROUP_MIN_TRAFFIC     50 /* in number of packet */

#define AICWF_GET_FIRST_GROUP_ID(map) (fls64(map) - 1)

#define AICWF_MUMIMO_INFO_POS_ID(info)   (((info) >> 6) & 0x3)
#define AICWF_MUMIMO_INFO_GROUP_ID(info) ((info) & 0x3f)

static inline struct aicwf_mu_group *
aicwf_mu_group_from_id(struct aicwf_mu_info *mu, int id)
{
	if (id > NX_MU_GROUP_MAX)
		return NULL;

	return &mu->groups[id - 1];
}

void aicwf_mu_group_sta_init(struct aicwf_sta *sta,
			     const struct ieee80211_vht_cap *vht_cap);
void aicwf_mu_group_sta_del(struct aicwf_hw *aicwf_hw, struct aicwf_sta *sta);
u64 aicwf_mu_group_sta_get_map(struct aicwf_sta *sta);
int aicwf_mu_group_sta_get_pos(struct aicwf_hw *aicwf_hw, struct aicwf_sta *sta,
			       int group_id);

void aicwf_mu_group_init(struct aicwf_hw *aicwf_hw);

void aicwf_mu_set_active_sta(struct aicwf_hw *aicwf_hw, struct aicwf_sta *sta,
			     int traffic);
void aicwf_mu_set_active_group(struct aicwf_hw *aicwf_hw, int group_id);
void aicwf_mu_group_sta_select(struct aicwf_hw *aicwf_hw);

#else /* ! CONFIG_AICWF_MUMIMO_TX */

static inline void
aicwf_mu_group_sta_init(struct aicwf_sta *sta,
			const struct ieee80211_vht_cap *vht_cap)
{
}

static inline void aicwf_mu_group_sta_del(struct aicwf_hw *aicwf_hw,
					  struct aicwf_sta *sta)
{
}

static inline u64 aicwf_mu_group_sta_get_map(struct aicwf_sta *sta)
{
	return 0;
}

static inline int aicwf_mu_group_sta_get_pos(struct aicwf_hw *aicwf_hw,
					     struct aicwf_sta *sta, int group_id)
{
	return 0;
}

static inline void aicwf_mu_group_init(struct aicwf_hw *aicwf_hw)
{
}

static inline void aicwf_mu_set_active_sta(struct aicwf_hw *aicwf_hw,
					   struct aicwf_sta *sta, int traffic)
{
}

static inline void aicwf_mu_set_active_group(struct aicwf_hw *aicwf_hw,
					     int group_id)
{
}

static inline void aicwf_mu_group_sta_select(struct aicwf_hw *aicwf_hw)
{
}

#endif /* CONFIG_AICWF_MUMIMO_TX */

#endif /* _AICWF_MU_GROUP_H_ */
