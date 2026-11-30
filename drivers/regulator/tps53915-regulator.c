/*
 * tps53915-regulator.c - Voltage and current regulation for the TPS53915
 *
 * Copyright (C) 2018 NOVATEK MICROELECTRONICS CORP.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#include <linux/module.h>
#include <linux/init.h>
#include <linux/i2c.h>
#include <linux/err.h>
#include <linux/platform_device.h>
#include <linux/regulator/driver.h>
#include <linux/io.h>
#include <linux/of.h>
#include <linux/regulator/of_regulator.h>
#include <linux/regulator/machine.h>
#include <linux/slab.h>

#define MARGIN_HIGH_EN    0xA8
#define MARGIN_LOW_EN     0x98

enum {
	TPS53915_HIGHEST_VOLTAGE = 0x0,
	TPS53915_1P_13V = TPS53915_HIGHEST_VOLTAGE, //1.13V
	TPS53915_1P_12V,                            //1.12V
	TPS53915_1P_11V,                            //1.11V
	TPS53915_1P_09V,                            //1.09V
	TPS53915_1P_08V,                            //1.08V
	TPS53915_1P_07V,                            //1.07V
	TPS53915_1P_06V,                            //1.06V
	TPS53915_1P_05V,                            //1.05V
	TPS53915_1P_04V,                            //1.04V
	TPS53915_1P_03V,                            //1.03V
	TPS53915_1P_02V,                            //1.02V
	TPS53915_1P_01V,                            //1.01V
	TPS53915_1P_00V,                            //1.00V
	TPS53915_0P_99V,                            //0.99V
	TPS53915_0P_98V,                            //0.98V
	TPS53915_0P_97V,                            //0.97V
	TPS53915_0P_96V,                            //0.96V
	TPS53915_0P_95V,                            //0.95V
	TPS53915_0P_94V,                            //0.94V
	TPS53915_0P_93V,                            //0.93V 
	TPS53915_0P_92V,                            //0.92V => 20
	TPS53915_0P_91V,                            //0.91V
	TPS53915_0P_90V,                            //0.90V
	TPS53915_0P_89V,                            //0.89V
	TPS53915_0P_88V,                            //0.88V
	TPS53915_0P_87V,                            //0.87V
	TPS53915_0P_86V,                            //0.86V
	TPS53915_0P_85V,                            //0.85V
	TPS53915_0P_84V,                            //0.84V
	TPS53915_0P_83V,                            //0.83V
	TPS53915_0P_82V,                            //0.82V
	TPS53915_0P_81V,                            //0.81V
	TPS53915_0P_80V,                            //0.80V
	TPS53915_0P_79V,                            //0.79V
	TPS53915_0P_78V,                            //0.78V
	TPS53915_0P_77V,                            //0.77V
	TPS53915_0P_76V,                            //0.76V
	TPS53915_0P_75V,                            //0.75V
	TPS53915_LOWEST_VOLTAGE = TPS53915_0P_75V,
	TPS53915_TOTAL_VOLTAGE_LEVEL,
	TPS53915_DEFAULT_VOLTAGE = TPS53915_0P_92V,
};

typedef struct {
	u32 adjust_cmd_value;
	u32 margin_cmd_value;
	int actual_voltage;
	int target_voltage;

} poweric_voltagetbl;

poweric_voltagetbl  voltage_table[TPS53915_TOTAL_VOLTAGE_LEVEL] = {
/*adj cmd(0xD4)  mgin cmd(0xD5) real vtg  desire vtg*/
	{0x1c,       0xC0,       1104700,    1130000},  //[00][1.13][v]
	{0x1b,       0xC0,       1097200,    1120000},  //[01][1.12][v]
	{0x1a,       0xB0,       1080000,    1100000},  //[02][1.11][v]
	{0x19,       0xB0,       1072500,    1090000},  //[03][1.09][v]
	{0x18,       0xB0,       1060500,    1080000},  //[04][1.08][v]
	{0x16,       0xB0,       1050100,    1070000},  //[05][1.07][v]
	{0x15,       0xB0,       1042600,    1060000},  //[06][1.06][v]
	{0x14,       0xB0,       1035400,    1050000},  //[07][1.05][v]
	{0x12,       0xB0,       1020100,    1040000},  //[08][1.04][v]
	{0x11,       0xB0,       1012600,    1030000},  //[09][1.03][v]
	{0x10,       0xB0,       1005100,    1020000},  //[10][1.02][v]
	{0x1c,       0x10,        996500,    1010000},  //[11][1.01][v]
	{0x1b,       0x0B,        980900,    1000000},  //[12][1.00][v]
	{0x1a,       0x0a,        974200,     990000},  //[13][0.99][v]
	{0x18,       0x08,        960800,     980000},  //[14][0.98][v]
	{0x17,       0x07,        954000,     970000},  //[15][0.97][v]
	{0x15,       0x05,        940500,     960000},  //[16][0.96][v]
	{0x14,       0x04,        933900,     950000},  //[17][0.95][v]
	{0x12,       0x02,        920100,     940000},  //[18][0.94][v]
	{0x11,       0x01,        913400,     930000},  //[19][0.93][v]
	{0x10,       0x00,        906700,     920000},  //[20][0.92]<-default
	{0x0D,       0x01,        892700,     910000},  //[21][0.91][v]
	{0x0C,       0x00,        885700,     900000},  //[22][0.90][v]
	{0x0A,       0x00,        872200,     890000},  //[23][0.89][v]
	{0x09,       0x00,        865300,     880000},  //[24][0.88][v]
	{0x07,       0x00,        851400,     870000},  //[25][0.87][v]
	{0x06,       0x00,        845000,     860000},  //[26][0.86][v]
	{0x04,       0x00,        831400,     850000},  //[27][0.85][v]
	{0x03,       0x00,        824500,     840000},  //[28][0.84][v]
	{0x03,       0x01,        815800,     830000},  //[29][0.83][v]
	{0x03,       0x02,        807100,     820000},  //[30][0.82][v]
	{0x03,       0x04,        791000,     810000},  //[31][0.81][v]
	{0x03,       0x05,        783100,     800000},  //[32][0.80][v]
	{0x03,       0x06,        775000,     790000},  //[33][0.79][v]
	{0x03,       0x08,        760000,     780000},  //[34][0.78][v]
	{0x03,       0x09,        750000,     770000},  //[35][0.77][v]
	{0x03,       0x0a,        744200,     760000},  //[36][0.76][v]
	{0x03,       0x0c,        730100,     750000}   //[37][0.75][v]
};

