/*
 * hal_adcmp.c- Sigmastar
 *
 * Copyright (c) [2019~2020] SigmaStar Technology.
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

#include "hal_adcmp.h"

static int hal_adcmp_chan_check(struct hal_adcmp_dev *adcmp_dev, u8 channel)
{
    u8 i      = 0;
    u8 adc_ch = 0;

    if (adcmp_dev->group)
        adc_ch = HAL_ADCMP_CH_NUM;
    else
        adc_ch = HAL_PMADCMP_CH_NUM;

    if (channel >= adc_ch)
    {
        adcmp_err("adcmp channel exceed maximum\n");
        return -HAL_ADCMP_CHANNEL_ERR;
    }

    for (i = 0; i < HAL_ADCMP_MAX_CH; i++)
    {
        if (channel == adcmp_dev->regu_cfg.ch_list[i])
            return 0;
        if (channel == adcmp_dev->inje_cfg.ch_list[i])
            return 0;
    }

    adcmp_err("adcmp channel no supported\n");
    return -HAL_ADCMP_CHANNEL_ERR;
}

static void hal_adcmp_comp_cal_en(struct hal_adcmp_dev *adcmp_dev)
{
    HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_LOAD_EN, HAL_ADCMP_LOAD_EN_BIT);
    HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_CAL_EN, HAL_ADCMP_AUTO_CAL_EN_BIT);
    HAL_ADCMP_DELAY(120);
    HAL_ADCMP_CLR_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_CAL_EN, HAL_ADCMP_AUTO_CAL_EN_BIT);
}

static void hal_adcmp_regular_trig_method(struct hal_adcmp_dev *adcmp_dev, u8 method)
{
    if (method)
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_TRI_CRTL, HAL_ADCMP_REGU_TRI_MET_BIT);
    }
    else
    {
        HAL_ADCMP_CLR_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_TRI_CRTL, HAL_ADCMP_REGU_TRI_MET_BIT);
    }
}

static void hal_adcmp_inject_trig_method(struct hal_adcmp_dev *adcmp_dev, u8 method)
{
    if (method)
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_TRI_CRTL, HAL_ADCMP_INJE_TRI_MET_BIT);
    }
    else
    {
        HAL_ADCMP_CLR_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_TRI_CRTL, HAL_ADCMP_INJE_TRI_MET_BIT);
    }
}

static void hal_adcmp_regular_con_mode(struct hal_adcmp_dev *adcmp_dev, u8 mode)
{
    if (mode)
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_CTRL, HAL_ADCMP_REGU_CONT_BIT); // continuous mode
    }
    else
    {
        HAL_ADCMP_CLR_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_CTRL, HAL_ADCMP_REGU_CONT_BIT); // single mode
    }
}

static void hal_adcmp_inject_con_mode(struct hal_adcmp_dev *adcmp_dev, u8 mode)
{
    if (mode)
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_CTRL, HAL_ADCMP_INJE_CONT_BIT); // continuous mode
    }
    else
    {
        HAL_ADCMP_CLR_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_CTRL, HAL_ADCMP_INJE_CONT_BIT); // single mode
    }
}

void hal_adcmp_wdg_range(struct hal_adcmp_dev *adcmp_dev, u8 channel, u16 upper_bd, u16 lower_bd)
{
    HAL_ADCMP_WRITE_WORD(adcmp_dev->wdg_base + HAL_WDG_REG_DAT_HIGH + ((channel * 2) << 2), upper_bd);
    HAL_ADCMP_WRITE_WORD(adcmp_dev->wdg_base + HAL_WDG_REG_DAT_LOW + ((channel * 2) << 2), lower_bd);
    adcmp_dev->upper_bd[channel] = upper_bd;
    adcmp_dev->lower_bd[channel] = lower_bd;
}

int hal_adcmp_wdg_en(struct hal_adcmp_dev *adcmp_dev, u8 channel, u8 enable)
{
    int ret = 0;

    ret = hal_adcmp_chan_check(adcmp_dev, channel);
    if (ret)
        return ret;

    if (enable)
    {
        if (channel < 16)
            HAL_ADCMP_SET_WORD(adcmp_dev->wdg_base + HAL_WDG_REG_INT_EN_L, BIT0 << channel);
        else
            HAL_ADCMP_SET_WORD(adcmp_dev->wdg_base + HAL_WDG_REG_INT_EN_H, BIT0 << (channel - 16));
    }
    else
    {
        if (channel < 16)
            HAL_ADCMP_CLR_WORD(adcmp_dev->wdg_base + HAL_WDG_REG_INT_EN_L, BIT0 << channel);
        else
            HAL_ADCMP_CLR_WORD(adcmp_dev->wdg_base + HAL_WDG_REG_INT_EN_H, BIT0 << (channel - 16));
    }

    return ret;
}

static void hal_adcmp_dma_config(struct hal_adcmp_dev *adcmp_dev)
{
    if (adcmp_dev->group)
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->piu_base + HAL_ADCMP_REG_DMA_INT_EN, HAL_ADCMP_DMA_INT_EN_BIT);
        HAL_ADCMP_WRITE_WORD(adcmp_dev->piu_base + HAL_ADCMP_REG_MIU_SIZE_L, (adcmp_dev->dma_size) & 0xFFFF);
        HAL_ADCMP_WRITE_WORD(adcmp_dev->piu_base + HAL_ADCMP_REG_MIU_SIZE_H, (adcmp_dev->dma_size >> 16) & 0xFFFF);
        HAL_ADCMP_WRITE_WORD(adcmp_dev->piu_base + HAL_ADCMP_REG_MIU_ADDR_L, (adcmp_dev->dma_addr.miu_addr) & 0xFFFF);
        HAL_ADCMP_WRITE_WORD(adcmp_dev->piu_base + HAL_ADCMP_REG_MIU_ADDR_M,
                             (adcmp_dev->dma_addr.miu_addr >> 16) & 0xFFFF);
        HAL_ADCMP_WRITE_WORD(adcmp_dev->piu_base + HAL_ADCMP_REG_MIU_ADDR_H,
                             (adcmp_dev->dma_addr.miu_addr >> 32) & 0x000F);
    }
    else
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->piu_base + HAL_PMADCMP_REG_DMA_EN, HAL_PMADCMP_DMA_INT_EN_BIT);
        HAL_ADCMP_WRITE_WORD(adcmp_dev->piu_base + HAL_PMADCMP_REG_MIU_SIZE_L, (adcmp_dev->dma_size) & 0xFFFF);
        HAL_ADCMP_WRITE_WORD(adcmp_dev->piu_base + HAL_PMADCMP_REG_MIU_SIZE_H, (adcmp_dev->dma_size >> 16) & 0xFFFF);
        HAL_ADCMP_WRITE_WORD(adcmp_dev->piu_base + HAL_PMADCMP_REG_MIU_ADDR_L, (adcmp_dev->dma_addr.miu_addr) & 0xFFFF);
        HAL_ADCMP_WRITE_WORD(adcmp_dev->piu_base + HAL_PMADCMP_REG_MIU_ADDR_M,
                             (adcmp_dev->dma_addr.miu_addr >> 16) & 0xFFFF);
        HAL_ADCMP_WRITE_WORD(adcmp_dev->piu_base + HAL_PMADCMP_REG_MIU_ADDR_H,
                             (adcmp_dev->dma_addr.miu_addr >> 32) & 0x000F);
    }

    HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_INT_EN, HAL_ADCMP_INJE_EN_BIT);
    //    HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_INT_EN, HAL_ADCMP_REGU_INT_EN_BIT);
    //    HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_INT_EN, HAL_ADCMP_INJE_INT_EN_BIT);
}

static void hal_adcmp_regular_seq(struct hal_adcmp_dev *adcmp_dev, u8 index, u8 channel)
{
    if (channel < 16)
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_GPIO_EN_L, BIT0 << channel);
    }
    else
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_GPIO_EN_H, BIT0 << (channel - 16));
    }

    HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->adc_base + HAL_ADCMP_REG_REGU_SEQ_1ST + ((index / 3) << 2),
                              (channel << ((index % 3) * HAL_ADCMP_REGU_LIST_OFFSET)),
                              (0x1F << ((index % 3) * HAL_ADCMP_REGU_LIST_OFFSET)));
}

static void hal_adcmp_inject_seq(struct hal_adcmp_dev *adcmp_dev, u8 index, u8 channel)
{
    if (channel < 16)
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_GPIO_EN_L, BIT0 << channel);
    }
    else
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_GPIO_EN_H, BIT0 << (channel - 16));
    }

    HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->adc_base + HAL_ADCMP_REG_INJ_SEQ_1ST + ((index / 3) << 2),
                              (channel << ((index % 3) * HAL_ADCMP_INJE_LIST_OFFSET)),
                              (0x1F << ((index % 3) * HAL_ADCMP_INJE_LIST_OFFSET)));
}

u32 hal_adcmp_get_ref_vol(struct hal_adcmp_dev *adcmp_dev, u8 channel)
{
    u32 voltage = 0;

    if (channel < 16)
    {
        voltage = (HAL_ADCMP_READ_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_REF_VOL_L) & (BIT0 << channel))
                      ? HAL_ADCMP_VOL_1P5
                      : HAL_ADCMP_VOL_3P3;
    }
    else
    {
        voltage = (HAL_ADCMP_READ_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_REF_VOL_H) & (BIT0 << (channel - 16)))
                      ? HAL_ADCMP_VOL_1P5
                      : HAL_ADCMP_VOL_3P3;
    }

    if ((HAL_ADCMP_READ_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_ANA_TEST) & HAL_ADCMP_REF_VOL_1P8_BIT)
        && (voltage == HAL_ADCMP_VOL_1P5))
    {
        voltage = HAL_ADCMP_VOL_1P8;
    }

    return voltage;
}

static int hal_adcmp_set_ref_vol(struct hal_adcmp_dev *adcmp_dev, u8 channel, u32 ref_vol)
{
    int ret = 0;

    switch (ref_vol)
    {
        case HAL_ADCMP_VOL_1P5:
            HAL_ADCMP_CLR_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_ANA_TEST, HAL_ADCMP_REF_VOL_1P8_BIT);
            if (channel < 16)
            {
                HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->adc_base + HAL_ADCMP_REG_REF_VOL_L, BIT0 << channel,
                                          BIT0 << channel);
            }
            else
            {
                HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->adc_base + HAL_ADCMP_REG_REF_VOL_H, BIT0 << (channel - 16),
                                          BIT0 << (channel - 16));
            }
            break;

        case HAL_ADCMP_VOL_1P8:
            HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_ANA_TEST, HAL_ADCMP_REF_VOL_1P8_BIT);
            if (channel < 16)
            {
                HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->adc_base + HAL_ADCMP_REG_REF_VOL_L, BIT0 << channel,
                                          BIT0 << channel);
            }
            else
            {
                HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->adc_base + HAL_ADCMP_REG_REF_VOL_H, BIT0 << (channel - 16),
                                          BIT0 << (channel - 16));
            }
            break;

        case HAL_ADCMP_VOL_3P3:
            HAL_ADCMP_CLR_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_ANA_TEST, HAL_ADCMP_REF_VOL_1P8_BIT);
            if (channel < 16)
            {
                HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->adc_base + HAL_ADCMP_REG_REF_VOL_L, 0, BIT0 << channel);
            }
            else
            {
                HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->adc_base + HAL_ADCMP_REG_REF_VOL_H, 0, BIT0 << (channel - 16));
            }
            break;

        default:
            adcmp_err("reference voltage is not supported\n");
            return -HAL_ADCMP_REF_VOL_ERR;
    }

    return ret;
}

static void hal_adcmp_seq_len(struct hal_adcmp_dev *adcmp_dev, u8 regu_len, u8 inje_len)
{
    HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->adc_base + HAL_ADCMP_REG_SEQ_LEN, inje_len << HAL_ADCMP_INJE_LEN_OFFSET,
                              HAL_ADCMP_INJE_LEN_MASK);
    HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->adc_base + HAL_ADCMP_REG_SEQ_LEN, regu_len << HAL_ADCMP_REGU_LEN_OFFSET,
                              HAL_ADCMP_REGU_LEN_MASK);
}

static void hal_adcmp_enable(struct hal_adcmp_dev *adcmp_dev, u8 enable)
{
    if (enable)
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_CTRL, HAL_ADCMP_SAR_EN_BIT);
        HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_BG_EN, HAL_ADCMP_BG_EN_BIT);
    }
    else
    {
        HAL_ADCMP_CLR_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_BG_EN, HAL_ADCMP_BG_EN_BIT);
        HAL_ADCMP_CLR_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_CTRL, HAL_ADCMP_SAR_EN_BIT);
    }
}

static u16 hal_adcmp_restore(struct hal_adcmp_dev *adcmp_dev, u8 channel, u16 reg_data)
{
    u32 adc_restore = 0;

    adc_restore =
        reg_data * (adcmp_dev->inter_res[channel] + adcmp_dev->exter_res[channel]) / adcmp_dev->inter_res[channel];
    adc_restore = (adc_restore >= 0xFFF) ? 0xFFFF : adc_restore;

    return (u16)adc_restore;
}

static int hal_adcmp_trigger_load(struct hal_adcmp_dev *adcmp_dev)
{
    if ((!adcmp_dev->inje_cfg.enable) && (!adcmp_dev->regu_cfg.enable))
    {
        adcmp_err("adcmp must be enabled before obtaining data\n");
        return -HAL_ADCMP_TRIGGER_ERR;
    }

    /*single mode conversion must be trigger start bit every time before obtaining data*/
    if ((adcmp_dev->inje_cfg.enable) && (adcmp_dev->inje_cfg.conver_mode == HAL_ADCMP_SINGLE_CONVER))
    {
        {
            HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_CTRL, HAL_ADCMP_INJE_STR_BIT);
            HAL_ADCMP_DELAY(10);
        }
    }

    /*sw trigger method must be set bit every time before obtaining data*/
    if (adcmp_dev->regu_cfg.trig_mode == HAL_ADCMP_SW_TRIGGER)
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_TRI_CRTL, HAL_ADCMP_REGU_SW_TRI_BIT);
        HAL_ADCMP_DELAY(20);
    }
    if (adcmp_dev->inje_cfg.trig_mode == HAL_ADCMP_SW_TRIGGER)
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_TRI_CRTL, HAL_ADCMP_INJE_SW_TRI_BIT);
        HAL_ADCMP_DELAY(10);
    }

    /*load data*/
    HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_LOAD_EN, HAL_ADCMP_LOAD_EN_BIT);
    HAL_ADCMP_DELAY(1);

    return 0;
}

