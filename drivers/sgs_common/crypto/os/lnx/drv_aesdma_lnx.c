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

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/platform_device.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/of_device.h>
#include <linux/of_irq.h>
#include <linux/slab.h>

#include <ms_msys.h>
#include "ms_platform.h"

#include "drv_miu.h"
#include "drv_aesdma_internal.h"
#include "hal_aesdma.h"
#include "akcipher_ioctl.h"
#include "alg_aesdma.h"

#define DRV_AESDMA_DONES_NUM           3
#define DRV_AESDMA_DONE_INDEX_SKCIPHER 0
#define DRV_AESDMA_DONE_INDEX_HASH     1
#define DRV_AESDMA_DONE_INDEX_AKCIPHER 2

struct platform_device *      g_drv_aesdma_pdev;
extern struct attribute_group drv_aesdma_debug_attr_grp;
extern CamOsMutex_t           skcipher_lock;
extern CamOsMutex_t           hash_lock;
extern CamOsMutex_t           akcipher_lock;

//***********************************************************************************************************
// Common Setting
//***********************************************************************************************************
typedef struct
{
    // common attr(get from dts)
    unsigned int      irqs[HAL_AESDMA_IRQS_NUM_MAX]; // 0:WADR_ERR(SKCIPHER),1:PS(HASH&AKCIPHER)
    struct completion irq_dones[DRV_AESDMA_DONES_NUM];
    struct clk *      clks[HAL_AESDMA_CLKS_NUM_MAX];           // 0:aesdma,1:rng
    unsigned int      clk_init_freqs[HAL_AESDMA_CLKS_NUM_MAX]; // 0:aesdma,1:rng, only for init
    unsigned char     hash_async_buf[DRV_HASH_DIGEST_SIZE_MAX];
    // statistics
    u64 skcipher_count;  // count : trig count
    u64 skcipher_icount; // icount: irq count
    u64 skcipher_tdata;  // tdata : total calculate data(bytes)
    u64 skcipher_ttime;  // ttime : total calculate time(us)
    u64 skcipher_ldata;  // ldata : last calculate data(bytes)
    u64 skcipher_ltime;  // ltime : last calculate time(us)
    u64 hash_count;
    u64 hash_icount;
    u64 hash_tdata;
    u64 hash_ttime;
    u64 hash_ldata;
    u64 hash_ltime;
    u64 akcipher_count;
    u64 akcipher_icount;
    u64 akcipher_tdata;
    u64 akcipher_ttime;
    u64 akcipher_ldata;
    u64 akcipher_ltime;
    u64 rng_count;
} __attribute__((aligned(16))) drv_aesdma_config;

//***********************************************************************************************************
// AESDMA_LOG Setting
//***********************************************************************************************************

int drv_aesdma_log_level = DRV_AESDMA_LOG_LEVEL_ERROR;

void drv_aesdma_log_debug_dump_data(void *addr, int size)
{
    unsigned char *out_buf = (unsigned char *)addr;
    int            i;
    if (DRV_AESDMA_LOG_LEVEL_DEBUG > drv_aesdma_log_level)
    {
        return;
    }
    for (i = 0; i < size; i++)
    {
        drv_aesdma_log_debug(KERN_CONT "%02x ", out_buf[i]);
        if (i % 16 == 15)
        {
            drv_aesdma_log_debug(KERN_CONT "\r\n");
        }
    }
    drv_aesdma_log_debug(KERN_CONT "\r\n");
}

void drv_aesdma_log_error_dump_data(void *addr, int size)
{
    unsigned char *out_buf = (unsigned char *)addr;
    int            i;
    if (DRV_AESDMA_LOG_LEVEL_ERROR > drv_aesdma_log_level)
    {
        return;
    }
    for (i = 0; i < size; i++)
    {
        drv_aesdma_log_error(KERN_CONT "%02x ", out_buf[i]);
        if (i % 16 == 15)
        {
            drv_aesdma_log_error(KERN_CONT "\r\n");
        }
    }
    drv_aesdma_log_error(KERN_CONT "\r\n");
}

//***********************************************************************************************************
// AESDMA IRQS
//***********************************************************************************************************
typedef struct
{
    char name[30];
    irqreturn_t (*handle)(int, void *);
} drv_aesdma_irq;

