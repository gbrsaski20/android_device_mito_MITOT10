/*
 * MITO T10 (MT6582) LVDS panel via MT8193 bridge
 *
 * Panel: 1280x800 (WXGA), 8-bit VESA LVDS, 150x94 mm active area
 * Bridge: MediaTek MT8193 (I2C address 0x3A)
 *
 * Ported from the stock 3.4.67 MITO_T10_201411 kernel
 * (driver mr906_hd_boe_lvds_mt8193_lcm_drv) to the 3.10.57 LCM_DRIVER ABI.
 *
 * The LCM_PARAMS layout is byte-identical between 3.4.67 and 3.10.x, so the
 * values below are taken verbatim from the stock kernel's lcm_get_params()
 * (0xc047cedc) and the MT8193 register sequence from lcm_init() (0xc047cff4).
 */

#include <linux/string.h>
#include <linux/delay.h>
#include <mach/mt_gpio.h>
#include <linux/xlog.h>

#include "lcm_drv.h"
#include "mt8193_lvds.h"

#define LOG_TAG "LCM"

#ifndef pr_fmt
#define pr_fmt(fmt) LOG_TAG ": " fmt
#endif

/* ------------------------------------------------------------------------ */
/* Panel geometry                                                           */
/* ------------------------------------------------------------------------ */

#define FRAME_WIDTH   1280
#define FRAME_HEIGHT   800

/* Horizontal timing (from stock get_params) */
#define HSYNC_PULSE_WIDTH   5
#define HSYNC_BACK_PORCH   120
#define HSYNC_FRONT_PORCH   20

/* Vertical timing */
#define VSYNC_PULSE_WIDTH   1
#define VSYNC_BACK_PORCH   23
#define VSYNC_FRONT_PORCH   1

/* Active area, millimetres */
#define PANEL_PHYS_WIDTH   150
#define PANEL_PHYS_HEIGHT   94

/* DPI clocking.  mipi_pll_clk_ref is the stock value 0x2bb13b13. */
#define PANEL_PLL_CLK_REF   0x2bb13b13
#define PANEL_DPI_CLK_DIV   4
#define PANEL_DPI_CLK_DUTY  2

#define LCD_DATA_FORMAT     LCD_DATA_FORMAT_VESA8BIT

/* ------------------------------------------------------------------------ */
/* GPIOs                                                                    */
/* ------------------------------------------------------------------------ */

/* Backlight enable / panel power rail control (stock uses GPIO 0x75 = 117) */
#define GPIO_LCD_BL_EN      0x75
/* Bridge reset.  The stock driver toggles it inside the MT8193 sequences. */
#define GPIO_LCD_RST        0xFFFFFFFF
#define GPIO_LCD_PWR        0xFFFFFFFF
#define GPIO_LCD_BRIDGE_EN  0xFFFFFFFF

/* ------------------------------------------------------------------------ */
/* MT8193 register access                                                   */
/* ------------------------------------------------------------------------ */

extern int mt8193_i2c_write(u16 addr, u32 data);
extern int mt8193_i2c_read(u16 addr, u32 *data);

#define MT8193_REG_WRITE(add, data)  mt8193_i2c_write((add), (data))
#define MT8193_REG_READ(add, pval)   mt8193_i2c_read((add), (pval))

/* Register addresses used by the stock driver */
#define REG_0400    0x0400
#define REG_0404    0x0404
#define REG_0408    0x0408
#define REG_041C    0x041c
#define REG_0420    0x0420
#define REG_0424    0x0424
#define REG_0428    0x0428
#define REG_0430    0x0430
#define REG_0434    0x0434
#define REG_0438    0x0438
#define REG_044C    0x044c
#define REG_0454    0x0454
#define REG_0458    0x0458
#define REG_045C    0x045c
#define REG_0818    0x0818
#define REG_081C    0x081c
#define REG_0820    0x0820
#define REG_082C    0x082c
#define REG_1108    0x1108
#define REG_110C    0x110c
#define REG_122C    0x122c
#define REG_1230    0x1230
#define REG_1310    0x1310
#define REG_1314    0x1314
#define REG_1318    0x1318
#define REG_131C    0x131c
#define REG_1320    0x1320
#define REG_134C    0x134c

/* Delays used by the stock sequence (microseconds) */
#define DELAY_CK_STABLE_US   200   /* 0xc8 */
#define DELAY_SEQ_SHORT_US    10   /* 0x0a */
#define DELAY_SEQ_MID_US      50   /* 0x32 */

