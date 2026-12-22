/* Copyright Statement:
 *
 * This software/firmware and related documentation ("MediaTek Software") are
 * protected under relevant copyright laws. The information contained herein
 * is confidential and proprietary to MediaTek Inc. and/or its licensors.
 * Without the prior written permission of MediaTek inc. and/or its licensors,
 * any reproduction, modification, use or disclosure of MediaTek Software,
 * and information contained herein, in whole or in part, shall be strictly prohibited.
 */
#define LOG_TAG "LCM"

#ifndef BUILD_LK
#include <linux/string.h>
#include <linux/kernel.h>
#endif

#include "lcm_drv.h"
#include "lcm_util.h"

#ifdef BUILD_LK
#include <platform/mt_gpio.h>
#include <platform/mt_i2c.h>
#include <string.h>
#include <debug.h>
#endif

#ifdef BUILD_LK
#define LCM_LOGI(string, args...)  dprintf(CRITICAL, "[LK/"LOG_TAG"]"string, ##args)
#else
#define LCM_LOGI(fmt, args...)  pr_notice("[KERNEL/"LOG_TAG"]"fmt, ##args)
#endif

static LCM_UTIL_FUNCS lcm_util;

#define SET_RESET_PIN(v)    (lcm_util.set_reset_pin((v)))
#define MDELAY(n)       (lcm_util.mdelay(n))
#define UDELAY(n)       (lcm_util.udelay(n))

#define dsi_set_cmdq_V2(cmd, count, ppara, force_update) \
    lcm_util.dsi_set_cmdq_V2(cmd, count, ppara, force_update)

#define FRAME_WIDTH (1080)
#define FRAME_HEIGHT (2408)
#define HFP (56)
#define HSA (12)
#define HBP (46)
#define VFP (54)
#define VFP_LOW (0)
#define VSA (4)
#define VBP (16)

#define REGFLAG_DELAY       0xFFFC
#define REGFLAG_UDELAY      0xFFFB
#define REGFLAG_END_OF_TABLE    0xFFFD
#define REGFLAG_RESET_LOW   0xFFFE
#define REGFLAG_RESET_HIGH  0xFFFF

#define A22_LCD_PM_EN_PIN (136)
#define A22_LCD_ENP_PIN (137)
#define A22_LCD_ENN_PIN (138)

struct LCM_setting_table {
	unsigned int cmd;
	unsigned char count;
	unsigned char para_list[200];
};

#ifndef TRUE
#define TRUE 1
#endif

#ifndef FALSE
#define FALSE 0
#endif

extern unsigned char mt6833_which_lcd_module_triple(void);

static void a22_gpio_out(unsigned int pin, int value)
{
	pin |= 0x80000000U;
	mt_set_gpio_mode(pin, GPIO_MODE_00);
	mt_set_gpio_dir(pin, GPIO_DIR_OUT);
	mt_set_gpio_out(pin, value ? GPIO_OUT_ONE : GPIO_OUT_ZERO);
}

static struct LCM_setting_table lcm_suspend_setting[] = {
	{0x28, 0, {} },
	{REGFLAG_DELAY, 50, {} },
	{0x10, 0, {} },
	{REGFLAG_DELAY, 110, {} },
};

