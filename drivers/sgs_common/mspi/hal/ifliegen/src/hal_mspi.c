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

#include <mspi_os.h>
#if (defined CONFIG_BDMA_SUPPORT) || (defined CONFIG_SGS_BDMA)
#include <drv_bdma.h>
#endif
#if (defined CONFIG_GPIO_SUPPORT) || (defined CONFIG_SGS_GPIO)
#include <drv_gpio.h>
#endif
#include <hal_mspi.h>
#include <hal_mspireg.h>

#define HAL_MSPI_USE_LOCK 0

#ifdef CONFIG_ARM64
#define HAL_MSPI_READ_WORD(_reg)        (*(volatile u16 *)(u64)(_reg))
#define HAL_MSPI_WRITE_WORD(_reg, _val) ((*(volatile u16 *)(u64)(_reg)) = (u16)(_val))
#define HAL_MSPI_WRITE_WORD_MASK(_reg, _val, _mask) \
    ((*(volatile u16 *)(u64)(_reg)) = ((*(volatile u16 *)(u64)(_reg)) & ~(_mask)) | ((u16)(_val) & (_mask)))
#else
#define HAL_MSPI_READ_WORD(_reg)        (*(volatile u16 *)(u32)(_reg))
#define HAL_MSPI_WRITE_WORD(_reg, _val) ((*(volatile u16 *)(u32)(_reg)) = (u16)(_val))
#define HAL_MSPI_WRITE_WORD_MASK(_reg, _val, _mask) \
    ((*(volatile u16 *)(u32)(_reg)) = ((*(volatile u16 *)(u32)(_reg)) & ~(_mask)) | ((u16)(_val) & (_mask)))
#endif

#define HAL_MSPI_READ(_reg_)                    HAL_MSPI_READ_WORD(hal->base + ((_reg_) << 2))
#define HAL_MSPI_WRITE(_reg_, _val_)            HAL_MSPI_WRITE_WORD(hal->base + ((_reg_) << 2), (_val_))
#define HAL_MSPI_WRITE_MASK(_reg_, _val_, mask) HAL_MSPI_WRITE_WORD_MASK(hal->base + ((_reg_) << 2), (_val_), (mask))

#define HAL_MSPI_READ_INDEX  0x0
#define HAL_MSPI_WRITE_INDEX 0x1

#define HAL_MSPI_TIMEOUT_CNT 30000

#define HAL_MSPI_DMA_MODE_MAX 3

typedef enum
{
    HAL_MSPI_OFF = 0,
    HAL_MSPI_ON,
} hal_mspi_cs_state;

typedef enum
{
    HAL_MSPI_CS0 = 0,
    HAL_MSPI_CS1,
    HAL_MSPI_CS2,
} hal_mspi_cs_ch;

typedef struct
{
    u8 tr_start; // time from trigger to first SPI clock
    u8 tr_end;   // time from last SPI clock to transferred done
    u8 tb;       // time between byte to byte transfer
    u8 trw;      // time between last write and first read
} hal_mspi_dc;

typedef enum
{
    HAL_MSPI_TRSTART,
    HAL_MSPI_TREND,
    HAL_MSPI_TB,
    HAL_MSPI_TRW
} hal_mspi_dc_type;

typedef enum
{
    HAL_MSPI_POL,
    HAL_MSPI_PHA,
    HAL_MSPI_CLK
} hal_mspi_clk_type;

typedef struct
{
    u8 write_bits[8]; // bits will be transferred in write buffer
    u8 read_bits[8];  // bits Will be transferred in read buffer
} hal_mspi_frame;

#if HAL_MSPI_USE_LOCK
static CamOsMutex_t hal_mspi_lock;
#define hal_mspi_lock()   CamOsMutexLock(&hal_mspi_lock);
#define hal_mspi_unlock() CamOsMutexUnlock(&hal_mspi_lock);
#else
#define hal_mspi_lock()
#define hal_mspi_unlock()
#endif

#if (defined CONFIG_BDMA_SUPPORT) || (defined CONFIG_SGS_BDMA)
static int hal_mspi_get_bdma_ch(u8 channel)
{
    switch (channel)
    {
        case 0:
            return BDMA2_CH1;
        case 1:
            return BDMA2_CH2;
        default:
            return -HAL_MSPI_BDMA_CH_INVAILD;
    }
}
#define HAL_MSPI_BDMA_SEL_WRITE (0x0)
#define HAL_MSPI_BDMA_SEL_READ  (0x1)
static int hal_mspi_get_bdma_path(u8 ch, u8 mode)
{
    // mode 0:write;  1:read
    if (mode)
    {
        switch (ch)
        {
            case 0:
                return BDMA_SRC_MSPI0;
            case 1:
                return BDMA_SRC_MSPI1;
            default:
                return -HAL_MSPI_BDMA_PATH_INVAILD;
        }
    }
    else
    {
        switch (ch)
        {
            case 0:
                return BDMA_DST_MSPI0;
            case 1:
                return BDMA_DST_MSPI1;
            default:
                return -HAL_MSPI_BDMA_PATH_INVAILD;
        }
    }

    return -HAL_MSPI_BDMA_CH_INVAILD;
}
#endif

static void hal_mspi_enable(struct hal_mspi *hal, u8 enable)
{
    hal_mspi_lock();
    if (enable)
    {
        HAL_MSPI_WRITE(HAL_MSPI_CTRL, HAL_MSPI_READ(HAL_MSPI_CTRL) | HAL_MSPI_REG_INT_ENABLE);
    }
    else
    {
        HAL_MSPI_WRITE(HAL_MSPI_CTRL, HAL_MSPI_READ(HAL_MSPI_CTRL) & (~HAL_MSPI_REG_INT_ENABLE));
    }
    hal_mspi_unlock();
}

static void hal_mspi_init(struct hal_mspi *hal)
{
    hal_mspi_lock();
    HAL_MSPI_WRITE(HAL_MSPI_CTRL, HAL_MSPI_READ(HAL_MSPI_CTRL) | (HAL_MSPI_REG_RESET | HAL_MSPI_REG_ENABLE));

    if (hal->clk_out_mode)
    {
        HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_CLK_NOT_GATED, HAL_MSPI_REG_CLK_NOT_GATED_MASK,
                            HAL_MSPI_REG_CLK_NOT_GATED_MASK);
    }

    hal_mspi_unlock();
    hal_mspi_enable(hal, 1);
}

static void hal_mspi_reset_dc_cfg(struct hal_mspi *hal)
{
    hal_mspi_lock();
    // DC reset
    HAL_MSPI_WRITE(HAL_MSPI_REG_DC_TR_START, 0x00);
    HAL_MSPI_WRITE(HAL_MSPI_REG_DC_TB, 0x00);
    hal_mspi_unlock();
}

static u8 hal_mspi_dc_cfg_max(hal_mspi_dc_type type)
{
    switch (type)
    {
        case HAL_MSPI_TRSTART:
            return HAL_MSPI_REG_DC_TRSTART_MAX;
        case HAL_MSPI_TREND:
            return HAL_MSPI_REG_DC_TREND_MAX;
        case HAL_MSPI_TB:
            return HAL_MSPI_REG_DC_TB_MAX;
        case HAL_MSPI_TRW:
            return HAL_MSPI_REG_DC_TRW_MAX;
        default:
            return 0;
    }
}

