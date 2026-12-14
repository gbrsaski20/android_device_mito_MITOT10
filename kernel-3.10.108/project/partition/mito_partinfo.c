#include <partition_define.h>
#include <linux/types.h>

/* MITO T10 partition layout; MBR offset matches the stock boot flow. */
u64 MBR_START_ADDRESS_BYTE = 6144 * 1024;