static irqreturn_t wadr_err_irq_handle(int irq, void *argu);
static irqreturn_t ps_irq_handle(int irq, void *argu);

static drv_aesdma_irq drv_aesdma_irqs_tbl[HAL_AESDMA_IRQS_NUM_MAX] = {
    {
        .name   = "wadr_err interrupt",
        .handle = wadr_err_irq_handle,
    },
    {.name = "ps interrupt", .handle = ps_irq_handle}};

static irqreturn_t wadr_err_irq_handle(int irq, void *argu)
{
#ifndef CONFIG_SGS_AESDMA_OPTEE
    struct device *    dev    = argu;
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(dev);

    if (hal_skcipher_done())
    {
        drv_aesdma_add_skcipher_icount_one();
        hal_skcipher_clear_int();
        complete(&config->irq_dones[DRV_AESDMA_DONE_INDEX_SKCIPHER]);
    }
#endif /* CONFIG_SGS_AESDMA_OPTEE */

    return IRQ_HANDLED;
}

static irqreturn_t ps_irq_handle(int irq, void *argu)
{
#ifndef CONFIG_SGS_AESDMA_OPTEE
    struct device *    dev    = argu;
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(dev);

    // judge the source of irq
    if (hal_hash_done())
    {
        drv_aesdma_add_hash_icount_one();
        hal_hash_read_out((u32 *)config->hash_async_buf);
        hal_hash_clear_int();
        complete(&config->irq_dones[DRV_AESDMA_DONE_INDEX_HASH]);
    }
    else if (hal_akcipher_done())
    {
        drv_aesdma_add_akcipher_icount_one();
        hal_akcipher_clear_int();
        complete(&config->irq_dones[DRV_AESDMA_DONE_INDEX_AKCIPHER]);
    }
#endif /* CONFIG_SGS_AESDMA_OPTEE */

    return IRQ_HANDLED;
}

unsigned int drv_aesdma_get_irq_index(unsigned int index)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->irqs[index];
}

unsigned int drv_aesdma_get_irq_state_index(unsigned int index)
{
    bool               state  = 0;
    int                ret    = 0;
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    ret                       = irq_get_irqchip_state(config->irqs[index], IRQCHIP_STATE_MASKED, &state);
    return (state == 0 ? DRV_AESDMA_ENABLE : DRV_AESDMA_DISABLE);
}

unsigned int drv_aesdma_set_irq_state_index(unsigned int index, unsigned int enable)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);

    if (drv_aesdma_get_irq_state_index(index) == enable)
    {
        return DRV_AESDMA_SUCCESS;
    }

    if (enable)
    {
        if (request_irq(config->irqs[index], drv_aesdma_irqs_tbl[index].handle, 0, drv_aesdma_irqs_tbl[index].name,
                        &g_drv_aesdma_pdev->dev))
        {
            drv_aesdma_log_error("[%s,%d] request irq %d fail\r\n", __FUNCTION__, index, __LINE__);
            return DRV_AESDMA_FAIL;
        }
    }
    else
    {
        free_irq(config->irqs[index], &g_drv_aesdma_pdev->dev);
    }
    drv_aesdma_log_debug("[%s,%d] %d %s SUCCESS\r\n", __FUNCTION__, __LINE__, index, enable ? "ENABLE" : "DISABLE");

    return DRV_AESDMA_SUCCESS;
}

unsigned int drv_skcipher_wait_done_timeout(unsigned int timeout)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return wait_for_completion_timeout(&config->irq_dones[DRV_AESDMA_DONE_INDEX_SKCIPHER], msecs_to_jiffies(timeout));
}

unsigned int drv_hash_wait_done_timeout(unsigned int timeout)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return wait_for_completion_timeout(&config->irq_dones[DRV_AESDMA_DONE_INDEX_HASH], msecs_to_jiffies(timeout));
}

unsigned int drv_akcipher_wait_done_timeout(unsigned int timeout)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return wait_for_completion_timeout(&config->irq_dones[DRV_AESDMA_DONE_INDEX_AKCIPHER], msecs_to_jiffies(timeout));
}

#ifdef __KERNEL__
EXPORT_SYMBOL(drv_skcipher_wait_done_timeout);
EXPORT_SYMBOL(drv_hash_wait_done_timeout);
EXPORT_SYMBOL(drv_akcipher_wait_done_timeout);
#endif