void hal_adcmp_dma_en(struct hal_adcmp_dev *adcmp_dev, u8 enable)
{
    if (adcmp_dev->group)
    {
        HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->piu_base + HAL_ADCMP_REG_DMA_EN, enable << HAL_ADCMP_SW_RST_OFFSET,
                                  HAL_ADCMP_SW_RST_BIT);
        HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->piu_base + HAL_ADCMP_REG_DMA_EN, enable << HAL_ADCMP_DMA_EN_OFFSET,
                                  HAL_ADCMP_DMA_EN_BIT);
    }
    else
    {
        HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->piu_base + HAL_PMADCMP_REG_DMA_EN, enable << HAL_PMADCMP_SW_RST_OFFSET,
                                  HAL_PMADCMP_SW_RST_BIT);
        HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->piu_base + HAL_PMADCMP_REG_DMA_EN, enable << HAL_PMADCMP_DMA_EN_OFFSET,
                                  HAL_PMADCMP_DMA_EN_BIT);
    }
}

int hal_adcmp_dma_data(struct hal_adcmp_dev *adcmp_dev)
{
    int ret = 0;

    ret = hal_adcmp_trigger_load(adcmp_dev);
    if (ret)
        return ret;

    if (adcmp_dev->dma_callback)
    {
        ret = adcmp_dev->dma_callback(adcmp_dev);
        if (ret)
        {
            adcmp_err("dma data not completed\n");
            return -HAL_ADCMP_DMA_DONE_ERR;
        }
    }
    else
    {
        adcmp_err("unsupported dma mode\n");
        return -HAL_ADCMP_DMA_DONE_ERR;
    }

    HAL_ADCMP_CACHE_INVALIDATE(adcmp_dev->dma_addr.virt_addr, adcmp_dev->dma_size);
    memcpy(adcmp_dev->dma_data, adcmp_dev->dma_addr.virt_addr, adcmp_dev->dma_size);

    return 0;
}

