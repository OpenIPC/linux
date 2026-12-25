/*
 * hal_adcmp.h- Sigmastar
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

#ifndef _HAL_ADCMP_H_
#define _HAL_ADCMP_H_

#include <adcmp_os.h>

#ifdef CONFIG_ARM64
#define HAL_ADCMP_READ_WORD(_reg)        (*(volatile u16 *)(u64)(_reg))
#define HAL_ADCMP_WRITE_WORD(_reg, _val) ((*(volatile u16 *)(u64)(_reg)) = (u16)(_val))
#define HAL_ADCMP_WRITE_WORD_MASK(_reg, _val, _mask) \
    ((*(volatile u16 *)(u64)(_reg)) = ((*(volatile u16 *)(u64)(_reg)) & ~(_mask)) | ((u16)(_val) & (_mask)))
#define HAL_ADCMP_SET_WORD(_reg, _mask) \
    ((*(volatile u16 *)(u64)(_reg)) = (u16)((*(volatile u16 *)(u64)(_reg)) | (_mask)))
#define HAL_ADCMP_CLR_WORD(_reg, _mask) \
    ((*(volatile u16 *)(u64)(_reg)) = (u16)((*(volatile u16 *)(u64)(_reg)) & ~(_mask)))
#else
#define HAL_ADCMP_READ_WORD(_reg)        (*(volatile u16 *)(u32)(_reg))
#define HAL_ADCMP_WRITE_WORD(_reg, _val) ((*(volatile u16 *)(u32)(_reg)) = (u16)(_val))
#define HAL_ADCMP_WRITE_WORD_MASK(_reg, _val, _mask) \
    ((*(volatile u16 *)(u32)(_reg)) = ((*(volatile u16 *)(u32)(_reg)) & ~(_mask)) | ((u16)(_val) & (_mask)))
#define HAL_ADCMP_SET_WORD(_reg, _mask) \
    ((*(volatile u16 *)(u32)(_reg)) = (u16)((*(volatile u16 *)(u32)(_reg)) | (_mask)))
#define HAL_ADCMP_CLR_WORD(_reg, _mask) \
    ((*(volatile u16 *)(u32)(_reg)) = (u16)((*(volatile u16 *)(u32)(_reg)) & ~(_mask)))
#endif

#if !defined(BIT0) && !defined(BIT1)
#define BIT0  0x0001
#define BIT1  0x0002
#define BIT2  0x0004
#define BIT3  0x0008
#define BIT4  0x0010
#define BIT5  0x0020
#define BIT6  0x0040
#define BIT7  0x0080
#define BIT8  0x0100
#define BIT9  0x0200
#define BIT10 0x0400
#define BIT11 0x0800
#define BIT12 0x1000
#define BIT13 0x2000
#define BIT14 0x4000
#define BIT15 0x8000
#endif

#define HAL_ADCMP_CH_NUM   (2)
#define HAL_PMADCMP_CH_NUM (24)

#define HAL_ADCMP_BANK_NUM     (4)
#define HAL_ADCMP_MAX_CH       (24)
#define HAL_ADCMP_REGU_CH      (23)
#define HAL_ADCMP_INJE_CH      (12)
#define HAL_ADCMP_INVALID_CHAN (24)

/* adcmp register*/
#define HAL_ADCMP_REG_CAL_EN      (0X20 << 2)
#define HAL_ADCMP_AUTO_CAL_EN_BIT BIT0

#define HAL_ADCMP_REG_BG_EN (0x30 << 2)
#define HAL_ADCMP_BG_EN_BIT BIT2

#define HAL_ADCMP_REG_ANA_TEST    (0x31 << 2)
#define HAL_ADCMP_REF_VOL_1P8_BIT BIT13

#define HAL_ADCMP_REG_REF_VOL_L   (0x32 << 2)
#define HAL_ADCMP_REG_REF_VOL_H   (0x33 << 2)
#define HAL_ADCMP_REG_GPIO_EN_L   (0x34 << 2)
#define HAL_ADCMP_REG_GPIO_EN_H   (0x35 << 2)
#define HAL_ADCMP_REG_P_DELAY_L   (0x37 << 2)
#define HAL_ADCMP_REG_P_DELAY_H   (0x38 << 2)
#define HAL_ADCMP_REG_N_DELAY_L   (0x39 << 2)
#define HAL_ADCMP_REG_N_DELAY_H   (0x3A << 2)
#define HAL_ADCMP_REG_INJE_OFFSET (0x40 << 2)
#define HAL_ADCMP_REG_ONESHOT_PRD (0x4E << 2)