unsigned long drv_aesdma_get_clk_freq_index(unsigned int index)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return clk_get_rate(config->clks[index]);
}

unsigned long drv_aesdma_set_clk_freq_index(unsigned int index, unsigned long freq)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);

    if (!config->clks[index])
    {
        drv_aesdma_log_error("[%s,%d] %d FAIL\r\n", __FUNCTION__, __LINE__, index);
        return DRV_AESDMA_FAIL;
    }

    if (clk_set_rate(config->clks[index], freq))
    {
        drv_aesdma_log_error("[%s,%d] %d FAIL\r\n", __FUNCTION__, __LINE__, index);
        return DRV_AESDMA_FAIL;
    }

    return DRV_AESDMA_SUCCESS;
}

unsigned int drv_aesdma_get_clk_state_index(unsigned int index)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return __clk_is_enabled(config->clks[index]);
}

unsigned int drv_aesdma_set_clk_state_index(unsigned int index, unsigned int enable)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);

    if (!config->clks[index])
    {
        drv_aesdma_log_error("[%s,%d] %d FAIL\r\n", __FUNCTION__, __LINE__, index);
        return DRV_AESDMA_FAIL;
    }

    if (enable)
    {
        if (clk_prepare_enable(config->clks[index]))
        {
            drv_aesdma_log_error("[%s,%d] %d FAIL\r\n", __FUNCTION__, __LINE__, index);
            return DRV_AESDMA_FAIL;
        }
    }
    else
    {
        clk_disable_unprepare(config->clks[index]);
    }
    drv_aesdma_log_debug("[%s,%d] %d %s SUCCESS\r\n", __FUNCTION__, __LINE__, index, enable ? "ENABLE" : "DISABLE");

    return DRV_AESDMA_SUCCESS;
}

unsigned int drv_aesdma_get_log_level(void)
{
    return drv_aesdma_log_level;
}

unsigned int drv_aesdma_set_log_level(unsigned int num)
{
    if (num >= DRV_AESDMA_LOG_LEVEL_EMERG && num <= DRV_AESDMA_LOG_LEVEL_DEBUG)
    {
        drv_aesdma_log_level = num;
        return DRV_AESDMA_SUCCESS;
    }

    return DRV_AESDMA_FAIL;
}

unsigned long long drv_aesdma_get_skcipher_count(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->skcipher_count;
}

unsigned int drv_aesdma_add_skcipher_count_one(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);

    if (config->skcipher_count != ULLONG_MAX)
    {
        config->skcipher_count += 1;
        return DRV_AESDMA_SUCCESS;
    }

    return DRV_AESDMA_FAIL;
}

unsigned long long drv_aesdma_get_hash_count(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->hash_count;
}

unsigned int drv_aesdma_add_hash_count_one(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);

    if (config->hash_count != ULLONG_MAX)
    {
        config->hash_count += 1;
        return DRV_AESDMA_SUCCESS;
    }

    return DRV_AESDMA_FAIL;
}

unsigned long long drv_aesdma_get_akcipher_count(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->akcipher_count;
}

unsigned int drv_aesdma_add_akcipher_count_one(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);

    if (config->akcipher_count != ULLONG_MAX)
    {
        config->akcipher_count += 1;
        return DRV_AESDMA_SUCCESS;
    }

    return DRV_AESDMA_FAIL;
}

unsigned long long drv_aesdma_get_rng_count(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->rng_count;
}

unsigned int drv_aesdma_add_rng_count_one(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);

    if (config->rng_count != ULLONG_MAX)
    {
        config->rng_count += 1;
        return DRV_AESDMA_SUCCESS;
    }

    return DRV_AESDMA_FAIL;
}

unsigned char *drv_aesdma_get_async_buf(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return (unsigned char *)config->hash_async_buf;
}
#ifdef __KERNEL__
EXPORT_SYMBOL(drv_aesdma_get_async_buf);
#endif

u64 drv_aesdma_get_skcipher_icount(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->skcipher_icount;
}

unsigned int drv_aesdma_add_skcipher_icount_one(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);

    if (config->skcipher_icount != ULLONG_MAX)
    {
        config->skcipher_icount += 1;
        return DRV_AESDMA_SUCCESS;
    }
    return DRV_AESDMA_FAIL;
}

u64 drv_aesdma_get_hash_icount(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->hash_icount;
}

