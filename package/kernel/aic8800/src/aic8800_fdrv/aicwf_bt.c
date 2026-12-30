// SPDX-License-Identifier: GPL-2.0
/* Copyright (C) 2020 AIC semiconductor. */

#include <linux/completion.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/firmware.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/overflow.h>
#include <linux/unaligned.h>

#include "aicwf_defs.h"
#include "aicwf_msg_tx.h"
#include "aicwf_bt.h"

#define AIC_BT_FW_ADID "aic8800d80/fw_adid_8800d80_u02.bin"
#define AIC_BT_FW_PATCH "aic8800d80/fw_patch_8800d80_u02.bin"
#define AIC_BT_FW_TABLE "aic8800d80/fw_patch_table_8800d80_u02.bin"
#define AIC_BT_PATCH_TAG "AICBT_PT_TAG"
#define AIC_BT_PATCH_TAG_SIZE 16
#define AIC_BT_PATCH_RECORD_SIZE 24
#define AIC_BT_PATCH_PAIR_SIZE 8
#define AIC_BT_PATCH_BLOCK_SIZE 1024
#define AIC_BT_MODE_ONLY_COANT 5
#define AIC_BT_PORT_UART 2
#define AIC_BT_UART_BAUD 1500000
/* Keep host CRTSCTS enabled, but disable controller-side flow control:
 * with it enabled the AIC8800D80 BG firmware does not reply to the
 * 241-byte Write Extended Inquiry Response (0x0c52) command.
 */
#define AIC_BT_UART_FLOW_CTRL 0
#define AIC_BT_LOW_POWER_DISABLE 0
#define AIC_BT_TX_POWER_LEVEL 0x00006f2f

enum aic_bt_patch_type {
	AIC_BT_PATCH_INFO,
	AIC_BT_PATCH_TRAP,
	AIC_BT_PATCH_B4,
	AIC_BT_PATCH_MODE,
	AIC_BT_PATCH_POWER_ON,
	AIC_BT_PATCH_AF,
	AIC_BT_PATCH_VERSION,
};

struct aic_bt_patch_info {
	u32 adid;
	u32 patch;
};

static DEFINE_MUTEX(aicwf_bt_state_lock);
static DECLARE_COMPLETION(aicwf_bt_completion);
static int aicwf_bt_status = -ENODEV;
static bool aicwf_bt_completed;
static struct gpio_desc *aicwf_bt_reset;

bool aicwf_bt_supported(struct device *dev)
{
	struct device_node *bt_node, *wifi_node;
	bool supported = false;

	if (!dev || !dev->of_node)
		return false;

	bt_node = of_find_compatible_node(NULL, NULL, "aic,aic8800d80-bt");
	if (!bt_node)
		return false;

	wifi_node = of_parse_phandle(bt_node, "aic,firmware-sdio", 0);
	if (wifi_node == dev->of_node)
		supported = true;
	of_node_put(wifi_node);
	of_node_put(bt_node);
	return supported;
}

int aicwf_bt_power_on(struct device *dev)
{
	struct device_node *bt_node;
	struct gpio_desc *reset;

	bt_node = of_find_compatible_node(NULL, NULL, "aic,aic8800d80-bt");
	if (!bt_node)
		return 0;

	if (!of_find_property(bt_node, "reset-gpios", NULL)) {
		of_node_put(bt_node);
		return 0;
	}
	reset = devm_fwnode_gpiod_get_index(dev, of_fwnode_handle(bt_node),
					    "reset", 0, GPIOD_OUT_HIGH, NULL);
	of_node_put(bt_node);
	if (IS_ERR(reset))
		return dev_err_probe(dev, PTR_ERR(reset),
				     "failed to get Bluetooth reset GPIO\n");

	/* Match the vendor shared loader: assert BT_RST, wait 10 ms, release. */
	fsleep(10000);
	gpiod_set_value_cansleep(reset, 0);
	aicwf_bt_reset = reset;
	return 0;
}

void aicwf_bt_power_off(void)
{
	if (aicwf_bt_reset) {
		gpiod_set_value_cansleep(aicwf_bt_reset, 1);
		aicwf_bt_reset = NULL;
	}
}

static void aicwf_bt_complete(int err)
{
	mutex_lock(&aicwf_bt_state_lock);
	if (!aicwf_bt_completed) {
		aicwf_bt_status = err;
		aicwf_bt_completed = true;
		complete_all(&aicwf_bt_completion);
	}
	mutex_unlock(&aicwf_bt_state_lock);
}

void aicwf_bt_abort(int err)
{
	aicwf_bt_complete(err);
}

void aicwf_bt_ready(void)
{
	aicwf_bt_complete(0);
}

int aicwf_bt_wait_ready(unsigned long timeout)
{
	long left;
	int status;

	mutex_lock(&aicwf_bt_state_lock);
	if (aicwf_bt_completed) {
		status = aicwf_bt_status;
		mutex_unlock(&aicwf_bt_state_lock);
		return status;
	}
	mutex_unlock(&aicwf_bt_state_lock);

	left = wait_for_completion_timeout(&aicwf_bt_completion, timeout);
	if (!left)
		return -ETIMEDOUT;

	mutex_lock(&aicwf_bt_state_lock);
	status = aicwf_bt_completed ? aicwf_bt_status : -ETIMEDOUT;
	mutex_unlock(&aicwf_bt_state_lock);
	return status;
}
EXPORT_SYMBOL_GPL(aicwf_bt_wait_ready);

