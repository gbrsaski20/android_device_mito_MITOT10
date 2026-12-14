#!/bin/sh
# Port the MT6582 GPIO-usage ATAG mechanism (present in 3.10.57, absent in the
# 3.10.108 giraffe base). MITO's cust_gpio_usage.h resolves pins through
# gpio_usage->*, supplied by the bootloader via ATAG_GPIO_USAGE_TAG.
# Idempotent: safe to re-run.
set -e
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cp "$HERE/gpio_usage_para.h" include/mach/gpio_usage_para.h

python3 - <<'PY'
p='arch/arm/include/uapi/asm/setup.h'
s=open(p).read()
if 'gpio_usage_para.h' not in s:
    old='#include <mach/mt_devinfo.h>'
    assert old in s, 'setup.h include anchor missing'
    s=s.replace(old, old+'\n#include <mach/gpio_usage_para.h>', 1)
if 'ATAG_GPIO_USAGE_TAG' not in s:
    anchor='struct tag {\n\tstruct tag_header hdr;'
    assert anchor in s, 'setup.h struct tag anchor missing'
    s=s.replace(anchor, '#define ATAG_GPIO_USAGE_TAG  (0x41000819)\n\n'+anchor, 1)
if 'gpio_usage_data;' not in s:
    old='\t\tmem_desc_t tee_reserved_mem;'
    assert old in s, 'setup.h union anchor missing'
    s=s.replace(old, old+'\n\t\tstruct _gpio_usage gpio_usage_data;', 1)
open(p,'w').write(s)

p='arch/arm/mach-mt6582/mt_devs.c'
s=open(p).read()
if 'struct _gpio_usage g_usage;' not in s:
    anchor='static int use_bl_fb = 0;'
    assert anchor in s, 'mt_devs.c global anchor missing'
    s=s.replace(anchor,
      'static struct _gpio_usage g_usage;\n'
      'struct _gpio_usage *gpio_usage = NULL;\n\n'+anchor, 1)
if 'parse_tag_gpio_use_data_fixup' not in s:
    fn='''static int __init parse_tag_gpio_use_data_fixup(const struct tag *tags)
{
  g_usage = tags->u.gpio_usage_data;
  gpio_usage = &g_usage;
  printk("gu map ver=%x start=%x end=%x\\n", gpio_usage->version,
         gpio_usage->als_eint_pin, gpio_usage->msdc1_dat3_m_msdc1_dat);
  return 0;
}

'''
    anchor='static int __init parse_tag_videofb_fixup(const struct tag *tags)'
    assert anchor in s, 'mt_devs.c parse function anchor missing'
    s=s.replace(anchor, fn+anchor, 1)
if 'tags->hdr.tag == ATAG_GPIO_USAGE_TAG' not in s:
    old='        }else if (tags->hdr.tag == ATAG_DEVINFO_DATA){'
    assert old in s, 'mt_devs.c tag loop anchor missing'
    s=s.replace(old,
      '        }\n        else if (tags->hdr.tag == ATAG_GPIO_USAGE_TAG) {\n'
      '            parse_tag_gpio_use_data_fixup(tags);\n'
      '        }'+old[9:], 1)
open(p,'w').write(s)
print('gpio ATAG patch applied (idempotent)')
PY