static void hal_mspi_set_dc_timing(struct hal_mspi *hal, hal_mspi_dc_type type, u8 timing)
{
    u16 value = 0;
    hal_mspi_lock();
    switch (type)
    {
        case HAL_MSPI_TRSTART:
            value = HAL_MSPI_READ(HAL_MSPI_REG_DC_TR_START);
            value &= (~HAL_MSPI_REG_DC_MASK);
            value |= timing;
            HAL_MSPI_WRITE(HAL_MSPI_REG_DC_TR_START, value);
            break;
        case HAL_MSPI_TREND:
            value = HAL_MSPI_READ(HAL_MSPI_REG_DC_TR_END);
            value &= HAL_MSPI_REG_DC_MASK;
            value |= timing << HAL_MSPI_REG_DC_BIT;
            HAL_MSPI_WRITE(HAL_MSPI_REG_DC_TR_END, value);
            break;
        case HAL_MSPI_TB:
            value = HAL_MSPI_READ(HAL_MSPI_REG_DC_TB);
            value &= (~HAL_MSPI_REG_DC_MASK);
            value |= timing;
            HAL_MSPI_WRITE(HAL_MSPI_REG_DC_TB, value);
            break;
        case HAL_MSPI_TRW:
            value = HAL_MSPI_READ(HAL_MSPI_REG_DC_TRW);
            value &= HAL_MSPI_REG_DC_MASK;
            value |= timing << HAL_MSPI_REG_DC_BIT;
            HAL_MSPI_WRITE(HAL_MSPI_REG_DC_TRW, value);
            break;
    }

    hal_mspi_unlock();
}

static int hal_dc_set_tr_start(struct hal_mspi *hal, u8 tr_start)
{
    u8  tr_start_max;
    int ret = HAL_MSPI_OK;

    tr_start_max = hal_mspi_dc_cfg_max(HAL_MSPI_TRSTART);
    if (tr_start > tr_start_max)
        ret = -HAL_MSPI_PARAM_OVERFLOW;
    else
        hal_mspi_set_dc_timing(hal, HAL_MSPI_TRSTART, tr_start);
    return ret;
}

static int hal_dc_set_tr_end(struct hal_mspi *hal, u8 tr_end)
{
    u8  tr_end_max;
    int ret = HAL_MSPI_OK;

    tr_end_max = hal_mspi_dc_cfg_max(HAL_MSPI_TREND);
    if (tr_end > tr_end_max)
        ret = -HAL_MSPI_PARAM_OVERFLOW;
    else
        hal_mspi_set_dc_timing(hal, HAL_MSPI_TREND, tr_end);
    return ret;
}

static int hal_dc_set_tb(struct hal_mspi *hal, u8 tb)
{
    u8  tb_max;
    int ret = HAL_MSPI_OK;

    tb_max = hal_mspi_dc_cfg_max(HAL_MSPI_TB);
    if (tb > tb_max)
        ret = -HAL_MSPI_PARAM_OVERFLOW;
    else
        hal_mspi_set_dc_timing(hal, HAL_MSPI_TB, tb);
    return ret;
}

static int hal_dc_set_trw(struct hal_mspi *hal, u8 trw)
{
    u8  trw_max;
    int ret = HAL_MSPI_OK;

    trw_max = hal_mspi_dc_cfg_max(HAL_MSPI_TRW);
    if (trw > trw_max)
        ret = -HAL_MSPI_PARAM_OVERFLOW;
    else
        hal_mspi_set_dc_timing(hal, HAL_MSPI_TRW, trw);
    return ret;
}

static int hal_mspi_dc_cfg(struct hal_mspi *hal, hal_mspi_dc *cfg)
{
    int ret = HAL_MSPI_OK;

    if (cfg == NULL)
    {
        hal_mspi_reset_dc_cfg(hal);
        return HAL_MSPI_OK;
    }
    ret = hal_dc_set_tr_start(hal, cfg->tr_start);
    if (ret != HAL_MSPI_OK)
        goto err_exit;
    ret = hal_dc_set_tr_end(hal, cfg->tr_end);
    if (ret != HAL_MSPI_OK)
        goto err_exit;
    ret = hal_dc_set_tb(hal, cfg->tb);
    if (ret != HAL_MSPI_OK)
        goto err_exit;
    ret = hal_dc_set_trw(hal, cfg->trw);
    if (ret != HAL_MSPI_OK)
        goto err_exit;
    return HAL_MSPI_OK;

err_exit:
    ret = -HAL_MSPI_DCCONFIG_ERROR;
    return ret;
}

static void hal_mspi_set_clk_timing(struct hal_mspi *hal, hal_mspi_clk_type type, u8 value)
{
    u16 reg_value = 0;
    hal_mspi_lock();
    switch (type)
    {
        case HAL_MSPI_POL:
            reg_value = HAL_MSPI_READ(HAL_MSPI_REG_CLK_CLOCK);
            reg_value &= ~(HAL_MSPI_REG_CLK_POLARITY_MASK);
            reg_value |= value << HAL_MSPI_REG_CLK_POLARITY_BIT;
            break;
        case HAL_MSPI_PHA:
            reg_value = HAL_MSPI_READ(HAL_MSPI_REG_CLK_CLOCK);
            reg_value &= ~(HAL_MSPI_REG_CLK_PHASE_MASK);
            reg_value |= value << HAL_MSPI_REG_CLK_PHASE_BIT;
            break;
        case HAL_MSPI_CLK:
            reg_value = HAL_MSPI_READ(HAL_MSPI_REG_CLK_CLOCK);
            reg_value &= HAL_MSPI_REG_CLK_CLOCK_MASK;
            reg_value |= value << HAL_MSPI_REG_CLK_CLOCK_BIT;
            break;
    }
    HAL_MSPI_WRITE(HAL_MSPI_REG_CLK_CLOCK, reg_value);
    hal_mspi_unlock();
}

static void hal_mspi_reset_clk_cfg(struct hal_mspi *hal)
{
    u16 value;
    hal_mspi_lock();
    // reset clock
    value = HAL_MSPI_READ(HAL_MSPI_CTRL);
    value &= 0x3F;
    HAL_MSPI_WRITE(HAL_MSPI_CTRL, value);
    hal_mspi_unlock();
}

static void hal_mspi_reset_frame_cfg(struct hal_mspi *hal)
{
    hal_mspi_lock();
    // Frame reset
    HAL_MSPI_WRITE(HAL_MSPI_REG_FRAME_WBIT, 0xFFF);
    HAL_MSPI_WRITE(HAL_MSPI_REG_FRAME_WBIT + 1, 0xFFF);
    HAL_MSPI_WRITE(HAL_MSPI_REG_FRAME_RBIT, 0xFFF);
    HAL_MSPI_WRITE(HAL_MSPI_REG_FRAME_RBIT + 1, 0xFFF);
    hal_mspi_unlock();
}

