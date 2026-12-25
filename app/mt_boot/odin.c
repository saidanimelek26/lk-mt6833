#include <debug.h>
#include <err.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdbool.h>
#include <kernel/thread.h>
#include <kernel/event.h>
#include <dev/udc.h>
#include <platform/mt_typedefs.h>
#include <platform/mt_gpt.h>
#include <platform/boot_mode.h>
#ifdef CFG_MTK_WDT_COMMON
#include <mtk_wdt.h>
#else
#include <platform/mtk_wdt.h>
#endif
#include <part_interface.h>
#include <storage_api.h>
#include <version.h>
#include "sparse_format.h"
#include "odin.h"

#ifndef MACH_FPGA_NO_DISPLAY
#include <video.h>
#include <platform/mt_disp_drv.h>
#include <platform/mt_leds.h>
#endif

#ifndef PART_MAX_COUNT
#define PART_MAX_COUNT          128
#endif

#define ODIN_MAX_USB_BULK       (16 * 1024)
#define ODIN_PKT_SIZE           1024
#define ODIN_PIT_MAGIC          0x12349876U
#define ODIN_PIT_MAX_SIZE       (16 * 1024)
#define ODIN_PIT_MAX_ENTRIES    120
#define ODIN_PIT_CHUNK_SIZE     500
#define ODIN_DEFAULT_PART_SIZE  0x20000U
#define ODIN_PROTO_VERSION      0x00020000U
#define ODIN_DEVICE_TYPE_MMC    30U
#define ODIN_MAX_BLKSZ          4096U
#define ODIN_WRITE_CHUNK_MAX    (4 * 1024 * 1024)

#define ODIN_REQ_SESSION        0x64U
#define ODIN_REQ_PIT            0x65U
#define ODIN_REQ_XMIT           0x66U
#define ODIN_REQ_CLOSE          0x67U
#define ODIN_RSP_ERR            0xFFFFFFFFU

#define ODIN_SESSION_BEGIN      0U
#define ODIN_SESSION_DEV_TYPE   1U
#define ODIN_SESSION_TOTAL_SZ   2U
#define ODIN_SESSION_PART_SZ    5U
#define ODIN_SESSION_ERASE_UD   7U
#define ODIN_SESSION_TFLASH     8U
#define ODIN_SESSION_SALES      9U

#define ODIN_PIT_FLASH          0U
#define ODIN_PIT_DUMP           1U
#define ODIN_PIT_PART           2U
#define ODIN_PIT_END            3U

#define ODIN_XMIT_FLASH         0U
#define ODIN_XMIT_PART          2U
#define ODIN_XMIT_END           3U

#define ODIN_CLOSE_END          0U
#define ODIN_CLOSE_REBOOT       1U
#define ODIN_CLOSE_REBOOT_DL    2U
#define ODIN_CLOSE_POWER_OFF    3U

#define ODIN_STATE_OFFLINE      0
#define ODIN_STATE_ONLINE       1
#define ODIN_STATE_ERROR        2

#define ODIN_COLOR_BG           0x091526U
#define ODIN_COLOR_ACCENT       0x00A8E8U
#define ODIN_COLOR_ACCENT_LT    0x5CD6FFU
#define ODIN_COLOR_CARD         0x10223AU
#define ODIN_COLOR_BORDER       0x2A4B75U
#define ODIN_COLOR_TEXT         0xFFFFFFU
#define ODIN_COLOR_MUTED        0x9AB4D0U
#define ODIN_COLOR_BAR_BG       0x1C3554U
#define ODIN_COLOR_BAR_FG       0x00C896U
#define ODIN_COLOR_ERR          0xFF5252U

#define EXPAND_STR(x)           #x
#define TO_STR(x)               EXPAND_STR(x)

struct odin_pit_header {
	uint32_t magic;
	uint32_t count;
	char gang[8];
	char project[8];
	uint32_t reserved;
} __attribute__((packed));

struct odin_pit_entry {
	uint32_t binary_type;
	uint32_t device_type;
	uint32_t id;
	uint32_t attributes;
	uint32_t update_attributes;
	uint32_t block_size_or_offset;
	uint32_t block_count;
	uint32_t file_offset;
	uint32_t file_size;
	char partition_name[32];
	char flash_filename[32];
	char fota_filename[32];
} __attribute__((packed));

struct odin_rsp {
	uint32_t id;
	uint32_t data;
} __attribute__((packed));

enum odin_sparse_phase {
	SP_INACTIVE = 0,
	SP_FILE_HDR,
	SP_FILE_EXTRA,
	SP_CHUNK_HDR,
	SP_CHUNK_EXTRA,
	SP_RAW_DATA,
	SP_FILL_VAL,
	SP_SKIP_DATA,
	SP_DONE
};

struct odin_sparse_ctx {
	enum odin_sparse_phase phase;
	sparse_header_t file_hdr;
	chunk_header_t chunk_hdr;
	uint8_t hdr_buf[sizeof(sparse_header_t)];
	uint32_t hdr_pos;
	uint32_t skip_rem;
	uint32_t chunks_done;
	uint32_t data_rem;
	uint64_t chunk_out_bytes;
	uint8_t fill_buf[4];
	uint32_t fill_pos;
};

struct odin_flash_ctx {
	bool active;
	bool is_sparse;
	int32_t part_id;
	uint32_t region;
	uint64_t part_base;
	uint64_t part_size;
	uint64_t write_pos;
	uint32_t blksz;
	uint32_t carry_len;
	char part_name[36];
	struct odin_sparse_ctx sparse;
};

extern char sn_buf[];
extern void mtk_wdt_disable(void);
extern void mtk_arch_reset(char mode);
extern void mt_power_off(void) __attribute__((weak));
extern void mt6575_power_off(void) __attribute__((weak));
extern const char *mt_param_get_model(void) __attribute__((weak));
extern const char *mt_param_get_sales_code(void) __attribute__((weak));
extern void Set_RTC_Recovery_Mode(bool flag) __attribute__((weak));
extern void Set_Clr_RTC_PDN1_bit13(bool flag) __attribute__((weak));
extern void mtk_wdt_fastboot_set(int fastboot_en) __attribute__((weak));

#ifndef MACH_FPGA_NO_DISPLAY
extern void video_set_bgfg_colors(unsigned bg, unsigned fg);
extern void video_drawstr_scale_by_pixel_noflush(unsigned int x, unsigned int y,
	int font_scale, const char *s);
extern void video_fill_rect_noflush(unsigned int x, unsigned int y,
	unsigned int w, unsigned int h, const unsigned int color);
extern int disp_bls_set_backlight(unsigned int level) __attribute__((weak));
#endif

static event_t odin_usb_online;
static event_t odin_txn_done;
static struct udc_endpoint *odin_in;
static struct udc_endpoint *odin_out;
static struct udc_endpoint *odin_endpoints[2];
static struct udc_request *odin_req;
static volatile int odin_txn_status;
static volatile int odin_usb_state = ODIN_STATE_OFFLINE;

static uint8_t *odin_scratch;
static uint32_t odin_scratch_size;

static uint8_t odin_pkt_buf[ODIN_PKT_SIZE] __attribute__((aligned(64)));
static struct odin_rsp odin_rsp_buf[8] __attribute__((aligned(64)));
static uint8_t odin_tx_chunk[512] __attribute__((aligned(64)));
static char odin_dvif_buf[512] __attribute__((aligned(64)));
static uint8_t odin_pit_buf[ODIN_PIT_MAX_SIZE] __attribute__((aligned(64)));
static uint8_t odin_carry_buf[ODIN_MAX_BLKSZ] __attribute__((aligned(64)));
static uint32_t odin_fill_buf[16384] __attribute__((aligned(64)));
static char odin_at_tx_buf[1024] __attribute__((aligned(64)));
static char odin_at_line[256];
static unsigned int odin_at_len;
static bool odin_at_echo;
static bool odin_session_closed;

static uint32_t odin_pit_size;
static bool odin_pit_loaded;
static uint32_t odin_pit_mode;
static uint32_t odin_file_part_size = ODIN_DEFAULT_PART_SIZE;
static uint32_t odin_seq_received;
static uint64_t odin_total_bytes;
static uint64_t odin_flashed_bytes;
static struct odin_flash_ctx odin_flash;

static char odin_ui_status[64] = "Waiting for USB connection";
static char odin_ui_part[40] = "";
static int odin_ui_percent = -1;
static bool odin_ui_error;