#define HAL_ADCMP_REG_CTRL      (0x50 << 2)
#define HAL_ADCMP_SAR_EN_BIT    BIT0
#define HAL_ADCMP_REGU_CONT_BIT BIT1
#define HAL_ADCMP_INJE_CONT_BIT BIT2
#define HAL_ADCMP_REGU_STR_BIT  BIT4
#define HAL_ADCMP_INJE_STR_BIT  BIT5
#define HAL_ADCMP_REGU_END_BIT  BIT6
#define HAL_ADCMP_INJE_END_BIT  BIT7
#define HAL_ADCMP_DATA_ALIGN    BIT13

#define HAL_ADCMP_REG_SEQ_LEN     (0x51 << 2)
#define HAL_ADCMP_INJE_LEN_OFFSET 0
#define HAL_ADCMP_REGU_LEN_OFFSET 8
#define HAL_ADCMP_INJE_LEN_MASK   (BIT0 | BIT1 | BIT2 | BIT3)
#define HAL_ADCMP_REGU_LEN_MASK   (BIT8 | BIT9 | BIT10 | BIT11 | BIT12)

#define HAL_ADCMP_REG_INJ_SEQ_1ST  (0x52 << 2)
#define HAL_ADCMP_INJE_LIST_OFFSET 5

#define HAL_ADCMP_REG_REGU_SEQ_1ST (0x56 << 2)
#define HAL_ADCMP_REGU_LIST_OFFSET 5

#define HAL_ADCMP_REG_TRI_CRTL       (0x5E << 2)
#define HAL_ADCMP_REGU_TRI_SEL       0
#define HAL_ADCMP_INJE_TRI_SEL       4
#define HAL_ADCMP_INJE_SW_TRI_BIT    BIT8
#define HAL_ADCMP_REGU_SW_TRI_BIT    BIT9
#define HAL_ADCMP_REGU_TRI_MET_BIT   BIT10
#define HAL_ADCMP_INJE_TRI_MET_BIT   BIT11
#define HAL_ADCMP_REGU_TRIG_SEL_MASK (BIT0 | BIT1 | BIT2 | BIT3)
#define HAL_ADCMP_INJE_TRIG_SEL_MASK (BIT4 | BIT5 | BIT6 | BIT7)

#define HAL_ADCMP_REG_AVG_CNT    (0x5F << 2)
#define HAL_ADCMP_AVG_CNT_OFFSET 1
#define HAL_ADCMP_AVG_CNT_MASK   (BIT1 | BIT2)

#define HAL_ADCMP_REG_LOAD_EN (0x60 << 2)
#define HAL_ADCMP_LOAD_EN_BIT BIT0

#define HAL_ADCMP_REG_ADC_DATA (0x65 << 2)

#define HAL_ADCMP_REG_INT_EN      (0x7D << 2)
#define HAL_ADCMP_INJE_EN_BIT     BIT0
#define HAL_ADCMP_REGU_INT_EN_BIT BIT1
#define HAL_ADCMP_INJE_INT_EN_BIT BIT2

#define HAL_ADCMP_REG_ADC_OFFSET (0x7E << 2)
#define HAL_ADCMP_OFFSET_OPR     8
#define HAL_ADCMP_OFFSET_CALIBRA 9
#define HAL_ADCMP_CALIBRA_MASK   (BIT9 | BIT10 | BIT11 | BIT12 | BIT13)

/* dma register*/
#define HAL_ADCMP_REG_DMA_EN       (0x40 << 2)
#define HAL_ADCMP_DMA_EN_BIT       BIT0
#define HAL_ADCMP_SW_RST_BIT       BIT1
#define HAL_ADCMP_REG_MIU_ADDR_L   (0x41 << 2)
#define HAL_ADCMP_REG_MIU_ADDR_M   (0x42 << 2)
#define HAL_ADCMP_REG_MIU_ADDR_H   (0x43 << 2)
#define HAL_ADCMP_REG_MIU_SIZE_L   (0x44 << 2)
#define HAL_ADCMP_REG_MIU_SIZE_H   (0x45 << 2)
#define HAL_ADCMP_REG_MIU_PRIOR    (0x46 << 2)
#define HAL_ADCMP_REG_DMA_INT_EN   (0x47 << 2)
#define HAL_ADCMP_DMA_INT_EN_BIT   BIT0
#define HAL_ADCMP_DMA_INT_FLAG_BIT BIT8
#define HAL_ADCMP_DMA_EN_OFFSET    0
#define HAL_ADCMP_SW_RST_OFFSET    1