struct tps53915_data {
	struct i2c_client	*client;
	int margin_status;
};

static int tps53915_read_reg(struct tps53915_data *tps53915, u8 reg)
{
	int ret = i2c_smbus_read_byte_data(tps53915->client, reg);

	if (ret > 0)
		ret &= 0xff;

	return ret;
}

static int tps53915_write_reg(struct tps53915_data *tps53915,
		u8 reg, u8 value)
{
	return i2c_smbus_write_byte_data(tps53915->client, reg, value);
}

static int tps53915_set_init_value(struct tps53915_data *tps53915)
{
	int ret = 0;
	u32 adjust_cmd, margin_cmd;

	ret = tps53915_write_reg(tps53915, 0x10, 0);
	if (ret)
		return -EINVAL;

	ret = tps53915_write_reg(tps53915, 0x1, MARGIN_HIGH_EN);
	if (ret)
		return -EINVAL;

	tps53915->margin_status = 1;

	ret = tps53915_write_reg(tps53915, 0x2, 0xF);
	if (ret)
		return -EINVAL;

	margin_cmd = voltage_table[TPS53915_DEFAULT_VOLTAGE].margin_cmd_value;
	adjust_cmd = voltage_table[TPS53915_DEFAULT_VOLTAGE].adjust_cmd_value;

	if (tps53915_write_reg(tps53915, 0xD5, margin_cmd) == 0)
		ret = tps53915_write_reg(tps53915, 0xD4, adjust_cmd);

	return ret;
}


static int tps53915_list_voltage(struct regulator_dev *rdev,
		unsigned int selector)
{
	if (rdev_get_id(rdev) != 0)
		return -EINVAL;

	return voltage_table[selector].target_voltage;
}

static int tps53915_get_voltage_sel(struct regulator_dev *rdev)
{
	struct tps53915_data *tps53915 = rdev_get_drvdata(rdev);
	u32 val, val_margin;
	int cnt;

	val = tps53915_read_reg(tps53915, 0xD4);
	val_margin = tps53915_read_reg(tps53915, 0xD5);

	for (cnt = 0; cnt < TPS53915_TOTAL_VOLTAGE_LEVEL; cnt++) {
		if ((val == voltage_table[cnt].adjust_cmd_value) && \
			(val_margin == voltage_table[cnt].margin_cmd_value))
			break;
	}

	return cnt;
}

static int tps53915_set_voltage_sel(struct regulator_dev *rdev,
				   unsigned selector)
{
	struct tps53915_data *tps53915 = rdev_get_drvdata(rdev);
	u32 margin_cmd, adjust_cmd;
	int ret = 0;
	u32 val, val_margin;
	int cnt;

	margin_cmd = voltage_table[selector].margin_cmd_value;
	adjust_cmd = voltage_table[selector].adjust_cmd_value;

	val = tps53915_read_reg(tps53915, 0xD4);
	val_margin = tps53915_read_reg(tps53915, 0xD5);

	for (cnt = 0; cnt < TPS53915_TOTAL_VOLTAGE_LEVEL; cnt++) {
		if ((val == voltage_table[cnt].adjust_cmd_value) && \
			(val_margin == voltage_table[cnt].margin_cmd_value))
			break;
	}

	if (selector >= TPS53915_0P_84V) {
		if (tps53915->margin_status == 1) {
			ret = tps53915_write_reg(tps53915, 0x01, MARGIN_LOW_EN);
			tps53915->margin_status = 0;
		}
	} else {
		if (tps53915->margin_status == 0) {
			ret = tps53915_write_reg(tps53915, 0x01, MARGIN_HIGH_EN);
			tps53915->margin_status = 1;
		}
	}

	if (ret) {
		dev_err(&tps53915->client->dev, "i2c write error\n");
		return ret;
	}

	if (tps53915_write_reg(tps53915, 0xD4, adjust_cmd) == 0)
		ret = tps53915_write_reg(tps53915, 0xD5, margin_cmd);

	return ret;
}