static void hal_mspi_set_per_frame_size(struct hal_mspi *hal, u8 direct, u8 offset, u8 size)
{
    u8  index      = 0;
    u16 value      = 0;
    u8  bit_offset = 0;
    u16 reg_index  = 0;

    hal_mspi_lock();
    if (direct == HAL_MSPI_READ_INDEX)
    {
        reg_index = HAL_MSPI_REG_FRAME_RBIT;
    }
    else
    {
        reg_index = HAL_MSPI_REG_FRAME_WBIT;
    }
    if (offset >= 4)
    {
        index++;
        offset -= 4;
    }
    bit_offset = offset * HAL_MSPI_REG_FRAME_BIT_FIELD;
    value      = HAL_MSPI_READ(reg_index + index);
    value &= ~(HAL_MSPI_REG_FRAME_BIT_MASK << bit_offset);
    value |= size << bit_offset;
    HAL_MSPI_WRITE((reg_index + index), value);
    hal_mspi_unlock();
}

static int hal_mspi_frame_cfg(struct hal_mspi *mspi, hal_mspi_frame *frame)
{
    int ret   = HAL_MSPI_OK;
    u8  index = 0;

    if (frame == NULL)
    {
        hal_mspi_reset_frame_cfg(mspi);
        return HAL_MSPI_OK;
    }
    // read buffer bit config
    for (index = 0; index < HAL_MSPI_REG_READ_BUF_MAX; index++)
    {
        if (frame->read_bits[index] > HAL_MSPI_REG_FRAME_BIT_MAX)
        {
            ret = -HAL_MSPI_PARAM_OVERFLOW;
        }
        else
        {
            hal_mspi_set_per_frame_size(mspi, HAL_MSPI_READ_INDEX, index, frame->read_bits[index]);
        }
    }
    // write buffer bit config
    for (index = 0; index < HAL_MSPI_REG_WRITE_BUF_MAX; index++)
    {
        if (frame->write_bits[index] > HAL_MSPI_REG_FRAME_BIT_MAX)
        {
            ret = -HAL_MSPI_PARAM_OVERFLOW;
        }
        else
        {
            hal_mspi_set_per_frame_size(mspi, HAL_MSPI_WRITE_INDEX, index, frame->write_bits[index]);
        }
    }
    return ret;
}

static void hal_mspi_rw_buf_size(struct hal_mspi *hal, u8 direct, u8 size)
{
    u16 data = HAL_MSPI_READ(HAL_MSPI_REG_RBF_SIZE);

    if (direct == HAL_MSPI_READ_INDEX)
    {
        data &= HAL_MSPI_REG_RWSIZE_MASK;
        data |= size << HAL_MSPI_REG_RSIZE_BIT;
    }
    else
    {
        data &= ~HAL_MSPI_REG_RWSIZE_MASK;
        data |= size;
    }
    HAL_MSPI_WRITE(HAL_MSPI_REG_RBF_SIZE, data);
}

static int hal_mspi_wait_done(struct hal_mspi *hal, u8 cs)
{
    int ret     = 0;
    u32 timeout = HAL_MSPI_TIMEOUT_CNT;
    // trigger operation

    if (hal->wait_done)
    {
        ret = hal->wait_done(hal, cs);
    }
    else
    {
        while (!hal_mspi_check_done(hal) && --timeout)
        {
            hal_mspi_delay_us(10);
        }

        if (0 == timeout)
        {
            hal_mspi_err("wait done polling timeout\n");
            return -HAL_MSPI_TIMEOUT;
        }
        else
        {
            hal_mspi_clear_done(hal);
        }
    }

    HAL_MSPI_WRITE(HAL_MSPI_REG_RBF_SIZE, 0x0);

    return ret;
}

static int hal_mspi_full_duplex_buf(struct hal_mspi *hal, u8 cs, u8 *rx_buff, u8 *tx_buff, u16 size)
{
    u8  index      = 0;
    u16 value      = 0;
    int ret        = HAL_MSPI_OK;
    u8  shift      = 0;
    u8  w_msb_mode = !(HAL_MSPI_READ(HAL_MSPI_REG_WLSB_FIRST) & HAL_MSPI_REG_WLSB_FIRST_BIT);
    u8  r_msb_mode = !(HAL_MSPI_READ(HAL_MSPI_REG_RLSB_FIRST) & HAL_MSPI_REG_RLSB_FIRST_BIT);

    hal_mspi_lock();

    for (index = 0; index < size; index++)
    {
        if (index & 1)
        {
            if (hal->bits_per_word <= 8)
            {
                shift = (w_msb_mode) ? (8 - hal->bits_per_word) : 0;
                value = (tx_buff[index] << (shift + 8)) | ((tx_buff[index - 1] << shift) & 0xff);
            }
            else
            {
                shift = 16 - hal->bits_per_word;
                if (w_msb_mode)
                {
                    value = ((tx_buff[index] << shift) & 0xff) | (tx_buff[index - 1] << 8);
                }
                else
                {
                    // NO LSB
                }
            }
            HAL_MSPI_WRITE((HAL_MSPI_REG_WRITE_BUF + (index >> 1)), value);
        }
        else if (index == (size - 1))
        {
            shift = (w_msb_mode) ? (8 - hal->bits_per_word) : 0;
            HAL_MSPI_WRITE((HAL_MSPI_REG_WRITE_BUF + (index >> 1)), (tx_buff[index] << shift) & 0xff);
        }
    }

    hal_mspi_rw_buf_size(hal, HAL_MSPI_WRITE_INDEX, size);
    hal_mspi_trigger(hal, cs);
    ret = hal_mspi_wait_done(hal, cs);
    if (ret)
    {
        goto err_out;
    }

    for (index = 0; index < size; index++)
    {
        if (index & 1)
        {
            value = HAL_MSPI_READ((HAL_MSPI_REG_FULL_DEPLUX + (index >> 1)));
            if (r_msb_mode)
            {
                if (hal->bits_per_word <= 8)
                {
                    shift              = hal->bits_per_word;
                    rx_buff[index]     = (value >> 8) & ((0x1 << shift) - 0x1);
                    rx_buff[index - 1] = value & ((0x1 << shift) - 0x1);
                }
                else
                {
                    shift              = hal->bits_per_word - 8;
                    rx_buff[index]     = value & ((0x1 << shift) - 0x1);
                    rx_buff[index - 1] = value >> 8;
                }
            }
            else
            {
                if (hal->bits_per_word <= 8)
                {
                    shift              = hal->bits_per_word;
                    rx_buff[index]     = (value >> 8) & ((0x1 << shift) - 0x1);
                    rx_buff[index - 1] = value & ((0x1 << shift) - 0x1);
                }
                else
                {
                    // NO LSB
                }
            }
        }
        else if (index == (size - 1))
        {
            value          = HAL_MSPI_READ((HAL_MSPI_REG_FULL_DEPLUX + (index >> 1)));
            shift          = hal->bits_per_word;
            rx_buff[index] = value & ((0x1 << shift) - 0x1);
        }
    }

err_out:
    hal_mspi_unlock();
    return ret;
}

