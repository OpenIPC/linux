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

#include "hal_adclp.h"

void hal_adclp_int_clear(struct hal_adclp_dev *adclp_dev)
{
    HAL_ADCLP_WRITE_WORD_MASK(adclp_dev->base + HAL_ADCLP_REG_INT_CLR, 0x1 << adclp_dev->channel,
                              0x1 << adclp_dev->channel);
}

u16 hal_adclp_int_status(struct hal_adclp_dev *adclp_dev)
{
    u16 status;

    status = HAL_ADCLP_READ_WORD(adclp_dev->base + HAL_ADCLP_REG_INT_STATUS);
    status &= (0x1 << adclp_dev->channel);

    return status ? 1 : 0;
}

void hal_adclp_muxsel_select(struct hal_adclp_dev *adclp_dev, enum adclp_vdd_type type)
{
    switch (type)
    {
        case ADCLP_VDD_CPU:
            HAL_ADCLP_WRITE_WORD_MASK(adclp_dev->base + HAL_ADCLP_REG_GCR_SAR_CH8, 0, HAL_ADCLP_SAR_CH8_MUX_BIT);
            break;

        case ADCLP_VDD_DLA:
            HAL_ADCLP_WRITE_WORD_MASK(adclp_dev->base + HAL_ADCLP_REG_GCR_SAR_CH8, 1, HAL_ADCLP_SAR_CH8_MUX_BIT);
            break;

        case ADCLP_VDD_NODIE:
            HAL_ADCLP_WRITE_WORD_MASK(adclp_dev->base + HAL_ADCLP_REG_GCR_SAR_CH8, 2, HAL_ADCLP_SAR_CH8_MUX_BIT);
            break;

        case ADCLP_VDD_CORE:
            HAL_ADCLP_WRITE_WORD_MASK(adclp_dev->base + HAL_ADCLP_REG_GCR_SAR_CH8, 3, HAL_ADCLP_SAR_CH8_MUX_BIT);
            break;

        default:
            HAL_ADCLP_WRITE_WORD_MASK(adclp_dev->base + HAL_ADCLP_REG_GCR_SAR_CH8, 4, HAL_ADCLP_SAR_CH8_MUX_BIT);
            break;
    }
}

void hal_adclp_muxsel_enbale(struct hal_adclp_dev *adclp_dev, u8 enable)
{
    if (enable)
    {
        HAL_ADCLP_SET_WORD(adclp_dev->base + HAL_ADCLP_REG_GCR_SAR_CH8, HAL_ADCLP_SAR_CH8_EN_BIT);
    }
    else
    {
        HAL_ADCLP_CLR_WORD(adclp_dev->base + HAL_ADCLP_REG_GCR_SAR_CH8, HAL_ADCLP_SAR_CH8_EN_BIT);
    }
}

void hal_adclp_1ch_mode(struct hal_adclp_dev *adclp_dev, u8 enable)
{
    if (enable)
    {
        HAL_ADCLP_SET_WORD(adclp_dev->base + HAL_ADCLP_REG_CTRL0, HAL_ADCLP_SINGLE_CH_EN_BIT);
        HAL_ADCLP_WRITE_WORD_MASK(adclp_dev->base + HAL_ADCLP_REG_CTRL0, adclp_dev->channel, HAL_ADCLP_SINGLE_CH_BIT);
    }
    else
    {
        HAL_ADCLP_CLR_WORD(adclp_dev->base + HAL_ADCLP_REG_CTRL0, HAL_ADCLP_SINGLE_CH_EN_BIT);
        HAL_ADCLP_WRITE_WORD_MASK(adclp_dev->base + HAL_ADCLP_REG_CTRL0, 0, HAL_ADCLP_SINGLE_CH_BIT);
    }
}

void hal_adclp_9ch_mode(struct hal_adclp_dev *adclp_dev, u8 enable)
{
    if (enable)
    {
        hal_adclp_1ch_mode(adclp_dev, 0);
        HAL_ADCLP_SET_WORD(adclp_dev->base + HAL_ADCLP_REG_9CH_MODE_EN, HAL_ADCLP_9CH_MODE_EN_BIT);
    }
    else
    {
        HAL_ADCLP_CLR_WORD(adclp_dev->base + HAL_ADCLP_REG_9CH_MODE_EN, HAL_ADCLP_9CH_MODE_EN_BIT);
    }
}

void hal_adclp_8ch_mode(struct hal_adclp_dev *adclp_dev)
{
    hal_adclp_1ch_mode(adclp_dev, 0);
    HAL_ADCLP_SET_WORD(adclp_dev->base + HAL_ADCLP_REG_CTRL0, HAL_ADCLP_8CH_MODE_EN_BIT);
}

void hal_adclp_4ch_mode(struct hal_adclp_dev *adclp_dev)
{
    hal_adclp_1ch_mode(adclp_dev, 0);
    HAL_ADCLP_CLR_WORD(adclp_dev->base + HAL_ADCLP_REG_CTRL0, HAL_ADCLP_8CH_MODE_EN_BIT);
}

