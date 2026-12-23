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
extern void mt_disp_update(unsigned int x, unsigned int y, unsigned int width, unsigned int height);
extern unsigned int DISP_GetScreenWidth(void);
extern unsigned int DISP_GetScreenHeight(void);
extern int disp_bls_set_backlight(int level_256);
#define MODULE_NAME "[BOOT_MENU]"
extern void cmdline_append(const char* append_string);
extern bool boot_ftrace;
bool g_boot_menu = false;

static void boot_menu_draw_centered(unsigned int y, const char *s, int scale, unsigned int screen_w)
{
	unsigned int len = strlen(s);
	unsigned int w = len * 8 * scale;
	unsigned int x = (screen_w > w) ? (screen_w - w) / 2 : 0;

	video_drawstr_scale_by_pixel_noflush(x, y, scale, s);
}

static void boot_menu_redraw(int select, const char **items, int count,
	const char *title1, const char *title2, int scale,
	unsigned int screen_w, unsigned int screen_h)
{
	unsigned int line_h = 16 * scale + 44;
	unsigned int total = (unsigned int)(count + 3);
	unsigned int total_h = total * line_h;
	unsigned int y = (screen_h > total_h) ? (screen_h - total_h) / 2 : 0;
	unsigned int sel_y = 0;
	char buf[64];
	char tmp[40];
	int i;

	video_set_default_color();
	boot_menu_draw_centered(y, title1, scale, screen_w);
	y += line_h;
	boot_menu_draw_centered(y, title2, scale, screen_w);
	y += line_h * 2;
	for (i = 0; i < count; i++) {
		snprintf(tmp, sizeof(tmp), "%s%s", items[i],
			(i == select) ? " <<==" : "");
		snprintf(buf, sizeof(buf), "%-34s", tmp);
		if (i == select)
			sel_y = y;
		boot_menu_draw_centered(y, buf, scale, screen_w);
		y += line_h;
	}
	if (select >= 0 && select < count) {
		snprintf(tmp, sizeof(tmp), "%s%s", items[select], " <<==");
		snprintf(buf, sizeof(buf), "%-34s", tmp);
		video_set_bgfg_colors(0xFFFFFF, 0x000000);
		boot_menu_draw_centered(sel_y, buf, scale, screen_w);
		video_set_default_color();
	}
	mt_disp_update(0, 0, screen_w, screen_h);
}

void boot_mode_menu_select()
{
	const char *title1 = "Select Boot Mode:";
	const char *title2 = "[VOLUME_UP to select. VOLUME_DOWN is OK.]";
	const char *items[5];
	int modes[5];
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
	items[count] = "[Recovery    Mode]";
	modes[count++] = RECOVERY_BOOT;
#ifdef MTK_FASTBOOT_SUPPORT
	items[count] = "[Fastboot    Mode]";
	modes[count++] = FASTBOOT;
#endif
	items[count] = "[Normal      Boot]";
	modes[count++] = NORMAL_BOOT;
#if !defined(USER_LOAD) || defined(MTK_BUILD_ROOT) || defined(MTK_BUILD_ENHANCE_MENU)
	items[count] = "[Normal      Boot +ftrace]";
	modes[count++] = NORMAL_BOOT;
	ftrace_idx = count - 1;
	items[count] = "[Normal      kmemleak on]";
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
