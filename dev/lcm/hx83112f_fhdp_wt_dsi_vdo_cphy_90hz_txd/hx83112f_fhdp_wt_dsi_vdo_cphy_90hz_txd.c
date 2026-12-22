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
#define HFP (174)
#define HSA (20)
#define HBP (22)
#define VFP (78)
#define VFP_LOW (0)
#define VSA (15)
#define VBP (15)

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

static struct mt_i2c_t lcm_bias_i2c;

static int _lcm_i2c_try_write(int id, int addr, unsigned char reg, unsigned char value)
{
	unsigned char write_data[2];

	write_data[0] = reg;
	write_data[1] = value;

	lcm_bias_i2c.id = (U16)id;
	lcm_bias_i2c.addr = (U16)addr;
	lcm_bias_i2c.mode = ST_MODE;
	lcm_bias_i2c.speed = 100;

	return i2c_write(&lcm_bias_i2c, write_data, 2);
}

static int _lcm_i2c_write_bytes(unsigned char reg, unsigned char value)
{
	kal_int32 ret_code = I2C_OK;
	int id, i2c_addr;

	ret_code = _lcm_i2c_try_write(6, 0x3e, reg, value);
	if (ret_code == I2C_OK)
		return ret_code;

	if (lcm_util_get_i2c_lcd_bias(&id, &i2c_addr) == 0 && (id != 6 || i2c_addr != 0x3e)) {
		ret_code = _lcm_i2c_try_write(id, i2c_addr, reg, value);
		if (ret_code == I2C_OK)
			return ret_code;
	}
	if (ret_code < 0)
		dprintf(0, "[LCM][ERROR] %s: %d\n", __func__, ret_code);

	return ret_code;
}

static struct LCM_setting_table lcm_suspend_setting[] = {
	{0x28, 0, {} },
	{REGFLAG_DELAY, 50, {} },
	{0x10, 0, {} },
	{REGFLAG_DELAY, 110, {} },
	{0xb9, 3, {0x83, 0x11, 0x2f} },
	{0xb1, 1, {0x01} },
};

