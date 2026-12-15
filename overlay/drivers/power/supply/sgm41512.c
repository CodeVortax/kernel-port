// SPDX-License-Identifier: GPL-2.0
/*
 * Minimal SGM41512 I2C battery charger driver for the Realme C51.
 *
 * The stock Android kernel uses the large OPLUS charger stack on top of this
 * chip, which is not portable to mainline 7.1.  This driver intentionally
 * keeps only the safe autonomous-charge path: configure the input current,
 * charge current, termination current and charge voltage once, then expose
 * the charger status through the standard power_supply class.  The fuel gauge
 * remains the SC27xx FGU driver.
 *
 * The stock board uses the SGM41512 at I2C address 0x6b on I2C2, with the
 * interrupt on AP GPIO 133.  Charging is enabled only when the chip reports
 * a valid VBUS and power-good state.
 */

#include <linux/delay.h>
#include <linux/i2c.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/power_supply.h>
#include <linux/workqueue.h>

#define SGM41512_REG_00			0x00
#define SGM41512_REG_01			0x01
#define SGM41512_REG_02			0x02
#define SGM41512_REG_03			0x03
#define SGM41512_REG_04			0x04
#define SGM41512_REG_05			0x05
#define SGM41512_REG_06			0x06
#define SGM41512_REG_07			0x07
#define SGM41512_REG_08			0x08
#define SGM41512_REG_09			0x09
#define SGM41512_REG_0A			0x0a
#define SGM41512_REG_0B			0x0b

#define REG00_ENHIZ_MASK		BIT(7)
#define REG00_IINLIM_MASK		GENMASK(4, 0)

#define REG01_WDT_RESET_MASK		BIT(6)
#define REG01_OTG_CONFIG_MASK		BIT(5)
#define REG01_CHG_CONFIG_MASK		BIT(4)

#define REG02_ICHG_MASK			GENMASK(5, 0)

#define REG03_IPRECHG_MASK		GENMASK(7, 4)
#define REG03_ITERM_MASK		GENMASK(3, 0)

#define REG04_VREG_MASK			GENMASK(7, 3)
#define REG04_VRECHG_MASK		BIT(0)

#define REG05_EN_TERM_MASK		BIT(7)
#define REG05_WDT_MASK			GENMASK(5, 4)
#define REG05_EN_TIMER_MASK		BIT(3)
#define REG05_CHG_TIMER_MASK		BIT(2)

#define REG08_VBUS_STAT_MASK		GENMASK(7, 5)
#define REG08_CHRG_STAT_MASK		GENMASK(4, 3)
#define REG08_PG_STAT_MASK		BIT(2)

#define REG08_VBUS_NONE			0
#define REG08_VBUS_SDP			1
#define REG08_VBUS_CDP			2
#define REG08_VBUS_DCP			3
#define REG08_VBUS_MAX			7

#define REG08_CHRG_IDLE			0
#define REG08_CHRG_PRECHARGE		1
#define REG08_CHRG_FAST			2
#define REG08_CHRG_DONE			3

#define REG09_FAULT_WDT			BIT(7)
#define REG09_FAULT_BOOST		BIT(6)
#define REG09_FAULT_CHRG_MASK		GENMASK(5, 4)
#define REG09_FAULT_BAT			BIT(3)
#define REG09_FAULT_NTC_MASK		GENMASK(2, 0)

#define SGM41512_IIN_OFFSET_MA		100
#define SGM41512_IIN_STEP_MA		100
#define SGM41512_IIN_MIN_MA		100
#define SGM41512_IIN_MAX_MA		3200

#define SGM41512_ICHG_STEP_MA		60
#define SGM41512_ICHG_MIN_MA		0
#define SGM41512_ICHG_MAX_MA		3000

#define SGM41512_ITERM_OFFSET_MA	60
#define SGM41512_ITERM_STEP_MA		60
#define SGM41512_ITERM_MIN_MA		60
#define SGM41512_ITERM_MAX_MA		960

#define SGM41512_VREG_OFFSET_MV		3848
#define SGM41512_VREG_STEP_MV		32
#define SGM41512_VREG_MIN_MV		3848
#define SGM41512_VREG_MAX_MV		4616

#define SGM41512_DEFAULT_IIN_MA		500
#define SGM41512_DEFAULT_ICHG_MA	1000000
#define SGM41512_DEFAULT_ITERM_MA	120000
#define SGM41512_DEFAULT_VREG_UV	4200000

#define SGM41512_POLL_MS		5000

struct sgm41512 {
	struct i2c_client *client;
	struct device *dev;
	struct power_supply *psy;
	struct mutex lock;
	struct delayed_work poll_work;
	int irq;
	u32 input_current_ua;
	u32 charge_current_ua;
	u32 charge_voltage_uv;
	u32 term_current_ua;
	bool online;
	bool charging;
	bool full;
	bool fault;
};