void hal_adcmp_channel_data(struct hal_adcmp_dev *adcmp_dev, u8 channel, u16 *adc_data)
{
    int ret         = 0;
    u32 ref_vol     = 0;
    u16 adc_reg_val = 0;

    ret = hal_adcmp_chan_check(adcmp_dev, channel);
    if (ret)
    {
        *adc_data = 0;
        return;
    }

    ret = hal_adcmp_trigger_load(adcmp_dev);
    if (ret)
    {
        *adc_data = 0;
        return;
    }

    if (channel < 16)
    {
        ref_vol = HAL_ADCMP_READ_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_REF_VOL_L) & (BIT0 << channel);
    }
    else
    {
        ref_vol = HAL_ADCMP_READ_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_REF_VOL_H) & (BIT0 << (channel - 16));
    }

    if (ref_vol)
    {
        adc_reg_val = HAL_ADCMP_READ_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_ADC_DATA + (channel << 2));
        *adc_data   = adc_reg_val;
    }
    else
    {
        /* NOTE:
         *
         * if the reference voltage is 3.3V, it will be affected by external resistance
         * and data needs to be restored.
         */
        adc_reg_val = HAL_ADCMP_READ_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_ADC_DATA + (channel << 2));
        *adc_data   = hal_adcmp_restore(adcmp_dev, channel, adc_reg_val);
    }
}