/* ------------------------------------------------------------------------ */
/* Utilities                                                                */
/* ------------------------------------------------------------------------ */

static LCM_UTIL_FUNCS lcm_util = {0};

/*
 * udelay()/mdelay() are macros (and GCC builtins) once <linux/delay.h> is in
 * scope, so the identically named LCM utility hooks cannot be spelled
 * directly.  Undefine the macros just long enough to take the pointers, then
 * put the kernel versions back for the rest of the file.
 */
#pragma push_macro("udelay")
#pragma push_macro("mdelay")
#undef udelay
#undef mdelay

static void lcm_udelay(unsigned int us)
{
	if (lcm_util.udelay)
		lcm_util.udelay(us);
}

static void lcm_mdelay(unsigned int ms)
{
	if (lcm_util.mdelay)
		lcm_util.mdelay(ms);
}

#pragma pop_macro("udelay")
#pragma pop_macro("mdelay")

#define UDELAY(n)  lcm_udelay(n)
#define MDELAY(n)  lcm_mdelay(n)

static inline void mt8193_write(u16 addr, u32 data)
{
	if (MT8193_REG_WRITE(addr, data) != 0)
		pr_err("MT8193 write 0x%04x=0x%08x failed\n", addr, data);
}

static inline u32 mt8193_read(u16 addr)
{
	u32 val = 0;

	if (MT8193_REG_READ(addr, &val) != 0) {
		pr_err("MT8193 read 0x%04x failed\n", addr);
		return 0;
	}
	return val;
}

/* read-modify-write helper matching the stock bic/orr idiom */
static inline void mt8193_rmw(u16 addr, u32 clear_mask, u32 set_mask)
{
	u32 v = mt8193_read(addr);

	v &= ~clear_mask;
	v |= set_mask;
	mt8193_write(addr, v);
}

static void lcm_set_gpio_output(unsigned int gpio, unsigned int output)
{
	if (gpio == 0xFFFFFFFF)
		return;

	mt_set_gpio_mode(gpio, GPIO_MODE_00);
	mt_set_gpio_dir(gpio, GPIO_DIR_OUT);
	mt_set_gpio_out(gpio, output ? GPIO_OUT_ONE : GPIO_OUT_ZERO);
}

/* ------------------------------------------------------------------------ */
/* MT8193 clock generator setup                                             */
/* ------------------------------------------------------------------------ */

static void lcm_mt8193_set_ckgen(void)
{
	u32 v;

	/* PLL1: keep the stock divider/monitor settings */
	v = mt8193_read(REG_PLL_GPANACFG0);
	v &= ~(0x7c000000);
	v |= (RG_PLL1_FBDIV | RG_PLL1_PREDIV | RG_PLL1_RST_DLY |
	      RG_PLL1_LF | RG_PLL1_MONCKEN | RG_PLL1_VODEN | RG_NFIPLL_EN);
	mt8193_write(REG_PLL_GPANACFG0, v);

	/* 0x134c: set the panel pixel-clock divider field */
	v = mt8193_read(REG_134C);
	v &= ~(0x7c000000);
	v |= 0x4d300982;
	mt8193_write(REG_134C, v);

	/* 0x1254: LVDS PLL post-divider */
	v = mt8193_read(0x1254);
	v &= ~(0xf);
	v |= 0x104;
	mt8193_write(0x1254, v);
}

/* ------------------------------------------------------------------------ */
/* LVDS transmitter setup                                                   */
/* ------------------------------------------------------------------------ */

static void lcm_mt8193_set_lvds(void)
{
	/*
	 * Horizontal / vertical total and start/end windows, VESA 8-bit.
	 * V_TOTAL = 800 + 1 + 23 + 1  = 825
	 * H_TOTAL = 1280 + 5 + 120 + 20 = 1425
	 * H_START = 5 + 120 = 125
	 * V_START = 1 + 23  = 24
	 * H_DELAY = H_TOTAL - V_DELAY(2) = 1423
	 */
	mt8193_write(0x1318, 0x32215000);
	mt8193_write(0x131c, 0x000410d0);
	UDELAY(DELAY_CK_STABLE_US);
	mt8193_write(0x131c, 0x000410c0);

	/* enable the LVDS PLL output */
	mt8193_rmw(0x134c, 0, 0x80000000);
	UDELAY(DELAY_CK_STABLE_US);

	/* clear the LVDS reset / sync bits before programming the timing */
	mt8193_rmw(0x1318, 0x8800, 0);
	UDELAY(DELAY_CK_STABLE_US);

	/* deassert the LVDS core reset */
	{
		u32 v = mt8193_read(0x1320);
		mt8193_write(0x1320, v & ~0x400);
		UDELAY(DELAY_CK_STABLE_US);
		mt8193_write(0x1320, (v & ~0x800000) & ~0x400);
		UDELAY(DELAY_CK_STABLE_US);
	}
}