void hal_adclp_set_bound(struct hal_adclp_dev *adclp_dev, u16 max, u16 min)
{
    HAL_ADCLP_WRITE_WORD((adclp_dev->base + HAL_ADCLP_REG_CH1_UPB + (adclp_dev->channel << 2)), max & 0x3FF);
    HAL_ADCLP_WRITE_WORD((adclp_dev->base + HAL_ADCLP_REG_CH1_LOB + (adclp_dev->channel << 2)), min & 0x3FF);
    adclp_dev->upper_bound = max & 0x3FF;
    adclp_dev->lower_bound = min & 0x3FF;
}

void hal_adclp_set_vol(struct hal_adclp_dev *adclp_dev, u32 ref_vol)
{
    switch (ref_vol)
    {
        case HAL_ADCLP_VOL_2P0:
            HAL_ADCLP_WRITE_WORD_MASK(adclp_dev->base + HAL_ADCLP_REG_CH_REF_V_SEL, 0, BIT0 << (adclp_dev->channel));
            break;

        case HAL_ADCLP_VOL_3P3:
            HAL_ADCLP_WRITE_WORD_MASK(adclp_dev->base + HAL_ADCLP_REG_CH_REF_V_SEL, BIT0 << (adclp_dev->channel),
                                      BIT0 << (adclp_dev->channel));
            break;

        default:
            HAL_ADCLP_WRITE_WORD_MASK(adclp_dev->base + HAL_ADCLP_REG_CH_REF_V_SEL, BIT0 << (adclp_dev->channel),
                                      BIT0 << (adclp_dev->channel));
            break;
    }
}

u16 hal_adclp_get_data(struct hal_adclp_dev *adclp_dev)
{
    u16 value = 0;

    if (adclp_dev->mux_chan)
    {
        hal_adclp_muxsel_enbale(adclp_dev, 1);
    }

    HAL_ADCLP_SET_WORD(adclp_dev->base + HAL_ADCLP_REG_CTRL0, HAL_ADCLP_LOAD_EN_BIT);
    value = HAL_ADCLP_READ_WORD(adclp_dev->base + HAL_ADCLP_REG_CH1_DATA + (adclp_dev->channel << 2));

    if (adclp_dev->mux_chan)
    {
        hal_adclp_muxsel_enbale(adclp_dev, 0);
    }

    return value;
}

void hal_adclp_init(struct hal_adclp_dev *adclp_dev, u8 is_resume)
{
    static u32 ch_num = 0;
    static u32 max_ch = 0;

    if (is_resume)
    {
        ch_num--;
    }

    max_ch = max_ch > adclp_dev->channel ? max_ch : adclp_dev->channel;

    /* the sampling method uses freerun mode */
    HAL_ADCLP_WRITE_WORD(adclp_dev->base + HAL_ADCLP_REG_CTRL0, 0x0220);

    if (!ch_num)
    {
        hal_adclp_1ch_mode(adclp_dev, 1);
    }
    else
    {
        if (max_ch >= 4)
        {
            hal_adclp_8ch_mode(adclp_dev);
        }
        else
        {
            hal_adclp_4ch_mode(adclp_dev);
        }
    }

    if (adclp_dev->mux_chan && ch_num)
    {
        hal_adclp_9ch_mode(adclp_dev, 1);
    }

    hal_adclp_set_vol(adclp_dev, adclp_dev->ref_vol);
    hal_adclp_set_bound(adclp_dev, adclp_dev->upper_bound, adclp_dev->lower_bound);

    if ((adclp_dev->int_en) && (adclp_dev->channel < HAL_ADCLP_INT_VALID_CHAN))
    {
        /* before interrupt unmasking, the flag needs to be cleared once */
        hal_adclp_int_clear(adclp_dev);
        HAL_ADCLP_WRITE_WORD_MASK(adclp_dev->base + HAL_ADCLP_REG_INT_MASK, 0, 0x1 << adclp_dev->channel);
    }

    ch_num++;
}

void hal_adclp_deinit(struct hal_adclp_dev *adclp_dev)
{
    if ((adclp_dev->int_en) && (adclp_dev->channel < HAL_ADCLP_INT_VALID_CHAN))
    {
        HAL_ADCLP_WRITE_WORD_MASK(adclp_dev->base + HAL_ADCLP_REG_INT_MASK, 0x1 << adclp_dev->channel,
                                  0x1 << adclp_dev->channel);
        hal_adclp_int_clear(adclp_dev);
    }

    hal_adclp_set_vol(adclp_dev, 0);
    hal_adclp_set_bound(adclp_dev, 0, 0);

    HAL_ADCLP_WRITE_WORD(adclp_dev->base + HAL_ADCLP_REG_CTRL0, 0x0140);
}