u32 drv_aesdma_add_hash_icount_one(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);

    if (config->hash_icount != ULLONG_MAX)
    {
        config->hash_icount += 1;
        return DRV_AESDMA_SUCCESS;
    }
    return DRV_AESDMA_FAIL;
}

u64 drv_aesdma_get_akcipher_icount(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->akcipher_icount;
}

u32 drv_aesdma_add_akcipher_icount_one(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);

    if (config->akcipher_icount != ULLONG_MAX)
    {
        config->akcipher_icount += 1;
        return DRV_AESDMA_SUCCESS;
    }
    return DRV_AESDMA_FAIL;
}

//***********************************************************************************************************
// Process Record
//***********************************************************************************************************

u64 drv_aesdma_get_skcipher_tdata(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->skcipher_tdata;
}

u64 drv_aesdma_get_skcipher_ttime(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->skcipher_ttime;
}

u64 drv_aesdma_get_skcipher_ldata(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->skcipher_ldata;
}

u64 drv_aesdma_get_skcipher_ltime(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->skcipher_ltime;
}

void drv_aesdma_skcipher_record(u64 data, u64 time)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);

    if ((config->skcipher_tdata + data < config->skcipher_tdata)
        || (config->skcipher_ttime + time < config->skcipher_ttime))
    {
        // if overflow, clear record
        drv_aesdma_log_info("%s overflow,re-record\r\n", __FUNCTION__);
        config->skcipher_tdata = data;
        config->skcipher_ttime = time;
        config->skcipher_ldata = data;
        config->skcipher_ltime = time;
    }
    else
    {
        config->skcipher_tdata += data;
        config->skcipher_ttime += time;
        config->skcipher_ldata = data;
        config->skcipher_ltime = time;
    }
}

u64 drv_aesdma_get_hash_tdata(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->hash_tdata;
}

u64 drv_aesdma_get_hash_ttime(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->hash_ttime;
}

u64 drv_aesdma_get_hash_ldata(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->hash_ldata;
}

u64 drv_aesdma_get_hash_ltime(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->hash_ltime;
}

void drv_aesdma_hash_record(u64 data, u64 time)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);

    if ((config->hash_tdata + data < config->hash_tdata) || (config->hash_ttime + time < config->hash_ttime))
    {
        // if overflow, clear record
        drv_aesdma_log_info("%s overflow,re-record\r\n", __FUNCTION__);
        config->hash_tdata = data;
        config->hash_ttime = time;
        config->hash_ldata = data;
        config->hash_ltime = time;
    }
    else
    {
        config->hash_tdata += data;
        config->hash_ttime += time;
        config->hash_ldata = data;
        config->hash_ltime = time;
    }
}

u64 drv_aesdma_get_akcipher_tdata(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->akcipher_tdata;
}

u64 drv_aesdma_get_akcipher_ttime(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->akcipher_ttime;
}

u64 drv_aesdma_get_akcipher_ldata(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->akcipher_ldata;
}

u64 drv_aesdma_get_akcipher_ltime(void)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);
    return config->akcipher_ltime;
}

void drv_aesdma_akcipher_record(u64 data, u64 time)
{
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&g_drv_aesdma_pdev->dev);

    if ((config->akcipher_tdata + data < config->akcipher_tdata)
        || (config->akcipher_ttime + time < config->akcipher_ttime))
    {
        // if overflow, clear record
        drv_aesdma_log_info("%s overflow,re-record\r\n", __FUNCTION__);
        config->akcipher_tdata = data;
        config->akcipher_ttime = time;
        config->akcipher_ldata = data;
        config->akcipher_ltime = time;
    }
    else
    {
        config->akcipher_tdata += data;
        config->akcipher_ttime += time;
        config->akcipher_ldata = data;
        config->akcipher_ltime = time;
    }
}

