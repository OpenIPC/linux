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

#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/err.h>
#include <linux/interrupt.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/of_device.h>
#include <linux/spi/spi.h>
#include <linux/clk-provider.h>
#include <ms_platform.h>
#include <drv_gpio.h>
#include <gpio.h>
#include <padmux.h>
#include <drv_padmux.h>
#include <drv_puse.h>
#include <hal_mspi.h>
#include <hal_mspireg.h>
#include <mspi_os.h>
#include <linux/version.h>

#ifdef CONFIG_CAM_CLK
#include "drv_camclk_Api.h"
#endif

#define MSPI_TIMEOUT_MS     2000
#define MSPI_DMA_ALLOC_SIZE 4096

#define SGS_SPI_MODE_BITS (SPI_CPOL | SPI_CPHA | SPI_CS_HIGH | SPI_3WIRE | SPI_LSB_FIRST)

struct mspi_clk
{
    u32 src;
    u8  div;
    u32 rate;
};

struct mspi_clk_tbl
{
    u32              src;
    u32              div;
    u32              cfg_tbl_sz;
    struct mspi_clk *cfg_tbl;
};

struct mspi_control
{
    int       irq_num;
    char      irq_name[20];
    int       len;
    const u8 *tx_buf;
    u8 *      rx_buf;

    u8 * buffer;
    u64  phys_addr;
    u16  mode;
    u8   div;
    s16  bus_num;
    bool use_dma;
    bool xfer_dma;
    u32  mosi_pad;
    u32  mosi_mode;
    bool pin_4to3;
    u32  bits_per_word;
    u32  max_speed_hz;
    u32  word_size;
    u32  cs_setup_fifo;
    u32  cs_setup_dmatx;
    u32  cs_setup_dmarx;
    u32  cs_hold_fifo;
    u32  cs_hold_dmatx;
    u32  cs_hold_dmarx;
    bool nohandshake;

    CamOsTsem_t mspi_done_sem;
    CamOsTsem_t bdma_done_sem;

#ifdef CONFIG_CAM_CLK
    void **camclk;
#endif

    struct hal_mspi         hal;
    struct platform_device *pdev;
    struct mspi_clk_tbl     mspi_clk_tbl;
};

#if LINUX_VERSION_CODE <= KERNEL_VERSION(4, 9, 84)
struct spi_delay
{
#define SPI_DELAY_UNIT_USECS 0
#define SPI_DELAY_UNIT_NSECS 1
#define SPI_DELAY_UNIT_SCK   2
    u16 value;
    u8  unit;
};
#endif

static irqreturn_t drv_mspi_interrupt(int irq, void *dev_id)
{
    struct spi_master *  master  = dev_id;
    struct mspi_control *control = spi_master_get_devdata(master);
    u16                  done    = hal_mspi_check_done(&control->hal);

    if (done)
    {
        hal_mspi_clear_done(&control->hal);
        CamOsTsemUp(&control->mspi_done_sem);
    }
    return IRQ_HANDLED;
}

s32 drv_mspi_wait_bdma_done(struct hal_mspi *hal)
{
    struct mspi_control *control = container_of(hal, struct mspi_control, hal);

    if (CAM_OS_TIMEOUT == CamOsTsemTimedDown(&control->bdma_done_sem, MSPI_TIMEOUT_MS))
    {
        dev_err(&control->pdev->dev, "wait bdma_done timeout\n");
        return -HAL_MSPI_TIMEOUT;
    }

    return 0;
}

void drv_mspi_bdma_callback(void *data)
{
    struct hal_mspi *    hal     = (struct hal_mspi *)data;
    struct mspi_control *control = container_of(hal, struct mspi_control, hal);

    CamOsTsemUp(&control->bdma_done_sem);
}

s32 drv_mspi_waitdone(struct hal_mspi *mspi, u8 cs)
{
    struct mspi_control *control = container_of(mspi, struct mspi_control, hal);

    if (CAM_OS_TIMEOUT == CamOsTsemTimedDown(&control->mspi_done_sem, MSPI_TIMEOUT_MS))
    {
        dev_err(&control->pdev->dev, "wait mspi_done timeout\n");
        return -HAL_MSPI_TIMEOUT;
    }
    return HAL_MSPI_OK;
}

