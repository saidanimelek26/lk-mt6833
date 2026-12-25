/*This file implements MTK boot mode.*/

#include <sys/types.h>
#include <debug.h>
#include <err.h>
#include <reg.h>
#include <string.h>
#include <video.h>
#include <platform/mt_typedefs.h>
#include <platform/boot_mode.h>
#include <platform/mt_reg_base.h>
#include <platform/mtk_key.h>
#include <platform/mt_gpt.h>
#include <target/cust_key.h>
#include <platform/mtk_wdt.h>
extern  int unshield_recovery_detection(void);
extern BOOL recovery_check_command_trigger(void);
extern void boot_mode_menu_select();
extern void mtk_wdt_disable(void);
extern void video_drawstr_scale_by_pixel_noflush(unsigned int x, unsigned int y, int font_scale, const char *s);
extern void video_set_bgfg_colors(unsigned int bg, unsigned int fg);
extern void video_set_default_color(void);
extern void video_fill_rect_noflush(unsigned int x, unsigned int y, unsigned int w, unsigned int h, const unsigned int color);
extern void mt_disp_update(unsigned int x, unsigned int y, unsigned int width, unsigned int height);
extern unsigned int DISP_GetScreenWidth(void);
extern unsigned int DISP_GetScreenHeight(void);
extern int disp_bls_set_backlight(int level_256);
#define MODULE_NAME "[BOOT_MENU]"
extern void cmdline_append(const char* append_string);
extern bool boot_ftrace;
bool g_boot_menu = false;

static void boot_menu_draw_text(unsigned int x, unsigned int y, int scale, const char *s, unsigned int bg, unsigned int fg)
{
	video_set_bgfg_colors(bg, fg);
	video_drawstr_scale_by_pixel_noflush(x, y, scale, s);
}

static void boot_menu_draw_centered(unsigned int y, const char *s, int scale, unsigned int bg, unsigned int fg, unsigned int screen_w)
{
	unsigned int len = strlen(s);
	unsigned int w = len * 8 * scale;
	unsigned int x = (screen_w > w) ? (screen_w - w) / 2 : 0;

	boot_menu_draw_text(x, y, scale, s, bg, fg);
}

static void boot_menu_redraw(int select, const char **items, int count,
	const char *title1, const char *title2, int scale,
	unsigned int screen_w, unsigned int screen_h)
{
	unsigned int row_h = 118;
	unsigned int gap = 18;
	unsigned int pad = 24;
	unsigned int card_w = (screen_w > 200) ? screen_w - 200 : screen_w;
	unsigned int card_x = (screen_w - card_w) / 2;
	unsigned int card_h = pad * 2 + (unsigned int)count * row_h + (unsigned int)(count - 1) * gap;
	unsigned int card_y = (screen_h > card_h) ? (screen_h - card_h) / 2 + 60 : 0;
	unsigned int title_y = (card_y > 280) ? card_y - 280 : 90;
	unsigned int footer_y = card_y + card_h + 90;
	unsigned int ry;
	int i;

	video_fill_rect_noflush(0, 0, screen_w, screen_h, 0x0D1117);
	video_fill_rect_noflush(0, 0, screen_w, 14, 0xFF7A29);
	video_fill_rect_noflush(0, 14, screen_w, 4, 0xFFB25E);

	boot_menu_draw_centered(title_y, title1, scale, 0x0D1117, 0xFFFFFF, screen_w);
	boot_menu_draw_centered(title_y + 16 * scale + 24, title2, 2, 0x0D1117, 0x9AA7BD, screen_w);

	video_fill_rect_noflush(card_x, card_y, card_w, card_h, 0x171D2B);
	video_fill_rect_noflush(card_x, card_y, card_w, 4, 0x3A4A6B);
	video_fill_rect_noflush(card_x, card_y + card_h - 4, card_w, 4, 0x3A4A6B);
	video_fill_rect_noflush(card_x, card_y, 4, card_h, 0x3A4A6B);
	video_fill_rect_noflush(card_x + card_w - 4, card_y, 4, card_h, 0x3A4A6B);

	for (i = 0; i < count; i++) {
		ry = card_y + pad + (unsigned int)i * (row_h + gap);
		if (i == select) {
			video_fill_rect_noflush(card_x + 14, ry, card_w - 28, row_h, 0xFF7A29);
			boot_menu_draw_text(card_x + 48, ry + (row_h - 16 * scale) / 2, scale, items[i], 0xFF7A29, 0x1A120B);
		} else {
			boot_menu_draw_text(card_x + 48, ry + (row_h - 16 * scale) / 2, scale, items[i], 0x171D2B, 0xE8ECF5);
		}
	}

	if (footer_y + 60 > screen_h)
		footer_y = (screen_h > 140) ? screen_h - 140 : screen_h - 60;
	boot_menu_draw_centered(footer_y, "[ VOL+ ] Move        [ VOL- ] OK", 2, 0x0D1117, 0x8A94A6, screen_w);

	video_set_default_color();
	mt_disp_update(0, 0, screen_w, screen_h);
}