int hal_adcmp_inject_trig_delay(struct hal_adcmp_dev *adcmp_dev, u32 p_delay, u32 n_delay)
{
    if (!adcmp_dev->inje_cfg.seq_len)
    {
        adcmp_err("trigger delay sample must use inject mode\n");
        return -HAL_ADCMP_TRIG_DELAY_ERR;
    }

    HAL_ADCMP_WRITE_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_P_DELAY_L, p_delay & 0xFFFF);
    HAL_ADCMP_WRITE_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_P_DELAY_H, (p_delay >> 16) & 0x3);
    HAL_ADCMP_WRITE_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_N_DELAY_L, n_delay);
    HAL_ADCMP_WRITE_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_N_DELAY_H, (n_delay >> 16) & 0x3);
    adcmp_dev->inje_cfg.p_delay = p_delay;
    adcmp_dev->inje_cfg.n_delay = n_delay;

    return 0;
}

void hal_adcmp_regular_enable(struct hal_adcmp_dev *adcmp_dev, u8 enable)
{
    if (enable)
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_CTRL, HAL_ADCMP_REGU_STR_BIT);
        if (adcmp_dev->regu_cfg.trig_mode == HAL_ADCMP_SW_TRIGGER)
            HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_TRI_CRTL, HAL_ADCMP_REGU_SW_TRI_BIT);
    }
    else
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_CTRL, HAL_ADCMP_REGU_END_BIT);
    }
    adcmp_dev->regu_cfg.enable = enable;
}

