// SPDX-License-Identifier: GPL-2.0
/*
 ******************************************************************************
 *
 * Copyright (C) 2020 AIC semiconductor.
 *
 * @brief mesh function
 *
 ******************************************************************************
 */

#include "aicwf_mesh.h"

struct aicwf_mesh_proxy *aicwf_get_mesh_proxy_info(struct aicwf_vif *p_aicwf_vif,
						   u8 *p_sta_addr, bool local)
{
	struct aicwf_mesh_proxy *p_mesh_proxy = NULL;
	struct aicwf_mesh_proxy *p_cur_proxy;

	/* Look for proxied devices with provided address */
	list_for_each_entry(p_cur_proxy, &p_aicwf_vif->ap.proxy_list, list) {
		if (p_cur_proxy->local != local)
			continue;

		if (!memcmp(&p_cur_proxy->ext_sta_addr, p_sta_addr, ETH_ALEN)) {
			p_mesh_proxy = p_cur_proxy;
			break;
		}
	}

	/* Return the found information */
	return p_mesh_proxy;
}