static int hal_mspi_read_buf(struct hal_mspi *hal, u8 cs, u8 *data, u16 size)
{
    u8  index = 0;
    u16 value = 0;
    u16 i = 0, j = 0;
    int ret = HAL_MSPI_OK;
    u8  shift;
    u8  msb_mode = !(HAL_MSPI_READ(HAL_MSPI_REG_RLSB_FIRST) & HAL_MSPI_REG_RLSB_FIRST_BIT);

    hal_mspi_lock();
    for (i = 0; i < size; i += HAL_MSPI_REG_READ_BUF_MAX)
    {
        value = size - i;
        if (value > HAL_MSPI_REG_READ_BUF_MAX)
        {
            j = HAL_MSPI_REG_READ_BUF_MAX;
        }
        else
        {
            j = value;
        }
        hal_mspi_rw_buf_size(hal, HAL_MSPI_READ_INDEX, j);

        hal_mspi_trigger(hal, cs);
        ret = hal_mspi_wait_done(hal, cs);
        if (ret)
        {
            goto err_out;
        }

        for (index = 0; index < j; index++)
        {
            if (index & 1)
            {
                value = HAL_MSPI_READ((HAL_MSPI_REG_READ_BUF + (index >> 1)));
                if (msb_mode)
                {
                    // MSB MODE
                    if (hal->bits_per_word <= 8)
                    {
                        shift           = hal->bits_per_word;
                        data[index]     = (value >> 8) & ((0x1 << shift) - 0x1);
                        data[index - 1] = value & ((0x1 << shift) - 0x1);
                    }
                    else
                    {
                        // bits_per_word=9~15
                        shift           = hal->bits_per_word - 8;
                        data[index]     = value & ((0x1 << shift) - 0x1);
                        data[index - 1] = value >> 8;
                    }
                }
                else
                {
                    // LSB MODE
                    if (hal->bits_per_word <= 8)
                    {
                        shift           = hal->bits_per_word;
                        data[index]     = (value >> 8) & ((0x1 << shift) - 0x1);
                        data[index - 1] = value & ((0x1 << shift) - 0x1);
                    }
                    else
                    {
                        // bits_per_word=9~15
                        // NO LSB
                    }
                }
            }
            else if (index == (j - 1))
            {
                value       = HAL_MSPI_READ((HAL_MSPI_REG_READ_BUF + (index >> 1)));
                shift       = hal->bits_per_word;
                data[index] = value & ((0x1 << shift) - 0x1);
            }
        }
        data += j;
    }

err_out:
    hal_mspi_unlock();
    return ret;
}

static int hal_mspi_write_buf(struct hal_mspi *hal, u8 cs, u8 *data, u16 size)
{
    u8  index    = 0;
    u16 value    = 0;
    int ret      = HAL_MSPI_OK;
    u8  shift    = 0;
    u8  msb_mode = !(HAL_MSPI_READ(HAL_MSPI_REG_WLSB_FIRST) & HAL_MSPI_REG_WLSB_FIRST_BIT);

    hal_mspi_lock();

    for (index = 0; index < size; index++)
    {
        if (index & 1)
        {
            if (hal->bits_per_word <= 8)
            {
                shift = (msb_mode) ? (8 - hal->bits_per_word) : 0;
                value = (data[index] << (shift + 8)) | ((data[index - 1] << shift) & 0xff);
            }
            else
            {
                shift = 16 - hal->bits_per_word;
                if (msb_mode)
                {
                    value = ((data[index] << shift) & 0xff) | (data[index - 1] << 8);
                }
                else
                {
                    // NO LSB
                }
            }
            HAL_MSPI_WRITE((HAL_MSPI_REG_WRITE_BUF + (index >> 1)), value);
        }
        else if (index == (size - 1))
        {
            shift = 8 - hal->bits_per_word;
            HAL_MSPI_WRITE((HAL_MSPI_REG_WRITE_BUF + (index >> 1)), (data[index] << shift) & 0xff);
        }
    }

    hal_mspi_rw_buf_size(hal, HAL_MSPI_WRITE_INDEX, size);

    hal_mspi_trigger(hal, cs);
    ret = hal_mspi_wait_done(hal, cs);
    if (ret)
    {
        goto err_out;
    }
    // set write data size
err_out:
    hal_mspi_unlock();
    return ret;
}

int hal_mspi_trigger(struct hal_mspi *hal, u8 cs)
{
    if (hal->cs_auto)
    {
        if (cs < hal->cs_num)
        {
            if (cs == HAL_MSPI_CS0)
            {
                HAL_MSPI_WRITE(HAL_MSPI_REG_CS0_AUTO_TRIG, HAL_MSPI_REG_TRIG);
            }
            else if (cs == HAL_MSPI_CS1)
            {
                HAL_MSPI_WRITE(HAL_MSPI_REG_CS1_AUTO_TRIG, HAL_MSPI_REG_TRIG);
            }
        }
        else
        {
            HAL_MSPI_WRITE(HAL_MSPI_REG_TRIGGER, HAL_MSPI_REG_TRIG);
        }
    }
    else
    {
        HAL_MSPI_WRITE(HAL_MSPI_REG_TRIGGER, HAL_MSPI_REG_TRIG);
    }

    return HAL_MSPI_OK;
}

int hal_mspi_set_mode(struct hal_mspi *hal, hal_mspi_mode mode)
{
    if (mode >= HAL_MSPI_MODE_MAX)
    {
        return -HAL_MSPI_PARAM_OVERFLOW;
    }
    switch (mode)
    {
        case HAL_MSPI_MODE0:
            hal_mspi_set_clk_timing(hal, HAL_MSPI_POL, false);
            hal_mspi_set_clk_timing(hal, HAL_MSPI_PHA, false);

            break;
        case HAL_MSPI_MODE1:
            hal_mspi_set_clk_timing(hal, HAL_MSPI_POL, false);
            hal_mspi_set_clk_timing(hal, HAL_MSPI_PHA, true);
            break;
        case HAL_MSPI_MODE2:
            hal_mspi_set_clk_timing(hal, HAL_MSPI_POL, true);
            hal_mspi_set_clk_timing(hal, HAL_MSPI_PHA, false);
            break;
        case HAL_MSPI_MODE3:
            hal_mspi_set_clk_timing(hal, HAL_MSPI_POL, true);
            hal_mspi_set_clk_timing(hal, HAL_MSPI_PHA, true);
            break;
        default:
            hal_mspi_reset_clk_cfg(hal);
            return -HAL_MSPI_OPERATION_ERROR;
    }

    hal->spi_mode = mode;

    return HAL_MSPI_OK;
}

