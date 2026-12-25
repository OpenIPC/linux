/*
 * icp1301_regulator.c- Sgs
 *
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
 *
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License version 2 for more details.
 *
 */

#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/types.h>
#include <linux/string.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <asm/uaccess.h>
#include <linux/slab.h>
#include <linux/freezer.h>
#include <linux/wait.h>
#include <linux/power_supply.h>
#include <linux/platform_device.h>
#include <linux/of_platform.h>
#include <linux/regulator/of_regulator.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/machine.h>
#include <linux/debugfs.h>
#include <linux/i2c.h>
#include "suspend_info.h"
#include "icp1301.h"

#define ICP1301_PWR_NUM 13

struct icp_regulator
{
    struct regulator_desc *desc;
    struct icp_dev *       mfd;
    struct regulator_dev **rdev;
    int                    num_regulators;
};

enum
{
    PMIC_PWR_ID_BUCK1,
    PMIC_PWR_ID_BUCK2,
    PMIC_PWR_ID_BUCK3,
    PMIC_PWR_ID_BUCK4,
    PMIC_PWR_ID_LDO1,
    PMIC_PWR_ID_LDO2,
    PMIC_PWR_ID_LDO3,
    PMIC_PWR_ID_LDO4,
    PMIC_PWR_ID_LDO5,
    PMIC_PWR_ID_V3V3,
    PMIC_PWR_ID_SW1,
    PMIC_PWR_ID_SW2,
    PMIC_PWR_ID_SW3,
    PMIC_PWR_ID_SW4,
    PMIC_PWR_ID_MAX = PMIC_PWR_ID_SW4,
};

static struct of_regulator_match icp_regulator_matches[ICP1301_PWR_NUM] = {
    {.name = "buck1"}, {.name = "buck2"}, {.name = "buck3"}, {.name = "cpu_power"}, /*correspond pmic pin name buck4 */
    {.name = "ldo1"},  {.name = "ldo2"},  {.name = "ldo3"},  {.name = "ldo4"},      {.name = "ldo5"},
    {.name = "sw1"},   {.name = "sw2"},   {.name = "sw3"},   {.name = "sw4"},
};

typedef struct
{
    int min;
    int max;
} icp_voltage_struct;

static const icp_voltage_struct icp_voltage_range[] = {
    {400, 900},   // buck1
    {900, 2170},  // buck2
    {2200, 3470}, // buck3
    {400, 1670},  // buck4  now name cpu_power
    {500, 1770},  // ldo1
    {500, 1770},  // ldo2
    {1000, 3405}, // ldo3 {1000, 2770} {1500, 3405},
    {1000, 2270}, // ldo4
    {2000, 3270}, // ldo5
};

#define REG_TABLE_MAX 30

static int init_stage_reg_config_table[REG_TABLE_MAX][2]    = {};
static int init_stage_table_length                          = 0;
static int suspend_stage_reg_config_table[REG_TABLE_MAX][2] = {};
static int suspend_stage_table_length                       = 0;
static int resume_stage_reg_config_table[REG_TABLE_MAX][2]  = {};
static int resume_stage_table_length                        = 0;

extern int icp_write_regs(unsigned int reg, unsigned short num, unsigned int *val);
extern int icp_read_regs(unsigned int reg, unsigned short num, unsigned int *val);