static struct LCM_setting_table init_setting[] = {
	{0xff, 1, {0x10} },
	{0xfb, 1, {0x01} },
	{0xb0, 1, {0x00} },
	{0xc0, 1, {0x00} },
	{0xc1, 16, {0x89, 0x28, 0x00, 0x08, 0x00, 0xaa, 0x02, 0x0e, 0x00, 0x2b, 0x00, 0x07, 0x0d, 0xb7, 0x0c, 0xb7} },
	{0xc2, 2, {0x1b, 0xa0} },
	{0xff, 1, {0x20} },
	{0xfb, 1, {0x01} },
	{0x01, 1, {0x66} },
	{0x06, 1, {0x40} },
	{0x07, 1, {0x38} },
	{0x1b, 1, {0x01} },
	{0x5c, 1, {0x90} },
	{0x5e, 1, {0xb2} },
	{0x69, 1, {0xd1} },
	{0x95, 1, {0xd1} },
	{0x96, 1, {0xd1} },
	{0xf2, 1, {0x64} },
	{0xf4, 1, {0x64} },
	{0xf6, 1, {0x64} },
	{0xf8, 1, {0x64} },
	{0xff, 1, {0x21} },
	{0xfb, 1, {0x01} },
	{0xff, 1, {0x24} },
	{0xfb, 1, {0x01} },
	{0x01, 1, {0x0f} },
	{0x03, 1, {0x0c} },
	{0x05, 1, {0x1d} },
	{0x08, 1, {0x2f} },
	{0x09, 1, {0x2e} },
	{0x0a, 1, {0x2d} },
	{0x0b, 1, {0x2c} },
	{0x11, 1, {0x17} },
	{0x12, 1, {0x13} },
	{0x13, 1, {0x15} },
	{0x15, 1, {0x14} },
	{0x16, 1, {0x16} },
	{0x17, 1, {0x18} },
	{0x1b, 1, {0x01} },
	{0x1d, 1, {0x1d} },
	{0x20, 1, {0x2f} },
	{0x21, 1, {0x2e} },
	{0x22, 1, {0x2d} },
	{0x23, 1, {0x2c} },
	{0x29, 1, {0x17} },
	{0x2a, 1, {0x13} },
	{0x2b, 1, {0x15} },
	{0x2f, 1, {0x14} },
	{0x30, 1, {0x16} },
	{0x31, 1, {0x18} },
	{0x32, 1, {0x04} },
	{0x34, 1, {0x10} },
	{0x35, 1, {0x1f} },
	{0x36, 1, {0x1f} },
	{0x4d, 1, {0x19} },
	{0x4e, 1, {0x45} },
	{0x4f, 1, {0x45} },
	{0x53, 1, {0x45} },
	{0x71, 1, {0x30} },
	{0x79, 1, {0x11} },
	{0x7a, 1, {0x82} },
	{0x7b, 1, {0x94} },
	{0x7d, 1, {0x04} },
	{0x80, 1, {0x04} },
	{0x81, 1, {0x04} },
	{0x82, 1, {0x13} },
	{0x84, 1, {0x31} },
	{0x85, 1, {0x00} },
	{0x86, 1, {0x00} },
	{0x87, 1, {0x00} },
	{0x90, 1, {0x13} },
	{0x92, 1, {0x31} },
	{0x93, 1, {0x00} },
	{0x94, 1, {0x00} },
	{0x95, 1, {0x00} },
	{0x9c, 1, {0xf4} },
	{0x9d, 1, {0x01} },
	{0xa0, 1, {0x14} },
	{0xa2, 1, {0x14} },
	{0xa3, 1, {0x02} },
	{0xa4, 1, {0x04} },
	{0xa5, 1, {0x04} },
	{0xc6, 1, {0xc0} },
	{0xc9, 1, {0x00} },
	{0xd9, 1, {0x80} },
	{0xe9, 1, {0x02} },
	{0xff, 1, {0x25} },
	{0xfb, 1, {0x01} },
	{0x0f, 1, {0x1b} },
	{0x19, 1, {0xe4} },
	{0x21, 1, {0x40} },
	{0x66, 1, {0xd8} },
	{0x68, 1, {0x50} },
	{0x69, 1, {0x10} },
	{0x6b, 1, {0x00} },
	{0x6d, 1, {0x0d} },
	{0x6e, 1, {0x48} },
	{0x72, 1, {0x41} },
	{0x73, 1, {0x4a} },
	{0x74, 1, {0xd0} },
	{0x77, 1, {0x62} },
	{0x7d, 1, {0x40} },
	{0x7f, 1, {0x00} },
	{0x80, 1, {0x04} },
	{0x84, 1, {0x0d} },
	{0xcf, 1, {0x80} },
	{0xd6, 1, {0x80} },
	{0xd7, 1, {0x80} },
	{0xef, 1, {0x20} },
	{0xf0, 1, {0x84} },
	{0xff, 1, {0x26} },
	{0xfb, 1, {0x01} },
	{0x15, 1, {0x04} },
	{0x81, 1, {0x14} },
	{0x83, 1, {0x02} },
	{0x84, 1, {0x03} },
	{0x85, 1, {0x01} },
	{0x86, 1, {0x03} },
	{0x87, 1, {0x01} },
	{0x88, 1, {0x06} },
	{0x8a, 1, {0x1a} },
	{0x8b, 1, {0x11} },
	{0x8c, 1, {0x24} },
	{0x8e, 1, {0x42} },
	{0x8f, 1, {0x11} },
	{0x90, 1, {0x11} },
	{0x91, 1, {0x11} },
	{0x9a, 1, {0x81} },
	{0x9b, 1, {0x03} },
	{0x9c, 1, {0x00} },
	{0x9d, 1, {0x00} },
	{0x9e, 1, {0x00} },
	{0xff, 1, {0x27} },
	{0xfb, 1, {0x01} },
	{0x01, 1, {0x68} },
	{0x20, 1, {0x81} },
	{0x21, 1, {0xe9} },
	{0x25, 1, {0x82} },
	{0x26, 1, {0x1e} },
	{0x6e, 1, {0x00} },
	{0x6f, 1, {0x00} },
	{0x70, 1, {0x00} },
	{0x71, 1, {0x00} },
	{0x72, 1, {0x00} },
	{0x75, 1, {0x00} },
	{0x76, 1, {0x00} },
	{0x77, 1, {0x00} },
	{0x7d, 1, {0x09} },
	{0x7e, 1, {0x67} },
	{0x80, 1, {0x23} },
	{0x82, 1, {0x09} },
	{0x83, 1, {0x67} },
	{0x88, 1, {0x01} },
	{0x89, 1, {0x10} },
	{0xa6, 1, {0x23} },
	{0xa7, 1, {0x01} },
	{0xb6, 1, {0x40} },
	{0xff, 1, {0x2a} },
	{0xfb, 1, {0x01} },
	{0x00, 1, {0x91} },
	{0x03, 1, {0x20} },
	{0x07, 1, {0x5a} },
	{0x0a, 1, {0x70} },
	{0x0d, 1, {0x40} },
	{0x0e, 1, {0x02} },
	{0x11, 1, {0xf0} },
	{0x15, 1, {0x0f} },
	{0x16, 1, {0x1a} },
	{0x19, 1, {0x0e} },
	{0x1a, 1, {0xee} },
	{0x1b, 1, {0x14} },
	{0x1d, 1, {0x36} },
	{0x1e, 1, {0x4f} },
	{0x1f, 1, {0x4f} },
	{0x20, 1, {0x4f} },
	{0x28, 1, {0xf7} },
	{0x29, 1, {0x06} },
	{0x2a, 1, {0x03} },
	{0x2f, 1, {0x01} },
	{0x30, 1, {0x45} },
	{0x31, 1, {0xbd} },
	{0x34, 1, {0xf9} },
	{0x35, 1, {0x31} },
	{0x36, 1, {0x05} },
	{0x37, 1, {0xf4} },
	{0x38, 1, {0x35} },
	{0x39, 1, {0x01} },
	{0x3a, 1, {0x45} },
	{0xff, 1, {0x2c} },
	{0xfb, 1, {0x01} },
	{0xff, 1, {0xe0} },
	{0xfb, 1, {0x01} },
	{0x35, 1, {0x82} },
	{0xff, 1, {0xf0} },
	{0xfb, 1, {0x01} },
	{0x1c, 1, {0x01} },
	{0x33, 1, {0x01} },
	{0x5a, 1, {0x00} },
	{0xd2, 1, {0x52} },
	{0xff, 1, {0xd0} },
	{0xfb, 1, {0x01} },
	{0x53, 1, {0x22} },
	{0x54, 1, {0x02} },
	{0xff, 1, {0xc0} },
	{0xfb, 1, {0x01} },
	{0x9c, 1, {0x11} },
	{0x9d, 1, {0x11} },
	{0xff, 1, {0x2b} },
	{0xfb, 1, {0x01} },
	{0xb7, 1, {0x1a} },
	{0xb8, 1, {0x1d} },
	{0xc0, 1, {0x01} },
	{0xff, 1, {0x23} },
	{0xfb, 1, {0x01} },
	{0x00, 1, {0x00} },
	{0x07, 1, {0x20} },
	{0x08, 1, {0x03} },
	{0x09, 1, {0x2e} },
	{0xff, 1, {0x10} },
	{0x53, 1, {0x2c} },
	{0x68, 2, {0x02, 0x01} },
	{0x11, 1, {0x00} },
	{REGFLAG_DELAY, 120, {} },
	{0x29, 1, {0x00} },
};

