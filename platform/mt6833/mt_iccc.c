#include <stdint.h>
#include <string.h>
#include <malloc.h>
#include <debug.h>
#include <arch/ops.h>
#include <platform/boot_mode.h>
#include <platform/verified_boot.h>
#include <verified_boot_common.h>
#include <vboot_state.h>
#include <avb_RoT.h>
#include <part_interface.h>
#include <platform/efuse_runtime.h>
#include "mtk_secure_api.h"

#define ICCC_SMC_BL_INFO	0x82000150
#define ICCC_SMC_KERN_INFO	0x82000151
#define ICCC_SMC_VBMETA_INFO	0x82000152
#define ICCC_SMC_SYS_INFO	0x82000153
#define ICCC_SMC_ROT_INFO	0x82000154
#define ICCC_SMC_LOCK_FLAG	0x82000155

extern u32 get_devinfo_with_index(u32 index);

static uint32_t iccc_parse_date(const char *str)
{
	uint32_t year = 0;
	uint32_t month = 0;
	uint32_t day = 0;
	uint32_t part = 0;
	size_t i, len;

	if (!str || !str[0])
		return 0xffff8300U;

	len = strlen(str);
	for (i = 0; i < len; i++) {
		char c = str[i];

		if (c == '-') {
			part++;
			continue;
		}
		if (c < '0' || c > '9')
			return 0xffffffffU;
		if (part == 0)
			year = year * 10 + (uint32_t)(c - '0');
		else if (part == 1)
			month = month * 10 + (uint32_t)(c - '0');
		else if (part == 2)
			day = day * 10 + (uint32_t)(c - '0');
		else
			return 0xffffffffU;
	}

	if (year < 2000)
		return 0xffffffffU;

	return ((day << 11) | ((year - 2000U) << 4) | month);
}

static void iccc_send_buf(uint32_t smc_id, void *buf, size_t flush_len, size_t smc_len)
{
	arch_clean_invalidate_cache_range((addr_t)buf, flush_len);
	mt_secure_call(smc_id, (size_t)buf, smc_len, 0, 0);
}