int icp_regulator_set_voltage(struct regulator_dev *rdev, int min_uV, int max_uV, unsigned *selector)
{
    int id = rdev->desc->id;
    int voltage;
    int reg;

    voltage = min_uV / 1000;
    if ((voltage < icp_voltage_range[id].min) || (voltage > icp_voltage_range[id].max))
    {
        icp_err("ERR:%s(voltage)\n", __func__);
        return -1;
    }
    if (id > PMIC_PWR_ID_LDO5)
    {
        icp_err("ERR:%s(id)\n", __func__);
        return -1;
    }

    if (id == PMIC_PWR_ID_LDO3)
    { // LDO3
        if (voltage > 2270)
        {
            voltage = voltage - 1500;
            voltage = voltage / 15;
        }
        else
        {
            voltage = voltage - 1000;
            voltage = voltage / 10;
            voltage |= 0x80;
        }
    }
    else
    {
        voltage = voltage - icp_voltage_range[id].min;
        voltage = voltage / 10;
    }

    reg = ICP1301_REG_BUCK1_NOR_VO + id;
    icp_write_regs(reg, 1, &voltage);

    reg = ICP1301_REG_BUCK1_SLP_VO + id;
    icp_write_regs(reg, 1, &voltage);
    return 0;
}

static int icp_regulator_get_voltage(struct regulator_dev *rdev)
{
    int id      = rdev->desc->id;
    int voltage = 0;
    int reg;

    if (id > 8)
    {
        icp_err("ERR:%s(id)\n", __func__);
        return -1;
    }

    reg = ICP1301_REG_BUCK1_NOR_VO + id;
    if (icp_read_regs(reg, 1, &voltage))
        goto OUT;
    if (id == 6)
    { // LDO3
        if (voltage & 0x80)
        { // 1.8V
            voltage &= 0x7F;
            voltage = voltage * 10;
            voltage += icp_voltage_range[id].min;
        }
        else
        { // 3.3V
            voltage = voltage * 15;
            voltage += 1500;
        }
    }
    else
    {
        voltage = (voltage & 0x7F) * 10;
        voltage += icp_voltage_range[id].min;
    }
    voltage = voltage * 1000;
OUT:
    return voltage;
}

static int icp_regulator_enable(struct regulator_dev *rdev)
{
    int id = rdev->desc->id;
    int reg;
    int ofs;
    int val = 0;

    if (id <= PMIC_PWR_ID_BUCK4)
    {
        reg = ICP1301_REG_PWR_NOR_CONA;
        ofs = id;
    }
    else if (id <= PMIC_PWR_ID_LDO4)
    {
        reg = ICP1301_REG_PWR_NOR_CONB;
        ofs = id - PMIC_PWR_ID_LDO1;
    }
    else if (id <= PMIC_PWR_ID_V3V3)
    {
        reg = ICP1301_REG_PWR_NOR_CONC;
        ofs = id - PMIC_PWR_ID_LDO5;
    }
    else if (id <= PMIC_PWR_ID_SW4)
    {
        reg = ICP1301_REG_PWR_NOR_COND, ofs = id - PMIC_PWR_ID_SW1;
    }
    else
    {
        icp_err("ERR:%s\n", __func__);
        return -1;
    }
    val = 0x11 << ofs;
    icp_write_regs(reg, 1, &val);

    return 0;
}

static int icp_regulator_disable(struct regulator_dev *rdev)
{
    int id = rdev->desc->id;
    int reg;
    int ofs;
    int val = 0;

    // regulator_en[id] = 0;
    if (id <= PMIC_PWR_ID_BUCK4)
    {
        reg = ICP1301_REG_PWR_NOR_CONA;
        ofs = id;
    }
    else if (id <= PMIC_PWR_ID_LDO4)
    {
        reg = ICP1301_REG_PWR_NOR_CONB;
        ofs = id - PMIC_PWR_ID_LDO1;
    }
    else if (id <= PMIC_PWR_ID_V3V3)
    {
        reg = ICP1301_REG_PWR_NOR_CONC;
        ofs = id - PMIC_PWR_ID_LDO5;
    }
    else if (id <= PMIC_PWR_ID_SW4)
    {
        reg = ICP1301_REG_PWR_NOR_COND, ofs = id - PMIC_PWR_ID_SW1;
    }
    else
    {
        icp_err("ERR:%s\n", __func__);
        return -1;
    }
    val = 0x10 << ofs;
    icp_write_regs(reg, 1, &val);

    return 0;
}