static struct LCM_setting_table init_setting[] = {
	{0xb9, 3, {0x83, 0x11, 0x2f} },
	{0xce, 4, {0x00, 0x50, 0x00, 0x01} },
	{0xb1, 11, {0x40, 0x2a, 0x2a, 0x80, 0x80, 0xb8, 0x9e, 0x38, 0x1e, 0x06, 0x06} },
	{0xbd, 1, {0x01} },
	{0xb1, 3, {0x9b, 0x00, 0x81} },
	{0xbd, 1, {0x02} },
	{0xb1, 2, {0x2d, 0x2d} },
	{0xbd, 1, {0x00} },
	{0xb2, 13, {0x00, 0x02, 0x08, 0x90, 0x68, 0x00, 0x1c, 0x4c, 0x10, 0x08, 0x00, 0x6e, 0x22} },
	{0xb4, 24, {0x00, 0x7c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x72, 0x00, 0x00, 0x00, 0x00, 0x00, 0x72, 0x00, 0x00, 0x01, 0x02, 0x00, 0x1a, 0x00, 0x0c, 0x00, 0x0d} },
	{0xe9, 1, {0xc5} },
	{0xba, 1, {0x11} },
	{0xe9, 1, {0x3f} },
	{0xbd, 1, {0x01} },
	{0xbf, 1, {0x0b} },
	{0xbd, 1, {0x00} },
	{0xbd, 1, {0x01} },
	{0xc0, 13, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33} },
	{0xbd, 1, {0x00} },
	{0xc7, 2, {0xf0, 0x20} },
	{0xbd, 1, {0x01} },
	{0xc7, 1, {0x44} },
	{0xbd, 1, {0x00} },
	{0xcb, 4, {0x5f, 0x19, 0x06, 0xe6} },
	{0xcc, 1, {0x0a} },
	{0xd3, 23, {0x01, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0x00, 0x1c, 0x1c, 0x00, 0x00, 0x00, 0x00, 0x02, 0x21, 0x32, 0x10, 0x1c, 0x00, 0x1c} },
	{0xd5, 48, {0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x37, 0x37, 0x36, 0x36, 0x35, 0x35, 0x31, 0x31, 0x30, 0x30, 0x2f, 0x2f, 0x18, 0x18, 0x00, 0x01, 0x06, 0x07, 0x04, 0x05, 0x02, 0x03, 0x20, 0x21, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18} },
	{0xd6, 48, {0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x37, 0x37, 0x36, 0x36, 0x35, 0x35, 0x31, 0x31, 0x30, 0x30, 0x2f, 0x2f, 0x18, 0x18, 0x03, 0x02, 0x05, 0x04, 0x07, 0x06, 0x01, 0x00, 0x21, 0x20, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18} },
	{0xd8, 12, {0xaa, 0xab, 0xfa, 0xba, 0xaa, 0xaa, 0xaa, 0xab, 0xfa, 0xba, 0xaa, 0xaa} },
	{0xbd, 1, {0x01} },
	{0xd8, 12, {0xaa, 0xaa, 0xaf, 0xea, 0xab, 0xff, 0xaa, 0xaa, 0xaf, 0xea, 0xab, 0xff} },
	{0xbd, 1, {0x02} },
	{0xd8, 12, {0xaa, 0xaa, 0xaf, 0xea, 0xab, 0xff, 0xaa, 0xaa, 0xaf, 0xea, 0xab, 0xff} },
	{0xbd, 1, {0x03} },
	{0xd8, 24, {0xaa, 0xaa, 0xaf, 0xea, 0xaa, 0xaa, 0xaa, 0xaa, 0xaf, 0xea, 0xaa, 0xaa, 0xaa, 0xaa, 0xaf, 0xea, 0xab, 0xff, 0xaa, 0xaa, 0xaf, 0xea, 0xab, 0xff} },
	{0xbd, 1, {0x00} },
	{0xe7, 12, {0x4d, 0x2f, 0x0c, 0x0c, 0x23, 0x82, 0x35, 0x82, 0x39, 0x86, 0x04, 0x02} },
	{0xe9, 1, {0xd9} },
	{0xe7, 6, {0x08, 0x00, 0x00, 0x48, 0x17, 0x03} },
	{0xe9, 1, {0x3f} },
	{0xbd, 1, {0x01} },
	{0xe7, 8, {0x02, 0x50, 0xba, 0x01, 0x3f, 0x07, 0x3a, 0x0c} },
	{0xbd, 1, {0x02} },
	{0xe7, 17, {0x02, 0x02, 0x02, 0x02, 0x72, 0x01, 0x03, 0x01, 0x03, 0x01, 0x03, 0x22, 0x20, 0x28, 0x40, 0x01, 0x00} },
	{0xbd, 1, {0x03} },
	{0xe7, 2, {0x01, 0x01} },
	{0xe1, 1, {0x00} },
	{0xba, 4, {0x00, 0x00, 0x20, 0xc0} },
	{0xbd, 1, {0x00} },
	{0xc9, 4, {0x00, 0x1e, 0x07, 0x34} },
	{0x53, 1, {0x2c} },
	{0x11, 1, {0x00} },
	{REGFLAG_DELAY, 80, {} },
	{0x29, 1, {0x00} },
	{REGFLAG_DELAY, 20, {} },
	{0xcd, 18, {0x00, 0x3d, 0x00, 0x00, 0x01, 0x77, 0x10, 0x60, 0x10, 0x60, 0x00, 0x00, 0x00, 0x00, 0x01, 0x3d, 0x58, 0x01} },
	{0xcd, 1, {0x01} },
	{0x35, 1, {0x00} },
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

	params->dsi.PLL_CLOCK = 530;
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
	_lcm_i2c_write_bytes(0x00, 0x0f);
	_lcm_i2c_write_bytes(0x01, 0x0f);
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
	LCM_LOGI("%s,txd hx83112f backlight: level = %d\n", __func__, level);

	bl_level[0].para_list[0] = level;

	push_table(bl_level, sizeof(bl_level) / sizeof(struct LCM_setting_table), 1);
}

static unsigned int lcm_compare_id(void)
{
	return (mt6833_which_lcd_module_triple() == 5) ? 1 : 0;
}

LCM_DRIVER hx83112f_fhdp_wt_dsi_vdo_cphy_90hz_txd_lcm_drv = {
	.name = "hx83112f_fhdp_wt_dsi_vdo_cphy_90hz_txd",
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