u8 drv_aesdma_register(void)
{
    /************* register alg **********/
    if (unlikely(drv_skcipher_alg_register()))
    {
        drv_aesdma_log_error("skcipher alg register fail.\n");
        return DRV_AESDMA_FAIL;
    }
    if (unlikely(drv_hash_alg_register()))
    {
        drv_aesdma_log_error("hash alg register fail.\n");
        goto fail1;
    }
    if (unlikely(drv_akcipher_misc_register()))
    {
        drv_aesdma_log_error("akcipher misc register fail.\n");
        goto fail2;
    }
    if (unlikely(drv_rng_alg_register()))
    {
        drv_aesdma_log_error("hwrng register fail\r\n");
        goto fail3;
    }
    return DRV_AESDMA_SUCCESS;
    /*********** release resource when probe fail ***********/
    drv_rng_alg_unregister();
fail3:
    drv_akcipher_misc_deregister();
fail2:
    drv_hash_alg_unregister();
fail1:
    drv_skcipher_alg_unregister();
    return DRV_AESDMA_FAIL;
}

//***********************************************************************************************************
// Platform Setting
//***********************************************************************************************************

static int drv_aesdma_get_data_from_dts(struct platform_device *pdev, drv_aesdma_config *dts_config)
{
    int          i        = 0;
    unsigned int irq_nums = 0;
    unsigned int clk_nums = 0;
    irq_nums              = HAL_AESDMA_IRQS_NUM_MAX;
    clk_nums              = of_clk_get_parent_count(pdev->dev.of_node);
    drv_aesdma_log_debug("[crypto] irq_nums = %d,clk_nums = %d\n", irq_nums, clk_nums);

    if (unlikely(clk_nums > HAL_AESDMA_CLKS_NUM_MAX))
    {
        drv_aesdma_log_error("[crypto]clk max num = %x. pls check dtsi.\n", HAL_AESDMA_CLKS_NUM_MAX);
        return DRV_AESDMA_FAIL;
    }
    // irqs
    for (i = 0; i < irq_nums; i++)
    {
        dts_config->irqs[i] = irq_of_parse_and_map(pdev->dev.of_node, i);
    }
    // clks
    for (i = 0; i < clk_nums; i++)
    {
        dts_config->clks[i] = of_clk_get(pdev->dev.of_node, i);
        if (of_property_read_u32_index(pdev->dev.of_node, "clock_freqs", i, &dts_config->clk_init_freqs[i]))
        {
            drv_aesdma_log_error("[crypto] get clock freqs(%x) fail.\n", i);
            return DRV_AESDMA_FAIL;
        }
    }
    return DRV_AESDMA_SUCCESS;
}

