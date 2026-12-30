// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2024 AIC semiconductor.
 *
 * @file aicwf_chip_8800d80.c
 * @brief Chip operations for AIC8800D80
 */

#include <linux/types.h>
#include <linux/ieee80211.h>
#include "aicwf_chip_ops.h"
#include "aicwf_defs.h"
#include "aicwf_sdio.h"
#include "aicwf_compat_8800d80.h"
#include "aicwf_txrxif.h"

static int aic8800d80_init_capa(struct aicwf_hw *aicwf_hw)
{
	aicwf_hw->mod_params->sgi80 = true;
	aicwf_hw->mod_params->use_80 = true;
	return 0;
}

static int aic8800d80_userconfig_load(struct aicwf_hw *aicwf_hw)
{
	return aicwf_plat_userconfig_load_8800d80(aicwf_hw);
}

static int aic8800d80_set_rf_config(struct aicwf_hw *aicwf_hw,
				    struct mm_set_rf_calib_cfm *cfm)
{
	return aicwf_set_rf_config_8800d80(aicwf_hw, cfm);
}

static void aic8800d80_set_rf_calib_cfg(struct mm_set_rf_calib_req *rf_calib_req)
{
	rf_calib_req->cal_cfg_24g = 0x0f8f;
	rf_calib_req->cal_cfg_5g = 0x0f0f;
}

static u8 aic8800d80_cmd_hdr_checksum(u8 *hdr, int len)
{
	return crc8_ponl_107(hdr, 3);
}

static int aic8800d80_set_stack_start(struct aicwf_hw *aicwf_hw,
				      struct mm_set_stack_start_cfm *cfm)
{
	return aicwf_send_set_stack_start_req(aicwf_hw, 1, 0, CO_BIT(5), 0, cfm);
}

static int aic8800d80_get_userconfig_txpwr_ofst2x(struct aicwf_hw *aicwf_hw,
						  struct txpwr_ofst2x_conf *txpwr_ofst2x)
{
	get_userconfig_txpwr_ofst2x_in_fdrv(aicwf_hw, txpwr_ofst2x);
	return 0;
}

static int aic8800d80_ic_system_init(struct aicwf_hw *aicwf_hw, struct dbg_mem_read_cfm *cfm)
{
	u32 memdata_temp = 0x00000006;
	int ret;

	ret = aicwf_send_dbg_mem_block_write_req(aicwf_hw, 0x40504084, 4,
						 &memdata_temp);
	if (ret) {
		dev_err(aicwf_hw->dev, "[0x40504084] write fail: %d\n", ret);
		return -1;
	}

	ret = aicwf_send_dbg_mem_read_req(aicwf_hw, 0x40504084, cfm);
	if (ret) {
		dev_err(aicwf_hw->dev, "[0x40504084] rd fail\n");
		return -1;
	}
	dev_dbg(aicwf_hw->dev, "rd [0x40504084] = %x\n", cfm->memdata);
	return ret;
}

/* ========== Ops instances ========== */

const struct aic_chip_ops aic_chip_aic8800d80_ops = {
	.name						= "AIC8800D80",
	.is_old_ic					= false,
	.limit_by_testmode			= true,
	.use_80_bandwidth			= true,
	.init_capa					= aic8800d80_init_capa,
	.userconfig_load			= aic8800d80_userconfig_load,
	.set_rf_calib_cfg			= aic8800d80_set_rf_calib_cfg,
	.set_rf_config				= aic8800d80_set_rf_config,
	.cmd_hdr_checksum			= aic8800d80_cmd_hdr_checksum,
	.set_stack_start			= aic8800d80_set_stack_start,
	.get_userconfig_txpwr_ofst2x	= aic8800d80_get_userconfig_txpwr_ofst2x,
	.ic_system_init				= aic8800d80_ic_system_init,
	.fw_download				= aicwf_fw_download_8800d80,
};