static int odin_strcasecmp(const char *a, const char *b)
{
	while (*a && *b) {
		unsigned char ca = (unsigned char)*a;
		unsigned char cb = (unsigned char)*b;
		if (ca >= 'A' && ca <= 'Z')
			ca += 'a' - 'A';
		if (cb >= 'A' && cb <= 'Z')
			cb += 'a' - 'A';
		if (ca != cb)
			return (int)ca - (int)cb;
		a++;
		b++;
	}
	return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

static const char *odin_get_model_name(void)
{
#ifdef SAMSUNG_ODIN_MODEL
	return SAMSUNG_ODIN_MODEL;
#else
	if (mt_param_get_model) {
		const char *m = mt_param_get_model();
		if (m && m[0] != '\0')
			return m;
	}
#ifdef PROJECT
	return TO_STR(PROJECT);
#else
	return "MTK-DEVICE";
#endif
#endif
}

#ifndef MACH_FPGA_NO_DISPLAY
static void odin_draw_text(unsigned int x, unsigned int y, int scale,
	const char *s, unsigned int bg, unsigned int fg)
{
	video_set_bgfg_colors(bg, fg);
	video_drawstr_scale_by_pixel_noflush(x, y, scale, s);
}

static void odin_draw_centered(unsigned int y, const char *s, int scale,
	unsigned int bg, unsigned int fg, unsigned int screen_w)
{
	unsigned int len = strlen(s);
	unsigned int w = len * 8U * (unsigned int)scale;
	unsigned int x = (screen_w > w) ? (screen_w - w) / 2U : 0U;

	odin_draw_text(x, y, scale, s, bg, fg);
}

static void odin_ui_render(void)
{
	unsigned int screen_w = DISP_GetScreenWidth();
	unsigned int screen_h = DISP_GetScreenHeight();
	unsigned int card_w, card_x, card_h, card_y;
	unsigned int icon_cx, icon_y;
	unsigned int bar_x, bar_y, bar_w, bar_h, fill_w;
	char line[80];
	int pct;

	if (screen_w == 0)
		screen_w = 1080;
	if (screen_h == 0)
		screen_h = 2408;

	video_fill_rect_noflush(0, 0, screen_w, screen_h, ODIN_COLOR_BG);
	video_fill_rect_noflush(0, 0, screen_w, 14, ODIN_COLOR_ACCENT);
	video_fill_rect_noflush(0, 14, screen_w, 4, ODIN_COLOR_ACCENT_LT);

	odin_draw_text(44, 52, 2, "ODIN MODE (HIGH SPEED)", ODIN_COLOR_BG, ODIN_COLOR_ACCENT_LT);
	snprintf(line, sizeof(line), "PRODUCT: %s", odin_get_model_name());
	odin_draw_text(44, 98, 2, line, ODIN_COLOR_BG, ODIN_COLOR_TEXT);
	snprintf(line, sizeof(line), "SERIAL:  %s", sn_buf[0] ? sn_buf : "UNKNOWN");
	odin_draw_text(44, 138, 2, line, ODIN_COLOR_BG, ODIN_COLOR_MUTED);
	odin_draw_text(44, 178, 2, "PROTOCOL: ODIN v2.0", ODIN_COLOR_BG, ODIN_COLOR_MUTED);

	card_w = (screen_w > 140) ? screen_w - 140 : screen_w;
	card_x = (screen_w - card_w) / 2U;
	card_h = 620;
	card_y = (screen_h > card_h) ? (screen_h - card_h) / 2U + 40 : 240;

	video_fill_rect_noflush(card_x, card_y, card_w, card_h, ODIN_COLOR_CARD);
	video_fill_rect_noflush(card_x, card_y, card_w, 4, ODIN_COLOR_BORDER);
	video_fill_rect_noflush(card_x, card_y + card_h - 4, card_w, 4, ODIN_COLOR_BORDER);
	video_fill_rect_noflush(card_x, card_y, 4, card_h, ODIN_COLOR_BORDER);
	video_fill_rect_noflush(card_x + card_w - 4, card_y, 4, card_h, ODIN_COLOR_BORDER);

	icon_cx = screen_w / 2U;
	icon_y = card_y + 56;
	video_fill_rect_noflush(icon_cx - 24, icon_y, 48, 76, ODIN_COLOR_ACCENT);
	video_fill_rect_noflush(icon_cx - 60, icon_y + 76, 120, 18, ODIN_COLOR_ACCENT);
	video_fill_rect_noflush(icon_cx - 42, icon_y + 94, 84, 18, ODIN_COLOR_ACCENT);
	video_fill_rect_noflush(icon_cx - 24, icon_y + 112, 48, 16, ODIN_COLOR_ACCENT);
	video_fill_rect_noflush(icon_cx - 8, icon_y + 128, 16, 12, ODIN_COLOR_ACCENT);
	video_fill_rect_noflush(icon_cx - 72, icon_y + 152, 144, 12, ODIN_COLOR_ACCENT_LT);

	odin_draw_centered(card_y + 244, "Downloading...", 3,
		ODIN_COLOR_CARD, ODIN_COLOR_TEXT, screen_w);
	odin_draw_centered(card_y + 312, "Do not turn off target", 2,
		ODIN_COLOR_CARD, ODIN_COLOR_MUTED, screen_w);

	if (odin_ui_part[0] != '\0') {
		snprintf(line, sizeof(line), "PARTITION: %s", odin_ui_part);
		odin_draw_centered(card_y + 372, line, 2,
			ODIN_COLOR_CARD, ODIN_COLOR_ACCENT_LT, screen_w);
	}

	bar_w = (card_w > 120) ? card_w - 120 : card_w - 40;
	bar_x = (screen_w - bar_w) / 2U;
	bar_y = card_y + 432;
	bar_h = 34;
	pct = (odin_ui_percent < 0) ? 0 : (odin_ui_percent > 100 ? 100 : odin_ui_percent);
	fill_w = (bar_w * (unsigned int)pct) / 100U;

	video_fill_rect_noflush(bar_x, bar_y, bar_w, bar_h, ODIN_COLOR_BAR_BG);
	if (fill_w > 0) {
		video_fill_rect_noflush(bar_x, bar_y, fill_w, bar_h,
			odin_ui_error ? ODIN_COLOR_ERR : ODIN_COLOR_BAR_FG);
	}

	if (odin_ui_percent >= 0)
		snprintf(line, sizeof(line), "%s (%d%%)", odin_ui_status, pct);
	else
		snprintf(line, sizeof(line), "%s", odin_ui_status);

	odin_draw_centered(card_y + 500, line, 2,
		ODIN_COLOR_CARD, odin_ui_error ? ODIN_COLOR_ERR : ODIN_COLOR_TEXT, screen_w);

	odin_draw_centered(screen_h > 140 ? screen_h - 120 : screen_h - 50,
		"Hold VOL- + PWR (7s) to cancel / reboot", 2,
		ODIN_COLOR_BG, ODIN_COLOR_MUTED, screen_w);

	video_set_default_color();
	mt_disp_update(0, 0, screen_w, screen_h);
}

static void odin_ui_set(const char *status, const char *part, int pct, bool is_err)
{
	bool changed = false;

	if (status && strcmp(odin_ui_status, status) != 0) {
		strncpy(odin_ui_status, status, sizeof(odin_ui_status) - 1);
		odin_ui_status[sizeof(odin_ui_status) - 1] = '\0';
		changed = true;
	}
	if (part && strcmp(odin_ui_part, part) != 0) {
		strncpy(odin_ui_part, part, sizeof(odin_ui_part) - 1);
		odin_ui_part[sizeof(odin_ui_part) - 1] = '\0';
		changed = true;
	}
	if (pct != odin_ui_percent) {
		odin_ui_percent = pct;
		changed = true;
	}
	if (is_err != odin_ui_error) {
		odin_ui_error = is_err;
		changed = true;
	}
	if (changed)
		odin_ui_render();
}
#else
static void odin_ui_render(void) {}
static void odin_ui_set(const char *status, const char *part, int pct, bool is_err)
{
	(void)status;
	(void)part;
	(void)pct;
	(void)is_err;
}
#endif

static void odin_req_complete(struct udc_request *req, unsigned actual, int status)
{
	odin_txn_status = status;
	req->length = actual;
	event_signal(&odin_txn_done, 0);
}

static void odin_notify(struct udc_gadget *gadget, unsigned event)
{
	(void)gadget;
	if (event == UDC_EVENT_ONLINE) {
		odin_usb_state = ODIN_STATE_ONLINE;
		event_signal(&odin_usb_online, 0);
	} else if (event == UDC_EVENT_OFFLINE) {
		odin_usb_state = ODIN_STATE_OFFLINE;
	}
}

static int odin_usb_read_common(void *buf, unsigned len, bool stop_on_short)
{
	unsigned char *p = (unsigned char *)buf;
	unsigned total = 0;

	if (odin_usb_state == ODIN_STATE_ERROR)
		return -1;

	while (total < len) {
		unsigned xfer = len - total;
		int r;

		if (xfer > ODIN_MAX_USB_BULK)
			xfer = ODIN_MAX_USB_BULK;

		odin_req->buf = p + total;
		odin_req->length = xfer;
		odin_req->complete = odin_req_complete;

		r = udc_request_queue(odin_out, odin_req);
		if (r < 0) {
			odin_usb_state = ODIN_STATE_ERROR;
			return -1;
		}

		event_wait(&odin_txn_done);
		if (odin_txn_status < 0) {
			odin_usb_state = ODIN_STATE_ERROR;
			return -1;
		}

		total += odin_req->length;
		if (stop_on_short && odin_req->length < xfer)
			break;
	}

	return (int)total;
}

static int odin_usb_read_short(void *buf, unsigned len)
{
	return odin_usb_read_common(buf, len, true);
}

static int odin_usb_read_exact(void *buf, unsigned len)
{
	return odin_usb_read_common(buf, len, false);
}

static int odin_usb_write(const void *buf, unsigned len)
{
	const unsigned char *p = (const unsigned char *)buf;
	unsigned total = 0;

	if (odin_usb_state == ODIN_STATE_ERROR)
		return -1;

	while (total < len) {
		unsigned xfer = len - total;
		int r;

		if (xfer > ODIN_MAX_USB_BULK)
			xfer = ODIN_MAX_USB_BULK;

		odin_req->buf = (void *)(p + total);
		odin_req->length = xfer;
		odin_req->complete = odin_req_complete;

		r = udc_request_queue(odin_in, odin_req);
		if (r < 0) {
			odin_usb_state = ODIN_STATE_ERROR;
			return -1;
		}

		event_wait(&odin_txn_done);
		if (odin_txn_status < 0) {
			odin_usb_state = ODIN_STATE_ERROR;
			return -1;
		}

		total += odin_req->length;
	}

	return (int)total;
}

static int odin_send_rsp(uint32_t id, uint32_t data)
{
	odin_rsp_buf[0].id = id;
	odin_rsp_buf[0].data = data;
	return odin_usb_write(&odin_rsp_buf[0], sizeof(struct odin_rsp));
}

static int odin_send_err(int32_t err)
{
	return odin_send_rsp(ODIN_RSP_ERR, (uint32_t)err);
}

static bool odin_name_is_ext4_candidate(const char *name)
{
	static const char *const ext4_parts[] = {
		"super", "system", "vendor", "product", "odm",
		"userdata", "cache", "prism", "optics", "omr", "metadata"
	};
	unsigned i;

	for (i = 0; i < sizeof(ext4_parts) / sizeof(ext4_parts[0]); i++) {
		if (odin_strcasecmp(name, ext4_parts[i]) == 0)
			return true;
	}
	return false;
}

static bool odin_pit_validate(const uint8_t *buf, uint32_t max_len, uint32_t *out_size)
{
	const struct odin_pit_header *hdr = (const struct odin_pit_header *)buf;
	uint32_t expected;

	if (max_len < sizeof(*hdr))
		return false;
	if (hdr->magic != ODIN_PIT_MAGIC)
		return false;
	if (hdr->count == 0 || hdr->count > ODIN_PIT_MAX_ENTRIES)
		return false;

	expected = (uint32_t)sizeof(*hdr) + hdr->count * (uint32_t)sizeof(struct odin_pit_entry);
	if (expected > max_len)
		return false;

	if (out_size)
		*out_size = expected;
	return true;
}

static void odin_pit_build_from_gpt(void)
{
	struct odin_pit_header *hdr = (struct odin_pit_header *)odin_pit_buf;
	struct odin_pit_entry *ent;
	const char *model = odin_get_model_name();
	uint32_t count = 0;
	int i;

	memset(odin_pit_buf, 0, sizeof(odin_pit_buf));
	hdr->magic = ODIN_PIT_MAGIC;
	memcpy(hdr->gang, "COM_TAR2", 8);
	strncpy(hdr->project, model, sizeof(hdr->project));

	ent = (struct odin_pit_entry *)(odin_pit_buf + sizeof(*hdr));

	for (i = 0; i < PART_MAX_COUNT && count < ODIN_PIT_MAX_ENTRIES; i++) {
		char *name = NULL;
		uint64_t off, sz;
		uint32_t region;

		if (partition_get_name(i, &name) < 0 || !name || name[0] == '\0')
			break;

		off = partition_get_offset(i);
		sz = partition_get_size(i);
		region = partition_get_region(i);
		if (sz == 0)
			continue;

		memset(ent, 0, sizeof(*ent));
		ent->binary_type = 0;
		ent->device_type = 2;
		if (region == STORAGE_PHYS_PART_BOOT1)
			ent->id = 80;
		else if (region == STORAGE_PHYS_PART_BOOT2)
			ent->id = 90;
		else
			ent->id = count + 1;

		ent->attributes = odin_name_is_ext4_candidate(name) ? 5 : 1;
		ent->update_attributes = odin_name_is_ext4_candidate(name) ? 5 : 1;
		ent->block_size_or_offset = (uint32_t)(off >> 9);
		ent->block_count = (uint32_t)(sz >> 9);
		strncpy(ent->partition_name, name, sizeof(ent->partition_name) - 1);
		snprintf(ent->flash_filename, sizeof(ent->flash_filename), "%s.img", name);

		ent++;
		count++;
	}

	hdr->count = count;
	odin_pit_size = (uint32_t)sizeof(*hdr) + count * (uint32_t)sizeof(struct odin_pit_entry);
	odin_pit_loaded = true;
}

static void odin_pit_ensure_loaded(void)
{
	int idx;

	if (odin_pit_loaded)
		return;

	idx = partition_get_index_by_name("pit");
	if (idx >= 0) {
		uint64_t off = partition_get_offset(idx);
		uint64_t sz = partition_get_size(idx);
		uint32_t region = partition_get_region(idx);
		int32_t blksz = storage_get_blksz();
		uint32_t read_sz = (sz > ODIN_PIT_MAX_SIZE) ? ODIN_PIT_MAX_SIZE : (uint32_t)sz;
		uint32_t valid_sz = 0;

		if (blksz <= 0 || blksz > (int32_t)ODIN_MAX_BLKSZ)
			blksz = 512;
		read_sz = (read_sz / (uint32_t)blksz) * (uint32_t)blksz;

		if (read_sz >= sizeof(struct odin_pit_header)) {
			memset(odin_pit_buf, 0, sizeof(odin_pit_buf));
			if (storage_read(region, off, odin_pit_buf, read_sz) == (ssize_t)read_sz &&
			    odin_pit_validate(odin_pit_buf, read_sz, &valid_sz)) {
				odin_pit_size = valid_sz;
				odin_pit_loaded = true;
				dprintf(INFO, "[ODIN] loaded stock PIT (%u bytes)\n", odin_pit_size);
				return;
			}
		}
	}

	odin_pit_build_from_gpt();
	dprintf(INFO, "[ODIN] synthesized GPT PIT (%u bytes)\n", odin_pit_size);
}

static const struct odin_pit_entry *odin_pit_find_by_id(uint32_t part_id)
{
	const struct odin_pit_header *hdr;
	const struct odin_pit_entry *ent;
	uint32_t i;

	odin_pit_ensure_loaded();
	hdr = (const struct odin_pit_header *)odin_pit_buf;
	ent = (const struct odin_pit_entry *)(odin_pit_buf + sizeof(*hdr));

	for (i = 0; i < hdr->count; i++) {
		if (ent[i].id == part_id)
			return &ent[i];
	}
	return NULL;
}

static int odin_find_gpt_index_ci(const char *name)
{
	int idx = partition_get_index_by_name(name);
	int i;

	if (idx >= 0)
		return idx;

	for (i = 0; i < PART_MAX_COUNT; i++) {
		char *gpt_name = NULL;
		if (partition_get_name(i, &gpt_name) < 0 || !gpt_name || gpt_name[0] == '\0')
			break;
		if (odin_strcasecmp(gpt_name, name) == 0)
			return i;
	}
	return -1;
}

static int odin_resolve_target(const struct odin_pit_entry *ent, uint32_t *out_region,
	uint64_t *out_base, uint64_t *out_size, char *out_name, size_t out_name_sz)
{
	char pit_name[33];
	int idx;

	memcpy(pit_name, ent->partition_name, 32);
	pit_name[32] = '\0';

	if ((ent->id >= 80 && ent->id <= 89) ||
	    odin_strcasecmp(pit_name, "BOOTLOADER") == 0 ||
	    odin_strcasecmp(pit_name, "preloader") == 0) {
		idx = odin_find_gpt_index_ci("preloader");
		if (idx >= 0) {
			*out_region = partition_get_region(idx);
			*out_base = partition_get_offset(idx);
			*out_size = partition_get_size(idx);
		} else {
			*out_region = STORAGE_PHYS_PART_BOOT1;
			*out_base = (uint64_t)ent->block_size_or_offset << 9;
			*out_size = ent->block_count ? ((uint64_t)ent->block_count << 9) : (4U * 1024U * 1024U);
		}
		strncpy(out_name, pit_name, out_name_sz - 1);
		out_name[out_name_sz - 1] = '\0';
		return 0;
	}

	if (ent->id >= 90 && ent->id <= 99) {
		*out_region = STORAGE_PHYS_PART_BOOT2;
		*out_base = (uint64_t)ent->block_size_or_offset << 9;
		*out_size = ent->block_count ? ((uint64_t)ent->block_count << 9) : (4U * 1024U * 1024U);
		strncpy(out_name, pit_name, out_name_sz - 1);
		out_name[out_name_sz - 1] = '\0';
		return 0;
	}

	idx = odin_find_gpt_index_ci(pit_name);
	if (idx < 0 && odin_strcasecmp(pit_name, "MODEM") == 0)
		idx = odin_find_gpt_index_ci("md1img");
	if (idx < 0)
		return -1;

	*out_region = partition_get_region(idx);
	*out_base = partition_get_offset(idx);
	*out_size = partition_get_size(idx);
	strncpy(out_name, pit_name, out_name_sz - 1);
	out_name[out_name_sz - 1] = '\0';
	return 0;
}

static int odin_storage_write_blocks(uint32_t region, uint64_t offset,
	const uint8_t *data, uint32_t len)
{
	uint32_t done = 0;

	while (done < len) {
		uint32_t chunk = len - done;
		ssize_t written;

		if (chunk > ODIN_WRITE_CHUNK_MAX)
			chunk = ODIN_WRITE_CHUNK_MAX;

		written = storage_write(region, offset + done, (uint8_t *)(data + done), chunk);
		if (written != (ssize_t)chunk) {
			dprintf(CRITICAL, "[ODIN] storage_write failed off=0x%llx len=%u ret=%ld\n",
				(unsigned long long)(offset + done), chunk, (long)written);
			return -1;
		}
		done += chunk;
	}
	return 0;
}

static int odin_stream_write(struct odin_flash_ctx *ctx, const uint8_t *data, uint32_t len)
{
	uint32_t blksz = ctx->blksz;
	uint32_t bulk;

	if (len == 0)
		return 0;

	if (ctx->write_pos + ctx->carry_len + len > ctx->part_size) {
		dprintf(CRITICAL, "[ODIN] overflow on %s\n", ctx->part_name);
		return -1;
	}

	if (ctx->carry_len > 0) {
		uint32_t need = blksz - ctx->carry_len;
		uint32_t copy = (len < need) ? len : need;

		memcpy(odin_carry_buf + ctx->carry_len, data, copy);
		ctx->carry_len += copy;
		data += copy;
		len -= copy;

		if (ctx->carry_len == blksz) {
			if (odin_storage_write_blocks(ctx->region, ctx->part_base + ctx->write_pos,
			    odin_carry_buf, blksz) < 0)
				return -1;
			ctx->write_pos += blksz;
			ctx->carry_len = 0;
		}
	}

	bulk = (len / blksz) * blksz;
	if (bulk > 0) {
		if (odin_storage_write_blocks(ctx->region, ctx->part_base + ctx->write_pos,
		    data, bulk) < 0)
			return -1;
		ctx->write_pos += bulk;
		data += bulk;
		len -= bulk;
	}

	if (len > 0) {
		memcpy(odin_carry_buf, data, len);
		ctx->carry_len = len;
	}

	return 0;
}

static int odin_stream_flush(struct odin_flash_ctx *ctx)
{
	uint32_t blksz = ctx->blksz;
	uint32_t write_len;

	if (!ctx->active || ctx->carry_len == 0)
		return 0;

	memset(odin_carry_buf + ctx->carry_len, 0, blksz - ctx->carry_len);
	write_len = blksz;
	if (ctx->write_pos + write_len > ctx->part_size)
		write_len = (uint32_t)(ctx->part_size - ctx->write_pos);

	if (odin_storage_write_blocks(ctx->region, ctx->part_base + ctx->write_pos,
	    odin_carry_buf, write_len) < 0)
		return -1;

	ctx->write_pos += write_len;
	ctx->carry_len = 0;
	return 0;
}

static int odin_stream_skip(struct odin_flash_ctx *ctx, uint64_t skip_bytes)
{
	if (odin_stream_flush(ctx) < 0)
		return -1;
	if (ctx->write_pos + skip_bytes > ctx->part_size)
		return -1;
	ctx->write_pos += skip_bytes;
	return 0;
}

static int odin_stream_fill(struct odin_flash_ctx *ctx, uint32_t pattern, uint64_t total_bytes)
{
	uint32_t words = (uint32_t)(sizeof(odin_fill_buf) / sizeof(odin_fill_buf[0]));
	uint32_t i;

	if (odin_stream_flush(ctx) < 0)
		return -1;
	if (ctx->write_pos + total_bytes > ctx->part_size)
		return -1;

	for (i = 0; i < words; i++)
		odin_fill_buf[i] = pattern;

	while (total_bytes > 0) {
		uint32_t chunk = (total_bytes > sizeof(odin_fill_buf)) ?
			(uint32_t)sizeof(odin_fill_buf) : (uint32_t)total_bytes;

		if (odin_storage_write_blocks(ctx->region, ctx->part_base + ctx->write_pos,
		    (const uint8_t *)odin_fill_buf, chunk) < 0)
			return -1;
		ctx->write_pos += chunk;
		total_bytes -= chunk;
	}

	return 0;
}

static void odin_sparse_reset(struct odin_sparse_ctx *sp)
{
	memset(sp, 0, sizeof(*sp));
	sp->phase = SP_FILE_HDR;
}

static int odin_sparse_dispatch_chunk(struct odin_flash_ctx *ctx)
{
	struct odin_sparse_ctx *sp = &ctx->sparse;
	uint32_t chdr_sz = sp->file_hdr.chunk_hdr_sz;

	if (sp->chunk_hdr.total_sz < chdr_sz)
		return -1;

	sp->data_rem = sp->chunk_hdr.total_sz - chdr_sz;
	sp->chunk_out_bytes = (uint64_t)sp->chunk_hdr.chunk_sz * (uint64_t)sp->file_hdr.blk_sz;

	switch (sp->chunk_hdr.chunk_type) {
		case CHUNK_TYPE_RAW:
			if ((uint64_t)sp->data_rem != sp->chunk_out_bytes)
				return -1;
			if (sp->data_rem == 0) {
				sp->chunks_done++;
				sp->phase = SP_CHUNK_HDR;
				sp->hdr_pos = 0;
			} else {
				sp->phase = SP_RAW_DATA;
			}
			return 0;

		case CHUNK_TYPE_FILL:
			if (sp->data_rem != 4)
				return -1;
			sp->fill_pos = 0;
			sp->phase = SP_FILL_VAL;
			return 0;

		case CHUNK_TYPE_DONT_CARE:
			if (sp->data_rem != 0)
				return -1;
			if (odin_stream_skip(ctx, sp->chunk_out_bytes) < 0)
				return -1;
			sp->chunks_done++;
			sp->phase = SP_CHUNK_HDR;
			sp->hdr_pos = 0;
			return 0;

		case CHUNK_TYPE_CRC:
			if (sp->data_rem == 0) {
				sp->chunks_done++;
				sp->phase = SP_CHUNK_HDR;
				sp->hdr_pos = 0;
			} else {
				sp->phase = SP_SKIP_DATA;
			}
			return 0;

		default:
			dprintf(CRITICAL, "[ODIN] unknown sparse chunk type 0x%x\n",
				sp->chunk_hdr.chunk_type);
			return -1;
	}
}

static int odin_sparse_feed(struct odin_flash_ctx *ctx, const uint8_t *data, uint32_t len)
{
	struct odin_sparse_ctx *sp = &ctx->sparse;

	while (len > 0) {
		switch (sp->phase) {
			case SP_FILE_HDR: {
				uint32_t need = (uint32_t)sizeof(sparse_header_t) - sp->hdr_pos;
				uint32_t take = (len < need) ? len : need;
				uint64_t out_span;

				memcpy(sp->hdr_buf + sp->hdr_pos, data, take);
				sp->hdr_pos += take;
				data += take;
				len -= take;

				if (sp->hdr_pos < sizeof(sparse_header_t))
					break;

				memcpy(&sp->file_hdr, sp->hdr_buf, sizeof(sparse_header_t));
				if (sp->file_hdr.magic != SPARSE_HEADER_MAGIC ||
				    sp->file_hdr.major_version != 1 ||
				    sp->file_hdr.file_hdr_sz < sizeof(sparse_header_t) ||
				    sp->file_hdr.chunk_hdr_sz < sizeof(chunk_header_t) ||
				    sp->file_hdr.blk_sz < 512 ||
				    (sp->file_hdr.blk_sz & 3U) != 0)
					return -1;

				out_span = (uint64_t)sp->file_hdr.total_blks * (uint64_t)sp->file_hdr.blk_sz;
				if (out_span > ctx->part_size) {
					dprintf(CRITICAL, "[ODIN] sparse span 0x%llx > part 0x%llx\n",
						(unsigned long long)out_span,
						(unsigned long long)ctx->part_size);
					return -1;
				}

				sp->skip_rem = sp->file_hdr.file_hdr_sz - (uint32_t)sizeof(sparse_header_t);
				sp->hdr_pos = 0;
				sp->phase = sp->skip_rem ? SP_FILE_EXTRA : SP_CHUNK_HDR;
				break;
			}

			case SP_FILE_EXTRA: {
				uint32_t take = (len < sp->skip_rem) ? len : sp->skip_rem;
				sp->skip_rem -= take;
				data += take;
				len -= take;
				if (sp->skip_rem == 0) {
					sp->hdr_pos = 0;
					sp->phase = SP_CHUNK_HDR;
				}
				break;
			}

			case SP_CHUNK_HDR: {
				uint32_t need, take;

				if (sp->chunks_done >= sp->file_hdr.total_chunks) {
					sp->phase = SP_DONE;
					return 0;
				}

				need = (uint32_t)sizeof(chunk_header_t) - sp->hdr_pos;
				take = (len < need) ? len : need;
				memcpy(sp->hdr_buf + sp->hdr_pos, data, take);
				sp->hdr_pos += take;
				data += take;
				len -= take;

				if (sp->hdr_pos < sizeof(chunk_header_t))
					break;

				memcpy(&sp->chunk_hdr, sp->hdr_buf, sizeof(chunk_header_t));
				sp->skip_rem = sp->file_hdr.chunk_hdr_sz - (uint32_t)sizeof(chunk_header_t);
				sp->hdr_pos = 0;
				if (sp->skip_rem > 0) {
					sp->phase = SP_CHUNK_EXTRA;
				} else if (odin_sparse_dispatch_chunk(ctx) < 0) {
					return -1;
				}
				break;
			}

			case SP_CHUNK_EXTRA: {
				uint32_t take = (len < sp->skip_rem) ? len : sp->skip_rem;
				sp->skip_rem -= take;
				data += take;
				len -= take;
				if (sp->skip_rem == 0) {
					if (odin_sparse_dispatch_chunk(ctx) < 0)
						return -1;
				}
				break;
			}

			case SP_RAW_DATA: {
				uint32_t take = (len < sp->data_rem) ? len : sp->data_rem;
				if (odin_stream_write(ctx, data, take) < 0)
					return -1;
				sp->data_rem -= take;
				data += take;
				len -= take;
				if (sp->data_rem == 0) {
					sp->chunks_done++;
					sp->hdr_pos = 0;
					sp->phase = SP_CHUNK_HDR;
				}
				break;
			}

			case SP_FILL_VAL: {
				uint32_t need = 4U - sp->fill_pos;
				uint32_t take = (len < need) ? len : need;

				memcpy(sp->fill_buf + sp->fill_pos, data, take);
				sp->fill_pos += take;
				data += take;
				len -= take;

				if (sp->fill_pos == 4) {
					uint32_t pat;
					memcpy(&pat, sp->fill_buf, 4);
					if (odin_stream_fill(ctx, pat, sp->chunk_out_bytes) < 0)
						return -1;
					sp->chunks_done++;
					sp->hdr_pos = 0;
					sp->phase = SP_CHUNK_HDR;
				}
				break;
			}

			case SP_SKIP_DATA: {
				uint32_t take = (len < sp->data_rem) ? len : sp->data_rem;
				sp->data_rem -= take;
				data += take;
				len -= take;
				if (sp->data_rem == 0) {
					sp->chunks_done++;
					sp->hdr_pos = 0;
					sp->phase = SP_CHUNK_HDR;
				}
				break;
			}

			case SP_DONE:
			default:
				return 0;
		}
	}

	return 0;
}

static void odin_flash_reset(void)
{
	memset(&odin_flash, 0, sizeof(odin_flash));
	odin_flash.part_id = -1;
}

static int odin_handle_xmit_end(const uint32_t *pkt)
{
	uint32_t dest = pkt[2];
	uint32_t actual_size = pkt[3];
	uint32_t part_id;
	uint32_t is_final;
	char disp_part[36];
	int pct;

	if (dest == 0) {
		part_id = pkt[6];
		is_final = pkt[7];
	} else {
		part_id = pkt[8];
		is_final = pkt[6];
	}

	if (actual_size > odin_seq_received || actual_size > odin_scratch_size) {
		odin_ui_set("Invalid transfer size", NULL, odin_ui_percent, true);
		return -1;
	}

	if (!odin_flash.active || odin_flash.part_id != (int32_t)part_id) {
		const struct odin_pit_entry *ent = odin_pit_find_by_id(part_id);
		int32_t blksz;

		odin_flash_reset();
		if (!ent) {
			dprintf(CRITICAL, "[ODIN] unknown PIT part_id %u\n", part_id);
			odin_ui_set("Unknown PIT partition ID", NULL, odin_ui_percent, true);
			return -1;
		}

		if (odin_resolve_target(ent, &odin_flash.region, &odin_flash.part_base,
		    &odin_flash.part_size, odin_flash.part_name, sizeof(odin_flash.part_name)) < 0) {
			dprintf(CRITICAL, "[ODIN] partition not found in GPT: %.32s\n", ent->partition_name);
			odin_ui_set("Partition not in GPT", ent->partition_name, odin_ui_percent, true);
			return -1;
		}

		blksz = storage_get_blksz();
		if (blksz <= 0 || blksz > (int32_t)ODIN_MAX_BLKSZ)
			blksz = 512;

		odin_flash.blksz = (uint32_t)blksz;
		odin_flash.part_id = (int32_t)part_id;
		odin_flash.active = true;

		if (actual_size >= sizeof(sparse_header_t)) {
			const sparse_header_t *sh = (const sparse_header_t *)odin_scratch;
			if (sh->magic == SPARSE_HEADER_MAGIC && sh->major_version == 1) {
				odin_flash.is_sparse = true;
				odin_sparse_reset(&odin_flash.sparse);
			}
		}

		odin_ui_set("Flashing...", odin_flash.part_name,
			odin_ui_percent < 0 ? 0 : odin_ui_percent, false);

		dprintf(INFO, "[ODIN] flashing %s (id=%u reg=%u base=0x%llx size=0x%llx sparse=%d)\n",
			odin_flash.part_name, part_id, odin_flash.region,
			(unsigned long long)odin_flash.part_base,
			(unsigned long long)odin_flash.part_size,
			odin_flash.is_sparse ? 1 : 0);
	}

	strncpy(disp_part, odin_flash.part_name, sizeof(disp_part) - 1);
	disp_part[sizeof(disp_part) - 1] = '\0';

	if (actual_size > 0) {
		int rc;

		if (odin_flash.is_sparse)
			rc = odin_sparse_feed(&odin_flash, odin_scratch, actual_size);
		else
			rc = odin_stream_write(&odin_flash, odin_scratch, actual_size);

		if (rc < 0) {
			odin_ui_set("Flash write error", disp_part, odin_ui_percent, true);
			odin_flash_reset();
			return -1;
		}
	}

	if (is_final) {
		if (odin_stream_flush(&odin_flash) < 0) {
			odin_ui_set("Flash flush error", disp_part, odin_ui_percent, true);
			odin_flash_reset();
			return -1;
		}
		odin_flash_reset();
	}

	odin_flashed_bytes += actual_size;
	if (odin_total_bytes > 0) {
		pct = (int)((odin_flashed_bytes * 100ULL) / odin_total_bytes);
		if (pct > 100)
			pct = 100;
	} else {
		pct = is_final ? 100 : 50;
	}

	odin_ui_set("Flashing...", disp_part, pct, false);
	return 0;
}

static const char *odin_get_sales_code(void)
{
	if (mt_param_get_sales_code) {
		const char *sc = mt_param_get_sales_code();
		if (sc && sc[0] != '\0')
			return sc;
	}
	return "XAA";
}

static int odin_at_send(const char *s)
{
	size_t len = strlen(s);
	size_t off = 0;

	while (off < len) {
		size_t chunk = len - off;
		if (chunk > sizeof(odin_at_tx_buf))
			chunk = sizeof(odin_at_tx_buf);
		memcpy(odin_at_tx_buf, s + off, chunk);
		if (odin_usb_write(odin_at_tx_buf, (unsigned)chunk) < 0)
			return -1;
		off += chunk;
	}
	return 0;
}

static int odin_at_send_fmt(const char *fmt, ...)
{
	va_list ap;
	int len;

	va_start(ap, fmt);
	len = vsnprintf(odin_at_tx_buf, sizeof(odin_at_tx_buf), fmt, ap);
	va_end(ap);

	if (len <= 0)
		return 0;
	if ((size_t)len >= sizeof(odin_at_tx_buf))
		len = (int)sizeof(odin_at_tx_buf) - 1;
	return odin_usb_write(odin_at_tx_buf, (unsigned)len);
}

static int odin_strncasecmp(const char *a, const char *b, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++) {
		unsigned char ca = (unsigned char)a[i];
		unsigned char cb = (unsigned char)b[i];
		if (ca >= 'A' && ca <= 'Z')
			ca += 'a' - 'A';
		if (cb >= 'A' && cb <= 'Z')
			cb += 'a' - 'A';
		if (ca != cb)
			return (int)ca - (int)cb;
		if (ca == '\0')
			return 0;
	}
	return 0;
}