static int drv_mspi_clk_tbl_init(struct spi_master *master, u32 *src_tbl, u32 src_tbl_sz)
{
    u8                   i   = 0;
    u8                   j   = 0;
    u32                  clk = 0;
    u32 *                div_tbl;
    u32                  div_tbl_sz;
    struct mspi_control *control = spi_master_get_devdata(master);
    struct mspi_clk_tbl *clk_tbl = &control->mspi_clk_tbl;
    struct mspi_clk      mspi_clk_temp;
    u32                  mspiclk_div_tbl[] = HAL_MSPI_CLK_DIV_VAL;

    // clock table divide table cfg
    div_tbl_sz = ARRAY_SIZE(mspiclk_div_tbl);
    div_tbl    = mspiclk_div_tbl;

    // clock table config table malloc
    control->mspi_clk_tbl.cfg_tbl_sz = div_tbl_sz * src_tbl_sz;
    control->mspi_clk_tbl.cfg_tbl =
        devm_kmalloc(&control->pdev->dev, sizeof(struct mspi_clk) * control->mspi_clk_tbl.cfg_tbl_sz, GFP_KERNEL);
    if (!control->mspi_clk_tbl.cfg_tbl)
    {
        dev_err(&control->pdev->dev, "allocate clock configurations failed\n");
        return -ENOMEM;
    }

    memset(&mspi_clk_temp, 0, sizeof(struct mspi_clk));
    memset(clk_tbl->cfg_tbl, 0, sizeof(struct mspi_clk) * clk_tbl->cfg_tbl_sz);

    for (i = 0; i < src_tbl_sz; i++)
    {
        for (j = 0; j < div_tbl_sz; j++)
        {
            clk                                       = src_tbl[i];
            clk_tbl->cfg_tbl[j + div_tbl_sz * i].src  = clk;
            clk_tbl->cfg_tbl[j + div_tbl_sz * i].div  = j;
            clk_tbl->cfg_tbl[j + div_tbl_sz * i].rate = clk / div_tbl[j];
        }
    }

    for (i = 0; i < clk_tbl->cfg_tbl_sz; i++)
    {
        for (j = i; j < clk_tbl->cfg_tbl_sz; j++)
        {
            if (clk_tbl->cfg_tbl[i].rate > clk_tbl->cfg_tbl[j].rate)
            {
                memcpy(&mspi_clk_temp, &clk_tbl->cfg_tbl[i], sizeof(struct mspi_clk));

                memcpy(&clk_tbl->cfg_tbl[i], &clk_tbl->cfg_tbl[j], sizeof(struct mspi_clk));

                memcpy(&clk_tbl->cfg_tbl[j], &mspi_clk_temp, sizeof(struct mspi_clk));
            }
        }
    }

    for (i = 0; i < clk_tbl->cfg_tbl_sz; i++)
    {
        dev_dbg(&control->pdev->dev, "[%hhu] clock rate    = %u\n", i, clk_tbl->cfg_tbl[i].rate);
    }

    master->max_speed_hz  = control->mspi_clk_tbl.cfg_tbl[control->mspi_clk_tbl.cfg_tbl_sz - 1].rate;
    master->min_speed_hz  = control->mspi_clk_tbl.cfg_tbl[0].rate;
    return 0;
}

static u32 drv_spi_delay_to_clk(struct mspi_control *mspi, struct spi_delay *delay)
{
    if (!mspi || !delay)
    {
        return 0;
    }

    switch (delay->unit)
    {
        case SPI_DELAY_UNIT_SCK:
            return delay->value * mspi->mspi_clk_tbl.div;

        case SPI_DELAY_UNIT_USECS:
            return delay->value / DIV_ROUND_UP(1000000, mspi->mspi_clk_tbl.src);

        case SPI_DELAY_UNIT_NSECS:
            return delay->value / DIV_ROUND_UP(1000000000, mspi->mspi_clk_tbl.src);
    }

    return 0;
}

static void drv_mspi_cs_timing_init(struct mspi_control *control)
{
    struct spi_delay cs_timing = {0};

    if (control->hal.cs_auto)
    {
        cs_timing.unit              = SPI_DELAY_UNIT_NSECS;
        cs_timing.value             = control->cs_setup_fifo;
        control->hal.cs_setup_fifo  = drv_spi_delay_to_clk(control, &cs_timing);
        cs_timing.unit              = SPI_DELAY_UNIT_NSECS;
        cs_timing.value             = control->cs_setup_dmatx;
        control->hal.cs_setup_dmatx = drv_spi_delay_to_clk(control, &cs_timing);
        cs_timing.unit              = SPI_DELAY_UNIT_NSECS;
        cs_timing.value             = control->cs_setup_dmarx;
        control->hal.cs_setup_dmarx = drv_spi_delay_to_clk(control, &cs_timing);
        cs_timing.unit              = SPI_DELAY_UNIT_NSECS;
        cs_timing.value             = control->cs_hold_fifo;
        control->hal.cs_hold_fifo   = drv_spi_delay_to_clk(control, &cs_timing);
        cs_timing.unit              = SPI_DELAY_UNIT_NSECS;
        cs_timing.value             = control->cs_hold_dmatx;
        control->hal.cs_hold_dmatx  = drv_spi_delay_to_clk(control, &cs_timing);
        cs_timing.unit              = SPI_DELAY_UNIT_NSECS;
        cs_timing.value             = control->cs_hold_dmarx;
        control->hal.cs_hold_dmarx  = drv_spi_delay_to_clk(control, &cs_timing);
    }
}