void platform_iccc_send(void)
{
	const struct avb_rot_info *rot = get_avb_rot_info();
	uint8_t *buf;
	uint32_t *w;
	int lock_state = DEVICE_STATE_UNLOCKED;
	int warranty = 1;
	uint32_t trustboot;
	uint32_t iccc_lock;
	uint32_t iccc_warranty;
	int qlock;
	int qwarr;

	buf = memalign(4096, 4096);
	if (!buf)
		return;
	w = (uint32_t *)buf;

	qlock = sec_query_device_lock(&lock_state);
	if (qlock != 0)
		lock_state = DEVICE_STATE_UNLOCKED;
	qwarr = sec_query_warranty(&warranty);
	if (qwarr != 0)
		warranty = 1;

	if (qlock == 0)
		iccc_lock = (lock_state == DEVICE_STATE_UNLOCKED) ? 1U : 0U;
	else
		iccc_lock = (g_boot_state != BOOT_STATE_GREEN) ? 1U : 0U;
	if (g_boot_state != BOOT_STATE_GREEN)
		iccc_warranty = 1U;
	else if (qwarr == 0)
		iccc_warranty = warranty ? 1U : 0U;
	else
		iccc_warranty = 0U;

	dprintf(CRITICAL, "[iccc] lock=%d warranty=%d iccclock=%u icccwarr=%u boot_state=%u valid=%u lock2=%u osver=0x%x ospatch=0x%x bootpatch=0x%x vendpatch=0x%x pubk=%08x vbdig=%08x\n",
		lock_state, warranty, iccc_lock, iccc_warranty, g_boot_state, rot->valid, rot->device_lock_state,
		rot->os_version_packed,
		iccc_parse_date(rot->os_patchlevel_str) & 0x7ffU,
		iccc_parse_date(rot->boot_patchlevel_str),
		iccc_parse_date(rot->vendor_patchlevel_str),
		(uint32_t)rot->pubk_hash[0] | ((uint32_t)rot->pubk_hash[1] << 8) |
		((uint32_t)rot->pubk_hash[2] << 16) | ((uint32_t)rot->pubk_hash[3] << 24),
		(uint32_t)rot->vbmeta_digest[0] | ((uint32_t)rot->vbmeta_digest[1] << 8) |
		((uint32_t)rot->vbmeta_digest[2] << 16) | ((uint32_t)rot->vbmeta_digest[3] << 24));

	memset(buf, 0xff, 192);
	buf[0] = 0xfa;
	buf[1] = 0xff;
	buf[2] = 0xb4;
	buf[3] = 0x00;
	w[1] = get_devinfo_with_index(0);
	w[2] = 11U;
	w[3] = 11U;
	{
		uint32_t ef6 = 0;

		if (efuse_runtime_read(6U, &ef6) == 0) {
			w[4] = (ef6 >> 3) & 1U;
			w[13] = (ef6 >> 2) & 1U;
		}
	}
	w[5] = iccc_lock;
	w[7] = get_devinfo_with_index(14);
	w[11] = iccc_lock ? 0x15U : 0U;
	w[14] = get_devinfo_with_index(15);
	w[15] = 4U;
	w[16] = 4U;
	w[17] = 4U;
	w[18] = 4U;
	w[27] = 4U;
	{
		static uint8_t persistent_buf[512];
		uint64_t persistent_off =
			partition_get_offset_by_name("persistent");

		if (persistent_off != (uint64_t)-1 &&
		    partition_read("persistent", (off_t)persistent_off,
				   persistent_buf, sizeof(persistent_buf)) >= 4) {
			w[8] = ((uint32_t)persistent_buf[0] << 24) |
				((uint32_t)persistent_buf[1] << 16) |
				((uint32_t)persistent_buf[2] << 8) |
				(uint32_t)persistent_buf[3];
		}
	}
	buf[112] = '0';
	buf[113] = 0;
	buf[114] = 0;
	buf[115] = 0;
	w[29] = get_devinfo_with_index(12);
	w[30] = get_devinfo_with_index(13);
	w[31] = 0U;
	w[32] = 0U;
	iccc_send_buf(ICCC_SMC_BL_INFO, buf, 192, 0xb4);

	memset(buf, 0xff, 128);
	buf[0] = 0xfb;
	buf[1] = 0xff;
	buf[2] = 0x70;
	buf[3] = 0x00;
	iccc_send_buf(ICCC_SMC_KERN_INFO, buf, 128, 0x70);

	memset(buf, 0xff, 64);
	buf[0] = 0xfe;
	buf[1] = 0xff;
	buf[2] = 0x40;
	buf[3] = 0x00;
	w[1] = g_boot_state;
	w[2] = iccc_lock;
	w[3] = rot->os_version_packed;
	w[4] = iccc_parse_date(rot->os_patchlevel_str) & 0x7ffU;
	memcpy(buf + 20, rot->pubk_hash, 32);
	w[13] = iccc_parse_date(rot->boot_patchlevel_str);
	w[14] = iccc_parse_date(rot->vendor_patchlevel_str);
	iccc_send_buf(ICCC_SMC_ROT_INFO, buf, 64, 0x40);

	trustboot = (g_boot_state == BOOT_STATE_GREEN) ? 0U : 2U;
	memset(buf, 0xff, 128);
	buf[0] = 0xfd;
	buf[1] = 0xff;
	buf[2] = 0x6c;
	buf[3] = 0x00;
	if (trustboot == 0U) {
		buf[8] = 0;
		buf[9] = 0;
		buf[10] = 0;
		buf[11] = 0;
	} else {
		buf[8] = 1;
		buf[9] = (uint8_t)(trustboot + 1U);
		buf[10] = (uint8_t)(trustboot + 1U);
		buf[11] = (uint8_t)(trustboot + 1U);
	}
	iccc_send_buf(ICCC_SMC_SYS_INFO, buf, 128, 0x6c);

	memset(buf, 0xff, 128);
	buf[0] = 0xfc;
	buf[1] = 0xff;
	buf[2] = 0x68;
	buf[3] = 0x00;
	w[1] = iccc_warranty;
	memcpy(buf + 8, rot->vbmeta_digest, 32);
	iccc_send_buf(ICCC_SMC_VBMETA_INFO, buf, 128, 0x68);

	memset(buf, 0x00, 64);
	buf[0] = 0x01;
	iccc_send_buf(ICCC_SMC_LOCK_FLAG, buf, 64, 0x04);

	free(buf);
}