void hal_mspi_cs_assert(struct hal_mspi *hal, u8 cs, u8 cs_keep)
{
    u16 reg_data = 0;
    u8  bit_mask = 0;
    hal_mspi_lock();

    if (cs < hal->cs_num)
    {
        if (hal->cs_auto)
        {
            reg_data = HAL_MSPI_READ(HAL_MSPI_REG_CS_CTRL);
            reg_data |= HAL_MSPI_REG_CS_AUTO_TRIG_MASK;
            HAL_MSPI_WRITE(HAL_MSPI_REG_CS_CTRL, reg_data);

            reg_data = HAL_MSPI_READ(HAL_MSPI_REG_CHIP_CS);
            bit_mask = ~(1 << cs);
            reg_data &= bit_mask;
            HAL_MSPI_WRITE(HAL_MSPI_REG_CHIP_CS, reg_data);

            if (hal->cs_level)
            {
                reg_data = HAL_MSPI_READ(HAL_MSPI_REG_CS_ACTIVE_LEVEL);
                reg_data |= (1 << cs);
                HAL_MSPI_WRITE(HAL_MSPI_REG_CS_ACTIVE_LEVEL, reg_data);
            }
            else
            {
                reg_data = HAL_MSPI_READ(HAL_MSPI_REG_CS_ACTIVE_LEVEL);
                reg_data &= ~(1 << cs);
                HAL_MSPI_WRITE(HAL_MSPI_REG_CS_ACTIVE_LEVEL, reg_data);
            }

            if (cs_keep)
            {
                HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_CS_CTRL, (1 << cs), (1 << cs));
            }
            else
            {
                HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_CS_CTRL, 0, (1 << cs));
            }
        }
        else
        {
            reg_data = HAL_MSPI_READ(HAL_MSPI_REG_CHIP_CS);
            if (hal->cs_level)
            {
                bit_mask = (1 << cs);
                reg_data |= bit_mask;
            }
            else
            {
                bit_mask = ~(1 << cs);
                reg_data &= bit_mask;
            }
            HAL_MSPI_WRITE(HAL_MSPI_REG_CHIP_CS, reg_data);

            reg_data = HAL_MSPI_READ(HAL_MSPI_REG_CS_CTRL);
            reg_data &= ~HAL_MSPI_REG_CS_AUTO_TRIG_MASK;
            HAL_MSPI_WRITE(HAL_MSPI_REG_CS_CTRL, reg_data);
        }
    }
    else
    {
#if (defined CONFIG_GPIO_SUPPORT) || (defined CONFIG_SGS_GPIO)
        if (hal->cs_level)
        {
            drv_gpio_pull_high(hal->cs_ext[cs - hal->cs_num]);
            drv_gpio_pad_oen(hal->cs_ext[cs - hal->cs_num]);
        }
        else
        {
            drv_gpio_pull_low(hal->cs_ext[cs - hal->cs_num]);
            drv_gpio_pad_oen(hal->cs_ext[cs - hal->cs_num]);
        }
        reg_data = HAL_MSPI_READ(HAL_MSPI_REG_CS_CTRL);
        reg_data &= ~HAL_MSPI_REG_CS_AUTO_TRIG_MASK;
        HAL_MSPI_WRITE(HAL_MSPI_REG_CS_CTRL, reg_data);
#else
        hal_mspi_err("not support hal cs-ext,because GPIO API do not exist\n");
#endif
    }
    hal_mspi_unlock();
}

void hal_mspi_cs_deassert(struct hal_mspi *hal, u8 cs, u8 cs_keep)
{
    u16 reg_data = 0;
    u8  bit_mask = 0;
    hal_mspi_lock();

    if (cs < hal->cs_num)
    {
        if (!cs_keep && !hal->cs_auto)
        {
            reg_data = HAL_MSPI_READ(HAL_MSPI_REG_CHIP_CS);
            if (hal->cs_level)
            {
                bit_mask = ~(1 << cs);
                reg_data &= bit_mask;
            }
            else
            {
                bit_mask = (1 << cs);
                reg_data |= bit_mask;
            }
            HAL_MSPI_WRITE(HAL_MSPI_REG_CHIP_CS, reg_data);
        }
    }
    else
    {
#if (defined CONFIG_GPIO_SUPPORT) || (defined CONFIG_SGS_GPIO)
        if (!cs_keep)
        {
            if (hal->cs_level)
            {
                drv_gpio_pull_low(hal->cs_ext[cs - hal->cs_num]);
            }
            else
            {
                drv_gpio_pull_high(hal->cs_ext[cs - hal->cs_num]);
            }
        }
#else
        hal_mspi_err("not support hal cs-ext,because GPIO API do not exit\n");
#endif
    }
    hal_mspi_unlock();
}

static int hal_get_trg_delay_mode(struct hal_mspi *hal, u32 div, bool is_tx)
{
    u32 mode = 0;

    if (hal->use_dma)
    {
        if ((div == 2) && (!hal->nohandshake) && is_tx)
        {
            mode = HAL_MSPI_TRG_DELAY2;
        }
        else
        {
            mode = HAL_MSPI_TRG_DELAY1;
        }
    }
    else
    {
        mode = HAL_MSPI_TRG_DELAY0;
    }

    return mode;
}
static int hal_set_trg_delay_time(struct hal_mspi *hal, u32 div, bool is_tx)
{
    int setup;
    u32 mode = hal_get_trg_delay_mode(hal, div, is_tx);

    // mode 1 3
    switch (mode)
    {
        case HAL_MSPI_TRG_DELAY0:
            setup = hal->cs_setup - 1;
            break;
        case HAL_MSPI_TRG_DELAY1:
            setup = hal->cs_setup - div - 1;
            break;
        case HAL_MSPI_TRG_DELAY2:
            setup = hal->cs_setup - (div << 1) - 1;
            break;
        default:
            break;
    }

    // mode 0 2
    if (!(hal->spi_mode & 0x1))
    {
        setup = setup - (div >> 1);
    }

    if (setup < 0)
    {
        setup = 0;
    }
    return setup;
}

static int hal_get_rtn_delay_mode(struct hal_mspi *hal, u32 div, bool is_tx)
{
    u32 mode = 0;

    if (hal->use_dma)
    {
        if (is_tx)
        {
            mode = HAL_MSPI_RTN_DELAY0;
        }
        else if ((div == 2) && !(is_tx))
        {
            mode = HAL_MSPI_RTN_DELAY2;
        }
        else
        {
            mode = HAL_MSPI_RTN_DELAY1;
        }
    }
    else
    {
        mode = HAL_MSPI_RTN_DELAY0;
    }

    return mode;
}
int i = 0;

static int hal_set_rtn_delay_time(struct hal_mspi *hal, u32 div, bool is_tx)
{
    int hold;
    u32 mode = hal_get_rtn_delay_mode(hal, div, is_tx);

    // mode 0 2
    switch (mode)
    {
        case HAL_MSPI_RTN_DELAY0:
            hold = hal->cs_hold - div - 2;
            break;
        case HAL_MSPI_RTN_DELAY1:
            hold = hal->cs_hold - (div << 1) - 2;
            break;
        case HAL_MSPI_RTN_DELAY2:
            hold = hal->cs_hold - div - (div << 1) - 2;
            break;
        default:
            break;
    }

    // mode 1 3
    if (hal->spi_mode & 0x1)
    {
        hold = hold - (div >> 1);
    }

    if (hold < 0)
    {
        hold = 0;
    }
    return hold;
}

int hal_mspi_set_cs_timing(struct hal_mspi *hal, bool is_tx)
{
    u32 div;
    u32 setup;
    u32 hold;

    if (hal->cs_auto)
    {
        hal_mspi_lock();

        div   = (2 << ((HAL_MSPI_READ(HAL_MSPI_REG_CLK_CLOCK) >> HAL_MSPI_REG_CLK_CLOCK_BIT)
                     & HAL_MSPI_REG_CLK_CLOCK_MASK));
        setup = hal_set_trg_delay_time(hal, div, is_tx);
        hold  = hal_set_rtn_delay_time(hal, div, is_tx);

        HAL_MSPI_WRITE(HAL_MSPI_REG_CS_TRIG_TIME_L, setup & 0xFFFF);
        HAL_MSPI_WRITE(HAL_MSPI_REG_CS_TRIG_TIME_H, (setup >> 16) & 0xFFFF);

        HAL_MSPI_WRITE(HAL_MSPI_REG_CS_RETURN_TIME_L, hold & 0xFFFF);
        HAL_MSPI_WRITE(HAL_MSPI_REG_CS_RETURN_TIME_H, (hold >> 16) & 0xFFFF);
        hal_mspi_unlock();
    }

    if (hal->nohandshake)
    {
        hal_mspi_lock();
        if (is_tx && hal->use_dma)
        {
            HAL_MSPI_WRITE(HAL_MSPI_REG_DC_TR_START, 0x1);
        }
        else
        {
            HAL_MSPI_WRITE(HAL_MSPI_REG_DC_TR_START, 0x0);
        }
        hal_mspi_unlock();
    }

    return HAL_MSPI_OK;
}