void hal_adcmp_inject_enable(struct hal_adcmp_dev *adcmp_dev, u8 enable)
{
    if (enable)
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_CTRL, HAL_ADCMP_INJE_STR_BIT);
        if (adcmp_dev->inje_cfg.trig_mode == HAL_ADCMP_SW_TRIGGER)
            HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_TRI_CRTL, HAL_ADCMP_INJE_SW_TRI_BIT);
    }
    else
    {
        HAL_ADCMP_SET_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_CTRL, HAL_ADCMP_INJE_END_BIT);
    }
    adcmp_dev->inje_cfg.enable = enable;
}

u8 hal_adcmp_get_regular_mode(struct hal_adcmp_dev *adcmp_dev)
{
    u8 value = 0;

    value = HAL_ADCMP_READ_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_TRI_CRTL);
    value &= HAL_ADCMP_REGU_TRIG_SEL_MASK;

    return value;
}

int hal_adcmp_regular_trig_mode(struct hal_adcmp_dev *adcmp_dev, enum hal_adcmp_trig_mode mode)
{
    if (mode >= HAL_ADCMP_NO_SUPPORT)
    {
        adcmp_err("out of regular trigger mode support range\n");
        return -HAL_ADCMP_REGU_MODE_ERR;
    }

    HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->adc_base + HAL_ADCMP_REG_TRI_CRTL, (mode << HAL_ADCMP_REGU_TRI_SEL),
                              HAL_ADCMP_REGU_TRIG_SEL_MASK);
    adcmp_dev->regu_cfg.trig_mode = mode;

    return 0;
}