static u32 drv_mspi_set_clock(struct mspi_control *control, u32 speed)
{
    u8 i = 0;
#ifdef CONFIG_CAM_CLK
    u8                   cam_on;
    CAMCLK_Set_Attribute camclk_attr_set;
#else
    struct clk *clock;
#endif
    struct mspi_clk_tbl *clk_tbl = &control->mspi_clk_tbl;

    for (i = 0; i < clk_tbl->cfg_tbl_sz; i++)
    {
        if (speed < clk_tbl->cfg_tbl[i].rate)
        {
            break;
        }
    }

    if (i >= 1)
    {
        i--;
    }
    else
    {
        return 0;
    }

#ifdef CONFIG_CAM_CLK
    if (CamClkGetOnOff(control->camclk[0], &cam_on))
    {
        return 0;
    }
    if (!cam_on)
    {
        if (CamClkSetOnOff(control->camclk[0], 1))
        {
            return 0;
        }
    }
    CAMCLK_SETRATE_ROUNDUP(camclk_attr_set, clk_tbl->cfg_tbl[i].src);
    if (CamClkAttrSet(control->camclk[0], &camclk_attr_set))
    {
        return 0;
    }
#else
    clock = of_clk_get(control->pdev->dev.of_node, 0);
    if (IS_ERR(clock))
    {
        dev_err(&control->pdev->dev, "get clock failed\n");
        return 0;
    }
    clk_set_rate(clock, clk_tbl->cfg_tbl[i].src);
    clk_put(clock);
#endif

    control->div = clk_tbl->cfg_tbl[i].div;
    hal_mspi_set_div_clk(&control->hal, clk_tbl->cfg_tbl[i].div);
    if (control->hal.cs_auto)
    {
        clk_tbl->src = clk_tbl->cfg_tbl[i].src;
        clk_tbl->div = clk_tbl->cfg_tbl[i].div;
        drv_mspi_cs_timing_init(control);
    }

    return clk_tbl->cfg_tbl[i].rate;
}
#ifdef CONFIG_MS_MOVE_DMA
static int drv_mspi_select_dma_clk(u8 u8Channel, struct mspi_control *mspi)
{
#ifdef CONFIG_CAM_CLK
    u8                   cam_on;
    CAMCLK_Get_Attribute camclk_attr_get;
    CAMCLK_Set_Attribute camclk_attr_set;
#else
    u32            num_parents;
    struct clk *   movdma_clock;
    struct clk_hw *movdma_hw;
    struct clk_hw *parent_hw;
#endif

#ifdef CONFIG_CAM_CLK
    if (CamClkGetOnOff(mspi->camclk[1], &cam_on))
    {
        return -HAL_MSPI_CLKCONFIG_ERROR;
    }
    if (!cam_on)
    {
        if (CamClkSetOnOff(mspi->camclk[1], 1))
        {
            return -HAL_MSPI_CLKCONFIG_ERROR;
        }
    }
    if (CamClkAttrGet(mspi->camclk[1], &camclk_attr_get))
    {
        return -HAL_MSPI_CLKCONFIG_ERROR;
    }
    CAMCLK_SETPARENT(camclk_attr_set, camclk_attr_get.u32Parent[u8Channel]);
#else
    num_parents = of_clk_get_parent_count(mspi->pdev->dev.of_node);
    if (num_parents < 2)
    {
        return -HAL_MSPI_CLKCONFIG_ERROR;
    }
    movdma_clock = of_clk_get(mspi->pdev->dev.of_node, 1);
    if (IS_ERR(movdma_clock))
    {
        return -HAL_MSPI_CLKCONFIG_ERROR;
    }
    movdma_hw = __clk_get_hw(movdma_clock);
    parent_hw = clk_hw_get_parent_by_index(movdma_hw, u8Channel);
    clk_set_parent(movdma_clock, parent_hw->clk);
    clk_prepare_enable(movdma_clock);
    clk_put(movdma_clock);
#endif

    return HAL_MSPI_OK;
}
#else
static int drv_mspi_select_dma_clk(u8 u8Channel, struct mspi_control *mspi)
{
    return 0;
}
#endif

static int drv_mspi_set_mode(struct mspi_control *control, struct spi_device *spi)
{
    if (control->mode == spi->mode)
    {
        return 0;
    }

    control->mode         = spi->mode;
    control->hal.cs_level = ((spi->mode & SPI_CS_HIGH) == SPI_CS_HIGH);

    hal_mspi_cs_deassert(&control->hal, spi->chip_select, false);

    if (hal_mspi_set_mode(&control->hal, control->mode & (SPI_CPHA | SPI_CPOL))
        || hal_mspi_set_lsb(&control->hal, (control->mode & SPI_LSB_FIRST) >> 3)
        || hal_mspi_set_3wire_mode(&control->hal, (control->mode & SPI_3WIRE)))
    {
        return -EIO;
    }

    return 0;
}

static int drv_mspi_setup(struct spi_device *spi)
{
    int                  err       = 0;
    u32                  new_clock = 0;
    struct mspi_control *control   = spi_master_get_devdata(spi->master);

    err = drv_mspi_set_mode(control, spi);
    if (err)
    {
        return err;
    }

    if (control->max_speed_hz != spi->max_speed_hz)
    {
        new_clock = drv_mspi_set_clock(control, spi->max_speed_hz);
        if (new_clock > 0)
        {
            spi->max_speed_hz     = new_clock;
            control->max_speed_hz = spi->max_speed_hz;
        }
        else
        {
            return -EIO;
        }
    }

    if (control->bits_per_word != spi->bits_per_word)
    {
        control->xfer_dma          = (spi->bits_per_word % 8 == 0) ? control->use_dma : false;
        control->bits_per_word     = spi->bits_per_word;
        control->hal.bits_per_word = spi->bits_per_word;
        if (spi->bits_per_word > HAL_MSPI_MAX_SUPPORT_BITS)
        {
            return -EINVAL;
        }
        if (spi->bits_per_word > 8)
        {
            control->word_size = 2;
        }
        else
        {
            control->word_size = 1;
        }
        hal_mspi_set_frame_cfg(&control->hal, spi->bits_per_word);
    }
    return 0;
}

