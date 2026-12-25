/*
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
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
 *
 */

#include <voltage_os.h>
#include <hal_idac.h>

u8 hal_idac_get_n_volt(struct hal_idac *idac)
{
    return 47;
}

void hal_idac_get_volts(struct hal_idac *idac, u32 *mv)
{
    u8  i, j;
    u32 temp;
    u32 volts[64];

    for (i = 0; i < sizeof(volts) / sizeof(u32) / 4; i++)
    {
        volts[i * 4]     = idac->base_volt_mv + 5 * idac->resistor_ohm / 10000 * i;
        volts[i * 4 + 1] = idac->base_volt_mv - 5 * idac->resistor_ohm / 10000 * i;
        volts[i * 4 + 2] = idac->base_volt_mv + 10 * idac->resistor_ohm / 10000 * i;
        volts[i * 4 + 3] = idac->base_volt_mv - 10 * idac->resistor_ohm / 10000 * i;
    }

    for (i = 0; i < sizeof(volts) / sizeof(u32) - 1; i++)
    {
        for (j = 0; j < sizeof(volts) / sizeof(u32) - 1 - i; j++)
        {
            if (volts[j] > volts[j + 1])
            {
                temp         = volts[j];
                volts[j]     = volts[j + 1];
                volts[j + 1] = temp;
            }
        }
    }

    j    = 0;
    temp = 0;
    for (i = 0; i < sizeof(volts) / sizeof(u32); i++)
    {
        if (temp != volts[i])
        {
            temp    = volts[i];
            mv[j++] = temp;
        }
    }
}

void hal_idac_init(struct hal_idac *hal)
{
    if (hal->pad == PAD_PM_GPIO4)
    {
        // set pad to analog mode
        SETREG8(GET_REG_ADDR(BASE_REG_PADTOP_PA, 0x40), BIT0);
        // enable idac
        SETREG8(GET_REG_ADDR(BASE_REG_PMSAR_PA, 0x73), BIT0);
        // switch to sw mode
        SETREG8(GET_REG_ADDR(BASE_REG_PMSAR_PA, 0x71), BIT6);
    }
}

u32 hal_idac_get(struct hal_idac *hal)
{
    u16 reg    = 0;
    u8  unit   = 0;
    u8  level  = 0;
    u8  source = 0;
    int voloff = 0;

    if (hal->pad == PAD_PM_GPIO4)
    {
        reg = INREG16(GET_REG_ADDR(BASE_REG_PMSAR_PA, 0x71));
    }

    // unit   = (reg & (1 << 5)) ? 10 : 20;
    unit   = (reg & (1 << 5)) ? (5 * hal->resistor_ohm / 10000) : (10 * hal->resistor_ohm / 10000);
    level  = reg & 0xF;
    source = reg & (1 << 4);

    voloff = unit * level;

    if (source)
    {
        return hal->base_volt_mv + voloff;
    }

    return hal->base_volt_mv - voloff;
}

void hal_idac_set(struct hal_idac *hal, u32 mv)
{
    u16 reg;
    u8  unit   = 0;
    u8  level  = 0;
    int voloff = mv - hal->base_volt_mv;
    u8  source = (voloff < 0) ? 0 : 1;
    u32 voloff_abs;

    if (voloff < 0)
    {
        voloff_abs = -voloff;
    }
    else
    {
        voloff_abs = voloff;
    }

    if ((voloff_abs / (5 * hal->resistor_ohm / 10000)) > 0xF)
    {
        if (voloff < 0)
        {
            voloff = voloff - (10 * hal->resistor_ohm / 10000 - 1);
        }
        level = voloff_abs / (10 * hal->resistor_ohm / 10000);
    }
    else
    {
        if (voloff < 0)
        {
            voloff = voloff - (5 * hal->resistor_ohm / 10000 - 1);
        }
        unit  = 1; // 0.5uA
        level = voloff_abs / (5 * hal->resistor_ohm / 10000);
    }

    if (level > 0xF)
    {
        level = 0;
    }

    if (hal->pad == PAD_PM_GPIO4)
    {
        reg = INREG16(GET_REG_ADDR(BASE_REG_PMSAR_PA, 0x71));
        reg &= 0xFFC0;
        reg |= level | (unit << 5) | (source << 4);
        OUTREG16(GET_REG_ADDR(BASE_REG_PMSAR_PA, 0x71), reg);
    }
}
