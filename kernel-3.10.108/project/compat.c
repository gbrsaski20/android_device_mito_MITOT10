/* Compatibility shims: symbols the 3.10.108 base expects but whose owners
 * lived in the 3.10.57 mach-mt6582 tree / ATAG parsing path. Values mirror
 * the 3.10.57 defaults; bootloader ATAG override is not available here. */
#include <linux/types.h>
#include "dct/dct/cust_eint.h"
#include <mach/mt_vibrator_cust.h>

#define DEF_EINT(name, num) \
    struct cust_eint name = { #name, num, 0, CUST_EINTF_TRIGGER_FALLING, CUST_EINT_DEBOUNCE_DISABLE }

DEF_EINT(cust_eint_touch_panel, 2);
DEF_EINT(cust_eint_als, 1);
DEF_EINT(cust_eint_chr_stat, 7);
DEF_EINT(cust_eint_gse_1, 0);
DEF_EINT(cust_eint_gse_2, 0);
DEF_EINT(cust_eint_accdet, 0);
DEF_EINT(cust_eint_mt6323_pmic, 0);

struct vibrator_cust_data vibrator_cust_data_fromtag = { false, 0 };
unsigned int g_para_version = 0;
