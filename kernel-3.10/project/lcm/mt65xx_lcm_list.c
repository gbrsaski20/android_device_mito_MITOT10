/*
 * MITO T10 (MT6582) LCM driver list
 *
 * The MITO T10 ships exactly one panel configuration:
 *   mr906 HD 1280x800 LVDS, driven through a MediaTek MT8193 bridge.
 *
 * The stock 3.4.67 kernel built a single-entry driver table with
 * lcm_count == 1 and the auto-detect config forced to "specified"
 * (0xc0a3a134 == 1), so there is no runtime panel detection to preserve.
 */

#include <lcm_drv.h>

#ifdef BUILD_LK
#include <platform/disp_drv_platform.h>
#else
#include <linux/delay.h>
#include <mach/mt_gpio.h>
#endif

extern LCM_DRIVER mr906_hd_boe_lvds_mt8193_lcm_drv;

LCM_DRIVER *lcm_driver_list[] = {
	&mr906_hd_boe_lvds_mt8193_lcm_drv,
};

unsigned int lcm_count = sizeof(lcm_driver_list) / sizeof(LCM_DRIVER *);

/*
 * Kept for API compatibility with the display driver, which calls this when
 * the LCM config is set to triple-ID mode.  The MITO T10 has no ID pins
 * wired, so always report the single supported panel.
 */
unsigned char which_lcd_module_triple(void)
{
	return 0;
}
