#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <malloc.h>
#include <debug.h>
#include <part_interface.h>

#define PARAM_MAGIC             0xcafe0003U
#define PARAM_TAIL_SECTORS      0x800U
#define PARAM_BUF_SIZE          0x1000U
#define PARAM_ADV_ENV_OFFSET    0x200U
#define PARAM_INT_BASE_OFFSET   0x200U
#define PARAM_STR_BASE_OFFSET   0x300U
#define PARAM_FIELDS_OFFSET     0x710U
#define PARAM_DEBUG_LOW         0x4f4cU
#define PARAM_DEBUG_MID         0x494dU
#define PARAM_DEBUG_HIGH        0x4948U
#define PARAM_DEBUG_AUTO        0x5541U

extern u32 get_devinfo_with_index(u32 index);

static bool g_param_ready = false;
static uint32_t g_param_base_bytes = 0x300000U;
static uint32_t g_debug_level = PARAM_DEBUG_LOW;
static uint32_t g_odin_download = 0;
static uint32_t g_fmm_lock = 0;
static char g_sales_code[8];
static char g_carrierid[8];
static char g_serialno[32];

static bool is_valid_debug_level(uint32_t lvl)
{
	return (lvl == PARAM_DEBUG_LOW || lvl == PARAM_DEBUG_MID ||
		lvl == PARAM_DEBUG_HIGH || lvl == PARAM_DEBUG_AUTO);
}

static void copy_ascii_code(char *dst, size_t dst_sz, const uint8_t *src, size_t max_len)
{
	size_t i, n = 0;

	for (i = 0; i < max_len && (n + 1) < dst_sz; i++) {
		uint8_t c = src[i];
		if (c == 0)
			break;
		if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
		    (c >= 'a' && c <= 'z')) {
			dst[n++] = (char)c;
		} else {
			n = 0;
			break;
		}
	}
	dst[n] = '\0';
}

static void parse_sec_sn(const uint8_t *buf, size_t len)
{
	size_t i, j;

	for (i = 0; i + 7 < len; i++) {
		if (memcmp(buf + i, "SEC_SN=", 7) == 0) {
			const uint8_t *p = buf + i + 7;
			size_t rem = len - (i + 7);
			for (j = 0; j < rem && j < sizeof(g_serialno) - 1; j++) {
				uint8_t c = p[j];
				if ((c >= '0' && c <= '9') ||
				    (c >= 'A' && c <= 'Z') ||
				    (c >= 'a' && c <= 'z'))
					g_serialno[j] = (char)c;
				else
					break;
			}
			g_serialno[j] = '\0';
			return;
		}
	}
}

static void mt_param_load_once(void)
{
	uint8_t *buf;
	u64 part_sz;
	uint32_t magic = 0;
	ssize_t rd;
	bool valid = false;

	if (g_param_ready)
		return;
	g_param_ready = true;

	part_sz = partition_get_size_by_name("param");
	if (part_sz > (u64)PARAM_TAIL_SECTORS * 512ULL)
		g_param_base_bytes = (uint32_t)(part_sz - (u64)PARAM_TAIL_SECTORS * 512ULL);

	buf = memalign(64, PARAM_BUF_SIZE);
	if (buf) {
		memset(buf, 0, PARAM_BUF_SIZE);
		rd = partition_read("param", (off_t)g_param_base_bytes, buf, PARAM_BUF_SIZE);
		if (rd >= (ssize_t)PARAM_BUF_SIZE) {
			memcpy(&magic, buf, sizeof(magic));
			if (magic == PARAM_MAGIC)
				valid = true;
		}
		if (!valid) {
			memset(buf, 0, PARAM_BUF_SIZE);
			rd = partition_read("param", (off_t)PARAM_ADV_ENV_OFFSET, buf, PARAM_BUF_SIZE);
			if (rd >= (ssize_t)PARAM_BUF_SIZE) {
				memcpy(&magic, buf, sizeof(magic));
				if (magic == PARAM_MAGIC)
					valid = true;
			}
		}
		if (valid) {
			uint32_t val;

			memcpy(&val, buf + PARAM_INT_BASE_OFFSET + 2 * 4, sizeof(val));
			if (is_valid_debug_level(val))
				g_debug_level = val;

			memcpy(&val, buf + PARAM_INT_BASE_OFFSET + 6 * 4, sizeof(val));
			if (val <= 1U)
				g_odin_download = val;

			copy_ascii_code(g_sales_code, sizeof(g_sales_code),
					buf + PARAM_INT_BASE_OFFSET + 7 * 4, 4);

			copy_ascii_code(g_carrierid, sizeof(g_carrierid),
					buf + PARAM_INT_BASE_OFFSET + 16 * 4, 4);

			memcpy(&val, buf + PARAM_INT_BASE_OFFSET + 29 * 4, sizeof(val));
			if (val <= 1U)
				g_fmm_lock = val;

			parse_sec_sn(buf + PARAM_STR_BASE_OFFSET + 1024, 1024);
		}
		free(buf);
	}

	if (g_serialno[0] == '\0') {
		snprintf(g_serialno, sizeof(g_serialno), "%08x%08x",
			 get_devinfo_with_index(12), get_devinfo_with_index(13));
	}
}

uint32_t mt_param_get_base_offset(void)
{
	mt_param_load_once();
	return g_param_base_bytes + PARAM_FIELDS_OFFSET;
}

uint32_t mt_param_get_item_offset(uint32_t id)
{
	mt_param_load_once();
	if (id < 64U)
		return g_param_base_bytes + PARAM_INT_BASE_OFFSET + id * 4U;
	if (id < 74U)
		return g_param_base_bytes + PARAM_STR_BASE_OFFSET + (id - 64U) * 1024U;
	return g_param_base_bytes + 0x2b00U + (id - 74U) * 10240U;
}

uint32_t mt_param_get_debug_level(void)
{
	mt_param_load_once();
	return g_debug_level;
}

uint32_t mt_param_get_odin_download(void)
{
	mt_param_load_once();
	return g_odin_download;
}

uint32_t mt_param_get_fmm_lock(void)
{
	mt_param_load_once();
	return g_fmm_lock;
}

const char *mt_param_get_sales_code(void)
{
	mt_param_load_once();
	return g_sales_code;
}

const char *mt_param_get_carrierid(void)
{
	mt_param_load_once();
	return g_carrierid;
}

const char *mt_param_get_serialno(void)
{
	mt_param_load_once();
	return g_serialno;
}