static void hal_mspi_cs_timing_select(struct hal_mspi *hal, int select)
{
    if (hal->cs_auto)
    {
        switch (select)
        {
            case HAL_MSPI_DLY_FIFO:
                hal->cs_setup = hal->cs_setup_fifo;
                hal->cs_hold  = hal->cs_hold_fifo;
                hal->use_dma  = 0;
                break;
            case HAL_MSPI_DLY_DMATX:
                hal->cs_setup = hal->cs_setup_dmatx;
                hal->cs_hold  = hal->cs_hold_dmatx;
                hal->use_dma  = 1;
                break;
            case HAL_MSPI_DLY_DMARX:
                hal->cs_setup = hal->cs_setup_dmarx;
                hal->cs_hold  = hal->cs_hold_dmarx;
                hal->use_dma  = 1;
                break;
            default:
                break;
        }
    }
}

int hal_mspi_set_lsb(struct hal_mspi *hal, u8 enable)
{
    hal_mspi_lock();

    HAL_MSPI_WRITE(HAL_MSPI_REG_RLSB_FIRST, enable);
    HAL_MSPI_WRITE(HAL_MSPI_REG_WLSB_FIRST, enable);

    hal_mspi_unlock();
    return HAL_MSPI_OK;
}

int hal_mspi_set_3wire_mode(struct hal_mspi *hal, u8 enable)
{
    hal_mspi_lock();

    HAL_MSPI_WRITE_MASK(HAL_MSPI_CTRL, enable, HAL_MSPI_REG_3WIREMODE_MASK);
    HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_DI_INPUT, enable ? HAL_MSPI_REG_DI_INPUT_MASK : 0, HAL_MSPI_REG_DI_INPUT_MASK);

    hal_mspi_unlock();
    return HAL_MSPI_OK;
}

int hal_mspi_config(struct hal_mspi *hal)
{
    int ret = HAL_MSPI_OK;

    hal_mspi_dc    dc_cfg;
    hal_mspi_frame frame_cfg;
    hal_mspi_mode  spi_mode = hal->spi_mode;

    dc_cfg.tb       = 0;
    dc_cfg.tr_end   = 0x0;
    dc_cfg.tr_start = 0x0;
    dc_cfg.trw      = 0;

#if HAL_MSPI_USE_LOCK
    CamOsMutexInit(&hal_mspi_lock);
#endif

    memset(&frame_cfg, 0x07, sizeof(hal_mspi_frame));
    hal_mspi_init(hal);

    ret = hal_mspi_dc_cfg(hal, &dc_cfg);
    if (ret)
    {
        return ret;
    }

    ret = hal_mspi_set_mode(hal, spi_mode);
    if (ret)
    {
        return ret;
    }

    ret = hal_mspi_frame_cfg(hal, &frame_cfg);
    if (ret)
    {
        return ret;
    }

    return hal_mspi_set_lsb(hal, 0);
}

int hal_mspi_full_duplex(struct hal_mspi *hal, u8 cs, u8 *rx_buff, u8 *tx_buff, u16 size, u8 cs_keep)
{
    u16 index            = 0;
    u16 frame_count      = 0;
    u16 last_frame_count = 0;
    int ret              = HAL_MSPI_OK;

    if (rx_buff == NULL || tx_buff == NULL)
    {
        return -HAL_MSPI_NULL;
    }

    hal_mspi_cs_timing_select(hal, HAL_MSPI_DLY_FIFO);
    hal_mspi_set_cs_timing(hal, 0);

    frame_count      = size / HAL_MSPI_REG_WRITE_BUF_MAX; // Cut data to frame by max frame size
    last_frame_count = size % HAL_MSPI_REG_WRITE_BUF_MAX; // Last data less than a HAL_MSPI_REG_WRITE_BUF_MAX fame

    for (index = 0; index < frame_count; index++)
    {
        if ((cs < hal->cs_num) && (hal->cs_auto))
        {
            if ((last_frame_count == 0) && (index == (frame_count - 1)) && !cs_keep)
            {
                HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_CS_CTRL, 0, (1 << cs));
            }
            else
            {
                HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_CS_CTRL, (1 << cs), (1 << cs));
            }
        }

        ret = hal_mspi_full_duplex_buf(hal, cs, rx_buff + index * HAL_MSPI_REG_READ_BUF_MAX,
                                       tx_buff + index * HAL_MSPI_REG_WRITE_BUF_MAX, HAL_MSPI_REG_WRITE_BUF_MAX);
        if (ret)
        {
            return -HAL_MSPI_OPERATION_ERROR;
        }
    }

    if (last_frame_count)
    {
        if ((cs < hal->cs_num) && (hal->cs_auto) && !cs_keep)
        {
            HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_CS_CTRL, 0, (1 << cs));
        }
        else
        {
            HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_CS_CTRL, (1 << cs), (1 << cs));
        }

        ret = hal_mspi_full_duplex_buf(hal, cs, rx_buff + frame_count * HAL_MSPI_REG_READ_BUF_MAX,
                                       tx_buff + frame_count * HAL_MSPI_REG_WRITE_BUF_MAX, last_frame_count);
    }

    if (ret)
    {
        return -HAL_MSPI_OPERATION_ERROR;
    }
    return HAL_MSPI_OK;
}

int hal_mspi_write(struct hal_mspi *hal, u8 cs, u8 *data, u16 size, u8 cs_keep)
{
    u16 index            = 0;
    u16 frame_count      = 0;
    u16 last_frame_count = 0;
    int ret              = HAL_MSPI_OK;

    if (data == NULL)
    {
        return -HAL_MSPI_NULL;
    }

    hal_mspi_cs_timing_select(hal, HAL_MSPI_DLY_FIFO);
    hal_mspi_set_cs_timing(hal, 1);

    frame_count      = size / HAL_MSPI_REG_WRITE_BUF_MAX; // Cut data to frame by max frame size
    last_frame_count = size % HAL_MSPI_REG_WRITE_BUF_MAX; // Last data less than a HAL_MSPI_REG_WRITE_BUF_MAX fame

    for (index = 0; index < frame_count; index++)
    {
        if ((cs < hal->cs_num) && (hal->cs_auto))
        {
            if ((last_frame_count == 0) && (index == (frame_count - 1)) && !cs_keep)
            {
                HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_CS_CTRL, 0, (1 << cs));
            }
            else
            {
                HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_CS_CTRL, (1 << cs), (1 << cs));
            }
        }

        ret = hal_mspi_write_buf(hal, cs, data + index * HAL_MSPI_REG_WRITE_BUF_MAX, HAL_MSPI_REG_WRITE_BUF_MAX);
        if (ret)
        {
            return -HAL_MSPI_OPERATION_ERROR;
        }
    }

    if (last_frame_count)
    {
        if ((cs < hal->cs_num) && (hal->cs_auto) && !cs_keep)
        {
            HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_CS_CTRL, 0, (1 << cs));
        }
        else
        {
            HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_CS_CTRL, (1 << cs), (1 << cs));
        }

        ret = hal_mspi_write_buf(hal, cs, data + frame_count * HAL_MSPI_REG_WRITE_BUF_MAX, last_frame_count);
    }

    if (ret)
    {
        return -HAL_MSPI_OPERATION_ERROR;
    }
    return HAL_MSPI_OK;
}