static int drv_aesdma_probe(struct platform_device *pdev)
{
    int                i          = 0;
    drv_aesdma_config  dts_config = {0};
    drv_aesdma_config *config     = (drv_aesdma_config *)kzalloc(sizeof(drv_aesdma_config), GFP_KERNEL);
    g_drv_aesdma_pdev             = pdev;

    drv_aesdma_log_debug("%s %d.\r\n", __FUNCTION__, __LINE__);
    if (config)
    {
        dev_set_drvdata(&pdev->dev, config);
    }
    else
    {
        drv_aesdma_log_error("alloc aesdma config fail.\n");
        goto fail;
    }
    /******** get data from dtsi ********/
    if (drv_aesdma_get_data_from_dts(pdev, &dts_config))
    {
        drv_aesdma_log_error("crypto get data from dts fail.\n");
        goto fail0;
    }

    /************* aesdma init **********/
    for (i = 0; i < HAL_AESDMA_CLKS_NUM_MAX; i++)
    {
        config->clks[i] = dts_config.clks[i];

        if (unlikely(drv_aesdma_set_clk_freq_index(i, dts_config.clk_init_freqs[i])))
        {
            drv_aesdma_log_error("crypto set clks freq(%d %x) fail. \n", i, dts_config.clk_init_freqs[i]);
            goto fail1;
        }
    }

#ifndef CONFIG_SGS_AESDMA_OPTEE
    for (i = 0; i < HAL_AESDMA_IRQS_NUM_MAX; i++)
    {
        config->irqs[i] = dts_config.irqs[i];
        // request irq
        if (unlikely(drv_aesdma_set_irq_state_index(i, DRV_AESDMA_ENABLE)))
        {
            drv_aesdma_log_error("crypto request irq(%d %d) fail. \n", i, dts_config.irqs[i]);
            goto fail1;
        }
    }
#endif /* CONFIG_SGS_AESDMA_OPTEE */

#ifdef SUPPORT_DRV_AESDMA_RNG_INIT
    if (unlikely(drv_aesdma_set_feature(DRV_AESDMA_FEATURE_RNG_INIT, DRV_AESDMA_ENABLE)))
    {
        drv_aesdma_log_error("[%s] set rng init fail\r\n", __FUNCTION__);
        goto fail1;
    }
#endif /* SUPPORT_DRV_AESDMA_RNG_INIT */

#ifdef SUPPORT_DRV_AESDMA_SCA
    if (unlikely(drv_aesdma_set_feature(DRV_AESDMA_FEATURE_SCA, DRV_AESDMA_ENABLE)))
    {
        drv_aesdma_log_error("[%s] set sca fail\r\n", __FUNCTION__);
        goto fail1;
    }
#endif /* SUPPORT_DRV_AESDMA_SCA */

#ifdef SUPPORT_DRV_AESDMA_MCG
    if (unlikely(drv_aesdma_set_feature(DRV_AESDMA_FEATURE_MCG, DRV_AESDMA_ENABLE)))
    {
        drv_aesdma_log_error("[%s] set mcg fail\r\n", __FUNCTION__);
        goto fail1;
    }
#endif /* SUPPORT_DRV_AESDMA_MCG */

#ifdef SUPPORT_DRV_AESDMA_PA
    if (unlikely(drv_aesdma_set_feature(DRV_AESDMA_FEATURE_PA, DRV_AESDMA_DISABLE)))
    {
        drv_aesdma_log_error("[%s] set pa fail\r\n", __FUNCTION__);
        goto fail1;
    }
#endif /* SUPPORT_DRV_AESDMA_PA */

#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
    if (unlikely(drv_aesdma_set_feature(DRV_AESDMA_FEATURE_MROUND, DRV_SKCIPHER_MROUND_NUM_4)))
    {
        drv_aesdma_log_error("[%s] set mround_num fail\r\n", __FUNCTION__);
        goto fail1;
    }
#endif /* SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND */

#ifdef CONFIG_SGS_AESDMA_DEBUG
    if (unlikely(sysfs_create_group(&pdev->dev.kobj, &drv_aesdma_debug_attr_grp)))
    {
        drv_aesdma_log_error("crypto create sysfs group fail.\n");
        goto fail1;
    }
#endif /* CONFIG_SGS_AESDMA_DEBUG */

    init_completion(&config->irq_dones[DRV_AESDMA_DONE_INDEX_SKCIPHER]);
    init_completion(&config->irq_dones[DRV_AESDMA_DONE_INDEX_HASH]);
    init_completion(&config->irq_dones[DRV_AESDMA_DONE_INDEX_AKCIPHER]);
    CamOsMutexInit(&skcipher_lock);
    CamOsMutexInit(&hash_lock);
    CamOsMutexInit(&akcipher_lock);

    if (unlikely(drv_aesdma_reset()))
    {
        drv_aesdma_log_error("[%s,%d] aesdma reset fail\r\n", __FUNCTION__, __LINE__);
        goto fail1;
    }

    drv_miu_module_reset("AESDMA", 0);
    drv_miu_module_reset("AESDMA", 1);

    if (unlikely(drv_aesdma_register()))
    {
        goto fail1;
    }

#ifdef CONFIG_HWIP_DEBUG
    if (drv_aesdma_debugsys_init())
    {
        drv_aesdma_log_error("%s aesdma sysfs debug node init FAIL,(%s:%d)\r\n", __FUNCTION__, __FILE__, __LINE__);
        goto fail1;
    }
#endif /* CONFIG_HWIP_DEBUG */

    drv_aesdma_log_error("%s success\r\n", __FUNCTION__);

    return DRV_AESDMA_SUCCESS;

fail1:
#ifdef SUPPORT_DRV_AESDMA_RNG_INIT
    drv_aesdma_set_feature(DRV_AESDMA_FEATURE_RNG_INIT, DRV_AESDMA_DISABLE);
#endif
#ifdef SUPPORT_DRV_AESDMA_SCA
    drv_aesdma_set_feature(DRV_AESDMA_FEATURE_SCA, DRV_AESDMA_DISABLE);
#endif
#ifdef SUPPORT_DRV_AESDMA_MCG
    drv_aesdma_set_feature(DRV_AESDMA_FEATURE_MCG, DRV_AESDMA_DISABLE);
#endif
#ifdef SUPPORT_DRV_AESDMA_PA
    drv_aesdma_set_feature(DRV_AESDMA_FEATURE_PA, DRV_AESDMA_DISABLE);
#endif
#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
    drv_aesdma_set_feature(DRV_AESDMA_FEATURE_MROUND, DRV_AESDMA_DISABLE);
#endif

#ifdef CONFIG_HWIP_DEBUG
    drv_aesdma_debugsys_deinit();
#endif /* CONFIG_HWIP_DEBUG */

#ifndef CONFIG_SGS_AESDMA_OPTEE
    for (i = 0; i < HAL_AESDMA_IRQS_NUM_MAX; i++)
    {
        drv_aesdma_set_irq_state_index(i, DRV_AESDMA_DISABLE);
    }
#endif /* CONFIG_SGS_AESDMA_OPTEE */

fail0:
    for (i = 0; i < HAL_AESDMA_CLKS_NUM_MAX; i++)
    {
        if (dts_config.clks[i])
        {
            clk_put(dts_config.clks[i]);
        }
    }
    kfree(config);

fail:
    drv_aesdma_log_error("%s fail\r\n", __FUNCTION__);

    return DRV_AESDMA_FAIL;
}