u8 hal_adcmp_get_inject_mode(struct hal_adcmp_dev *adcmp_dev)
{
    u16 value = 0;

    value = HAL_ADCMP_READ_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_TRI_CRTL);
    value = (value & HAL_ADCMP_INJE_TRIG_SEL_MASK) >> HAL_ADCMP_INJE_TRI_SEL;

    return value;
}

int hal_adcmp_inject_trig_mode(struct hal_adcmp_dev *adcmp_dev, enum hal_adcmp_trig_mode mode)
{
    if (mode >= HAL_ADCMP_NO_SUPPORT)
    {
        adcmp_err("out of regular trigger mode support range\n");
        return -HAL_ADCMP_INJE_MODE_ERR;
    }

    HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->adc_base + HAL_ADCMP_REG_TRI_CRTL, (mode << HAL_ADCMP_INJE_TRI_SEL),
                              HAL_ADCMP_INJE_TRIG_SEL_MASK);
    adcmp_dev->inje_cfg.trig_mode = mode;

    return 0;
}

int hal_adcmp_freerun(struct hal_adcmp_dev *adcmp_dev, u8 avg_cnt, u16 sample_time)
{
    if (!adcmp_dev->regu_cfg.seq_len)
    {
        adcmp_err("freerun sample must use regular mode\n");
        return -HAL_ADCMP_FREERUN_ERR;
    }
    else if (sample_time > 0x1FF)
    {
        adcmp_err("freerun sample time maximum is 0x1FF\n");
    }

    HAL_ADCMP_WRITE_WORD(adcmp_dev->adc_base + HAL_ADCMP_REG_ONESHOT_PRD, (sample_time & 0x1FF));
    HAL_ADCMP_WRITE_WORD_MASK(adcmp_dev->adc_base + HAL_ADCMP_REG_AVG_CNT, (avg_cnt << HAL_ADCMP_AVG_CNT_OFFSET),
                              HAL_ADCMP_AVG_CNT_MASK);
    hal_adcmp_regular_trig_mode(adcmp_dev, HAL_ADCMP_FREEERUN);
    hal_adcmp_regular_enable(adcmp_dev, 1);
    adcmp_dev->regu_cfg.avg_cnt     = avg_cnt;
    adcmp_dev->regu_cfg.sample_time = sample_time;

    return 0;
}