static u32 drv_mspi_cache_size_align(u32 size)
{
    return ALIGN(size, cache_line_size());
}

static int drv_mspi_transfer(struct spi_device *spi, struct spi_transfer *tfr, u8 cs_keep)
{
    int                  ret = 0;
    u8                   keep;
    u32                  done, len;
    bool                 pin_4to3;
    struct mspi_control *control = spi_master_get_devdata(spi->master);

    control->tx_buf = tfr->tx_buf;
    control->rx_buf = tfr->rx_buf;
    control->len    = tfr->len;

    if (control->use_dma)
    {
        ret = drv_mspi_select_dma_clk(spi->master->bus_num, control);
        if (ret)
        {
            dev_err(&spi->dev, "mspi selsect clock fail\n");
            return -EIO;
        }
    }

    while (CamOsTsemTimedDown(&control->mspi_done_sem, 0) == CAM_OS_OK)
        ;
    while (CamOsTsemTimedDown(&control->bdma_done_sem, 0) == CAM_OS_OK)
        ;

    pin_4to3 = control->pin_4to3 && !control->tx_buf && control->rx_buf;
    if (pin_4to3)
    {
#ifdef CONFIG_SGS_GPIO
        drv_gpio_pad_val_set(control->mosi_pad, PINMUX_FOR_GPIO_MODE);
        drv_gpio_pad_odn(control->mosi_pad);
#endif
    }

    /*
     * Document/spi/spi-summary:
     * which I/O buffers are used ... each spi_transfer wraps a
     * buffer for each transfer direction, supporting full duplex
     * (two pointers, maybe the same one in both cases) and half
     * duplex (one pointer is NULL) transfers;
     */

    for (done = 0; done < control->len && !ret; done += len)
    {
        u8 *tx = control->tx_buf ? (u8 *)control->tx_buf + done : NULL;
        u8 *rx = control->rx_buf ? control->rx_buf + done : NULL;

        len  = min_t(u32, control->len - done, MSPI_DMA_ALLOC_SIZE);
        keep = cs_keep || done + len < control->len;

        hal_mspi_cs_assert(&control->hal, spi->chip_select, keep);

        if (tx && rx)
        {
            ret = hal_mspi_full_duplex(&control->hal, spi->chip_select, rx, tx, len, keep);
        }
        else if (tx)
        {
            if (control->xfer_dma)
            {
                control->hal.size = drv_mspi_cache_size_align(len);
                memcpy(control->buffer, tx, len);
                ret = hal_mspi_dma_write(&control->hal, spi->chip_select, control->buffer, len);
            }
            else
            {
                ret = hal_mspi_write(&control->hal, spi->chip_select, tx, len, keep);
            }
        }
        else if (rx)
        {
            if (control->xfer_dma)
            {
                control->hal.size = drv_mspi_cache_size_align(len);
                ret               = hal_mspi_dma_read(&control->hal, spi->chip_select, control->buffer, len);
                if (!ret)
                {
                    memcpy(rx, control->buffer, len);
                }
            }
            else
            {
                ret = hal_mspi_read(&control->hal, spi->chip_select, rx, len, keep);
            }
        }
    }

    if (pin_4to3)
    {
#ifdef CONFIG_SGS_GPIO
        drv_gpio_pad_val_set(control->mosi_pad, control->mosi_mode);
#endif
    }

    if (ret)
    {
        dev_err(&spi->dev, "mspi transfer failed: %d\n", ret);
        ret = -EIO;
    }

    hal_mspi_cs_deassert(&control->hal, spi->chip_select, cs_keep && !ret);
    return ret;
}

static int drv_mspi_transfer_one(struct spi_master *master, struct spi_message *mesg)
{
    int                  ret = 0;
    bool                 cs_keep;
    u32                  speed_hz;
    struct spi_transfer *tfr;
    struct spi_device *  spi     = mesg->spi;
    struct mspi_control *control = spi_master_get_devdata(master);

    ret = drv_mspi_set_mode(control, spi);
    if (ret)
    {
        goto out;
    }

    list_for_each_entry(tfr, &mesg->transfers, transfer_list)
    {
        if (control->bits_per_word != tfr->bits_per_word)
        {
            control->xfer_dma          = (tfr->bits_per_word % 8 == 0) ? control->use_dma : false;
            control->bits_per_word     = tfr->bits_per_word;
            control->hal.bits_per_word = tfr->bits_per_word;
            if (tfr->bits_per_word > HAL_MSPI_MAX_SUPPORT_BITS)
            {
                ret = -EINVAL;
                goto out;
            }
            else if (tfr->bits_per_word > 8)
            {
                control->word_size = 2;
            }
            else
            {
                control->word_size = 1;
            }
            hal_mspi_set_frame_cfg(&control->hal, tfr->bits_per_word);
        }

        if (tfr->len % control->word_size != 0)
        {
            ret = -EINVAL;
            goto out;
        }

        if (tfr->speed_hz && (tfr->speed_hz != control->max_speed_hz))
        {
            speed_hz = drv_mspi_set_clock(control, tfr->speed_hz);
            if (speed_hz > 0)
            {
                control->max_speed_hz = speed_hz;
            }
            else
            {
                ret = -EINVAL;
                goto out;
            }
        }

        cs_keep = !(tfr->cs_change || list_is_last(&tfr->transfer_list, &mesg->transfers));

        ret = drv_mspi_transfer(spi, tfr, cs_keep);
        if (ret)
        {
            goto out;
        }
        mesg->actual_length += control->len;
    }

out:
    if (ret)
    {
        hal_mspi_cs_deassert(&control->hal, spi->chip_select, false);
    }

    /* Clear FIFOs, and disable the HW block */
    mesg->status = ret;
    spi_finalize_current_message(master);

    return HAL_MSPI_OK;
}