static int drv_aesdma_remove(struct platform_device *pdev)
{
    int                i      = 0;
    drv_aesdma_config *config = (drv_aesdma_config *)dev_get_drvdata(&pdev->dev);
    drv_aesdma_log_debug("%s,(%s:%d)\r\n", __FUNCTION__, __FILE__, __LINE__);

#ifdef CONFIG_HWIP_DEBUG
    drv_aesdma_debugsys_deinit();
#endif

    CamOsMutexDestroy(&akcipher_lock);
    CamOsMutexDestroy(&hash_lock);
    CamOsMutexDestroy(&skcipher_lock);

#ifdef CONFIG_SGS_AESDMA_DEBUG
    sysfs_remove_group(&pdev->dev.kobj, &drv_aesdma_debug_attr_grp);
#endif
    drv_rng_alg_unregister();
    drv_akcipher_misc_deregister();
    drv_hash_alg_unregister();
    drv_skcipher_alg_unregister();

#ifdef SUPPORT_DRV_AESDMA_RNG_INIT
    drv_aesdma_set_feature(DRV_AESDMA_FEATURE_RNG_INIT, DRV_AESDMA_DISABLE);
#endif
#ifdef SUPPORT_DRV_AESDMA_SCA
    drv_aesdma_set_feature(DRV_AESDMA_FEATURE_SCA, DRV_AESDMA_DISABLE);
#endif
#ifdef SUPPORT_DRV_AESDMA_MCG
    drv_aesdma_set_feature(DRV_AESDMA_FEATURE_MCG, DRV_AESDMA_DISABLE);
#endif
#ifdef SUPPORT_DRV_AESDMA_PA
    drv_aesdma_set_feature(DRV_AESDMA_FEATURE_PA, DRV_AESDMA_DISABLE);
#endif
#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
    drv_aesdma_set_feature(DRV_AESDMA_FEATURE_MROUND, DRV_AESDMA_DISABLE);
#endif

    for (i = 0; i < HAL_AESDMA_IRQS_NUM_MAX; i++)
    {
        drv_aesdma_set_irq_state_index(i, DRV_AESDMA_DISABLE);
    }

    for (i = 0; i < HAL_AESDMA_CLKS_NUM_MAX; i++)
    {
        clk_put(config->clks[i]);
    }
    kfree(config);
    return 0;
}

#ifdef CONFIG_PM_SLEEP
unsigned int rng_init_bakup, sca_bakup, mcg_bakup, pa_bakup, mround_num_bakup;

static int drv_aesdma_suspend(struct platform_device *pdev, pm_message_t state)
{
#ifdef SUPPORT_DRV_AESDMA_RNG_INIT
    rng_init_bakup = drv_aesdma_get_feature(DRV_AESDMA_FEATURE_RNG_INIT);
#endif
#ifdef SUPPORT_DRV_AESDMA_SCA
    sca_bakup = drv_aesdma_get_feature(DRV_AESDMA_FEATURE_SCA);
#endif
#ifdef SUPPORT_DRV_AESDMA_MCG
    mcg_bakup = drv_aesdma_get_feature(DRV_AESDMA_FEATURE_MCG);
#endif
#ifdef SUPPORT_DRV_AESDMA_PA
    pa_bakup = drv_aesdma_get_feature(DRV_AESDMA_FEATURE_PA);
#endif
#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
    mround_num_bakup = drv_aesdma_get_feature(DRV_AESDMA_FEATURE_MROUND);
#endif

    return DRV_AESDMA_SUCCESS;
}