u32 hal_adcmp_wdg_data_check(struct hal_adcmp_dev *adcmp_dev)
{
    u32 value = 0;

    value = HAL_ADCMP_READ_WORD(adcmp_dev->wdg_base + HAL_WDG_REG_DAT_FAIL_H) << 16
            | HAL_ADCMP_READ_WORD(adcmp_dev->wdg_base + HAL_WDG_REG_DAT_FAIL_L);

    return value;
}

enum hal_adcmp_int_type hal_adcmp_int_status(struct hal_adcmp_dev *adcmp_dev)
{
    u8 status = 0;

    status = HAL_ADCMP_READ_WORD(adcmp_dev->wdg_base + HAL_WDG_REG_FIQ_STA);

    if (status & HAL_WDG_INT_BIT)
        return HAL_ADCMP_WDG_INT;

    if (status & HAL_WDG_DMA_DONE_INT_BIT)
        return HAL_ADCMP_DMA_INT;

    return HAL_ADCMP_NO_INT;
}

void hal_adcmp_int_clear(struct hal_adcmp_dev *adcmp_dev, enum hal_adcmp_int_type type)
{
    switch (type)
    {
        case HAL_ADCMP_WDG_INT:
            HAL_ADCMP_SET_WORD(adcmp_dev->wdg_base + HAL_WDG_REG_FIQ_CLR, HAL_WDG_INT_BIT);
            HAL_ADCMP_CLR_WORD(adcmp_dev->wdg_base + HAL_WDG_REG_FIQ_CLR, HAL_WDG_INT_BIT);
            break;
        case HAL_ADCMP_DMA_INT:
            HAL_ADCMP_SET_WORD(adcmp_dev->wdg_base + HAL_WDG_REG_FIQ_CLR, HAL_WDG_DMA_DONE_INT_BIT);
            HAL_ADCMP_CLR_WORD(adcmp_dev->wdg_base + HAL_WDG_REG_FIQ_CLR, HAL_WDG_DMA_DONE_INT_BIT);
            break;
        case HAL_ADCMP_NO_INT:
            break;
        default:
            break;
    }
}