static int drv_of_clk_set(struct platform_device *pdev)
{
    int                i           = 0;
    int                ret         = 0;
    u8                 num_parents = 0;
    u32 *              src_tbl;
    u32                src_tbl_sz;
    struct spi_master *master = (struct spi_master *)platform_get_drvdata(pdev);
#ifdef CONFIG_CAM_CLK
    char                 cam_name[20];
    u32                  clock;
    u32                  dma_clock;
    CAMCLK_Get_Attribute stGetCfg;
    struct mspi_control *control = spi_master_get_devdata(master);
#else
    struct clk *clock;
    struct clk_hw *parent_hw;
#endif

#ifdef CONFIG_CAM_CLK
    control->camclk = kmalloc(sizeof(void *) * 2, GFP_KERNEL);
    if (!control->camclk)
    {
        dev_err(&pdev->dev, "allocate camclk failed\n");
        return -ENOMEM;
    }

    ret = of_property_read_u32_index(pdev->dev.of_node, "camclk", 0, &clock);
    if (ret)
    {
        dev_err(&pdev->dev, "get camclk property failed\n");
        return ret;
    }

    ret = of_property_read_u32_index(pdev->dev.of_node, "camclk", 1, &dma_clock);
    if (ret)
    {
        dev_err(&pdev->dev, "get dma camclk property failed\n");
        return ret;
    }

    if (!snprintf(cam_name, sizeof(cam_name), "mspi%d camclk", control->bus_num))
    {
        dev_err(&pdev->dev, "snprintf camclk name failed\n");
        kfree(control->camclk);
        return -ENOENT;
    }

    if (CamClkRegister(cam_name, clock, &control->camclk[0]))
    {
        dev_err(&pdev->dev, "register camclk failed\n");
        kfree(control->camclk);
        return -ENOENT;
    }

    if (CamClkRegister("dma camclk", dma_clock, &control->camclk[1]))
    {
        dev_err(&pdev->dev, "register dma camclk failed\n");
        kfree(control->camclk);
        return -ENOENT;
    }

    if (CamClkAttrGet(control->camclk[0], &stGetCfg))
    {
        dev_err(&pdev->dev, "get camclk failed\n");
        kfree(control->camclk);
        return -ENOENT;
    }
    num_parents = stGetCfg.u32NodeCount;
    src_tbl_sz  = num_parents;
    src_tbl     = kmalloc(sizeof(u32) * src_tbl_sz, GFP_KERNEL);
    if (!src_tbl)
    {
        dev_err(&pdev->dev, "allocate clock source table failed\n");
        kfree(control->camclk);
        return -ENOMEM;
    }

    for (i = 0; i < num_parents; i++)
    {
        src_tbl[i] = CamClkRateGet(stGetCfg.u32Parent[i]);
    }

    kfree(control->camclk);
#else
    // clock table source table cfg
    clock = of_clk_get(pdev->dev.of_node, 0);
    if (IS_ERR(clock))
    {
        dev_err(&pdev->dev, "get clock failed\n");
        return PTR_ERR(clock);
    }

    num_parents = clk_hw_get_num_parents(__clk_get_hw(clock));

    src_tbl_sz = num_parents;
    src_tbl = kmalloc(sizeof(u32) * src_tbl_sz, GFP_KERNEL);
    if (!src_tbl)
    {
        dev_err(&pdev->dev, "allocate clock source table failed\n");
        return -ENOMEM;
    }

    for (i = 0; i < num_parents; i++)
    {
        parent_hw = clk_hw_get_parent_by_index(__clk_get_hw(clock), i);
        src_tbl[i] = clk_get_rate(parent_hw->clk);
    }

    ret = clk_prepare_enable(clock);
    if (ret)
    {
        dev_err(&pdev->dev, "enable clock failed\n");
        kfree(src_tbl);
        return ret;
    }
    clk_put(clock);
#endif

    /* initialise the clock calc table for calc closest clock */
    ret = drv_mspi_clk_tbl_init(master, src_tbl, src_tbl_sz);
    if (ret)
    {
        dev_err(&pdev->dev, "clk tbl init err\n");
    }

    kfree(src_tbl);
    return ret;
}