void boot_mode_menu_select()
{
	const char *title1 = "BOOT MENU";
	const char *title2 = "SAMSUNG GALAXY A22 - SM-A226B";
	const char *items[8];
	int modes[8];
	int count = 0;
	int select = 0;
	int ftrace_idx = -1;
	int kmem_idx = -1;
	int scale = 3;
	unsigned int screen_w, screen_h;

#ifdef MACH_FPGA_NO_DISPLAY
	g_boot_mode = RECOVERY_BOOT;
	return;
#else
	items[count] = "Recovery Mode";
	modes[count++] = RECOVERY_BOOT;
#ifdef MTK_FASTBOOT_SUPPORT
	items[count] = "Fastboot Mode";
	modes[count++] = FASTBOOT;
#endif
#ifdef SAMSUNG_ODIN_SUPPORT
	items[count] = "Download Mode";
	modes[count++] = DOWNLOAD_BOOT;
#endif
	items[count] = "Normal Boot";
	modes[count++] = NORMAL_BOOT;
#if !defined(USER_LOAD) || defined(MTK_BUILD_ROOT) || defined(MTK_BUILD_ENHANCE_MENU)
	items[count] = "Normal Boot +ftrace";
	modes[count++] = NORMAL_BOOT;
	ftrace_idx = count - 1;
	items[count] = "Normal kmemleak on";
	modes[count++] = NORMAL_BOOT;
	kmem_idx = count - 1;
#endif

	screen_w = DISP_GetScreenWidth();
	screen_h = DISP_GetScreenHeight();
	if (screen_w == 0)
		screen_w = 1080;
	if (screen_h == 0)
		screen_h = 2408;

	disp_bls_set_backlight(255);
	video_clean_screen();
	boot_menu_redraw(select, items, count, title1, title2, scale, screen_w, screen_h);

	while (1) {
		if (mtk_detect_key(MT65XX_MENU_SELECT_KEY)) {
			g_boot_menu = true;
			select = (select + 1) % count;
			boot_menu_redraw(select, items, count, title1, title2, scale, screen_w, screen_h);
			mdelay(200);
		} else if (mtk_detect_key(MT65XX_MENU_OK_KEY)) {
			break;
		}
	}

	g_boot_mode = modes[select];
	if (select == ftrace_idx) {
		boot_ftrace = true;
		cmdline_append("androidboot.boot_trace=1");
	} else if (select == kmem_idx) {
		cmdline_append("kmemleak=on");
	}

	video_set_cursor(video_get_rows()/2 +8, 0);
	return;
#endif
}

BOOL boot_menu_key_trigger(void)
{
#if 1
	//wait
	ulong begin = get_timer(0);
	dprintf(INFO, "\n%s Check  boot menu\n",MODULE_NAME);
	dprintf(INFO, "%s Wait 50ms for special keys\n",MODULE_NAME);

	//let some case of recovery mode pass.
	if (unshield_recovery_detection()) {
		return TRUE;
	}

	while (get_timer(begin)<50) {
		if (mtk_detect_key(MT65XX_BOOT_MENU_KEY)) {
			mtk_wdt_disable();
			boot_mode_menu_select();
			mtk_wdt_init();
			return TRUE;
		}
	}
#endif
	return FALSE;
}

BOOL boot_menu_detection(void)
{
	return boot_menu_key_trigger();
}


int unshield_recovery_detection(void)
{
	//because recovery_check_command_trigger's BOOL is different from the BOOL in this file.
	//so use code like this type.
	return recovery_check_command_trigger()? TRUE:FALSE;
}