static void odin_reboot_now(void)
{
	mdelay(150);
	udc_stop();
	mdelay(150);
	mtk_arch_reset(1);
}

static void odin_power_off_now(void)
{
	mdelay(150);
	udc_stop();
	mdelay(150);
	if (mt_power_off)
		mt_power_off();
	else if (mt6575_power_off)
		mt6575_power_off();
	else
		mtk_arch_reset(1);
}

static void odin_build_dvif_string(void)
{
	uint64_t capa_gb = 0;
	const char *model = odin_get_model_name();
	const char *sn = sn_buf[0] ? sn_buf : "0000000000000000";
	const char *sales = odin_get_sales_code();

	if (last_lba(STORAGE_PHYS_PART_USER) > 0) {
		int32_t blksz = storage_get_blksz();
		if (blksz <= 0)
			blksz = 512;
		capa_gb = ((last_lba(STORAGE_PHYS_PART_USER) + 1ULL) * (uint64_t)blksz) >> 30;
	}
	if (capa_gb == 0)
		capa_gb = 64;

	snprintf(odin_dvif_buf, sizeof(odin_dvif_buf),
		"@#MODEL=%s;UN=%s;CAPA=%llu;VENDOR=SAMSUNG;FWVER=%s;PRODUCT=%s;SALES=%s;VER=%s;DID=%s;TMU_TEMP=30;RAND=00000000000000000000000000000000@#",
		model, sn, (unsigned long long)capa_gb, LK_VER_TAG, model, sales, LK_VER_TAG, sn);
}