#define HAL_PMADCMP_REG_DMA_EN       (0x3C << 2)
#define HAL_PMADCMP_DMA_EN_BIT       BIT0
#define HAL_PMADCMP_SW_RST_BIT       BIT1
#define HAL_PMADCMP_MIU_PRIOR        BIT4
#define HAL_PMADCMP_DMA_INT_EN_BIT   BIT8
#define HAL_PMADCMP_DMA_INT_FLAG_BIT BIT9
#define HAL_PMADCMP_REG_MIU_ADDR_L   (0x3D << 2)
#define HAL_PMADCMP_REG_MIU_ADDR_M   (0x3E << 2)
#define HAL_PMADCMP_REG_MIU_ADDR_H   (0x3F << 2)
#define HAL_PMADCMP_REG_MIU_SIZE_L   (0x40 << 2)
#define HAL_PMADCMP_REG_MIU_SIZE_H   (0x41 << 2)
#define HAL_PMADCMP_DMA_EN_OFFSET    0
#define HAL_PMADCMP_SW_RST_OFFSET    1

/* analog watchdog register*/
#define HAL_WDG_REG_DAT_LOW        (0x00 << 2)
#define HAL_WDG_REG_DAT_HIGH       (0x01 << 2)
#define HAL_WDG_REG_INT_EN_L       (0x30 << 2)
#define HAL_WDG_REG_INT_EN_H       (0x31 << 2)
#define HAL_WDG_REG_DAT_FAIL_L     (0x32 << 2)
#define HAL_WDG_REG_DAT_FAIL_H     (0x33 << 2)
#define HAL_WDG_REG_CH_DONE_INT_EN (0x40 << 2)

#define HAL_WDG_REG_FIQ_CLR      (0x63 << 2)
#define HAL_WDG_REG_FIQ_STA      (0x65 << 2)
#define HAL_WDG_INT_BIT          BIT0
#define HAL_WDG_SEQ_DONE_INT_BIT BIT1
#define HAL_WDG_ONE_CH_INT_BIT   BIT2
#define HAL_WDG_DMA_DONE_INT_BIT BIT3

/* opt register */
#define HAL_ADCMP_OTP_CH (0x52 << 2)
#define HAL_ADCMP_OTP_PS (0x53 << 2)

enum hal_adcmp_err
{
    HAL_ADCMP_FREERUN_ERR = 1,
    HAL_ADCMP_REGU_MODE_ERR,
    HAL_ADCMP_INJE_MODE_ERR,
    HAL_ADCMP_TRIG_DELAY_ERR,
    HAL_ADCMP_CHANNEL_ERR,
    HAL_ADCMP_REF_VOL_ERR,
    HAL_ADCMP_TRIGGER_ERR,
    HAL_ADCMP_DMA_DONE_ERR,
};

enum hal_adcmp_int_type
{
    HAL_ADCMP_WDG_INT,
    HAL_ADCMP_DMA_INT,
    HAL_ADCMP_NO_INT,
};

enum hal_adcmp_conver_mod
{
    HAL_ADCMP_SINGLE_CONVER = 0,
    HAL_ADCMP_CONTIN_CONVER = 1,
};

enum hal_adcmp_trig_method
{
    HAL_ADCMP_CONVER_TRIG = 0,
    HAL_ADCMP_SEQUEN_TRIG = 1,
};

enum hal_adcmp_ref_vol
{
    HAL_ADCMP_VOL_1P5 = 1500,
    HAL_ADCMP_VOL_1P8 = 1800,
    HAL_ADCMP_VOL_3P3 = 3300,
};