static int sgm41512_read(struct sgm41512 *sgm, u8 reg, u8 *val)
{
	int ret;

	ret = i2c_smbus_read_byte_data(sgm->client, reg);
	if (ret < 0)
		return ret;

	*val = ret;
	return 0;
}

static int sgm41512_write(struct sgm41512 *sgm, u8 reg, u8 val)
{
	return i2c_smbus_write_byte_data(sgm->client, reg, val);
}

static int sgm41512_update_bits(struct sgm41512 *sgm, u8 reg, u8 mask, u8 val)
{
	u8 old;
	int ret;

	ret = sgm41512_read(sgm, reg, &old);
	if (ret)
		return ret;

	old &= ~mask;
	old |= val & mask;
	return sgm41512_write(sgm, reg, old);
}

static int sgm41512_set_input_current(struct sgm41512 *sgm, u32 ua)
{
	u32 ma = DIV_ROUND_CLOSEST(ua, 1000);
	u8 val;

	ma = clamp(ma, SGM41512_IIN_MIN_MA, SGM41512_IIN_MAX_MA);
	val = (ma - SGM41512_IIN_OFFSET_MA) / SGM41512_IIN_STEP_MA;
	return sgm41512_update_bits(sgm, SGM41512_REG_00,
				    REG00_IINLIM_MASK, val);
}

static int sgm41512_set_charge_current(struct sgm41512 *sgm, u32 ua)
{
	u32 ma = DIV_ROUND_CLOSEST(ua, 1000);
	u8 val;

	ma = clamp(ma, SGM41512_ICHG_MIN_MA, SGM41512_ICHG_MAX_MA);
	val = DIV_ROUND_CLOSEST(ma, SGM41512_ICHG_STEP_MA);
	return sgm41512_update_bits(sgm, SGM41512_REG_02,
				    REG02_ICHG_MASK, val);
}

static int sgm41512_set_term_current(struct sgm41512 *sgm, u32 ua)
{
	u32 ma = DIV_ROUND_CLOSEST(ua, 1000);
	u8 val;

	ma = clamp(ma, SGM41512_ITERM_MIN_MA, SGM41512_ITERM_MAX_MA);
	val = DIV_ROUND_CLOSEST(ma - SGM41512_ITERM_OFFSET_MA,
				SGM41512_ITERM_STEP_MA);
	return sgm41512_update_bits(sgm, SGM41512_REG_03,
				    REG03_ITERM_MASK, val);
}

static int sgm41512_set_charge_voltage(struct sgm41512 *sgm, u32 uv)
{
	u32 mv = DIV_ROUND_CLOSEST(uv, 1000);
	u8 val;

	mv = clamp(mv, SGM41512_VREG_MIN_MV, SGM41512_VREG_MAX_MV);
	val = (mv - SGM41512_VREG_OFFSET_MV) / SGM41512_VREG_STEP_MV;
	return sgm41512_update_bits(sgm, SGM41512_REG_04,
				    REG04_VREG_MASK, val << 3);
}

static int sgm41512_hw_init(struct sgm41512 *sgm)
{
	int ret;

	/* Keep the watchdog disabled: no OPLUS charger service exists. */
	ret = sgm41512_update_bits(sgm, SGM41512_REG_05, REG05_WDT_MASK, 0);
	if (ret)
		return ret;

	/* Disable charging while programming the limits. */
	ret = sgm41512_update_bits(sgm, SGM41512_REG_01, REG01_CHG_CONFIG_MASK, 0);
	if (ret)
		return ret;

	ret = sgm41512_set_input_current(sgm, sgm->input_current_ua);
	if (ret)
		return ret;

	ret = sgm41512_set_charge_current(sgm, sgm->charge_current_ua);
	if (ret)
		return ret;

	ret = sgm41512_set_term_current(sgm, sgm->term_current_ua);
	if (ret)
		return ret;

	ret = sgm41512_set_charge_voltage(sgm, sgm->charge_voltage_uv);
	if (ret)
		return ret;

	/* Termination on; safety timer off; JEITA default. */
	ret = sgm41512_update_bits(sgm, SGM41512_REG_05,
				   REG05_EN_TERM_MASK | REG05_EN_TIMER_MASK |
				   REG05_CHG_TIMER_MASK,
				   REG05_EN_TERM_MASK);
	if (ret)
		return ret;

	/* Leave high-impedance mode and enable the charger. */
	ret = sgm41512_update_bits(sgm, SGM41512_REG_00, REG00_ENHIZ_MASK, 0);
	if (ret)
		return ret;

	return sgm41512_update_bits(sgm, SGM41512_REG_01,
				    REG01_CHG_CONFIG_MASK,
				    REG01_CHG_CONFIG_MASK);
}