int hal_adcmp_init(struct hal_adcmp_dev *adcmp_dev)
{
    u8  i      = 0;
    int ret    = 0;
    u8  adc_ch = 0;

    if (adcmp_dev->group)
        adc_ch = HAL_ADCMP_CH_NUM;
    else
        adc_ch = HAL_PMADCMP_CH_NUM;

    for (i = 0; i < adc_ch; i++)
    {
        ret = hal_adcmp_chan_check(adcmp_dev, i);
        if (ret)
        {
            adcmp_err("adcmp channel no support\n");
            return ret;
        }
    }

    adcmp_dev->adc_base = adcmp_dev->bank_base[0];
    adcmp_dev->wdg_base = adcmp_dev->bank_base[1];
    adcmp_dev->piu_base = adcmp_dev->bank_base[2];
    adcmp_dev->opt_base = adcmp_dev->bank_base[3];

    adcmp_dev->inje_cfg.conver_mode = HAL_ADCMP_SINGLE_CONVER;
    adcmp_dev->inje_cfg.trig_method = HAL_ADCMP_SEQUEN_TRIG;
    adcmp_dev->regu_cfg.conver_mode = HAL_ADCMP_CONTIN_CONVER;
    adcmp_dev->regu_cfg.trig_method = HAL_ADCMP_SEQUEN_TRIG;

    if (HAL_ADCMP_READ_WORD(adcmp_dev->opt_base + HAL_ADCMP_OTP_PS) & BIT0)
    {
        for (i = 0; i < adc_ch; i++)
        {
            adcmp_dev->inter_res[i] = (i % 2) ? (HAL_ADCMP_READ_WORD(adcmp_dev->opt_base + HAL_ADCMP_OTP_CH) >> 8)
                                              : (HAL_ADCMP_READ_WORD(adcmp_dev->opt_base + HAL_ADCMP_OTP_CH) & 0xFF);
        }
    }
    else
    {
        memset(adcmp_dev->inter_res, 20000, sizeof(adcmp_dev->inter_res));
    }

    for (i = 0; i < adc_ch; i++)
    {
        hal_adcmp_wdg_en(adcmp_dev, i, 1);
        hal_adcmp_wdg_range(adcmp_dev, i, adcmp_dev->upper_bd[i], adcmp_dev->lower_bd[i]);
        hal_adcmp_set_ref_vol(adcmp_dev, i, adcmp_dev->ref_vol[i]);
    }

    hal_adcmp_enable(adcmp_dev, 1);
    hal_adcmp_seq_len(adcmp_dev, adcmp_dev->regu_cfg.seq_len, adcmp_dev->inje_cfg.seq_len);

    for (i = 0; i < HAL_ADCMP_MAX_CH; i++)
    {
        hal_adcmp_inject_seq(adcmp_dev, i, HAL_ADCMP_INVALID_CHAN);
        hal_adcmp_regular_seq(adcmp_dev, i, HAL_ADCMP_INVALID_CHAN);
    }
    for (i = 0; i < adcmp_dev->inje_cfg.seq_len; i++)
    {
        hal_adcmp_inject_seq(adcmp_dev, i, adcmp_dev->inje_cfg.ch_list[i]);
    }
    for (i = 0; i < adcmp_dev->regu_cfg.seq_len; i++)
    {
        hal_adcmp_regular_seq(adcmp_dev, i, adcmp_dev->regu_cfg.ch_list[i]);
    }

    if (adcmp_dev->dma_en)
    {
        hal_adcmp_dma_config(adcmp_dev);
    }

    hal_adcmp_inject_con_mode(adcmp_dev, adcmp_dev->inje_cfg.conver_mode);
    hal_adcmp_regular_con_mode(adcmp_dev, adcmp_dev->regu_cfg.conver_mode);
    hal_adcmp_inject_trig_method(adcmp_dev, adcmp_dev->inje_cfg.trig_method);
    hal_adcmp_regular_trig_method(adcmp_dev, adcmp_dev->regu_cfg.trig_method);
    hal_adcmp_comp_cal_en(adcmp_dev);

    return ret;
}

void hal_adcmp_deinit(struct hal_adcmp_dev *adcmp_dev)
{
    u8 i      = 0;
    u8 adc_ch = 0;

    if (adcmp_dev->group)
        adc_ch = HAL_ADCMP_CH_NUM;
    else
        adc_ch = HAL_PMADCMP_CH_NUM;

    for (i = 0; i < adc_ch; i++)
    {
        hal_adcmp_wdg_en(adcmp_dev, i, 0);
        hal_adcmp_wdg_range(adcmp_dev, i, 0, 0);
        hal_adcmp_set_ref_vol(adcmp_dev, i, HAL_ADCMP_VOL_1P8);
    }

    hal_adcmp_enable(adcmp_dev, 0);
    hal_adcmp_seq_len(adcmp_dev, 0, 0);

    for (i = 0; i < HAL_ADCMP_MAX_CH; i++)
    {
        hal_adcmp_inject_seq(adcmp_dev, i, HAL_ADCMP_INVALID_CHAN);
        hal_adcmp_regular_seq(adcmp_dev, i, HAL_ADCMP_INVALID_CHAN);
    }

    hal_adcmp_inject_con_mode(adcmp_dev, 0);
    hal_adcmp_regular_con_mode(adcmp_dev, 0);
    hal_adcmp_inject_trig_method(adcmp_dev, 0);
    hal_adcmp_regular_trig_method(adcmp_dev, 0);

    hal_adcmp_regular_trig_mode(adcmp_dev, 0);
    hal_adcmp_regular_enable(adcmp_dev, 0);
    hal_adcmp_inject_trig_mode(adcmp_dev, 0);
    hal_adcmp_inject_enable(adcmp_dev, 0);
    hal_adcmp_inject_trig_delay(adcmp_dev, 0, 0);
    hal_adcmp_freerun(adcmp_dev, 0, 0);
}