enum hal_adcmp_trig_mode
{
    HAL_ADCMP_P0_RISE_EDGE = 0,
    HAL_ADCMP_N0_RISE_EDGE,
    HAL_ADCMP_P1_RISE_EDGE,
    HAL_ADCMP_N1_RISE_EDGE,
    HAL_ADCMP_P2_RISE_EDGE,
    HAL_ADCMP_N2_RISE_EDGE,
    HAL_ADCMP_P3_RISE_EDGE,
    HAL_ADCMP_N3_RISE_EDGE,
    HAL_ADCMP_P4_RISE_EDGE,
    HAL_ADCMP_N4_RISE_EDGE,
    HAL_ADCMP_P5_RISE_EDGE,
    HAL_ADCMP_N5_RISE_EDGE,
    HAL_ADCMP_SW_TRIGGER,
    HAL_ADCMP_EXT_TRIGGER,
    HAL_ADCMP_FREEERUN,
    HAL_ADCMP_NO_SUPPORT,
};

struct hal_adcmp_dma_addr
{
    u64 miu_addr;
    u64 phys_addr;
    u8 *virt_addr;
};

struct hal_adcmp_inject
{
    u8  enable;
    u8  seq_len;
    u32 p_delay;
    u32 n_delay;
    u8  trig_mode;
    u8  conver_mode;
    u8  trig_method;
    u8  ch_list[HAL_ADCMP_INJE_CH];
};

struct hal_adcmp_regular
{
    u8  enable;
    u8  seq_len;
    u8  avg_cnt;
    u8  trig_mode;
    u8  conver_mode;
    u8  trig_method;
    u16 sample_time;
    u8  ch_list[HAL_ADCMP_REGU_CH];
};

struct hal_adcmp_dev
{
    u32                       group;
    u8                        dma_en;
    u32                       dma_size;
    u16 *                     dma_data;
    u64                       adc_base;
    u64                       wdg_base;
    u64                       piu_base;
    u64                       opt_base;
    struct hal_adcmp_regular  regu_cfg;
    struct hal_adcmp_inject   inje_cfg;
    struct hal_adcmp_dma_addr dma_addr;
    int (*dma_callback)(void *);
    u32 ref_vol[HAL_ADCMP_MAX_CH];
    u32 lower_bd[HAL_ADCMP_MAX_CH];
    u32 upper_bd[HAL_ADCMP_MAX_CH];
    u32 inter_res[HAL_ADCMP_MAX_CH];
    u32 exter_res[HAL_ADCMP_MAX_CH];
    u64 bank_base[HAL_ADCMP_BANK_NUM];
};

void hal_adcmp_dma_en(struct hal_adcmp_dev *adcmp_dev, u8 enable);
int  hal_adcmp_dma_data(struct hal_adcmp_dev *adcmp_dev);
void hal_adcmp_channel_data(struct hal_adcmp_dev *adcmp_dev, u8 channel, u16 *adc_data);
int  hal_adcmp_inject_trig_delay(struct hal_adcmp_dev *adcmp_dev, u32 p_delay, u32 n_delay);
void hal_adcmp_regular_enable(struct hal_adcmp_dev *adcmp_dev, u8 enable);
void hal_adcmp_inject_enable(struct hal_adcmp_dev *adcmp_dev, u8 enable);
int  hal_adcmp_regular_trig_mode(struct hal_adcmp_dev *adcmp_dev, enum hal_adcmp_trig_mode mode);
int  hal_adcmp_inject_trig_mode(struct hal_adcmp_dev *adcmp_dev, enum hal_adcmp_trig_mode mode);
int  hal_adcmp_wdg_en(struct hal_adcmp_dev *adcmp_dev, u8 channel, u8 enable);
int  hal_adcmp_freerun(struct hal_adcmp_dev *adcmp_dev, u8 avg_cnt, u16 sample_time);
u32  hal_adcmp_wdg_data_check(struct hal_adcmp_dev *adcmp_dev);
void hal_adcmp_wdg_range(struct hal_adcmp_dev *adcmp_dev, u8 channel, u16 dat_high, u16 dat_low);
void hal_adcmp_int_clear(struct hal_adcmp_dev *adcmp_dev, enum hal_adcmp_int_type type);
int  hal_adcmp_init(struct hal_adcmp_dev *adcmp_dev);
void hal_adcmp_deinit(struct hal_adcmp_dev *adcmp_dev);

enum hal_adcmp_int_type hal_adcmp_int_status(struct hal_adcmp_dev *adcmp_dev);

#endif