static int drv_aesdma_resume(struct platform_device *pdev)
{
    if (unlikely(drv_aesdma_reset()))
    {
        drv_aesdma_log_error("[%s] aesdma reset fail\r\n", __FUNCTION__);
        goto fail1;
    }

    drv_miu_module_reset("AESDMA", 0);
    drv_miu_module_reset("AESDMA", 1);

#ifdef SUPPORT_DRV_AESDMA_RNG_INIT
    if (unlikely(drv_aesdma_set_feature(DRV_AESDMA_FEATURE_RNG_INIT, rng_init_bakup)))
    {
        drv_aesdma_log_error("[%s] rng init fail\r\n", __FUNCTION__);
        goto fail1;
    }
#endif
#ifdef SUPPORT_DRV_AESDMA_SCA
    if (unlikely(drv_aesdma_set_feature(DRV_AESDMA_FEATURE_SCA, sca_bakup)))
    {
        drv_aesdma_log_error("[%s] set sca fail\r\n", __FUNCTION__);
        goto fail1;
    }
#endif
#ifdef SUPPORT_DRV_AESDMA_MCG
    if (unlikely(drv_aesdma_set_feature(DRV_AESDMA_FEATURE_MCG, mcg_bakup)))
    {
        drv_aesdma_log_error("[%s] set mcg fail\r\n", __FUNCTION__);
        goto fail1;
    }
#endif
#ifdef SUPPORT_DRV_AESDMA_PA
    if (unlikely(drv_aesdma_set_feature(DRV_AESDMA_FEATURE_PA, pa_bakup)))
    {
        drv_aesdma_log_error("[%s] set pa fail\r\n", __FUNCTION__);
        goto fail1;
    }
#endif
#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
    if (unlikely(drv_aesdma_set_feature(DRV_AESDMA_FEATURE_MROUND, mround_num_bakup)))
    {
        drv_aesdma_log_error("[%s] set mround_num fail\r\n", __FUNCTION__);
        goto fail1;
    }
#endif

    return DRV_AESDMA_SUCCESS;

fail1:
#ifdef SUPPORT_DRV_AESDMA_RNG_INIT
    drv_aesdma_set_feature(DRV_AESDMA_FEATURE_RNG_INIT, DRV_AESDMA_DISABLE);
#endif
#ifdef SUPPORT_DRV_AESDMA_SCA
    drv_aesdma_set_feature(DRV_AESDMA_FEATURE_SCA, DRV_AESDMA_DISABLE);
#endif
#ifdef SUPPORT_DRV_AESDMA_MCG
    drv_aesdma_set_feature(DRV_AESDMA_FEATURE_MCG, DRV_AESDMA_DISABLE);
#endif
#ifdef SUPPORT_DRV_AESDMA_PA
    drv_aesdma_set_feature(DRV_AESDMA_FEATURE_PA, DRV_AESDMA_DISABLE);
#endif
#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
    drv_aesdma_set_feature(DRV_AESDMA_FEATURE_MROUND, DRV_AESDMA_DISABLE);
#endif

    return DRV_AESDMA_FAIL;
}
#endif

static const struct of_device_id drv_aesdma_dt_ids[] = {{.compatible = "sgs,aesdma"}, {}};
MODULE_DEVICE_TABLE(of, drv_aesdma_dt_ids);

static struct platform_driver drv_aesdma_driver = {
    .probe  = drv_aesdma_probe,
    .remove = drv_aesdma_remove,
#ifdef CONFIG_PM_SLEEP
    .suspend = drv_aesdma_suspend,
    .resume  = drv_aesdma_resume,
#endif
    .driver =
        {
            .name           = "drv_aesdma",
            .owner          = THIS_MODULE,
            .of_match_table = of_match_ptr(drv_aesdma_dt_ids),
        },
};

module_platform_driver(drv_aesdma_driver);

MODULE_DESCRIPTION("SGS AESDMA HW Acceleration Support.");
MODULE_LICENSE("GPL");
MODULE_AUTHOR("SGS");
