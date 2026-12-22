#include <stdint.h>
#include <debug.h>
#include <arch/ops.h>
#include <platform/boot_mode.h>
#include <part_interface.h>
#include <mblock.h>
#include "mtk_secure_api.h"

#define TZAR_SMC_START_SP 0xb2000014

extern BOOT_ARGUMENT *g_boot_arg;
extern int mboot_common_load_part(char *part_name, char *img_name, uint32_t addr);

int load_tzar(void)
{
	s64 sz;
	u64 addr;
	int len;
	int ret;

	sz = partition_get_size_by_name("tzar");
	if (sz <= 0) {
		dprintf(CRITICAL, "[tzar] get partition size fail\n");
		return -1;
	}

	addr = mblock_reserve_ext(&g_boot_arg->mblock_info,
				  (u64)sz, 0x1000, 0x100000000ULL, 0, "tzar");
	if (!addr) {
		dprintf(CRITICAL, "[tzar] buffer alloc fail\n");
		return -1;
	}

	len = mboot_common_load_part("tzar", "tzar", (uint32_t)addr);
	if (len <= 0) {
		dprintf(CRITICAL, "[tzar] load fail, len=%d\n", len);
		ret = -1;
		goto out;
	}

	arch_clean_invalidate_cache_range((addr_t)addr, (size_t)len);

	ret = (int)mt_secure_call(TZAR_SMC_START_SP, (size_t)addr, (size_t)len, 0, 0);
	if (ret != 0)
		dprintf(CRITICAL, "[tzar] start sp, ret=%d\n", ret);

out:
	mblock_create(&g_boot_arg->mblock_info, &g_boot_arg->orig_dram_info, addr, (u64)sz);
	return ret;
}