/* ------------------------------------------------------------------------ */
/* MT8193 init / suspend / resume                                           */
/* ------------------------------------------------------------------------ */

static void lcm_mt8193_init_seq(void)
{
	/* I2C / DDC bus pull-ups */
	mt8193_write(REG_122C, 0x0a);
	mt8193_write(REG_1230, 0x0a);

	/* clock gating: bring the bridge out of reset */
	mt8193_write(REG_110C, 0x07);
	UDELAY(DELAY_CK_STABLE_US);
	mt8193_write(REG_1108, 0x01);
	UDELAY(DELAY_CK_STABLE_US);
	mt8193_write(REG_110C, 0x06);
	UDELAY(DELAY_CK_STABLE_US);
	mt8193_write(REG_110C, 0x02);
	UDELAY(DELAY_SEQ_SHORT_US);

	/* release LVDS block reset */
	mt8193_write(REG_044C, 0x01);
	UDELAY(DELAY_CK_STABLE_US);

	/* PLL + LVDS programming */
	lcm_mt8193_set_ckgen();
	lcm_mt8193_set_lvds();

	/* LVDS channel / data-format configuration */
	mt8193_write(REG_045C, 0x07);
	mt8193_write(REG_0400, 0x00);
	mt8193_write(REG_0408, 0x04000000);
	mt8193_write(REG_041C, 0x00104000);
	mt8193_write(REG_0424, 0x03390591);
	mt8193_write(REG_0428, 0x00010005);
	mt8193_write(REG_0430, 0x007d057c);
	mt8193_write(REG_0434, 0x00180337);
	mt8193_write(REG_0438, 0x00180337);
	mt8193_write(REG_0420, 0x0002058f);
	mt8193_write(REG_0454, 0x01);
	mt8193_write(REG_0458, 0x02);
	mt8193_write(REG_0400, 0x8000);

	/* DSI/LVDS output enable block */
	mt8193_write(REG_0820, 0x07);
	mt8193_write(REG_0818, 0x00);
	mt8193_write(REG_0820, 0x07);
	mt8193_write(REG_081C, 0x80000000);
	mt8193_write(REG_082C, 0x03);

	/* pixel clock divider */
	mt8193_rmw(REG_1310, 0xfa000000, 0);
	UDELAY(DELAY_CK_STABLE_US);
	mt8193_write(REG_1320, 0x00000300);
	mt8193_write(REG_1310, 0x00c7e000);
	mt8193_write(REG_1314, 0x00);
	MDELAY(DELAY_SEQ_MID_US / 5);   /* stock: 0x0a then 0x01 (10us + 1us) */
	UDELAY(1);

	mt8193_write(REG_0818, 0x80000007);
	mt8193_write(REG_0404, 0x000a0040);
	UDELAY(DELAY_CK_STABLE_US);
	mt8193_write(REG_0404, 0x00020040);
	MDELAY(DELAY_SEQ_MID_US);

	/* panel power / backlight on */
	lcm_set_gpio_output(GPIO_LCD_BL_EN, 1);
}

static void lcm_mt8193_suspend_seq(void)
{
	/* backlight off first */
	lcm_set_gpio_output(GPIO_LCD_BL_EN, 0);

	/* mask the LVDS clock */
	mt8193_rmw(REG_1310, 0, 0xfa000000);
	UDELAY(DELAY_CK_STABLE_US);

	mt8193_write(REG_0818, 0x00);
	mt8193_write(REG_0820, 0x00);
	mt8193_write(REG_0400, 0x00);
	mt8193_write(REG_045C, 0x00);

	/* re-assert the LVDS core reset */
	{
		u32 v = mt8193_read(REG_1320) | 0x800000;
		mt8193_write(REG_1320, v);
		UDELAY(DELAY_CK_STABLE_US);
		mt8193_write(REG_1320, v | 0x400);
		UDELAY(DELAY_CK_STABLE_US);
	}
	mt8193_rmw(REG_1318, 0, 0x8800);
	UDELAY(DELAY_CK_STABLE_US);
	mt8193_rmw(REG_134C, 0x80000000, 0);
	UDELAY(DELAY_CK_STABLE_US);

	/* release LVDS block reset, gate the bridge clocks */
	mt8193_write(REG_044C, 0x00);
	mt8193_write(REG_110C, 0x06);
	UDELAY(DELAY_CK_STABLE_US);
	mt8193_write(REG_110C, 0x07);
	UDELAY(DELAY_CK_STABLE_US);
	mt8193_write(REG_1108, 0x00);
	UDELAY(DELAY_CK_STABLE_US);
	mt8193_write(REG_110C, 0x05);
	MDELAY(DELAY_SEQ_MID_US);
}