static void sgm41512_read_status(struct sgm41512 *sgm)
{
	u8 reg08 = 0, reg09 = 0;
	u8 vbus, chrg;
	bool online = false, charging = false, full = false, fault = false;

	if (!sgm41512_read(sgm, SGM41512_REG_08, &reg08)) {
		vbus = (reg08 & REG08_VBUS_STAT_MASK) >> 5;
		chrg = (reg08 & REG08_CHRG_STAT_MASK) >> 3;
		online = vbus != REG08_VBUS_NONE &&
			 (reg08 & REG08_PG_STAT_MASK);
		charging = online && (chrg == REG08_CHRG_PRECHARGE ||
				      chrg == REG08_CHRG_FAST);
		full = chrg == REG08_CHRG_DONE;
	}

	if (!sgm41512_read(sgm, SGM41512_REG_09, &reg09))
		fault = !!(reg09 & (REG09_FAULT_WDT | REG09_FAULT_BOOST |
				    REG09_FAULT_CHRG_MASK | REG09_FAULT_BAT |
				    REG09_FAULT_NTC_MASK));

	sgm->online = online;
	sgm->charging = charging;
	sgm->full = full;
	sgm->fault = fault;
}

static void sgm41512_poll_work(struct work_struct *work)
{
	struct sgm41512 *sgm = container_of(to_delayed_work(work),
					    struct sgm41512, poll_work);

	mutex_lock(&sgm->lock);
	sgm41512_read_status(sgm);
	mutex_unlock(&sgm->lock);

	power_supply_changed(sgm->psy);
	schedule_delayed_work(&sgm->poll_work,
			      msecs_to_jiffies(SGM41512_POLL_MS));
}

static irqreturn_t sgm41512_irq(int irq, void *data)
{
	struct sgm41512 *sgm = data;

	mod_delayed_work(system_wq, &sgm->poll_work, 0);
	return IRQ_HANDLED;
}

static int sgm41512_get_property(struct power_supply *psy,
				 enum power_supply_property psp,
				 union power_supply_propval *val)
{
	struct sgm41512 *sgm = power_supply_get_drvdata(psy);

	mutex_lock(&sgm->lock);
	sgm41512_read_status(sgm);

	switch (psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		val->intval = sgm->online;
		break;
	case POWER_SUPPLY_PROP_STATUS:
		if (!sgm->online)
			val->intval = POWER_SUPPLY_STATUS_DISCHARGING;
		else if (sgm->full)
			val->intval = POWER_SUPPLY_STATUS_FULL;
		else if (sgm->charging)
			val->intval = POWER_SUPPLY_STATUS_CHARGING;
		else
			val->intval = POWER_SUPPLY_STATUS_NOT_CHARGING;
		break;
	case POWER_SUPPLY_PROP_CHARGE_TYPE:
		if (!sgm->online)
			val->intval = POWER_SUPPLY_CHARGE_TYPE_NONE;
		else
			val->intval = POWER_SUPPLY_CHARGE_TYPE_FAST;
		break;
	case POWER_SUPPLY_PROP_HEALTH:
		val->intval = sgm->fault ? POWER_SUPPLY_HEALTH_UNSPEC_FAILURE :
					   POWER_SUPPLY_HEALTH_GOOD;
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
		val->intval = sgm->charge_current_ua;
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
		val->intval = sgm->charge_voltage_uv;
		break;
	case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
		val->intval = sgm->input_current_ua;
		break;
	default:
		mutex_unlock(&sgm->lock);
		return -EINVAL;
	}

	mutex_unlock(&sgm->lock);
	return 0;
}

static int sgm41512_set_property(struct power_supply *psy,
				 enum power_supply_property psp,
				 const union power_supply_propval *val)
{
	struct sgm41512 *sgm = power_supply_get_drvdata(psy);
	int ret = 0;

	mutex_lock(&sgm->lock);

	switch (psp) {
	case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
		sgm->input_current_ua = val->intval;
		ret = sgm41512_set_input_current(sgm, val->intval);
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
		sgm->charge_current_ua = val->intval;
		ret = sgm41512_set_charge_current(sgm, val->intval);
		break;
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
		sgm->charge_voltage_uv = val->intval;
		ret = sgm41512_set_charge_voltage(sgm, val->intval);
		break;
	default:
		ret = -EINVAL;
		break;
	}

	mutex_unlock(&sgm->lock);
	return ret;
}