static int odin_at_send_partlist(void)
{
	int i;

	for (i = 0; i < PART_MAX_COUNT; i++) {
		char *name = NULL;
		uint64_t off, sz;

		if (partition_get_name(i, &name) < 0 || !name || name[0] == '\0')
			break;
		off = partition_get_offset(i);
		sz = partition_get_size(i);
		if (sz == 0)
			continue;
		if (odin_at_send_fmt("\r\n+PART:%d,%s,0x%llx,0x%llx",
		    i + 1, name, (unsigned long long)off, (unsigned long long)sz) < 0)
			return -1;
	}
	return odin_at_send("\r\n\r\nOK\r\n");
}

static int odin_at_exec(const char *raw)
{
	char cmd[256];
	size_t i = 0, len;
	const char *model = odin_get_model_name();
	const char *sn = sn_buf[0] ? sn_buf : "0000000000000000";
	const char *sales = odin_get_sales_code();

	while (*raw == ' ' || *raw == '\t' || *raw == '\r' || *raw == '\n')
		raw++;

	while (raw[i] != '\0' && i < sizeof(cmd) - 1) {
		cmd[i] = raw[i];
		i++;
	}
	while (i > 0 && (cmd[i - 1] == ' ' || cmd[i - 1] == '\t' ||
	       cmd[i - 1] == '\r' || cmd[i - 1] == '\n')) {
		i--;
	}
	cmd[i] = '\0';
	len = i;

	if (len == 0)
		return 0;

	dprintf(CRITICAL, "[ODIN][AT] cmd: %s\n", cmd);

	if (odin_strcasecmp(cmd, "AT") == 0) {
		odin_ui_set("AT Connected", "", -1, false);
		return odin_at_send("\r\nOK\r\n");
	}
	if (odin_strcasecmp(cmd, "ATE0") == 0) {
		odin_at_echo = false;
		return odin_at_send("\r\nOK\r\n");
	}
	if (odin_strcasecmp(cmd, "ATE1") == 0) {
		odin_at_echo = true;
		return odin_at_send("\r\nOK\r\n");
	}
	if (odin_strcasecmp(cmd, "ATZ") == 0) {
		odin_at_echo = false;
		return odin_at_send("\r\nOK\r\n");
	}
	if (odin_strcasecmp(cmd, "ATI") == 0 || odin_strcasecmp(cmd, "ATI0") == 0) {
		odin_ui_set("AT Info Sent", "", -1, false);
		return odin_at_send_fmt(
			"\r\nManufacturer: SAMSUNG\r\nModel: %s\r\nRevision: %s\r\nSerial: %s\r\nCSC: %s\r\nMode: ODIN DOWNLOAD\r\n\r\nOK\r\n",
			model, LK_VER_TAG, sn, sales);
	}
	if (odin_strcasecmp(cmd, "AT+CGMI") == 0 || odin_strcasecmp(cmd, "AT+GMI") == 0) {
		return odin_at_send("\r\nSAMSUNG\r\n\r\nOK\r\n");
	}
	if (odin_strcasecmp(cmd, "AT+CGMM") == 0 || odin_strcasecmp(cmd, "AT+GMM") == 0 ||
	    odin_strcasecmp(cmd, "AT+MODEL") == 0 || odin_strcasecmp(cmd, "AT+MODEL?") == 0) {
		return odin_at_send_fmt("\r\n%s\r\n\r\nOK\r\n", model);
	}
	if (odin_strcasecmp(cmd, "AT+CGMR") == 0 || odin_strcasecmp(cmd, "AT+GMR") == 0 ||
	    odin_strcasecmp(cmd, "AT+SWVER") == 0 || odin_strcasecmp(cmd, "AT+SWVER?") == 0) {
		return odin_at_send_fmt("\r\n%s\r\n\r\nOK\r\n", LK_VER_TAG);
	}
	if (odin_strcasecmp(cmd, "AT+CGSN") == 0 || odin_strcasecmp(cmd, "AT+GSN") == 0 ||
	    odin_strcasecmp(cmd, "AT+SERIALNO") == 0 || odin_strcasecmp(cmd, "AT+SERIALNO?") == 0) {
		return odin_at_send_fmt("\r\n%s\r\n\r\nOK\r\n", sn);
	}
	if (odin_strncasecmp(cmd, "AT+DEVCONINFO", 13) == 0) {
		odin_ui_set("AT DEVCONINFO Sent", "", -1, false);
		return odin_at_send_fmt(
			"\r\n+DEVCONINFO:MN(%s);BASE(%s);VER(%s/%s/%s/%s);HIDVER(%s);MNC(00);MCC(000);PRD(%sZK%s);AID(%s);CC(%s);OMCCODE(%s);SN(%s);IMEI();UN(%s);PN();CON(AT,ODIN);LOCK(NONE);LIMIT(FALSE);SDP(0);HVID()\r\n\r\nOK\r\n",
			model, LK_VER_TAG, LK_VER_TAG, sales, LK_VER_TAG, LK_VER_TAG,
			LK_VER_TAG, model, sales, sales, sales, sales, sn, sn);
	}
	if (odin_strncasecmp(cmd, "AT+VERSNAME", 11) == 0) {
		return odin_at_send_fmt("\r\n+VERSNAME:1,%s\r\n\r\nOK\r\n", LK_VER_TAG);
	}
	if (odin_strncasecmp(cmd, "AT+PRECONFG", 11) == 0 ||
	    odin_strcasecmp(cmd, "AT+CSC") == 0 || odin_strcasecmp(cmd, "AT+CSC?") == 0) {
		return odin_at_send_fmt("\r\n+PRECONFG:1,%s\r\n\r\nOK\r\n", sales);
	}
	if (odin_strncasecmp(cmd, "AT+DVIF", 7) == 0) {
		odin_build_dvif_string();
		odin_ui_set("AT DVIF Sent", "", -1, false);
		return odin_at_send_fmt("\r\n%s\r\n\r\nOK\r\n", odin_dvif_buf);
	}
	if (odin_strncasecmp(cmd, "AT+FUS", 6) == 0 || odin_strcasecmp(cmd, "AT+ODIN") == 0) {
		odin_ui_set("ODIN Ready", "", -1, false);
		return odin_at_send("\r\nOK\r\n");
	}
	if (odin_strncasecmp(cmd, "AT+SYSSCOPE", 11) == 0) {
		return odin_at_send("\r\n+SYSSCOPE:1,0,0\r\n\r\nOK\r\n");
	}
	if (odin_strncasecmp(cmd, "AT+KSTRINGB", 11) == 0) {
		return odin_at_send("\r\n+KSTRINGB:0,OK\r\n\r\nOK\r\n");
	}
	if (odin_strcasecmp(cmd, "AT+PARTLIST") == 0 || odin_strncasecmp(cmd, "AT+PIT", 6) == 0) {
		return odin_at_send_partlist();
	}
	if (odin_strcasecmp(cmd, "AT+ERASE=USERDATA") == 0) {
		odin_ui_set("Erasing userdata...", "userdata", 0, false);
		if (partition_erase("userdata") < 0) {
			odin_ui_set("Erase userdata failed", "userdata", 0, true);
			return odin_at_send("\r\nERROR\r\n");
		}
		odin_ui_set("Userdata erased", "userdata", 100, false);
		return odin_at_send("\r\nOK\r\n");
	}
	if (odin_strcasecmp(cmd, "AT+REBOOT=RECOVERY") == 0 ||
	    odin_strcasecmp(cmd, "AT+RECOVERY") == 0) {
		odin_ui_set("Rebooting to Recovery...", "", 100, false);
		odin_at_send("\r\nOK\r\n");
		if (Set_RTC_Recovery_Mode)
			Set_RTC_Recovery_Mode(true);
		odin_reboot_now();
		return 0;
	}
	if (odin_strcasecmp(cmd, "AT+REBOOT=BOOTLOADER") == 0 ||
	    odin_strcasecmp(cmd, "AT+REBOOT=FASTBOOT") == 0 ||
	    odin_strcasecmp(cmd, "AT+FASTBOOT") == 0) {
		odin_ui_set("Rebooting to Fastboot...", "", 100, false);
		odin_at_send("\r\nOK\r\n");
		if (Set_Clr_RTC_PDN1_bit13)
			Set_Clr_RTC_PDN1_bit13(true);
		if (mtk_wdt_fastboot_set)
			mtk_wdt_fastboot_set(1);
		odin_reboot_now();
		return 0;
	}
	if (odin_strcasecmp(cmd, "AT+REBOOT") == 0 ||
	    odin_strcasecmp(cmd, "AT+REBOOT=NORMAL") == 0 ||
	    odin_strcasecmp(cmd, "AT+CFUN=1,1") == 0 ||
	    odin_strcasecmp(cmd, "AT+SWRST") == 0) {
		odin_ui_set("Rebooting...", "", 100, false);
		odin_at_send("\r\nOK\r\n");
		odin_reboot_now();
		return 0;
	}
	if (odin_strcasecmp(cmd, "AT+POWEROFF") == 0 ||
	    odin_strcasecmp(cmd, "AT+CPOF") == 0 ||
	    odin_strcasecmp(cmd, "AT+SHUTDOWN") == 0 ||
	    odin_strncasecmp(cmd, "AT+SYSSLEEP", 11) == 0) {
		odin_ui_set("Powering off...", "", 100, false);
		odin_at_send("\r\nOK\r\n");
		odin_power_off_now();
		return 0;
	}
	if (odin_strcasecmp(cmd, "AT+HELP") == 0 || odin_strcasecmp(cmd, "AT?") == 0) {
		return odin_at_send(
			"\r\nAT, ATI, ATE0/1, ATZ, AT+DEVCONINFO, AT+DVIF, AT+VERSNAME, AT+PRECONFG, AT+CSC, AT+CGMI/MM/MR/SN, AT+FUS?, AT+PARTLIST, AT+ERASE=USERDATA, AT+REBOOT[=RECOVERY|FASTBOOT], AT+POWEROFF\r\n\r\nOK\r\n");
	}

	return odin_at_send("\r\nERROR\r\n");
}