int hal_mspi_read(struct hal_mspi *hal, u8 cs, u8 *data, u16 size, u8 cs_keep)
{
    u16 index            = 0;
    u16 frame_count      = 0;
    u16 last_frame_count = 0;
    int ret              = HAL_MSPI_OK;

    if (data == NULL)
    {
        return -HAL_MSPI_NULL;
    }

    hal_mspi_cs_timing_select(hal, HAL_MSPI_DLY_FIFO);
    hal_mspi_set_cs_timing(hal, 0);

    frame_count      = size / HAL_MSPI_REG_WRITE_BUF_MAX; // Cut data to frame by max frame size
    last_frame_count = size % HAL_MSPI_REG_WRITE_BUF_MAX; // Last data less than a HAL_MSPI_REG_WRITE_BUF_MAX fame
    for (index = 0; index < frame_count; index++)
    {
        if ((cs < hal->cs_num) && (hal->cs_auto))
        {
            if ((last_frame_count == 0) && (index == (frame_count - 1)) && !cs_keep)
            {
                HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_CS_CTRL, 0, (1 << cs));
            }
            else
            {
                HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_CS_CTRL, (1 << cs), (1 << cs));
            }
        }

        ret = hal_mspi_read_buf(hal, cs, data + index * HAL_MSPI_REG_WRITE_BUF_MAX, HAL_MSPI_REG_WRITE_BUF_MAX);
        if (ret)
        {
            return -HAL_MSPI_OPERATION_ERROR;
        }
    }
    if (last_frame_count)
    {
        if ((cs < hal->cs_num) && (hal->cs_auto) && !cs_keep)
        {
            HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_CS_CTRL, 0, (1 << cs));
        }
        else
        {
            HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_CS_CTRL, (1 << cs), (1 << cs));
        }

        ret = hal_mspi_read_buf(hal, cs, data + frame_count * HAL_MSPI_REG_WRITE_BUF_MAX, last_frame_count);
    }
    if (ret)
    {
        return -HAL_MSPI_OPERATION_ERROR;
    }
    return HAL_MSPI_OK;
}

void hal_mspi_dma_nohandshake(struct hal_mspi *hal, bool enable, bool is_tx)
{
    u16 reg_data = 0;
    if (hal->nohandshake)
    {
        if (enable)
        {
            HAL_MSPI_WRITE(HAL_MSPI_REG_DMA_HANDSHAKE, 0x6);
            HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_DMA_HANDSHAKE_EN, 0x0, HAL_MSPI_REG_DMA_HANDSHAKE_EN_MASK);
            if (is_tx)
            {
                do
                {
                    reg_data = HAL_MSPI_READ(HAL_MSPI_REG_DMA_HANDSHAKE) & 0xC00;
                } while (0xC00 != reg_data);
            }
        }
        else
        {
            HAL_MSPI_WRITE_MASK(HAL_MSPI_REG_DMA_HANDSHAKE_EN, HAL_MSPI_REG_DMA_HANDSHAKE_EN_MASK,
                                HAL_MSPI_REG_DMA_HANDSHAKE_EN_MASK);
            HAL_MSPI_WRITE(HAL_MSPI_REG_DMA_HANDSHAKE, 0x1);
        }
    }
}

int hal_mspi_dma_nohandshake_check(struct hal_mspi *hal)
{
    u8 reg_data = 0;

    if (hal->nohandshake)
    {
        reg_data = HAL_MSPI_READ(HAL_MSPI_REG_DMA_HANDSHAKE);
        if (((reg_data & HAL_MSPI_REG_DMA_INT_TX_MASK) && (reg_data & HAL_MSPI_REG_DMA_ERR_TX_MASK))
            || ((reg_data & HAL_MSPI_REG_DMA_INT_RX_MASK) && (reg_data & HAL_MSPI_REG_DMA_ERR_RX_MASK)))
        {
            HAL_MSPI_WRITE(HAL_MSPI_REG_DMA_CLEAR_ERR_FLAG, 0x1);
            return -HAL_MSPI_ERR;
        }
    }

    return 0;
}

#if (defined CONFIG_BDMA_SUPPORT) || (defined CONFIG_SGS_BDMA)
int hal_mspi_dma_write(struct hal_mspi *hal, u8 cs, u8 *data, u32 size)
{
    int        ret    = 0;
    s8         dma_ch = 0;
    bdma_param param  = {0};
    if (data == NULL)
    {
        return -HAL_MSPI_NULL;
    }

    hal_mspi_cs_timing_select(hal, HAL_MSPI_DLY_DMATX);
    hal_mspi_set_cs_timing(hal, 1);

    dma_ch = hal_mspi_get_bdma_ch(hal->group);
    if (dma_ch == -HAL_MSPI_BDMA_CH_INVAILD)
    {
        hal_mspi_err("bus-%d WRONG DMA CHANNEL\n", hal->group);
        return -HAL_MSPI_ERR;
    }
    memset(&param, 0, sizeof(bdma_param));
    param.bIntMode   = 1; // 0:use polling mode
    param.eSrcSel    = BDMA_SRC_MIU0;
    param.eDstSel    = hal_mspi_get_bdma_path(hal->group, HAL_MSPI_BDMA_SEL_WRITE);
    param.u32TxCount = size;
    param.u32Pattern = 0;
    param.pSrcAddr   = (ss_phys_addr_t)hal->miu_addr;
    param.pfTxCbFunc = hal->bdma_callback;
    param.pTxCbParm  = (void *)hal;

    hal_mspi_cache_flush(data, hal->size);
    hal_mspi_lock();

    HAL_MSPI_WRITE(HAL_MSPI_REG_DMA_ENABLE, 0x01);
    HAL_MSPI_WRITE(HAL_MSPI_REG_DMA_RW_MODE, HAL_MSPI_REG_DMA_WRITE);

    HAL_MSPI_WRITE(HAL_MSPI_REG_DMA_DATA_LEN_L, size & 0xFFFF);
    HAL_MSPI_WRITE(HAL_MSPI_REG_DMA_DATA_LEN_H, ((size >> 16) & 0xFFFF));

    hal_mspi_rw_buf_size(hal, HAL_MSPI_WRITE_INDEX, 0);

    if (BDMA_PROC_DONE != drv_bdma_initialize((u8)dma_ch))
    {
        hal_mspi_err("bus-%d bdma init fail write\n", hal->group);
        ret = -HAL_MSPI_ERR;
        goto err_out;
    }

    if (BDMA_PROC_DONE != drv_bdma_transfer((u8)dma_ch, &param))
    {
        hal_mspi_err("bus-%d bdma set fail write\n", hal->group);
        ret = -HAL_MSPI_ERR;
        goto err_out;
    }

    hal_mspi_dma_nohandshake(hal, 1, 1);
    hal_mspi_trigger(hal, cs);

    if (!hal->wait_bdma_done || (0 != hal->wait_bdma_done(hal)))
    {
        hal_mspi_err("wait bdma done timeout !!!\r\n");
        ret = -HAL_MSPI_TIMEOUT;
        goto err_out;
    }

    ret = hal_mspi_wait_done(hal, cs);
    if (ret)
    {
        goto err_out;
    }
    ret = hal_mspi_dma_nohandshake_check(hal);

err_out:
    if (ret)
    {
        drv_bdma_abort((u8)dma_ch, &param);
    }
    hal_mspi_dma_nohandshake(hal, 0, 1);

    HAL_MSPI_WRITE(HAL_MSPI_REG_DMA_ENABLE, 0x00);
    hal_mspi_unlock();
    return ret;
}