static struct LCM_setting_table bl_level[] = {
	{0x51, 1, {0xFF} },
	{REGFLAG_END_OF_TABLE, 0x00, {} }
};

static void push_table(struct LCM_setting_table *table, unsigned int count, unsigned char force_update)
{
	unsigned int i;
	unsigned int cmd;

	for (i = 0; i < count; i++) {
		cmd = table[i].cmd;
		switch (cmd) {
		case REGFLAG_DELAY:
			MDELAY(table[i].count);
			break;
		case REGFLAG_UDELAY:
			UDELAY(table[i].count);
			break;
		case REGFLAG_END_OF_TABLE:
			break;
		default:
			dsi_set_cmdq_V2(cmd, table[i].count, table[i].para_list, force_update);
			break;
		}
	}
}

static void lcm_set_util_funcs(const LCM_UTIL_FUNCS *util)
{
	memcpy(&lcm_util, util, sizeof(LCM_UTIL_FUNCS));
}

static void lcm_get_params(LCM_PARAMS *params)
{
	memset(params, 0, sizeof(LCM_PARAMS));

	params->type = LCM_TYPE_DSI;

	params->width = FRAME_WIDTH;
	params->height = FRAME_HEIGHT;
	params->dsi.IsCphy = 1;

	params->dsi.mode = SYNC_PULSE_VDO_MODE;
	params->dsi.switch_mode = CMD_MODE;
	params->dsi.switch_mode_enable = 0;

	params->dsi.LANE_NUM = LCM_THREE_LANE;
	params->dsi.data_format.color_order = LCM_COLOR_ORDER_RGB;
	params->dsi.data_format.trans_seq = LCM_DSI_TRANS_SEQ_MSB_FIRST;
	params->dsi.data_format.padding = LCM_DSI_PADDING_ON_LSB;
	params->dsi.data_format.format = LCM_DSI_FORMAT_RGB888;

	params->dsi.packet_size = 256;
	params->dsi.PS = LCM_PACKED_PS_24BIT_RGB888;

	params->dsi.vertical_sync_active = VSA;
	params->dsi.vertical_backporch = VBP;
	params->dsi.vertical_frontporch = VFP;
	params->dsi.vertical_frontporch_for_low_power = VFP_LOW;
	params->dsi.vertical_active_line = FRAME_HEIGHT;

	params->dsi.horizontal_sync_active = HSA;
	params->dsi.horizontal_backporch = HBP;
	params->dsi.horizontal_frontporch = HFP;
	params->dsi.horizontal_active_pixel = FRAME_WIDTH;
	params->dsi.ssc_disable = 0;

	params->dsi.PLL_CLOCK = 533;
	params->dsi.HS_ZERO = 35;
	params->dsi.HS_TRAIL = 26;

	params->dsi.clk_lp_per_line_enable = 0;
	params->dsi.esd_check_enable = 0;
	params->dsi.customization_esd_check_enable = 0;
	params->dsi.lcm_esd_check_table[0].cmd = 0x0A;
	params->dsi.lcm_esd_check_table[0].count = 1;
	params->dsi.lcm_esd_check_table[0].para_list[0] = 0x9C;

	params->dsi.lane_swap_en = 0;
}