static int odin_at_feed(const uint8_t *buf, int len)
{
	int i;
	bool has_eol = false;

	for (i = 0; i < len; i++) {
		if (buf[i] == '\r' || buf[i] == '\n') {
			has_eol = true;
			break;
		}
	}

	if (!has_eol && len >= 2 && odin_at_len == 0 &&
	    (buf[0] == 'A' || buf[0] == 'a') && (buf[1] == 'T' || buf[1] == 't')) {
		size_t copy = ((size_t)len < sizeof(odin_at_line) - 1) ?
			(size_t)len : (sizeof(odin_at_line) - 1);
		memcpy(odin_at_line, buf, copy);
		odin_at_line[copy] = '\0';
		return odin_at_exec(odin_at_line);
	}

	for (i = 0; i < len; i++) {
		uint8_t c = buf[i];

		if (c == '\r' || c == '\n') {
			if (odin_at_len > 0) {
				if (odin_at_echo)
					odin_at_send("\r\n");
				odin_at_line[odin_at_len] = '\0';
				odin_at_len = 0;
				if (odin_at_exec(odin_at_line) < 0)
					return -1;
			}
		} else if (c == 0x08 || c == 0x7f) {
			if (odin_at_len > 0) {
				odin_at_len--;
				if (odin_at_echo)
					odin_at_send("\b \b");
			}
		} else if (c >= 0x20 && c < 0x7f) {
			if (odin_at_len < sizeof(odin_at_line) - 1) {
				odin_at_line[odin_at_len++] = (char)c;
				if (odin_at_echo) {
					odin_tx_chunk[0] = c;
					odin_usb_write(odin_tx_chunk, 1);
				}
			}
		}
	}

	return 0;
}