static int drv_of_params_set(struct platform_device *pdev)
{
    int ret = 0;
#ifdef CONFIG_SGS_PADMUX
    int puse = 0;
#endif
    u8   dma            = 0;
    u32  pad_ctrl       = 0;
    u32  cs_num         = 0;
    bool cs_auto        = 0;
    bool nohandshake    = 0;
    u32  cs_setup_fifo  = 0;
    u32  cs_setup_dmatx = 0;
    u32  cs_setup_dmarx = 0;
    u32  cs_hold_fifo   = 0;
    u32  cs_hold_dmatx  = 0;
    u32  cs_hold_dmarx  = 0;
    u32  irq            = 0;
    u32  mosi_pad       = 0;
    u32  mosi_mode      = 0;
    bool pin_4to3mode   = 0;
    u32  group          = 0;

    u32                  clk_out_mode = 0;
    u32                  poll_mode    = 0;
    struct resource *    res;
    u64                  io_addr;
    struct spi_master *  master  = (struct spi_master *)platform_get_drvdata(pdev);
    struct mspi_control *control = spi_master_get_devdata(master);

    ret = of_property_read_u32(pdev->dev.of_node, "mspi-group", &group);
    if (ret)
    {
        dev_err(&pdev->dev, "read mspi-group property failed\n");
        return ret;
    }

    irq = irq_of_parse_and_map(pdev->dev.of_node, 0);
    if (irq == 0)
    {
        dev_err(&pdev->dev, "get irq failed\n");
        return -ENOENT;
    }

    dma = of_property_read_bool(pdev->dev.of_node, "dma-enable");
    if (!dma)
    {
        dev_info(&pdev->dev, "set to buffer mode\n");
        dma = 0;
    }

    if (dma && hal_mspi_check_dma_mode(group))
    {
        dev_warn(&pdev->dev, "not support dma mode force to buffer mode\n");
        dma = 0;
    }
    else
    {
        nohandshake = of_property_read_bool(pdev->dev.of_node, "nohandshake");
        if (nohandshake)
        {
            dev_warn(&pdev->dev, "support dma nohandshake\n");
        }
    }

    of_property_read_u32(pdev->dev.of_node, "pad-ctrl", &pad_ctrl);
    if (ret)
    {
        pad_ctrl = 0;
    }

    ret = of_property_read_u32(pdev->dev.of_node, "clk-out-mode", &clk_out_mode);
    if (ret)
    {
        clk_out_mode = 0;
    }

    ret = of_property_read_u32(pdev->dev.of_node, "cs-num", &cs_num);
    if (ret)
    {
        cs_num = 1;
    }

    cs_auto = of_property_read_bool(pdev->dev.of_node, "cs-auto");
    if (cs_auto)
    {
        ret = of_property_read_u32(pdev->dev.of_node, "cs-setup-fifo", &cs_setup_fifo);
        if (ret)
        {
            cs_setup_fifo = 0;
        }

        ret = of_property_read_u32(pdev->dev.of_node, "cs-setup-dmatx", &cs_setup_dmatx);
        if (ret)
        {
            cs_setup_dmatx = 0;
        }

        ret = of_property_read_u32(pdev->dev.of_node, "cs-setup-dmarx", &cs_setup_dmarx);
        if (ret)
        {
            cs_setup_dmarx = 0;
        }

        ret = of_property_read_u32(pdev->dev.of_node, "cs-hold-fifo", &cs_hold_fifo);
        if (ret)
        {
            cs_hold_fifo = 0;
        }

        ret = of_property_read_u32(pdev->dev.of_node, "cs-hold-dmatx", &cs_hold_dmatx);
        if (ret)
        {
            cs_hold_dmatx = 0;
        }

        ret = of_property_read_u32(pdev->dev.of_node, "cs-hold-dmarx", &cs_hold_dmarx);
        if (ret)
        {
            cs_hold_dmarx = 0;
        }
    }

    pin_4to3mode = of_property_read_bool(pdev->dev.of_node, "4to3-mode");
    if (pin_4to3mode)
    {
#ifdef CONFIG_SGS_PADMUX
        puse     = drv_padmux_getpuse(PUSE_SPI, group, SPI_DI);
        mosi_pad = drv_padmux_getpad(puse);
        if (mosi_pad == PAD_UNKNOWN)
        {
            pin_4to3mode = 0;
        }
        else
        {
            mosi_mode = drv_padmux_getmode(puse);
            if (mosi_mode == PINMUX_FOR_UNKNOWN_MODE)
            {
                pin_4to3mode = 0;
            }
        }
#else
        dev_err(&pdev->dev, "not support 4to3 mode\n");
#endif
    }

    res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
    if (!res)
    {
        dev_err(&pdev->dev, "get memory resource failed\n");
        return -ENOENT;
    }
    io_addr = (IO_ADDRESS(res->start));

    master->num_chipselect = cs_num;
    master->bus_num        = group;

    control->hal.base           = (u64)io_addr;
    control->use_dma            = dma;
    control->bus_num            = group;
    control->mosi_pad           = mosi_pad;
    control->mosi_mode          = mosi_mode;
    control->pin_4to3           = pin_4to3mode;
    control->cs_setup_fifo      = cs_setup_fifo;
    control->cs_setup_dmatx     = cs_setup_dmatx;
    control->cs_setup_dmarx     = cs_setup_dmarx;
    control->cs_hold_fifo       = cs_hold_fifo;
    control->cs_hold_dmatx      = cs_hold_dmatx;
    control->cs_hold_dmarx      = cs_hold_dmarx;
    control->pdev               = pdev;
    control->hal.pad_ctrl       = pad_ctrl;
    control->hal.group          = group;
    control->hal.cs_auto        = cs_auto;
    control->hal.clk_out_mode   = clk_out_mode;
    control->hal.cs_num         = cs_num;
    control->hal.nohandshake    = nohandshake;
    control->hal.wait_bdma_done = drv_mspi_wait_bdma_done;
    control->hal.bdma_callback  = drv_mspi_bdma_callback;

    poll_mode = of_property_read_bool(pdev->dev.of_node, "use-polling");
    if (poll_mode)
    {
        control->hal.wait_done = NULL;
    }
    else
    {
        control->hal.wait_done = drv_mspi_waitdone;
    }

    CamOsTsemInit(&control->bdma_done_sem, 0);
    CamOsTsemInit(&control->mspi_done_sem, 0);
    if (!snprintf(control->irq_name, sizeof(control->irq_name), "mspi%d", group))
    {
        dev_err(&pdev->dev, "snprintf irq name failed\n");
        return -ENOENT;
    }

    ret = of_property_read_variable_u32_array(pdev->dev.of_node, "cs-ext", control->hal.cs_ext, 1, 16);
    if (ret > 0)
    {
        master->num_chipselect += ret;
    }

    ret = devm_request_irq(&pdev->dev, irq, drv_mspi_interrupt, 0, control->irq_name, (void *)master);
    if (ret)
    {
        dev_err(&pdev->dev, "request irq failed\n");
        return ret;
    }
    control->irq_num = irq;

    if (dma)
    {
        control->phys_addr = CamOsContiguousMemAlloc(MSPI_DMA_ALLOC_SIZE);
        if (!control->phys_addr)
        {
            dev_err(&pdev->dev, "allocate dma buffer failed\n");
            return -ENOMEM;
        }
        else
        {
            control->buffer       = (u8 *)CamOsMemMap(control->phys_addr, MSPI_DMA_ALLOC_SIZE, 0);
            control->hal.miu_addr = CamOsMemPhysToMiu(control->phys_addr);
        }
    }

    ret = drv_of_clk_set(pdev);
    if (ret)
    {
        dev_err(&pdev->dev, "mspi get clk failed\n");
    }

    return ret;
}