static void lcm_init_power(void)
{
	SET_RESET_PIN(0);
	MDELAY(15);
	a22_gpio_out(A22_LCD_PM_EN_PIN, 1);
	MDELAY(10);
	a22_gpio_out(A22_LCD_ENP_PIN, 1);
	MDELAY(10);
	a22_gpio_out(A22_LCD_ENN_PIN, 1);
	MDELAY(10);
	MDELAY(5);
}

static void lcm_suspend_power(void)
{
	SET_RESET_PIN(0);
	MDELAY(15);
	a22_gpio_out(A22_LCD_ENN_PIN, 0);
	MDELAY(10);
	a22_gpio_out(A22_LCD_ENP_PIN, 0);
	MDELAY(10);
	a22_gpio_out(A22_LCD_PM_EN_PIN, 0);
	MDELAY(10);
}

static void lcm_resume_power(void)
{
	lcm_init_power();
}

static void lcm_init(void)
{
	SET_RESET_PIN(1);
	MDELAY(1);
	SET_RESET_PIN(0);
	MDELAY(10);
	SET_RESET_PIN(1);
	MDELAY(10);

	push_table(init_setting, sizeof(init_setting) / sizeof(struct LCM_setting_table), 1);
}

static void lcm_suspend(void)
{
	push_table(lcm_suspend_setting, sizeof(lcm_suspend_setting) / sizeof(struct LCM_setting_table), 1);
	SET_RESET_PIN(0);
	MDELAY(10);
}

static void lcm_resume(void)
{
	lcm_init();
}

static void lcm_update(unsigned int x, unsigned int y, unsigned int width, unsigned int height)
{
}

static unsigned int lcm_ata_check(unsigned char *buffer)
{
	return 0;
}

static void lcm_setbacklight(unsigned int level)
{
	LCM_LOGI("%s,djn nt36672c backlight: level = %d\n", __func__, level);

	bl_level[0].para_list[0] = level;

	push_table(bl_level, sizeof(bl_level) / sizeof(struct LCM_setting_table), 1);
}

static unsigned int lcm_compare_id(void)
{
	return (mt6833_which_lcd_module_triple() == 6) ? 1 : 0;
}

LCM_DRIVER nt36672c_fhdp_wt_dsi_vdo_cphy_90hz_djn_lcm_drv = {
	.name = "nt36672c_fhdp_wt_dsi_vdo_cphy_90hz_djn",
	.set_util_funcs = lcm_set_util_funcs,
	.get_params = lcm_get_params,
	.init = lcm_init,
	.suspend = lcm_suspend,
	.resume = lcm_resume,
	.init_power = lcm_init_power,
	.compare_id = lcm_compare_id,
	.resume_power = lcm_resume_power,
	.suspend_power = lcm_suspend_power,
	.set_backlight = lcm_setbacklight,
	.ata_check = lcm_ata_check,
	.update = lcm_update,
};