static void odin_handle_dvif(void)
{
	size_t len;

	odin_build_dvif_string();
	len = strlen(odin_dvif_buf);
	if (len > 0)
		odin_usb_write(odin_dvif_buf, (unsigned)len);
}

static int odin_handle_session(const uint32_t *pkt)
{
	uint32_t sub = pkt[1];

	switch (sub) {
		case ODIN_SESSION_BEGIN:
			odin_flash_reset();
			odin_file_part_size = ODIN_DEFAULT_PART_SIZE;
			odin_total_bytes = 0;
			odin_flashed_bytes = 0;
			odin_seq_received = 0;
			odin_ui_set("Session started", "", 0, false);
			return odin_send_rsp(ODIN_REQ_SESSION, ODIN_PROTO_VERSION);

		case ODIN_SESSION_DEV_TYPE:
			return odin_send_rsp(ODIN_REQ_SESSION, ODIN_DEVICE_TYPE_MMC);

		case ODIN_SESSION_TOTAL_SZ:
			odin_total_bytes = ((uint64_t)pkt[3] << 32) | (uint64_t)pkt[2];
			odin_flashed_bytes = 0;
			return odin_send_rsp(ODIN_REQ_SESSION, 0);

		case ODIN_SESSION_PART_SZ:
			if (pkt[2] > 0 && pkt[2] <= odin_scratch_size)
				odin_file_part_size = pkt[2];
			else
				odin_file_part_size = ODIN_DEFAULT_PART_SIZE;
			return odin_send_rsp(ODIN_REQ_SESSION, 0);

		case ODIN_SESSION_ERASE_UD:
			odin_ui_set("Erasing userdata...", "userdata", 0, false);
			if (partition_erase("userdata") < 0) {
				odin_ui_set("Erase userdata failed", "userdata", 0, true);
				return odin_send_err(-1);
			}
			odin_ui_set("Userdata erased", "userdata", 100, false);
			return odin_send_rsp(ODIN_REQ_SESSION, 0);

		case ODIN_SESSION_TFLASH:
		case ODIN_SESSION_SALES:
		default:
			return odin_send_rsp(ODIN_REQ_SESSION, 0);
	}
}