static u32 aicwf_bt_mode_value(unsigned int pair, u32 value)
{
	/* D80 UART defaults from the combined Wi-Fi/Bluetooth vendor loader. */
	static const u32 mode[] = {
		1, U32_MAX, 0, AIC_BT_MODE_ONLY_COANT, AIC_BT_PORT_UART,
		AIC_BT_UART_BAUD, AIC_BT_UART_FLOW_CTRL,
		AIC_BT_LOW_POWER_DISABLE, AIC_BT_TX_POWER_LEVEL,
	};

	return pair < ARRAY_SIZE(mode) ? mode[pair] : value;
}

static int aicwf_bt_patch_table(struct aicwf_hw *hw,
				const struct firmware *fw, bool apply,
				struct aic_bt_patch_info *info)
{
	size_t offset = AIC_BT_PATCH_TAG_SIZE;
	u32 seen = 0;

	if (fw->size < AIC_BT_PATCH_TAG_SIZE ||
	    memcmp(fw->data, AIC_BT_PATCH_TAG, sizeof(AIC_BT_PATCH_TAG)))
		return -EBADMSG;

	while (offset < fw->size) {
		const u8 *data;
		size_t size;
		u32 type, count, pair;
		int err;

		if (fw->size - offset < AIC_BT_PATCH_RECORD_SIZE)
			return -EBADMSG;
		data = fw->data + offset;
		type = get_unaligned_le32(data + 16);
		count = get_unaligned_le32(data + 20);
		offset += AIC_BT_PATCH_RECORD_SIZE;
		if (type > AIC_BT_PATCH_VERSION)
			return -EOPNOTSUPP;
		if (!count || (seen & BIT(type)))
			return -EBADMSG;
		if (check_mul_overflow((size_t)count,
				       (size_t)AIC_BT_PATCH_PAIR_SIZE, &size) ||
		    size > fw->size - offset)
			return -EBADMSG;
		data = fw->data + offset;
		offset += size;

		switch (type) {
		case AIC_BT_PATCH_INFO:
			if (seen || count != 4)
				return -EBADMSG;
			info->adid = get_unaligned_le32(data + 4);
			info->patch = get_unaligned_le32(data + 12);
			if (!info->adid || !info->patch ||
			    !IS_ALIGNED(info->adid, 4) ||
			    !IS_ALIGNED(info->patch, 4))
				return -EBADMSG;
			break;
		case AIC_BT_PATCH_MODE:
			if (count < 9)
				return -EBADMSG;
			break;
		case AIC_BT_PATCH_POWER_ON:
			if (!(seen & BIT(AIC_BT_PATCH_MODE)))
				return -EBADMSG;
			break;
		default:
			break;
		}
		seen |= BIT(type);
		if (type == AIC_BT_PATCH_VERSION)
			continue;

		for (pair = 0; pair < count; pair++) {
			u32 address = get_unaligned_le32(data + pair * 8);
			u32 value = get_unaligned_le32(data + pair * 8 + 4);

			if (!IS_ALIGNED(address, 4))
				return -EBADMSG;
			if (!apply)
				continue;
			if (type == AIC_BT_PATCH_MODE)
				value = aicwf_bt_mode_value(pair, value);
			err = aicwf_send_dbg_mem_write_req(hw, address, value);
			if (err)
				return err;
		}
		if (apply && type == AIC_BT_PATCH_POWER_ON)
			msleep(100);
	}

	if (seen != GENMASK(AIC_BT_PATCH_VERSION, AIC_BT_PATCH_INFO))
		return -EBADMSG;
	return 0;
}

static int aicwf_bt_upload(struct aicwf_hw *hw, const struct firmware *fw,
			   u32 address)
{
	size_t offset;
	int err;

	if (!fw->size || fw->size > U32_MAX - address)
		return -EFBIG;

	for (offset = 0; offset < fw->size; offset += AIC_BT_PATCH_BLOCK_SIZE) {
		size_t size = min_t(size_t, AIC_BT_PATCH_BLOCK_SIZE,
				    fw->size - offset);

		err = aicwf_send_dbg_mem_block_write_req(hw, address + offset,
							 size, (u32 *)(fw->data + offset));
		if (err)
			return err;
	}
	return 0;
}

static int aicwf_bt_download_fw(struct aicwf_hw *hw)
{
	const struct firmware *table, *adid, *patch;
	struct aic_bt_patch_info info;
	int err;

	err = request_firmware(&table, AIC_BT_FW_TABLE, hw->dev);
	if (err)
		return err;
	err = aicwf_bt_patch_table(hw, table, false, &info);
	if (err)
		goto release_table;
	err = request_firmware(&adid, AIC_BT_FW_ADID, hw->dev);
	if (err)
		goto release_table;
	err = request_firmware(&patch, AIC_BT_FW_PATCH, hw->dev);
	if (err)
		goto release_adid;

	err = aicwf_bt_upload(hw, adid, info.adid);
	if (err)
		goto release_patch;
	err = aicwf_bt_upload(hw, patch, info.patch);
	if (err)
		goto release_patch;
	err = aicwf_bt_patch_table(hw, table, true, &info);

release_patch:
	release_firmware(patch);
release_adid:
	release_firmware(adid);
release_table:
	release_firmware(table);
	return err;
}

int aicwf_bt_download(struct aicwf_hw *hw)
{
	int err;

	err = aicwf_bt_download_fw(hw);
	if (err) {
		dev_err(hw->dev, "AIC8800D80 Bluetooth firmware download failed: %d\n",
			err);
		aicwf_bt_complete(err);
	} else {
		dev_info(hw->dev, "AIC8800D80 Bluetooth firmware ready\n");
	}
	return err;
}

MODULE_FIRMWARE(AIC_BT_FW_ADID);
MODULE_FIRMWARE(AIC_BT_FW_PATCH);
MODULE_FIRMWARE(AIC_BT_FW_TABLE);
