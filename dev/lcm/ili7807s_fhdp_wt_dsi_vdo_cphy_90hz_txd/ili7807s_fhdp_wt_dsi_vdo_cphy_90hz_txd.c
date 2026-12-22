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
#define VFP (30)
#define VFP_LOW (0)
#define VSA (4)
#define VBP (20)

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
	{REGFLAG_DELAY, 20, {} },
	{0x10, 0, {} },
	{REGFLAG_DELAY, 200, {} },
};

static struct LCM_setting_table init_setting[] = {
	{0xff, 3, {0x78, 0x07, 0x01} },
	{0x00, 1, {0x41} },
	{0x01, 1, {0x42} },
	{0x02, 1, {0x25} },
	{0x03, 1, {0x18} },
	{0x04, 1, {0xc3} },
	{0x05, 1, {0x03} },
	{0x06, 1, {0x00} },
	{0x07, 1, {0x0a} },
	{0x08, 1, {0x01} },
	{0x09, 1, {0x01} },
	{0x0a, 1, {0x73} },
	{0x0b, 1, {0x00} },
	{0x0c, 1, {0x00} },
	{0x0e, 1, {0x00} },
	{0x16, 1, {0x01} },
	{0x17, 1, {0x00} },
	{0x18, 1, {0x30} },
	{0x19, 1, {0x00} },
	{0x1a, 1, {0x20} },
	{0x1c, 1, {0x12} },
	{0x31, 1, {0x07} },
	{0x32, 1, {0x07} },
	{0x33, 1, {0x07} },
	{0x34, 1, {0x08} },
	{0x35, 1, {0x07} },
	{0x36, 1, {0x10} },
	{0x37, 1, {0x07} },
	{0x38, 1, {0x07} },
	{0x39, 1, {0x1b} },
	{0x3a, 1, {0x1a} },
	{0x3b, 1, {0x19} },
	{0x3c, 1, {0x18} },
	{0x3d, 1, {0x07} },
	{0x3e, 1, {0x07} },
	{0x3f, 1, {0x07} },
	{0x40, 1, {0x07} },
	{0x41, 1, {0x07} },
	{0x42, 1, {0x30} },
	{0x43, 1, {0x2e} },
	{0x44, 1, {0x2f} },
	{0x45, 1, {0x07} },
	{0x46, 1, {0x34} },
	{0x47, 1, {0x35} },
	{0x48, 1, {0x36} },
	{0x49, 1, {0x07} },
	{0x4a, 1, {0x29} },
	{0x4b, 1, {0x07} },
	{0x4c, 1, {0x00} },
	{0x4d, 1, {0x07} },
	{0x4e, 1, {0x10} },
	{0x4f, 1, {0x07} },
	{0x50, 1, {0x07} },
	{0x51, 1, {0x1b} },
	{0x52, 1, {0x1a} },
	{0x53, 1, {0x19} },
	{0x54, 1, {0x18} },
	{0x55, 1, {0x07} },
	{0x56, 1, {0x07} },
	{0x57, 1, {0x07} },
	{0x58, 1, {0x07} },
	{0x59, 1, {0x07} },
	{0x5a, 1, {0x30} },
	{0x5b, 1, {0x2e} },
	{0x5c, 1, {0x2f} },
	{0x5d, 1, {0x07} },
	{0x5e, 1, {0x34} },
	{0x5f, 1, {0x35} },
	{0x60, 1, {0x36} },
	{0x61, 1, {0x07} },
	{0x62, 1, {0x07} },
	{0x63, 1, {0x07} },
	{0x64, 1, {0x08} },
	{0x65, 1, {0x07} },
	{0x66, 1, {0x16} },
	{0x67, 1, {0x07} },
	{0x68, 1, {0x07} },
	{0x69, 1, {0x18} },
	{0x6a, 1, {0x19} },
	{0x6b, 1, {0x1a} },
	{0x6c, 1, {0x1b} },
	{0x6d, 1, {0x07} },
	{0x6e, 1, {0x07} },
	{0x6f, 1, {0x07} },
	{0x70, 1, {0x07} },
	{0x71, 1, {0x07} },
	{0x72, 1, {0x30} },
	{0x73, 1, {0x2e} },
	{0x74, 1, {0x2f} },
	{0x75, 1, {0x07} },
	{0x76, 1, {0x34} },
	{0x77, 1, {0x35} },
	{0x78, 1, {0x36} },
	{0x79, 1, {0x07} },
	{0x7a, 1, {0x29} },
	{0x7b, 1, {0x07} },
	{0x7c, 1, {0x00} },
	{0x7d, 1, {0x07} },
	{0x7e, 1, {0x16} },
	{0x7f, 1, {0x07} },
	{0x80, 1, {0x07} },
	{0x81, 1, {0x18} },
	{0x82, 1, {0x19} },
	{0x83, 1, {0x1a} },
	{0x84, 1, {0x1b} },
	{0x85, 1, {0x07} },
	{0x86, 1, {0x07} },
	{0x87, 1, {0x07} },
	{0x88, 1, {0x07} },
	{0x89, 1, {0x07} },
	{0x8a, 1, {0x30} },
	{0x8b, 1, {0x2e} },
	{0x8c, 1, {0x2f} },
	{0x8d, 1, {0x07} },
	{0x8e, 1, {0x34} },
	{0x8f, 1, {0x35} },
	{0x90, 1, {0x36} },
	{0xa0, 1, {0x43} },
	{0xa1, 1, {0x00} },
	{0xa2, 1, {0x00} },
	{0xa3, 1, {0x00} },
	{0xa4, 1, {0x00} },
	{0xa5, 1, {0x00} },
	{0xa6, 1, {0x0a} },
	{0xa7, 1, {0x40} },
	{0xa8, 1, {0x10} },
	{0xb0, 1, {0x00} },
	{0xb1, 1, {0x04} },
	{0xb2, 1, {0x00} },
	{0xb3, 1, {0x08} },
	{0xc5, 1, {0x0a} },
	{0xc6, 1, {0x00} },
	{0xc7, 1, {0x00} },
	{0xc8, 1, {0x00} },
	{0xc9, 1, {0x00} },
	{0xca, 1, {0x71} },
	{0xd1, 1, {0x10} },
	{0xd2, 1, {0x20} },
	{0xd3, 1, {0x00} },
	{0xd4, 1, {0x01} },
	{0xd5, 1, {0x20} },
	{0xd6, 1, {0x21} },
	{0xd7, 1, {0x03} },
	{0xd8, 1, {0x80} },
	{0xd9, 1, {0x24} },
	{0xda, 1, {0x01} },
	{0xdb, 1, {0x09} },
	{0xdc, 1, {0x08} },
	{0xdd, 1, {0xc4} },
	{0xde, 1, {0x00} },
	{0xdf, 1, {0x80} },
	{0xe0, 1, {0x40} },
	{0xe1, 1, {0x48} },
	{0xe2, 1, {0x10} },
	{0xe3, 1, {0x20} },
	{0xe4, 1, {0x00} },
	{0xe5, 1, {0x09} },
	{0xe6, 1, {0x21} },
	{0xed, 1, {0x55} },
	{0xef, 1, {0x30} },
	{0xf0, 1, {0x24} },
	{0xf4, 1, {0x54} },
	{0xff, 3, {0x78, 0x07, 0x11} },
	{0x00, 1, {0x38} },
	{0x01, 1, {0x39} },
	{0x02, 1, {0x3a} },
	{0x03, 1, {0x3b} },
	{0x38, 1, {0x00} },
	{0x39, 1, {0x00} },
	{0x3a, 1, {0x10} },
	{0x3b, 1, {0x07} },
	{0xff, 3, {0x78, 0x07, 0x02} },
	{0x1b, 1, {0x01} },
	{0x36, 1, {0x00} },
	{0x46, 1, {0x11} },
	{0x47, 1, {0x03} },
	{0x4f, 1, {0x01} },
	{0x5b, 1, {0x22} },
	{0xf9, 1, {0x34} },
	{0xff, 3, {0x78, 0x07, 0x12} },
	{0x48, 1, {0x05} },
	{0x49, 1, {0x00} },
	{0x4a, 1, {0x06} },
	{0x4b, 1, {0x1b} },
	{0x4e, 1, {0x03} },
	{0x52, 1, {0x13} },
	{0x53, 1, {0x22} },
	{0xc8, 1, {0x46} },
	{0xca, 1, {0x21} },
	{0xcb, 1, {0x32} },
	{0xff, 3, {0x78, 0x07, 0x04} },
	{0xb7, 1, {0xcf} },
	{0xb8, 1, {0x45} },
	{0xba, 1, {0x74} },
	{0xbd, 1, {0x01} },
	{0xff, 3, {0x78, 0x07, 0x05} },
	{0x1d, 1, {0x00} },
	{0x1e, 1, {0x7d} },
	{0x61, 1, {0xcb} },
	{0x72, 1, {0x57} },
	{0x74, 1, {0x56} },
	{0x76, 1, {0x55} },
	{0x7a, 1, {0x4d} },
	{0x7b, 1, {0x7e} },
	{0x7c, 1, {0x7e} },
	{0x46, 1, {0x45} },
	{0x47, 1, {0x55} },
	{0xb5, 1, {0x45} },
	{0xb7, 1, {0x55} },
	{0xc6, 1, {0x1b} },
	{0x56, 1, {0xff} },
	{0xff, 3, {0x78, 0x07, 0x06} },
	{0xc0, 1, {0x68} },
	{0xc1, 1, {0x19} },
	{0xc3, 1, {0x06} },
	{0x13, 1, {0x13} },
	{0xd6, 1, {0x55} },
	{0xcd, 1, {0x88} },
	{0x08, 1, {0x20} },
	{0x80, 1, {0x00} },
	{0xff, 3, {0x78, 0x07, 0x07} },
	{0x03, 1, {0x20} },
	{0x07, 1, {0x4c} },
	{0x12, 1, {0x00} },
	{0xff, 3, {0x78, 0x07, 0x08} },
	{0xe0, 31, {0x00, 0x00, 0x17, 0x3e, 0x00, 0x77, 0xa2, 0xc6, 0x14, 0xfc, 0x26, 0x66, 0x25, 0x94, 0xdc, 0x17, 0x2a, 0x4f, 0x8f, 0xb9, 0x3e, 0xee, 0x13, 0x41, 0x3f, 0x5a, 0x81, 0xb2, 0x0f, 0xd6, 0xd9} },
	{0xe1, 31, {0x00, 0x00, 0x17, 0x3e, 0x00, 0x77, 0xa2, 0xc6, 0x14, 0xfc, 0x26, 0x66, 0x25, 0x94, 0xdc, 0x17, 0x2a, 0x4f, 0x8f, 0xb9, 0x3e, 0xee, 0x13, 0x41, 0x3f, 0x5a, 0x81, 0xb2, 0x0f, 0xd6, 0xd9} },
	{0xff, 3, {0x78, 0x07, 0x0b} },
	{0xc6, 1, {0x85} },
	{0xc7, 1, {0x6c} },
	{0xc8, 1, {0x04} },
	{0xc9, 1, {0x04} },
	{0xca, 1, {0x87} },
	{0xcb, 1, {0x87} },
	{0xd8, 1, {0x04} },
	{0xd9, 1, {0x83} },
	{0xda, 1, {0x03} },
	{0xdb, 1, {0x03} },
	{0xdc, 1, {0x71} },
	{0xdd, 1, {0x71} },
	{0xab, 1, {0xe0} },
	{0xff, 3, {0x78, 0x07, 0x0c} },
	{0x40, 1, {0x26} },
	{0x41, 1, {0xaa} },
	{0x42, 1, {0x24} },
	{0x43, 1, {0xb2} },
	{0x44, 1, {0x26} },
	{0x45, 1, {0xb2} },
	{0x46, 1, {0x25} },
	{0x47, 1, {0xa2} },
	{0x48, 1, {0x24} },
	{0x49, 1, {0x9a} },
	{0x4a, 1, {0x26} },
	{0x4b, 1, {0xae} },
	{0x4c, 1, {0x25} },
	{0x4d, 1, {0x9e} },
	{0x4e, 1, {0x26} },
	{0x4f, 1, {0xb6} },
	{0x50, 1, {0x26} },
	{0x51, 1, {0xa6} },
	{0x03, 1, {0x46} },
	{0xff, 3, {0x78, 0x07, 0x0e} },
	{0x00, 1, {0xa3} },
	{0x02, 1, {0x0f} },
	{0x04, 1, {0x06} },
	{0xb0, 1, {0x01} },
	{0xb3, 1, {0x00} },
	{0xb4, 1, {0x33} },
	{0xd7, 1, {0xab} },
	{0xb9, 1, {0xcc} },
	{0xbd, 1, {0x00} },
	{0xc0, 1, {0x12} },
	{0xc1, 1, {0x80} },
	{0x21, 1, {0x85} },
	{0x23, 1, {0x85} },
	{0x41, 1, {0x44} },
	{0x05, 1, {0x20} },
	{0xff, 3, {0x78, 0x07, 0x1e} },
	{0x16, 1, {0x06} },
	{0x1e, 1, {0x3e} },
	{0x1f, 1, {0x3e} },
	{0x20, 1, {0x05} },
	{0x22, 1, {0x06} },
	{0x23, 1, {0x1b} },
	{0x6b, 1, {0x08} },
	{0x60, 1, {0x07} },
	{0x65, 1, {0x0a} },
	{0x66, 1, {0xe2} },
	{0x67, 1, {0x10} },
	{0x69, 1, {0x2d} },
	{0x6d, 1, {0x7c} },
	{0x61, 1, {0x85} },
	{0x63, 1, {0x85} },
	{0xa4, 1, {0x1d} },
	{0xa5, 1, {0x41} },
	{0xa6, 1, {0x31} },
	{0xa7, 1, {0x25} },
	{0xff, 3, {0x78, 0x07, 0x03} },
	{0x83, 1, {0xe0} },
	{0x84, 1, {0x10} },
	{0xff, 3, {0x78, 0x07, 0x00} },
	{0x53, 1, {0x2c} },
	{0x68, 2, {0x04, 0x00} },
	{0x11, 0, {} },
	{REGFLAG_DELAY, 120, {} },
	{0x29, 0, {} },
	{REGFLAG_DELAY, 20, {} },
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
	params->dsi.ssc_disable = 1;

	params->dsi.PLL_CLOCK = 505;
	params->dsi.HS_ZERO = 25;
	params->dsi.HS_TRAIL = 8;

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
	LCM_LOGI("%s,txd ili7807s backlight: level = %d\n", __func__, level);

	bl_level[0].para_list[0] = level;

	push_table(bl_level, sizeof(bl_level) / sizeof(struct LCM_setting_table), 1);
}

static unsigned int lcm_compare_id(void)
{
	return (mt6833_which_lcd_module_triple() == 1) ? 1 : 0;
}

LCM_DRIVER ili7807s_fhdp_wt_dsi_vdo_cphy_90hz_txd_lcm_drv = {
	.name = "ili7807s_fhdp_wt_dsi_vdo_cphy_90hz_txd",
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