static int odin_handle_pit(const uint32_t *pkt)
{
	uint32_t sub = pkt[1];

	switch (sub) {
		case ODIN_PIT_FLASH:
			odin_pit_mode = 0;
			return odin_send_rsp(ODIN_REQ_PIT, 0);

		case ODIN_PIT_DUMP:
			odin_pit_ensure_loaded();
			odin_pit_mode = 1;
			odin_ui_set("Reading PIT...", "pit", 0, false);
			return odin_send_rsp(ODIN_REQ_PIT, odin_pit_size);

		case ODIN_PIT_PART:
			if (odin_pit_mode == 0) {
				uint32_t sz = pkt[2];

				if (sz == 0 || sz > ODIN_PIT_MAX_SIZE)
					return odin_send_err(-1);
				if (odin_send_rsp(ODIN_REQ_PIT, 0) < 0)
					return -1;
				if (odin_usb_read_exact(odin_pit_buf, sz) != (int)sz)
					return -1;
				odin_pit_size = sz;
				return odin_send_rsp(ODIN_REQ_PIT, 0);
			} else {
				uint32_t idx = pkt[2];
				uint32_t off = idx * ODIN_PIT_CHUNK_SIZE;
				uint32_t chunk = 0;

				if (off < odin_pit_size) {
					chunk = odin_pit_size - off;
					if (chunk > ODIN_PIT_CHUNK_SIZE)
						chunk = ODIN_PIT_CHUNK_SIZE;
					memcpy(odin_tx_chunk, odin_pit_buf + off, chunk);
					return odin_usb_write(odin_tx_chunk, chunk);
				}
				return odin_send_err(-1);
			}

		case ODIN_PIT_END:
			if (odin_pit_mode == 0) {
				uint32_t valid_sz = 0;
				if (!odin_pit_validate(odin_pit_buf, odin_pit_size, &valid_sz)) {
					odin_ui_set("Invalid PIT file", "pit", 0, true);
					return odin_send_err(-1);
				}
				odin_pit_size = valid_sz;
				odin_pit_loaded = true;
			}
			return odin_send_rsp(ODIN_REQ_PIT, 0);

		default:
			return odin_send_err(-1);
	}
}