static int icp_regulator_is_enabled(struct regulator_dev *rdev)
{
    int id = rdev->desc->id;
    int reg;
    int ofs;
    int val = 0;

    if (id <= PMIC_PWR_ID_BUCK4)
    {
        reg = ICP1301_REG_PWR_NOR_CONA;
        ofs = id;
    }
    else if (id <= PMIC_PWR_ID_LDO4)
    {
        reg = ICP1301_REG_PWR_NOR_CONB;
        ofs = id - PMIC_PWR_ID_LDO1;
    }
    else if (id <= PMIC_PWR_ID_V3V3)
    {
        reg = ICP1301_REG_PWR_NOR_CONC;
        ofs = id - PMIC_PWR_ID_LDO5;
    }
    else if (id <= PMIC_PWR_ID_SW4)
    {
        reg = ICP1301_REG_PWR_NOR_COND, ofs = id - PMIC_PWR_ID_SW1;
    }
    else
    {
        icp_err("ERR:%s\n", __func__);
        return -1;
    }
    icp_read_regs(reg, 1, &val);

    return val & (1 << ofs);
}

static const struct regulator_ops regulator_ops_vctl = {
    .set_voltage = icp_regulator_set_voltage,
    .get_voltage = icp_regulator_get_voltage,
    .enable      = icp_regulator_enable,
    .disable     = icp_regulator_disable,
    .is_enabled  = icp_regulator_is_enabled,
};

static const struct regulator_ops regulator_ops_sw = {
    .enable     = icp_regulator_enable,
    .disable    = icp_regulator_disable,
    .is_enabled = icp_regulator_is_enabled,
};

static int regulator_open(struct inode *inode, struct file *file)
{
    return 0;
}

static ssize_t regulator_write(struct file *file, const char __user *data, size_t len, loff_t *ppos)
{
    struct regulator *my_regulator;
    char              buf[100];
    char              name[50];
    int               val;
    int               n;

    if (copy_from_user(buf, data, len))
    {
        icp_err("copy_from_user error %s\n", __func__);
        goto OUT;
    }
    n = sscanf(buf, "%s %d", (char *)&name, (unsigned int *)&val);
    if (n != 2)
    {
        icp_err("input: [regulator name] [val]\n");
        goto OUT;
    }

    my_regulator = regulator_get(NULL, name);
    regulator_set_voltage(my_regulator, val, val);

    regulator_put(my_regulator);

OUT:
    return len;
}

static ssize_t regulator_read(struct file *filp, char __user *to, size_t len, loff_t *ppos)
{
    return 0;
}

static int icp_parse_dt_reg_data(struct platform_device *pdev)
{
    struct of_regulator_match *matches;
    int                        ret, count;
    struct device_node *       np, *regulators;

    matches = icp_regulator_matches;
    count   = ARRAY_SIZE(icp_regulator_matches);

    np         = pdev->dev.of_node;
    regulators = of_get_child_by_name(np, "regulators");
    if (!regulators)
    {
        dev_err(&pdev->dev, "regulator node not found\n");
        return -1;
    }

    ret = of_regulator_match(&pdev->dev, regulators, matches, count);
    of_node_put(regulators);
    if (ret < 0)
    {
        dev_err(&pdev->dev, "Error parsing regulator init data: %d\n", ret);
        return -1;
    }

    return 0;
}

