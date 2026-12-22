// SPDX-License-Identifier: GPL-2.0-only
// WL2866D camera supplies. Register layout per GuidixX b19df8dc65fe,
// drivers/regulator/wl2866d-regulator.c. Only touch requested outputs.
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/regmap.h>
#include <linux/regulator/driver.h>

static const struct regulator_ops wl2866d_ops = {
	.enable = regulator_enable_regmap,
	.disable = regulator_disable_regmap,
	.is_enabled = regulator_is_enabled_regmap,
	.list_voltage = regulator_list_voltage_linear,
	.map_voltage = regulator_map_voltage_linear,
	.get_voltage_sel = regulator_get_voltage_sel_regmap,
	.set_voltage_sel = regulator_set_voltage_sel_regmap,
};

#define WL2866D_LDO(label, index, base, step, count) { \
	.name = label, .of_match = label, .regulators_node = "regulators", \
	.id = index, .type = REGULATOR_VOLTAGE, .owner = THIS_MODULE, \
	.ops = &wl2866d_ops, .min_uV = base, .uV_step = step, .n_voltages = count, \
	.vsel_reg = 0x03 + index, .vsel_mask = 0xff, \
	.enable_reg = 0x0e, .enable_mask = BIT(index), \
}

static const struct regulator_desc wl2866d_ldos[] = {
	WL2866D_LDO("dvdd1", 0,  600000,  6000, 151),
	WL2866D_LDO("dvdd2", 1,  600000,  6000, 151),
	WL2866D_LDO("avdd1", 2, 1200000, 12500, 145),
	WL2866D_LDO("avdd2", 3, 1200000, 12500, 145),
};

static void wl2866d_power_down(void *gpio)
{
	gpiod_set_value_cansleep(gpio, 0);
}

static int wl2866d_probe(struct i2c_client *client)
{
	static const struct regmap_config map = {
		.reg_bits = 8, .val_bits = 8, .max_register = 0x0f,
	};
	struct device *dev = &client->dev;
	struct regulator_config config = { .dev = dev };
	struct gpio_desc *enable;
	unsigned int i, code;
	int ret;

	config.regmap = devm_regmap_init_i2c(client, &map);
	if (IS_ERR(config.regmap))
		return PTR_ERR(config.regmap);
	enable = devm_gpiod_get(dev, "enable", GPIOD_OUT_HIGH);
	if (IS_ERR(enable))
		return dev_err_probe(dev, PTR_ERR(enable), "camera PMIC enable\n");
	ret = devm_add_action_or_reset(dev, wl2866d_power_down, enable);
	if (ret)
		return ret;
	usleep_range(2000, 3000);
	/* DVDD1 reset value is a sanity check, not a unique chip identifier. */
	ret = regmap_read(config.regmap, 0x03, &code);
	if (ret)
		return ret;
	if (code != 0x64 && code != 0x55)
		return -ENODEV;

	for (i = 0; i < ARRAY_SIZE(wl2866d_ldos); i++) {
		struct regulator_dev *rdev;

		rdev = devm_regulator_register(dev, &wl2866d_ldos[i], &config);
		if (IS_ERR(rdev))
			return dev_err_probe(dev, PTR_ERR(rdev), "register %s\n",
					     wl2866d_ldos[i].name);
	}
	return 0;
}

static const struct of_device_id wl2866d_match[] = {
	{ .compatible = "ovti,wl2866d" },
	{}
};
MODULE_DEVICE_TABLE(of, wl2866d_match);

static struct i2c_driver wl2866d_driver = {
	.driver = { .name = "wl2866d", .of_match_table = wl2866d_match },
	.probe = wl2866d_probe,
};
module_i2c_driver(wl2866d_driver);
MODULE_LICENSE("GPL");