static int odin_handle_xmit(const uint32_t *pkt)
{
	uint32_t sub = pkt[1];

	switch (sub) {
		case ODIN_XMIT_FLASH:
			odin_flash_reset();
			odin_seq_received = 0;
			return odin_send_rsp(ODIN_REQ_XMIT, 0);

		case ODIN_XMIT_PART: {
			uint32_t seq_size = pkt[2];
			uint32_t padded_size = 0;
			uint32_t off = 0;
			uint32_t seq_idx = 0;

			if (seq_size > 0) {
				uint32_t parts = (seq_size + odin_file_part_size - 1U) / odin_file_part_size;
				if (parts > odin_scratch_size / odin_file_part_size)
					return odin_send_err(-1);
				padded_size = parts * odin_file_part_size;
			}

			if (odin_send_rsp(ODIN_REQ_XMIT, 0) < 0)
				return -1;

			while (off < padded_size) {
				if (odin_usb_read_exact(odin_scratch + off, odin_file_part_size) != (int)odin_file_part_size)
					return -1;
				if (odin_send_rsp(0, seq_idx) < 0)
					return -1;

				off += odin_file_part_size;
				seq_idx++;
			}

			odin_seq_received = off;
			return 0;
		}

		case ODIN_XMIT_END:
			if (odin_handle_xmit_end(pkt) < 0)
				return odin_send_err(-1);
			return odin_send_rsp(ODIN_REQ_XMIT, 0);

		default:
			return odin_send_err(-1);
	}
}

static int odin_handle_close(const uint32_t *pkt)
{
	uint32_t sub = pkt[1];

	switch (sub) {
		case ODIN_CLOSE_END:
			odin_stream_flush(&odin_flash);
			odin_flash_reset();
			odin_session_closed = true;
			odin_ui_set("Transfer complete", "", 100, false);
			return odin_send_rsp(ODIN_REQ_CLOSE, 0);

		case ODIN_CLOSE_REBOOT:
		case ODIN_CLOSE_REBOOT_DL:
			odin_stream_flush(&odin_flash);
			odin_flash_reset();
			odin_ui_set("Rebooting...", "", 100, false);
			odin_send_rsp(ODIN_REQ_CLOSE, 0);
			odin_reboot_now();
			return 0;

		case ODIN_CLOSE_POWER_OFF:
			odin_stream_flush(&odin_flash);
			odin_flash_reset();
			odin_ui_set("Powering off...", "", 100, false);
			odin_send_rsp(ODIN_REQ_CLOSE, 0);
			odin_power_off_now();
			return 0;

		default:
			return odin_send_rsp(ODIN_REQ_CLOSE, 0);
	}
}

static void odin_session_loop(void)
{
	int session_active = 0;

	odin_at_len = 0;
	odin_session_closed = false;

	while (odin_usb_state == ODIN_STATE_ONLINE) {
		int r;

		memset(odin_pkt_buf, 0, sizeof(odin_pkt_buf));
		r = odin_usb_read_short(odin_pkt_buf, ODIN_PKT_SIZE);
		if (r < 0)
			break;
		if (r == 0)
			continue;

		if (odin_at_len == 0 && r >= 4 && r < ODIN_PKT_SIZE &&
		    memcmp(odin_pkt_buf, "ODIN", 4) == 0) {
			dprintf(CRITICAL, "[ODIN] handshake ODIN -> LOKE\n");
			memcpy(odin_tx_chunk, "LOKE", 4);
			if (odin_usb_write(odin_tx_chunk, 4) < 0)
				break;
			session_active = 1;
			odin_session_closed = false;
			odin_flash_reset();
			odin_ui_set("Connected - Ready", "", 0, false);
			continue;
		}

		if (odin_at_len == 0 && r >= 4 && r < ODIN_PKT_SIZE &&
		    memcmp(odin_pkt_buf, "DVIF", 4) == 0) {
			dprintf(CRITICAL, "[ODIN] DVIF query\n");
			odin_handle_dvif();
			odin_ui_set("Device Info Sent", "", -1, false);
			continue;
		}

		if (r < ODIN_PKT_SIZE &&
		    (!session_active ||
		     (odin_at_len == 0 && r >= 2 &&
		      (odin_pkt_buf[0] == 'A' || odin_pkt_buf[0] == 'a') &&
		      (odin_pkt_buf[1] == 'T' || odin_pkt_buf[1] == 't')))) {
			session_active = 0;
			if (odin_at_feed(odin_pkt_buf, r) < 0)
				break;
			continue;
		}

		if (!session_active)
			continue;

		if (r < ODIN_PKT_SIZE) {
			if (odin_usb_read_exact(odin_pkt_buf + r, ODIN_PKT_SIZE - (unsigned)r) !=
			    (int)(ODIN_PKT_SIZE - (unsigned)r))
				break;
		}

		{
			const uint32_t *pkt = (const uint32_t *)odin_pkt_buf;
			int rc = 0;

			switch (pkt[0]) {
				case ODIN_REQ_SESSION:
					rc = odin_handle_session(pkt);
					break;
				case ODIN_REQ_PIT:
					rc = odin_handle_pit(pkt);
					break;
				case ODIN_REQ_XMIT:
					rc = odin_handle_xmit(pkt);
					break;
				case ODIN_REQ_CLOSE:
					rc = odin_handle_close(pkt);
					break;
				default:
					dprintf(INFO, "[ODIN] unknown packet id 0x%x\n", pkt[0]);
					rc = odin_send_err(-1);
					break;
			}

			if (rc < 0)
				break;
			if (odin_session_closed) {
				session_active = 0;
				odin_session_closed = false;
			}
		}
	}
}

static int odin_handler(void *arg)
{
	(void)arg;

	for (;;) {
		event_wait(&odin_usb_online);
		odin_usb_state = ODIN_STATE_ONLINE;
		odin_ui_set("USB Connected", "", -1, false);
		odin_session_loop();
		odin_flash_reset();
		odin_usb_state = ODIN_STATE_OFFLINE;
		odin_ui_set("Waiting for USB connection", "", -1, false);
	}

	return 0;
}

static struct udc_gadget odin_gadget = {
	.notify         = odin_notify,
	.ifc_class      = 0x02,
	.ifc_subclass   = 0x02,
	.ifc_protocol   = 0x01,
	.ifc_endpoints  = 2,
	.ifc_string     = "Gadget Serial Control",
	.flags          = UDC_FLAG_CDC_ACM,
	.ept            = odin_endpoints,
};

int odin_init(void *base, unsigned size)
{
	thread_t *thr;

	dprintf(ALWAYS, "[ODIN] entering download mode\n");

	mtk_wdt_disable();

	odin_scratch = (uint8_t *)base;
	odin_scratch_size = size;
	odin_pit_loaded = false;
	odin_pit_size = 0;
	odin_flash_reset();

#ifndef MACH_FPGA_NO_DISPLAY
	mt65xx_backlight_on();
	if (disp_bls_set_backlight)
		disp_bls_set_backlight(255);
	video_clean_screen();
	odin_ui_render();
#endif

	event_init(&odin_usb_online, 0, EVENT_FLAG_AUTOUNSIGNAL);
	event_init(&odin_txn_done, 0, EVENT_FLAG_AUTOUNSIGNAL);

	odin_in = udc_endpoint_alloc(UDC_TYPE_BULK_IN, 512);
	if (!odin_in)
		return -1;

	odin_out = udc_endpoint_alloc(UDC_TYPE_BULK_OUT, 512);
	if (!odin_out) {
		udc_endpoint_free(odin_in);
		return -2;
	}

	odin_endpoints[0] = odin_in;
	odin_endpoints[1] = odin_out;

	odin_req = udc_request_alloc();
	if (!odin_req) {
		udc_endpoint_free(odin_out);
		udc_endpoint_free(odin_in);
		return -3;
	}

	if (udc_register_gadget(&odin_gadget)) {
		udc_request_free(odin_req);
		udc_endpoint_free(odin_out);
		udc_endpoint_free(odin_in);
		return -4;
	}

	thr = thread_create("odin", odin_handler, 0, DEFAULT_PRIORITY, DEFAULT_STACK_SIZE);
	if (!thr)
		return -5;

	thread_resume(thr);
	return 0;
}