static int icp_load_reg_config_info(struct device_node *np, char *reg_table_name, int reg_table[REG_TABLE_MAX][2])
{
    int num_parents      = 0;
    int i                = 0;
    int reg_table_length = 0;

    if (np == NULL)
    {
        icp_err("%s: the node is NULL\n", __func__);
        return -1;
    }

    if (reg_table_name == NULL)
    {
        icp_err("%s: reg table name is NULL\n", __func__);
        return -1;
    }

    if (of_find_property(np, reg_table_name, &num_parents))
    {
        num_parents /= sizeof(int);
        for (i = 0; i < num_parents; i += 2)
        {
            of_property_read_u32_index(np, reg_table_name, i, &reg_table[reg_table_length][0]);
            of_property_read_u32_index(np, reg_table_name, i + 1, &reg_table[reg_table_length][1]);

            if (reg_table[reg_table_length][0] > ICP1301_REG_RESV_DATA7)
            {
                icp_err("%s: The register 0x%x is no belong ICP1301\n", __func__, reg_table[reg_table_length][0]);
                reg_table_length = -1;
                break;
            }
            reg_table_length++;
            if (reg_table_length >= REG_TABLE_MAX)
            {
                icp_err("%s: The length of %s is too long \n", __func__, reg_table_name);
                reg_table_length = -1;
                break;
            }
        }
    }
    return reg_table_length;
}

static int icp_reg_config_info(struct platform_device *pdev)
{
    struct device_node *reg_config_table = NULL;
    struct device_node *np               = NULL;

    np               = of_get_parent(pdev->dev.of_node);
    reg_config_table = of_get_child_by_name(np, "reg_config");
    if (!reg_config_table)
    {
        dev_err(&pdev->dev, "reg config node not found\n");
        return -1;
    }

    init_stage_table_length =
        icp_load_reg_config_info(reg_config_table, "init_stage_reg_config_table", init_stage_reg_config_table);
    if (init_stage_table_length < 0)
    {
        icp_err("%s: icp1301 init stage reg config info is wrong\n", __func__);
        return -1;
    }

    suspend_stage_table_length =
        icp_load_reg_config_info(reg_config_table, "suspend_stage_reg_config_table", suspend_stage_reg_config_table);
    if (suspend_stage_table_length < 0)
    {
        icp_err("%s: icp1301 suspend stage reg config info is wrong\n", __func__);
        return -1;
    }

    resume_stage_table_length =
        icp_load_reg_config_info(reg_config_table, "resume_stage_reg_config_table", resume_stage_reg_config_table);
    if (resume_stage_table_length < 0)
    {
        icp_err("%s: icp1301 resume stage reg config info is wrong\n", __func__);
        return -1;
    }

    return 0;
}

static int icp1301_get_pmic_info(struct platform_device *pdev)
{
    struct device_node *np          = NULL;
    uint32_t            pmic_info   = 0;
    int                 i2c_bus     = 0;
    int                 resume_flag = 0;

    if (pdev == NULL)
    {
        goto out;
    }

    np = of_get_parent(pdev->dev.of_node);
    if (of_property_read_u32(np, "i2c_bus", &i2c_bus))
    {
        i2c_bus = 3; // default on I2C bus 3
    }

    if (of_property_read_u32(np, "resume_flag", &resume_flag))
    {
        resume_flag = 0;
    }

    pmic_info = (i2c_bus & 0x00000000F) + ((resume_flag << 16) & 0xFFFF0000);
out:
    suspend_info_set_pmic_info(pmic_info);
    return 0;
}

static int sgs_icp_specfic_configure(void)
{
    int reg = 0;
    int i   = 0;

    for (i = 0; i < init_stage_table_length; i++)
    {
        reg = init_stage_reg_config_table[i][1];
        icp_write_regs(init_stage_reg_config_table[i][0], 1, &reg);
    }

    reg = 0x0;
    if (icp_read_regs(ICP1301_REG_SYS_CFG1, 1, &reg))
        return -1;

    reg = reg & 0xF7;
    icp_write_regs(ICP1301_REG_SYS_CFG1, 1, &reg);

    return 0;
}

static const struct file_operations regulator_fops = {
    .open  = regulator_open,
    .write = regulator_write,
    .read  = regulator_read,
};