static int tps53915_map_voltage(struct regulator_dev *rdev, int min_uV, int max_uV)
{
	int cnt;

	for (cnt = 0; cnt < TPS53915_TOTAL_VOLTAGE_LEVEL; cnt++) {
		if ((max_uV >= voltage_table[cnt].target_voltage) && \
			(min_uV <= voltage_table[cnt].target_voltage))
			break;
	}

	return cnt;
}

static struct regulator_ops tps53915_ops = {
	.list_voltage		= tps53915_list_voltage,
	.get_voltage_sel	= tps53915_get_voltage_sel,
	.set_voltage_sel	= tps53915_set_voltage_sel,
	.map_voltage		= tps53915_map_voltage,
};

static const struct regulator_desc regulator = {
	.name		= "tps53915_vout",
	.id		= 0,
	.n_voltages	= TPS53915_TOTAL_VOLTAGE_LEVEL,
	.ops		= &tps53915_ops,
	.type		= REGULATOR_VOLTAGE,
	.owner		= THIS_MODULE,
};

static const struct regulator_desc regulator_ep = {
	.name		= "tps53915_vout_ep",
	.id		= 0,
	.n_voltages	= TPS53915_TOTAL_VOLTAGE_LEVEL,
	.ops		= &tps53915_ops,
	.type		= REGULATOR_VOLTAGE,
	.owner		= THIS_MODULE,
};

static struct regulator_init_data tps53915_init_data = {
	.constraints = {
		.max_uV			= 1130000,
		.min_uV			= 740000,
		.valid_ops_mask		= REGULATOR_CHANGE_VOLTAGE,
	},
};

static const struct of_device_id tps53915_dt_match[] = {
	{ .compatible = "nvt,tps53915" },
	{},
};
MODULE_DEVICE_TABLE(of, tps53915_dt_match);

static int tps53915_pmic_probe(struct i2c_client *client,
		const struct i2c_device_id *i2c_id)
{
	struct i2c_adapter *adapter = to_i2c_adapter(client->dev.parent);
	struct regulator_config config = { };
	struct tps53915_data *tps53915;
	struct regulator_dev *rdev;
	int ret = 0;

	if (!i2c_check_functionality(adapter, I2C_FUNC_SMBUS_BYTE))
		return -EIO;

	tps53915 = devm_kzalloc(&client->dev, sizeof(struct tps53915_data),
			       GFP_KERNEL);
	if (!tps53915)
		return -ENOMEM;

	tps53915->client = client;
	tps53915->margin_status = 0;

	config.dev = &client->dev;
	config.driver_data = tps53915;
	config.of_node = client->dev.of_node;
	config.init_data = &tps53915_init_data;

	if (strcmp(client->name, "tps53915_ep") == 0) {
		rdev = devm_regulator_register(&client->dev, &regulator_ep, &config);
		if (IS_ERR(rdev)) {
			ret = PTR_ERR(rdev);
			dev_err(&client->dev, "regulator init failed (%d)\n", ret);
			return ret;
		}
	} else {
		rdev = devm_regulator_register(&client->dev, &regulator, &config);
		if (IS_ERR(rdev)) {
			ret = PTR_ERR(rdev);
			dev_err(&client->dev, "regulator init failed (%d)\n", ret);
			return ret;
		}
	}

	i2c_set_clientdata(client, tps53915);

	if (tps53915_set_init_value(tps53915)) {
		dev_err(&client->dev, "init tps53915 failed\n");
		return -EINVAL;
	}

	return 0;
}

static const struct i2c_device_id tps53915_ids[] = {
	{ "tps53915", 0 },
	{ "tps53915_ep", 0 },
	{ },
};
MODULE_DEVICE_TABLE(i2c, tps53915_ids);

static struct i2c_driver tps53915_pmic_driver = {
	.probe		= tps53915_pmic_probe,
	.driver		= {
		.name	= "tps53915",
		.of_match_table = of_match_ptr(tps53915_dt_match),
	},
	.id_table	= tps53915_ids,
};

static int __init tps53915_pmic_init(void)
{
	return i2c_add_driver(&tps53915_pmic_driver);
}
subsys_initcall(tps53915_pmic_init);

static void __exit tps53915_pmic_exit(void)
{
	i2c_del_driver(&tps53915_pmic_driver);
}
module_exit(tps53915_pmic_exit);

MODULE_DESCRIPTION("TPS53915 voltage regulator driver");
MODULE_AUTHOR("Howard Chang");
MODULE_LICENSE("GPL");