static int drv_mspi_probe(struct platform_device *pdev)
{
    int                  ret = 0;
    struct mspi_control *control;
    struct spi_master *  master;

    master = spi_alloc_master(&pdev->dev, sizeof(struct mspi_control));
    if (!master)
    {
        dev_err(&pdev->dev, "allocate mspi master failed\n");
        return -ENOMEM;
    }

    platform_set_drvdata(pdev, master);
    control = spi_master_get_devdata(master);

    ret = drv_of_params_set(pdev);
    if (ret)
    {
        dev_err(&pdev->dev, "get mspi info of dts failed\n");
        goto err_params_set;
    }

    master->mode_bits            = SGS_SPI_MODE_BITS;
    master->bits_per_word_mask   = SPI_BPW_RANGE_MASK(1, HAL_MSPI_MAX_SUPPORT_BITS);
    master->transfer_one_message = drv_mspi_transfer_one;
    master->setup                = drv_mspi_setup;
    master->dev.of_node          = pdev->dev.of_node;

    /* initialise the hardware */
    ret = hal_mspi_config(&control->hal);
    if (ret)
    {
        dev_err(&pdev->dev, "mspi control hardware initialize failed\n");
        ret = -EIO;
        goto err_params_set;
    }

    if (control->hal.clk_out_mode)
    {
        if (!drv_mspi_set_clock(control, control->hal.clk_out_mode))
        {
            dev_err(&pdev->dev, "mspi set clock out mode failed\n");
            goto err_params_set;
        }
        return 0;
    }

    ret = spi_register_master(master);
    if (ret)
    {
        dev_err(&pdev->dev, "register spi master failed\n");
        goto err_params_set;
    }

    return 0;

err_params_set:
    if (control->buffer)
    {
        CamOsMemUnmap(control->buffer, MSPI_DMA_ALLOC_SIZE);
    }
    if (control->phys_addr)
    {
        CamOsContiguousMemRelease(control->phys_addr);
    }

    spi_master_put(master);
    return ret;
}