static int icp_regulator_probe(struct platform_device *pdev)
{
    struct regulator_config config = {};
    struct regulator_dev *  rdev;
    struct icp_regulator *  pmic;
    int                     i;

    pmic = devm_kzalloc(&pdev->dev, sizeof(*pmic), GFP_KERNEL);
    if (!pmic)
        return -ENOMEM;
    pmic->desc = devm_kcalloc(&pdev->dev, ICP1301_PWR_NUM, sizeof(struct regulator_desc), GFP_KERNEL);
    if (!pmic->desc)
        return -ENOMEM;
    pmic->rdev           = devm_kcalloc(&pdev->dev, ICP1301_PWR_NUM, sizeof(struct regulator_dev *), GFP_KERNEL);
    pmic->num_regulators = ARRAY_SIZE(icp_regulator_matches);
    platform_set_drvdata(pdev, pmic);

    icp_parse_dt_reg_data(pdev);

    for (i = 0; i < ICP1301_PWR_NUM; i++)
    {
        pmic->desc[i].type  = REGULATOR_VOLTAGE;
        pmic->desc[i].owner = THIS_MODULE;
        pmic->desc[i].id    = i;
        pmic->desc[i].name  = icp_regulator_matches[i].name;
        if (i < 9)
        {
            pmic->desc[i].ops                      = &regulator_ops_vctl;
            pmic->desc[i].continuous_voltage_range = true;
        }
        else
        {
            pmic->desc[i].ops = &regulator_ops_sw;
        }

        config.dev       = &pdev->dev;
        config.init_data = icp_regulator_matches[i].init_data;
        // config.driver_data = icp_dev;
        // config.dev->of_node = icp_dev->dev->of_node;
        config.of_node = icp_regulator_matches[i].of_node;

        if (config.of_node)
        {
            rdev          = devm_regulator_register(&pdev->dev, &pmic->desc[i], &config);
            pmic->rdev[i] = rdev;
        }
        else
        {
            icp_info("not found %s\n", icp_regulator_matches[i].name);
        }
    }
    debugfs_create_file("icp1301-regulator", S_IFREG | S_IRUGO, NULL, NULL, &regulator_fops);

    icp_reg_config_info(pdev);

    if (sgs_icp_specfic_configure() != 0)
    {
        icp_info("icp1301 specfic configure fail\n");
    }

    suspend_info_set_pmic_type(PMIC_ICP1301);
    icp1301_get_pmic_info(pdev);

    return 0;
}

static int icp_regulator_remove(struct platform_device *pdev)
{
    return 0;
}

#ifdef CONFIG_PM_SLEEP
static int icp_regulator_suspend(struct platform_device *dev, pm_message_t state)
{
    int i   = 0;
    int reg = 0;

    for (i = 0; i < suspend_stage_table_length; i++)
    {
        reg = suspend_stage_reg_config_table[i][1];
        icp_write_regs(suspend_stage_reg_config_table[i][0], 1, &reg);
    }

    return 0;
}

static int icp_regulator_resume(struct platform_device *pdev)
{
    int i   = 0;
    int reg = 0;

    for (i = 0; i < resume_stage_table_length; i++)
    {
        reg = resume_stage_reg_config_table[i][1];
        icp_write_regs(resume_stage_reg_config_table[i][0], 1, &reg);
    }

    return 0;
}
#endif

static const struct of_device_id icp_of_match[] = {{
                                                       .compatible = "ly,icp1301-regulator",
                                                   },
                                                   {}};

static struct platform_driver icp_regulator_driver = {
    .driver =
        {
            .name           = "icp1301-regulator",
            .of_match_table = of_match_ptr(icp_of_match),
        },
    .probe  = icp_regulator_probe,
    .remove = icp_regulator_remove,
#ifdef CONFIG_PM_SLEEP
    .suspend = icp_regulator_suspend,
    .resume  = icp_regulator_resume,
#endif
};

module_platform_driver(icp_regulator_driver);

MODULE_AUTHOR("laiyuanren");
MODULE_DESCRIPTION("ICP1301 regulator Driver");
MODULE_LICENSE("GPL");