static int sgm41512_property_is_writeable(struct power_supply *psy,
					  enum power_supply_property psp)
{
	switch (psp) {
	case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT:
	case POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE:
		return 1;
	default:
		return 0;
	}
}

static enum power_supply_property sgm41512_props[] = {
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_STATUS,
	POWER_SUPPLY_PROP_CHARGE_TYPE,
	POWER_SUPPLY_PROP_HEALTH,
	POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT,
	POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE,
	POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT,
};

static const struct power_supply_desc sgm41512_desc = {
	.name = "sgm41512-charger",
	.type = POWER_SUPPLY_TYPE_USB,
	.properties = sgm41512_props,
	.num_properties = ARRAY_SIZE(sgm41512_props),
	.get_property = sgm41512_get_property,
	.set_property = sgm41512_set_property,
	.property_is_writeable = sgm41512_property_is_writeable,
};

static int sgm41512_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct power_supply_config psy_cfg = {};
	struct sgm41512 *sgm;
	int ret;

	sgm = devm_kzalloc(dev, sizeof(*sgm), GFP_KERNEL);
	if (!sgm)
		return -ENOMEM;

	sgm->client = client;
	sgm->dev = dev;
	mutex_init(&sgm->lock);
	i2c_set_clientdata(client, sgm);

	sgm->input_current_ua = SGM41512_DEFAULT_IIN_MA * 1000;
	sgm->charge_current_ua = SGM41512_DEFAULT_ICHG_MA;
	sgm->term_current_ua = SGM41512_DEFAULT_ITERM_MA;
	sgm->charge_voltage_uv = SGM41512_DEFAULT_VREG_UV;

	of_property_read_u32(dev->of_node, "sgm,input-current-microamp",
			     &sgm->input_current_ua);
	of_property_read_u32(dev->of_node, "sgm,charge-current-microamp",
			     &sgm->charge_current_ua);
	of_property_read_u32(dev->of_node, "sgm,termination-current-microamp",
			     &sgm->term_current_ua);
	of_property_read_u32(dev->of_node, "sgm,charge-voltage-microvolt",
			     &sgm->charge_voltage_uv);

	ret = sgm41512_hw_init(sgm);
	if (ret) {
		dev_err(dev, "failed to initialise SGM41512: %d\n", ret);
		return ret;
	}

	psy_cfg.drv_data = sgm;
	psy_cfg.fwnode = dev_fwnode(dev);
	sgm->psy = devm_power_supply_register(dev, &sgm41512_desc, &psy_cfg);
	if (IS_ERR(sgm->psy))
		return dev_err_probe(dev, PTR_ERR(sgm->psy),
				     "failed to register power supply\n");

	INIT_DELAYED_WORK(&sgm->poll_work, sgm41512_poll_work);
	sgm41512_read_status(sgm);

	if (client->irq > 0) {
		ret = devm_request_threaded_irq(dev, client->irq, NULL,
						sgm41512_irq,
						IRQF_ONESHOT | IRQF_TRIGGER_FALLING,
						"sgm41512", sgm);
		if (ret)
			dev_warn(dev, "IRQ %d unavailable, polling only: %d\n",
				 client->irq, ret);
	}

	schedule_delayed_work(&sgm->poll_work,
			      msecs_to_jiffies(SGM41512_POLL_MS));
	dev_info(dev, "SGM41512 charger ready, %u uA in, %u uA charge, %u uV\n",
		 sgm->input_current_ua, sgm->charge_current_ua,
		 sgm->charge_voltage_uv);

	return 0;
}

static void sgm41512_remove(struct i2c_client *client)
{
	struct sgm41512 *sgm = i2c_get_clientdata(client);

	cancel_delayed_work_sync(&sgm->poll_work);
	mutex_destroy(&sgm->lock);
}

static const struct of_device_id sgm41512_of_match[] = {
	{ .compatible = "sgm,sgm41512" },
	{ .compatible = "oplus,sgm41512" },
	{ }
};
MODULE_DEVICE_TABLE(of, sgm41512_of_match);

static const struct i2c_device_id sgm41512_id[] = {
	{ "sgm41512", 0 },
	{ }
};
MODULE_DEVICE_TABLE(i2c, sgm41512_id);

static struct i2c_driver sgm41512_driver = {
	.driver = {
		.name = "sgm41512-charger",
		.of_match_table = sgm41512_of_match,
	},
	.probe = sgm41512_probe,
	.remove = sgm41512_remove,
	.id_table = sgm41512_id,
};
module_i2c_driver(sgm41512_driver);

MODULE_AUTHOR("kernel-port");
MODULE_DESCRIPTION("Minimal SGM41512 charger driver for the Realme C51");
MODULE_LICENSE("GPL");