static int drv_mspi_remove(struct platform_device *pdev)
{
#ifdef CONFIG_CAM_CLK
    u8 cam_on;
#else
    struct clk *clock;
#ifdef CONFIG_MS_MOVE_DMA
    struct clk *movdma_clock;
    struct clk_hw *movdma_hw;
#endif
    struct clk_hw *clock_hw;
    struct clk_hw *parent_hw;
#endif

    struct spi_master *  master  = platform_get_drvdata(pdev);
    struct mspi_control *control = spi_master_get_devdata(master);

    if (control->buffer)
    {
        CamOsMemUnmap(control->buffer, MSPI_DMA_ALLOC_SIZE);
    }
    if (control->phys_addr)
    {
        CamOsContiguousMemRelease(control->phys_addr);
    }

    if (master)
    {
        spi_unregister_master(master);
        spi_master_put(master);
#ifdef CONFIG_CAM_CLK
        if (CamClkGetOnOff(control->camclk[0], &cam_on))
        {
            dev_err(&pdev->dev, "mspi-%d cam clk 0 get on fail\n", control->bus_num);
            return -ENOENT;
        }
        if (cam_on)
        {
            if (CamClkSetOnOff(control->camclk[0], 0))
            {
                dev_err(&pdev->dev, "mspi-%d cam clk 0 set on fail\n", control->bus_num);
                return -ENOENT;
            }
        }
        if (CamClkUnregister(control->camclk[0]))
        {
            dev_err(&pdev->dev, "mspi-%d cam clk 0 unregister fail\n", control->bus_num);
            return -ENOENT;
        }

        if (CamClkGetOnOff(control->camclk[1], &cam_on))
        {
            dev_err(&pdev->dev, "mspi-%d cam clk 1 get on fail\n", control->bus_num);
            return -ENOENT;
        }
        if (cam_on)
        {
            if (CamClkSetOnOff(control->camclk[1], 0))
            {
                dev_err(&pdev->dev, "mspi-%d cam clk 1 set on fail\n", control->bus_num);
                return -ENOENT;
            }
        }
        if (CamClkUnregister(control->camclk[1]))
        {
            dev_err(&pdev->dev, "mspi-%d cam clk 1 unregister fail\n", control->bus_num);
            return -ENOENT;
        }
        if (control->camclk)
        {
            kfree(control->camclk);
            control->camclk = NULL;
        }
#else
        clock = of_clk_get(control->pdev->dev.of_node, 0);
        if (IS_ERR(clock))
        {
            dev_err(&pdev->dev, "get clock failed\n");
            return PTR_ERR(clock);
        }
        clock_hw = __clk_get_hw(clock);
        parent_hw = clk_hw_get_parent_by_index(clock_hw, 0);
        clk_set_parent(clock, parent_hw->clk);
        clk_disable_unprepare(clock);
        clk_put(clock);

#ifdef CONFIG_MS_MOVE_DMA
        movdma_clock = of_clk_get(control->pdev->dev.of_node, 1);
        if (IS_ERR(movdma_clock))
        {
            dev_err(&pdev->dev, "mspi-%d get clock fail 1\n", control->bus_num);
            return -ENOENT;
        }
        movdma_hw = __clk_get_hw(movdma_clock);
        parent_hw = clk_hw_get_parent_by_index(movdma_hw, 0);
        clk_set_parent(movdma_clock, parent_hw->clk);
        clk_disable_unprepare(movdma_clock);
        clk_put(movdma_clock);
#endif
#endif
    }
    else
    {
        return -EINVAL;
    }
    return 0;
}

#ifdef CONFIG_PM_SLEEP
static int drv_mspi_suspend(struct device *dev)
{
    return 0;
}

static int drv_mspi_resume(struct device *dev)
{
    int                     err      = 0;
    struct platform_device *plat_dev = to_platform_device(dev);
    struct spi_master *     spi_mst  = platform_get_drvdata(plat_dev);
    struct mspi_control *   control  = spi_master_get_devdata(spi_mst);

    err = hal_mspi_config(&control->hal);
    if (err)
    {
        return -HAL_MSPI_INIT_FLOW_ERROR;
    }

    err = hal_mspi_set_mode(&control->hal, control->mode & (SPI_CPHA | SPI_CPOL));
    if (err)
    {
        return -HAL_MSPI_INIT_FLOW_ERROR;
    }

    err = hal_mspi_set_lsb(&control->hal, (control->mode & SPI_LSB_FIRST) >> 3);
    if (err)
    {
        return -HAL_MSPI_INIT_FLOW_ERROR;
    }

    err = hal_mspi_set_3wire_mode(&control->hal, (control->mode & SPI_3WIRE));
    if (err)
    {
        return -HAL_MSPI_INIT_FLOW_ERROR;
    }

    hal_mspi_set_div_clk(&control->hal, control->div);

    return err;
}

#else
#define drv_mspi_suspend NULL
#define drv_mspi_resume  NULL
#endif

static const struct of_device_id mspi_of_device_id[] = {{
                                                            .compatible = "sgs,mspi",
                                                        },
                                                        {}};
MODULE_DEVICE_TABLE(of, mspi_of_device_id);

static const struct dev_pm_ops mspi_dev_pm_ops = {
    .suspend = drv_mspi_suspend,
    .resume  = drv_mspi_resume,
};

static struct platform_driver mspi_platform_driver = {
    .driver =
        {
            .name           = "spi",
            .owner          = THIS_MODULE,
            .pm             = &mspi_dev_pm_ops,
            .of_match_table = mspi_of_device_id,
        },
    .probe  = drv_mspi_probe,
    .remove = drv_mspi_remove,
};
module_platform_driver(mspi_platform_driver);

MODULE_DESCRIPTION("SPI controller driver for Sgs");
MODULE_LICENSE("GPL v2");
