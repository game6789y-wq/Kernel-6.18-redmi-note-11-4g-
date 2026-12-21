// SPDX-License-Identifier: GPL-2.0-only
// Experimental input-only path for an already powered spes FT3418.
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/input/mt.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/pinctrl/consumer.h>
#include "spes-fts.h"

static int spes_read(struct i2c_client *c, u8 reg, u8 *buf, u16 len)
{
	struct i2c_msg msgs[] = {
		{ .addr = c->addr, .len = 1, .buf = &reg },
		{ .addr = c->addr, .flags = I2C_M_RD, .len = len, .buf = buf },
	};
	int ret = i2c_transfer(c->adapter, msgs, ARRAY_SIZE(msgs));

	return ret == 2 ? 0 : (ret < 0 ? ret : -EIO);
}

struct spes_touch {
	struct input_dev *input;
	bool active;
};

static int spes_read_frame(void *ctx, unsigned char *frame)
{
	return spes_read(ctx, 1, frame, SPES_FRAME);
}

static irqreturn_t spes_irq(int irq, void *data)
{
	struct i2c_client *c = data;
	struct spes_touch *touch = i2c_get_clientdata(c);
	struct input_dev *input = touch->input;
	struct spes_point points[SPES_SLOTS];
	int mask, i;

	/* IRQF_ONESHOT serializes samples and the active flag. */
	mask = spes_sample(c, spes_read_frame, touch->active, points);
	if (mask < 0)
		return IRQ_HANDLED;
	for (i = 0; i < SPES_SLOTS; i++) {
		if (!(mask & BIT(i)))
			continue;
		input_mt_slot(input, i);
		input_mt_report_slot_state(input, MT_TOOL_FINGER, true);
		input_report_abs(input, ABS_MT_POSITION_X, points[i].x);
		input_report_abs(input, ABS_MT_POSITION_Y, points[i].y);
	}
	input_mt_sync_frame(input);
	input_sync(input);
	touch->active = mask != 0;
	return IRQ_HANDLED;
}

static int spes_fts_probe(struct i2c_client *c)
{
	struct device *dev = &c->dev;
	struct input_dev *input;
	struct spes_touch *touch;
	struct gpio_desc *line;
	struct pinctrl *pins;
	int ret, irq;
	u8 high, low;

	if (!of_machine_is_compatible("xiaomi,spes") || c->addr != 0x38)
		return -ENODEV;
	if (!i2c_check_functionality(c->adapter, I2C_FUNC_I2C))
		return -EOPNOTSUPP;
	ret = spes_read(c, 0xa3, &high, 1);
	if (ret)
		return ret;
	ret = spes_read(c, 0x9f, &low, 1);
	if (ret)
		return ret;
	if (high != 0x54 || low != 0x52)
		return -ENODEV;
	pins = devm_pinctrl_get_select(dev, "pmx_ts_active");
	if (IS_ERR(pins))
		return PTR_ERR(pins);
	line = devm_gpiod_get(dev, "focaltech,irq", GPIOD_IN);
	if (IS_ERR(line))
		return PTR_ERR(line);
	irq = gpiod_to_irq(line);
	if (irq < 0)
		return irq;
	if (!gpiod_is_active_low(line))
		return -EINVAL;
	if (c->irq != irq)
		dev_warn(dev, "using FTS GPIO IRQ %d instead of DT interrupt %d\n", irq, c->irq);
	touch = devm_kzalloc(dev, sizeof(*touch), GFP_KERNEL);
	if (!touch)
		return -ENOMEM;
	input = devm_input_allocate_device(dev);
	if (!input)
		return -ENOMEM;
	input->name = "spes FT3418 diagnostic";
	input->id.bustype = BUS_I2C;
	input_set_abs_params(input, ABS_MT_POSITION_X, 0, 1079, 0, 0);
	input_set_abs_params(input, ABS_MT_POSITION_Y, 0, 2399, 0, 0);
	ret = input_mt_init_slots(input, SPES_SLOTS, INPUT_MT_DIRECT | INPUT_MT_DROP_UNUSED);
	if (ret)
		return ret;
	ret = input_register_device(input);
	if (ret)
		return ret;
	touch->input = input;
	i2c_set_clientdata(c, touch);
	return devm_request_threaded_irq(dev, irq, NULL, spes_irq,
			IRQF_TRIGGER_FALLING | IRQF_ONESHOT, "spes-fts", c);
}

static const struct of_device_id spes_ids[] = {
	{ .compatible = "focaltech,fts" }, {}
};
MODULE_DEVICE_TABLE(of, spes_ids);
static struct i2c_driver spes_driver = {
	.driver = { .name = "spes-fts", .of_match_table = spes_ids },
	.probe = spes_fts_probe,
};
module_i2c_driver(spes_driver);
MODULE_LICENSE("GPL");