/* ------------------------------------------------------------------------ */
/* LCM driver callbacks                                                     */
/* ------------------------------------------------------------------------ */

static void lcm_set_util_funcs(const LCM_UTIL_FUNCS *util)
{
	memcpy(&lcm_util, util, sizeof(LCM_UTIL_FUNCS));
}

static void lcm_get_params(LCM_PARAMS *params)
{
	memset(params, 0, sizeof(LCM_PARAMS));

	params->type          = LCM_TYPE_DPI;
	params->ctrl          = LCM_CTRL_SERIAL_DBI;
	params->lcm_if        = LCM_INTERFACE_DSI0;
	params->width         = FRAME_WIDTH;
	params->height        = FRAME_HEIGHT;
	params->io_select_mode = 0;

	params->physical_width  = PANEL_PHYS_WIDTH;
	params->physical_height = PANEL_PHYS_HEIGHT;

	/* DPI / RGB interface */
	params->dpi.mipi_pll_clk_ref   = PANEL_PLL_CLK_REF;
	params->dpi.mipi_pll_clk_div1  = 0;
	params->dpi.mipi_pll_clk_div2  = 0;
	params->dpi.dpi_clk_div        = PANEL_DPI_CLK_DIV;
	params->dpi.dpi_clk_duty       = PANEL_DPI_CLK_DUTY;

	params->dpi.clk_pol   = LCM_POLARITY_RISING;
	params->dpi.de_pol    = LCM_POLARITY_RISING;
	params->dpi.vsync_pol = LCM_POLARITY_FALLING;
	params->dpi.hsync_pol = LCM_POLARITY_FALLING;

	params->dpi.hsync_pulse_width = HSYNC_PULSE_WIDTH;
	params->dpi.hsync_back_porch  = HSYNC_BACK_PORCH;
	params->dpi.hsync_front_porch = HSYNC_FRONT_PORCH;
	params->dpi.vsync_pulse_width = VSYNC_PULSE_WIDTH;
	params->dpi.vsync_back_porch  = VSYNC_BACK_PORCH;
	params->dpi.vsync_front_porch = VSYNC_FRONT_PORCH;

	params->dpi.format           = LCM_DPI_FORMAT_RGB888;
	params->dpi.rgb_order        = LCM_COLOR_ORDER_RGB;
	params->dpi.is_serial_output = 0;
	params->dpi.i2x_en           = 1;
	params->dpi.intermediat_buffer_num = 0;
	params->dpi.io_driving_current = LCM_DRIVING_CURRENT_4MA;

	/* LVDS is driven by the MT8193, so the SoC side is plain RGB/DPI */
	params->dpi.lvds_tx_en = 0;
}

static void lcm_init(void)
{
	lcm_set_gpio_output(GPIO_LCD_BL_EN, 0);
	MDELAY(10);

	lcm_mt8193_init_seq();

	pr_info("mr906_hd_boe_lvds_mt8193 init done\n");
}

static void lcm_suspend(void)
{
	lcm_mt8193_suspend_seq();
	pr_info("mr906_hd_boe_lvds_mt8193 suspended\n");
}

static void lcm_resume(void)
{
	lcm_mt8193_init_seq();
	pr_info("mr906_hd_boe_lvds_mt8193 resumed\n");
}

static void lcm_update(unsigned int x, unsigned int y,
		       unsigned int width, unsigned int height)
{
	/* DPI panel: the display controller pushes pixels, nothing to do */
}

static unsigned int lcm_compare_id(void)
{
	/* Single panel variant: always match */
	return 1;
}

/* ------------------------------------------------------------------------ */
/* Driver registration                                                      */
/* ------------------------------------------------------------------------ */

LCM_DRIVER mr906_hd_boe_lvds_mt8193_lcm_drv = {
	.name           = "mr906_hd_boe_lvds_mt8193",
	.set_util_funcs = lcm_set_util_funcs,
	.get_params     = lcm_get_params,
	.init           = lcm_init,
	.suspend        = lcm_suspend,
	.resume         = lcm_resume,
	.compare_id     = lcm_compare_id,
	.update         = lcm_update,
};