int hal_mspi_dma_read(struct hal_mspi *hal, u8 cs, u8 *data, u32 size)
{
    int        ret    = 0;
    s8         dma_ch = 0;
    bdma_param param  = {0};
    if (data == NULL)
    {
        return -HAL_MSPI_NULL;
    }

    hal_mspi_cs_timing_select(hal, HAL_MSPI_DLY_DMARX);
    hal_mspi_set_cs_timing(hal, 0);

    dma_ch = hal_mspi_get_bdma_ch(hal->group);
    if (dma_ch == -HAL_MSPI_BDMA_CH_INVAILD)
    {
        hal_mspi_err("bus-%d WRONG DMA CHANNEL\n", hal->group);
        return -HAL_MSPI_ERR;
    }
    memset(&param, 0, sizeof(bdma_param));
    param.bIntMode   = 1;
    param.eSrcSel    = hal_mspi_get_bdma_path(hal->group, HAL_MSPI_BDMA_SEL_READ);
    param.eDstSel    = BDMA_DST_MIU0;
    param.u32TxCount = size;
    param.u32Pattern = 0;
    param.pDstAddr   = (ss_phys_addr_t)hal->miu_addr;
    param.pfTxCbFunc = hal->bdma_callback;
    param.pTxCbParm  = (void *)hal;

    hal_mspi_lock();

    HAL_MSPI_WRITE(HAL_MSPI_REG_DMA_ENABLE, 0x01);
    HAL_MSPI_WRITE(HAL_MSPI_REG_DMA_RW_MODE, HAL_MSPI_REG_DMA_READ);

    HAL_MSPI_WRITE(HAL_MSPI_REG_DMA_DATA_LEN_L, size & 0xFFFF);
    HAL_MSPI_WRITE(HAL_MSPI_REG_DMA_DATA_LEN_H, (size >> 16) & 0x00FF); // total 24bit

    hal_mspi_rw_buf_size(hal, HAL_MSPI_READ_INDEX, 0); // spi length = 0

    if (BDMA_PROC_DONE != drv_bdma_initialize((u8)dma_ch))
    {
        hal_mspi_err("bus-%d bdma init fail write\n", hal->group);
        ret = -HAL_MSPI_ERR;
        goto err_out;
    }

    if (BDMA_PROC_DONE != drv_bdma_transfer((u8)dma_ch, &param))
    {
        hal_mspi_err("bus-%d bdma set fail read\n", hal->group);
        ret = -HAL_MSPI_ERR;
        goto err_out;
    }

    hal_mspi_cache_invalidate(data, hal->size);

    hal_mspi_dma_nohandshake(hal, 1, 0);
    hal_mspi_trigger(hal, cs);

    if (!hal->wait_bdma_done || (0 != hal->wait_bdma_done(hal)))
    {
        hal_mspi_err("wait bdma done timeout !!!\r\n");
        ret = -HAL_MSPI_TIMEOUT;
        goto err_out;
    }

    ret = hal_mspi_wait_done(hal, cs);
    if (ret)
    {
        goto err_out;
    }

    hal_mspi_cache_invalidate(data, hal->size);
    ret = hal_mspi_dma_nohandshake_check(hal);

err_out:
    if (ret)
    {
        drv_bdma_abort((u8)dma_ch, &param);
    }
    hal_mspi_dma_nohandshake(hal, 0, 0);
    HAL_MSPI_WRITE(HAL_MSPI_REG_DMA_ENABLE, 0x00);
    hal_mspi_unlock();
    return ret;
}
#else
int hal_mspi_dma_write(struct hal_mspi *hal, u8 cs, u8 *data, u32 size)
{
    hal_mspi_err("hal-%d dma write not support\n", hal->group);
    return -1;
}

int hal_mspi_dma_read(struct hal_mspi *hal, u8 cs, u8 *data, u32 size)
{
    hal_mspi_err("hal-%d dma read not support\n", hal->group);
    return -1;
}

#endif
u16 hal_mspi_check_done(struct hal_mspi *hal)
{
    return HAL_MSPI_READ(HAL_MSPI_REG_DONE);
}

void hal_mspi_clear_done(struct hal_mspi *hal)
{
    HAL_MSPI_WRITE(HAL_MSPI_REG_DONE_CLEAR, HAL_MSPI_REG_CLEAR_DONE);
}

void hal_mspi_set_div_clk(struct hal_mspi *hal, u8 div)
{
    u16 reg_value = 0;

    reg_value = HAL_MSPI_READ(HAL_MSPI_REG_CLK_CLOCK);
    reg_value &= HAL_MSPI_REG_CLK_CLOCK_MASK;
    reg_value |= div << HAL_MSPI_REG_CLK_CLOCK_BIT;
    HAL_MSPI_WRITE(HAL_MSPI_REG_CLK_CLOCK, reg_value);
}

int hal_mspi_check_dma_mode(u8 ch)
{
    if (ch > HAL_MSPI_DMA_MODE_MAX)
    {
        return -HAL_MSPI_HW_NOT_SUPPORT;
    }
    else
    {
        return HAL_MSPI_OK;
    }
}

int hal_mspi_set_frame_cfg(struct hal_mspi *hal, int bits_per_word)
{
    int            i;
    hal_mspi_frame frame_cfg;

    if (bits_per_word > HAL_MSPI_MAX_SUPPORT_BITS)
    {
        return -HAL_MSPI_PARAM_OVERFLOW;
    }
    else if (bits_per_word > 8)
    {
        for (i = 0; i < HAL_MSPI_REG_WRITE_BUF_MAX; i += 2)
        {
            frame_cfg.write_bits[i]     = bits_per_word - 8 - 1;
            frame_cfg.write_bits[i + 1] = 8 - 1;
        }
        for (i = 0; i < HAL_MSPI_REG_READ_BUF_MAX; i += 2)
        {
            frame_cfg.read_bits[i]     = bits_per_word - 8 - 1;
            frame_cfg.read_bits[i + 1] = 8 - 1;
        }
    }
    else
    {
        for (i = 0; i < HAL_MSPI_REG_WRITE_BUF_MAX; i++)
        {
            frame_cfg.write_bits[i] = bits_per_word - 1;
        }
        for (i = 0; i < HAL_MSPI_REG_READ_BUF_MAX; i++)
        {
            frame_cfg.read_bits[i] = bits_per_word - 1;
        }
    }
    hal_mspi_frame_cfg(hal, &frame_cfg);

    return HAL_MSPI_OK;
}
