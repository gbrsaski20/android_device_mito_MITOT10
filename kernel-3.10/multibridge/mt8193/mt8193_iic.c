/*
 * MT8193 I2C bridge driver - MITO T10 (MT6582)
 *
 * The MT8193 is a MediaTek display bridge that converts the SoC's parallel
 * RGB/DPI output into LVDS for the 1280x800 panel on the MITO T10.
 * It is controlled over I2C (slave address 0x3A, 7-bit).
 *
 * Ported from the 3.4.67 MTK ALPS multibridge driver to 3.10.57.
 * The register accessors (mt8193_i2c_read / mt8193_i2c_write) keep the same
 * signature and semantics so the LCM driver can be used unchanged.
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/delay.h>

#define MT8193_DEVICE_NAME        "mtk-multibridge"
#define MT8193_I2C_SLAVE_ADDR     0x3A
#define MT8193_MAX_TRANSACTION    8

static struct i2c_client *mt8193_i2c_client;

static const struct i2c_device_id mt8193_i2c_id[] = {
	{ MT8193_DEVICE_NAME, 0 },
	{ }
};
MODULE_DEVICE_TABLE(i2c, mt8193_i2c_id);

/* ------------------------------------------------------------------------ */
/* Register access                                                          */
/* ------------------------------------------------------------------------ */

/*
 * Addresses with the high byte >= 0x80 use "fast mode": a single address byte
 * followed by four data bytes.  Everything else uses a 16-bit address.
 */
static inline bool mt8193_fast_mode(u16 addr)
{
	return ((addr >> 8) & 0xFF) >= 0x80;
}

int mt8193_i2c_read(u16 addr, u32 *data)
{
	u8 rxbuf[MT8193_MAX_TRANSACTION] = {0};
	struct i2c_client *client = mt8193_i2c_client;
	u8 len;
	int ret;

	if (!client || !data)
		return -ENODEV;

	if (mt8193_fast_mode(addr)) {
		rxbuf[0] = (addr >> 8) & 0xFF;
		len = 1;
	} else {
		rxbuf[0] = (addr >> 8) & 0xFF;
		rxbuf[1] = addr & 0xFF;
		len = 2;
	}

	client->addr = (client->addr & I2C_MASK_FLAG);
	client->timing = 400;
	client->ext_flag = I2C_WR_FLAG;

	ret = i2c_master_send(client, (const char *)rxbuf, (4 << 8) | len);
	if (ret < 0) {
		pr_err("%s: read 0x%04x failed (%d)\n", __func__, addr, ret);
		return -EFAULT;
	}

	/* MT8193 returns the 32-bit value little-endian */
	*data = (rxbuf[3] << 24) | (rxbuf[2] << 16) | (rxbuf[1] << 8) | rxbuf[0];
	return 0;
}
EXPORT_SYMBOL_GPL(mt8193_i2c_read);

int mt8193_i2c_write(u16 addr, u32 data)
{
	u8 buf[MT8193_MAX_TRANSACTION];
	struct i2c_client *client = mt8193_i2c_client;
	struct i2c_msg msg;
	int ret;

	if (!client)
		return -ENODEV;

	if (mt8193_fast_mode(addr)) {
		buf[0] = (addr >> 8) & 0xFF;
		buf[1] = (data >> 24) & 0xFF;
		buf[2] = (data >> 16) & 0xFF;
		buf[3] = (data >> 8) & 0xFF;
		buf[4] = data & 0xFF;
	} else {
		buf[0] = (addr >> 8) & 0xFF;
		buf[1] = addr & 0xFF;
		buf[2] = (data >> 24) & 0xFF;
		buf[3] = (data >> 16) & 0xFF;
		buf[4] = (data >> 8) & 0xFF;
		buf[5] = data & 0xFF;
	}

	msg.addr   = client->addr & I2C_MASK_FLAG;
	msg.flags  = 0;
	msg.len    = mt8193_fast_mode(addr) ? 5 : 6;
	msg.buf    = buf;
	msg.timing = 400;

	ret = i2c_transfer(client->adapter, &msg, 1);
	if (ret < 0) {
		pr_err("%s: write 0x%04x=0x%08x failed (%d)\n",
		       __func__, addr, data, ret);
		return -EFAULT;
	}
	return 0;
}
EXPORT_SYMBOL_GPL(mt8193_i2c_write);

/* ------------------------------------------------------------------------ */
/* I2C driver                                                               */
/* ------------------------------------------------------------------------ */

static int mt8193_i2c_probe(struct i2c_client *client,
			    const struct i2c_device_id *id)
{
	client->timing = 400;
	mt8193_i2c_client = client;

	pr_info("%s: MT8193 bridge ready at 0x%02x\n", __func__, client->addr);
	return 0;
}

static int mt8193_i2c_remove(struct i2c_client *client)
{
	mt8193_i2c_client = NULL;
	return 0;
}

static struct i2c_driver mt8193_i2c_driver = {
	.probe    = mt8193_i2c_probe,
	.remove   = mt8193_i2c_remove,
	.driver   = { .name = MT8193_DEVICE_NAME },
	.id_table = mt8193_i2c_id,
};

/* ------------------------------------------------------------------------ */
/* Platform driver / board info                                             */
/* ------------------------------------------------------------------------ */

static struct i2c_board_info __initdata i2c_mt8193 = {
	I2C_BOARD_INFO(MT8193_DEVICE_NAME, (MT8193_I2C_SLAVE_ADDR >> 1)),
};

static int mt8193_probe(struct platform_device *pdev)
{
	if (i2c_add_driver(&mt8193_i2c_driver)) {
		pr_err("%s: unable to register MT8193 i2c driver\n", __func__);
		return -ENODEV;
	}
	return 0;
}

static int mt8193_remove(struct platform_device *pdev)
{
	i2c_del_driver(&mt8193_i2c_driver);
	return 0;
}

static struct platform_driver mt8193_mb_driver = {
	.probe  = mt8193_probe,
	.remove = mt8193_remove,
	.driver = { .name = "multibridge" },
};

static int __init mt8193_mb_init(void)
{
	i2c_register_board_info(0, &i2c_mt8193, 1);

	if (platform_driver_register(&mt8193_mb_driver)) {
		pr_err("%s: failed to register multibridge driver\n", __func__);
		return -ENODEV;
	}
	return 0;
}

static void __exit mt8193_mb_exit(void)
{
	platform_driver_unregister(&mt8193_mb_driver);
}

module_init(mt8193_mb_init);
module_exit(mt8193_mb_exit);

MODULE_AUTHOR("MediaTek Inc.");
MODULE_DESCRIPTION("MT8193 display bridge I2C driver");
MODULE_LICENSE("GPL");
