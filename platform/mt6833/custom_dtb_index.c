#include <debug.h>
#include <odm_mdtbo.h>
#include <platform/mt_gpio.h>
#include <platform/mt_gpt.h>

#define GPIO_PIN_FLAG(n)	(0x80000000U | (n))

#define LCD_ID0_GPIO		GPIO_PIN_FLAG(22)
#define LCD_ID1_GPIO		GPIO_PIN_FLAG(21)

#define LCD_HW_ID_LOW		0
#define LCD_HW_ID_HIGH		1
#define LCD_HW_ID_FLOAT		2
#define LCD_HW_ID_ERROR		3

struct a22_id_entry {
	unsigned int val;
	const char *name;
};

static const struct a22_id_entry g_a22_board_id_table[] = {
	{ 0x00, "S96801AA1" },
	{ 0x01, "S96801BA1" },
	{ 0x02, "S96801MA1" },
	{ 0x05, "S96801VA1" },
	{ 0x06, "S96801TA1" },
	{ 0x07, "S96801DA1" },
	{ 0x08, "S96801EA1" },
	{ 0x09, "S96801QA1" },
	{ 0x0A, "S96801FA1" },
	{ 0x0B, "S96801YA1" },
	{ 0x0C, "S96802AA1" },
	{ 0x0D, "S96802BA1" },
	{ 0x0E, "S96802YA1" },
	{ 0x0F, "S96803YA1" },
	{ 0x10, "S96806AA1" },
	{ 0x11, "S96806EA1" },
	{ 0x13, "S96803BA1" },
	{ 0x14, "S96803AA1" },
	{ 0xFF, "unknown"   },
};

static const struct a22_id_entry g_a22_hw_id_table[] = {
	{ 0x00, "REV0.1"  },
	{ 0x01, "REV0.1"  },
	{ 0x02, "REV0.2"  },
	{ 0x03, "REV0.3"  },
	{ 0x04, "REV1.0"  },
	{ 0x05, "REV1.1"  },
	{ 0xFF, "unknown" },
};

static int g_ids_inited = 0;
static unsigned int g_boardid_val = 0;
static unsigned int g_hwid_val = 0;
static unsigned char g_lcd_id_val = 0xFF;

static void a22_read_board_hw_ids(void)
{
	if (g_ids_inited)
		return;

	g_boardid_val =
		((mt_get_gpio_in(GPIO_PIN_FLAG(44)) & 1) << 0) |
		((mt_get_gpio_in(GPIO_PIN_FLAG(45)) & 1) << 1) |
		((mt_get_gpio_in(GPIO_PIN_FLAG(46)) & 1) << 2) |
		((mt_get_gpio_in(GPIO_PIN_FLAG(47)) & 1) << 3) |
		((mt_get_gpio_in(GPIO_PIN_FLAG(48)) & 1) << 4);

	g_hwid_val =
		((mt_get_gpio_in(GPIO_PIN_FLAG(16)) & 1) << 0) |
		((mt_get_gpio_in(GPIO_PIN_FLAG(19)) & 1) << 1) |
		((mt_get_gpio_in(GPIO_PIN_FLAG(20)) & 1) << 2);

	g_ids_inited = 1;
	dprintf(INFO, "[MT6833] boardid_gpio_mixed_val=0x%x hwid_gpio_mixed_val=0x%x\n",
		g_boardid_val, g_hwid_val);
}

unsigned int mt6833_get_board_id_val(void)
{
	a22_read_board_hw_ids();
	return g_boardid_val;
}

const char *mt6833_get_board_id_str(void)
{
	unsigned int i;
	a22_read_board_hw_ids();
	for (i = 0; i < sizeof(g_a22_board_id_table) / sizeof(g_a22_board_id_table[0]); i++) {
		if (g_a22_board_id_table[i].val == g_boardid_val)
			return g_a22_board_id_table[i].name;
	}
	return "unknown";
}

unsigned int mt6833_get_hw_id_val(void)
{
	a22_read_board_hw_ids();
	return g_hwid_val;
}

const char *mt6833_get_hw_id_str(void)
{
	unsigned int i;
	a22_read_board_hw_ids();
	for (i = 0; i < sizeof(g_a22_hw_id_table) / sizeof(g_a22_hw_id_table[0]); i++) {
		if (g_a22_hw_id_table[i].val == g_hwid_val)
			return g_a22_hw_id_table[i].name;
	}
	return "unknown";
}

static unsigned char read_triple_state_pin(unsigned int pin)
{
	int val_pd, val_pu;

	mt_set_gpio_mode(pin, GPIO_MODE_00);
	mt_set_gpio_dir(pin, GPIO_DIR_IN);
	mt_set_gpio_pull_enable(pin, GPIO_PULL_ENABLE);

	mt_set_gpio_pull_select(pin, GPIO_PULL_DOWN);
	udelay(100);
	val_pd = mt_get_gpio_in(pin);

	mt_set_gpio_pull_select(pin, GPIO_PULL_UP);
	udelay(100);
	val_pu = mt_get_gpio_in(pin);

	if (val_pd == 0 && val_pu == 0) {
		mt_set_gpio_pull_select(pin, GPIO_PULL_DOWN);
		return LCD_HW_ID_LOW;
	} else if (val_pd == 1 && val_pu == 1) {
		mt_set_gpio_pull_select(pin, GPIO_PULL_UP);
		return LCD_HW_ID_HIGH;
	} else if (val_pd == 0 && val_pu == 1) {
		mt_set_gpio_pull_enable(pin, GPIO_PULL_DISABLE);
		return LCD_HW_ID_FLOAT;
	}
	return LCD_HW_ID_ERROR;
}

unsigned char mt6833_which_lcd_module_triple(void)
{
	unsigned char id0, id1;

	if (g_lcd_id_val != 0xFF)
		return g_lcd_id_val;

	id0 = read_triple_state_pin(LCD_ID0_GPIO);
	id1 = read_triple_state_pin(LCD_ID1_GPIO);
	g_lcd_id_val = (unsigned char)((id1 << 2) | id0);

	dprintf(INFO, "which_lcd_module_triple,lcd_id0:%d lcd_id1:%d lcd_id:%d\n",
		id0, id1, g_lcd_id_val);
	return g_lcd_id_val;
}

const char *mt6833_get_detected_lcm_name(void)
{
	unsigned char lcd_id = mt6833_which_lcd_module_triple();

	switch (lcd_id) {
	case 0:
		return "nt36672c_fhdp_wt_dsi_vdo_cphy_90hz_tianma";
	case 1:
		return "ili7807s_fhdp_wt_dsi_vdo_cphy_90hz_txd";
	case 4:
		return "ft8722_fhdp_wt_dsi_vdo_cphy_90hz_truly";
	case 5:
		return "hx83112f_fhdp_wt_dsi_vdo_cphy_90hz_txd";
	case 6:
		return "nt36672c_fhdp_wt_dsi_vdo_cphy_90hz_djn";
	case 9:
		return "hx83112f_fhdp_wt_dsi_vdo_cphy_90hz_jdi";
	default:
		return "virtual_dsi_vdo_default";
	}
}

int customized_get_odm_mdtbo_index(void)
{
	a22_read_board_hw_ids();
	dprintf(INFO, "[MT6833] board_id=%s hw_id=%s dtbo_idx=0\n",
		mt6833_get_board_id_str(), mt6833_get_hw_id_str());
	return 0;
}
