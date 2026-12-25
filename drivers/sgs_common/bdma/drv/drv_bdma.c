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

#include <drv_bdma_os_impl.h>
#include <drv_bdma.h>
#include <hal_bdma.h>

struct drv_bdma
{
    u8          init;
    u32         irq;
    CamOsTsem_t sem;
    char        name[16];
#if defined(__KERNEL__)
#ifdef CONFIG_BDMA_DEBUG
    struct device *bdma_dev;
    dev_t          dev_t;
#endif
#endif
    bdma_param *    param;
    CamOsAtomic_t   busy;
    struct hal_bdma hal;
};

static struct drv_bdma bdma_ctrl[BDMA_CH_NUM];

#if defined(__KERNEL__)
#ifdef CONFIG_BDMA_DEBUG
static struct device *bdma_debug_dev;
static int            debug_options;
static const char *   help_msg =
    "-----------------------------------\n"
    "| bdma sysfs debug interface usage |\n"
    "-----------------------------------\n"
    "[show bdma debug debug info]:\n"
    "  cat <path>/debug\n"
    "[set bdma debug info options]:\n"
    "  echo 'help'     > <path>/debug # show this help\n"
    "  echo '[-]state' > <path>/debug # disable|enable show state\n"
    "  echo '[-]reg'   > <path>/debug # disable|enable show raw register value\n";

const char *bdma_src_string[BDMA_SRC_MSPI3 + 1] = {
    [BDMA_SRC_MIU0] = "MIU",    [BDMA_SRC_MIU1] = "MIU",    [BDMA_SRC_IMI] = "IMI",     [BDMA_SRC_PMIMI] = "PMIMI",
    [BDMA_SRC_PSRAM] = "PSRAM", [BDMA_SRC_MEM] = "FILL",    [BDMA_SRC_SPI] = "QSPI",    [BDMA_SRC_PMSPI] = "PMQSPI",
    [BDMA_SRC_MSPI0] = "MSPI0", [BDMA_SRC_MSPI1] = "MSPI1", [BDMA_SRC_MSPI2] = "MSPI2", [BDMA_SRC_MSPI3] = "MSPI3",
};

const char *bdma_dst_string[BDMA_DST_XZDEC + 1] = {
    [BDMA_DST_MIU0] = "MIU",     [BDMA_DST_MIU1] = "MIU",      [BDMA_DST_IMI] = "IMI",     [BDMA_DST_PMIMI] = "PMIMI",
    [BDMA_DST_PSRAM] = "PSRAM",  [BDMA_DST_SEARCH] = "SEARCH", [BDMA_DST_CRC] = "CRC",     [BDMA_DST_SPI] = "FSPI",
    [BDMA_DST_PMSPI] = "PMFSPI", [BDMA_DST_MSPI1] = "MSPI0",   [BDMA_DST_MSPI2] = "MSPI1", [BDMA_DST_MSPI3] = "MSPI2",
    [BDMA_DST_MSPI0] = "MSPI3",  [BDMA_DST_XZDEC] = "XZDEC",
};

enum debug_option
{
    SHOW_HELP   = 0b00000001,
    BASIC_STATE = 0b00000010,
    DUMP_REG    = 0b00000100,
};

static ssize_t sgs_bdma_debug_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    int enable = 1;

    if (NULL == buf)
    {
        return -EINVAL;
    }

    if (buf[0] == '-')
    {
        enable = 0;
        buf++;
    }

    if (!strncmp("help", buf, strlen("help")))
    {
        debug_options |= SHOW_HELP;
    }
    else if (!strncmp("state", buf, strlen("state")))
    {
        if (enable)
        {
            debug_options |= BASIC_STATE;
        }
        else
        {
            debug_options &= ~BASIC_STATE;
        }
    }
    else if (!strncmp("reg", buf, strlen("reg")))
    {
        if (enable)
        {
            debug_options |= DUMP_REG;
        }
        else
        {
            debug_options &= ~DUMP_REG;
        }
    }
    else
    {
        return -EINVAL;
    }

    return n;
}

static ssize_t sgs_bdma_debug_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *             str = buf;
    char *             end = buf + PAGE_SIZE;
    int                id;
    int                spline_len = 0;
    int                i;
    unsigned int *     base;
    struct bdma_debug *debug_msg = NULL;

    if ((!debug_options) || (debug_options & SHOW_HELP))
    {
        debug_options &= ~SHOW_HELP;
        str += scnprintf(str, end - str, help_msg);
        return (str - buf);
    }

    if (debug_options & BASIC_STATE)
    {
        if (!debug_msg)
        {
            debug_msg = CamOsMemAlloc(sizeof(bdma_param));
        }

        if (!debug_msg)
        {
            CamOsPrintf("[%s] CamOsMemAlloc Fail\r\n", __FUNCTION__);
            return (str - buf);
        }

        spline_len += scnprintf(str, end - str, "%-7s %-14s %-14s %-8s %-8s %-16s\n", "name", "reg_base", "interrupt",
                                "src", "dst", "status");
        str += spline_len;

        for (i = 0; i < spline_len; i++)
        {
            str += scnprintf(str, end - str, "*");
        }
        str += scnprintf(str, end - str, "\n");

        for (id = 0; id < BDMA_CH_NUM; id++)
        {
            if (!bdma_ctrl[id].init)
            {
                continue;
            }
            memset((void *)debug_msg, 0, sizeof(bdma_param));
            hal_bdma_get_msg(&bdma_ctrl[id].hal, debug_msg);
            str += scnprintf(str, end - str, "%-7s ", bdma_ctrl[id].name);
            str += scnprintf(str, end - str, "0x%-16lx ", (unsigned long)bdma_ctrl[id].hal.base);
            str += scnprintf(str, end - str, "%-10s ", debug_msg->init ? "Y" : "N");
            if ((debug_msg->src_sel != 0xff) && (debug_msg->dst_sel != 0xFF))
            {
                str += scnprintf(str, end - str, "%-8s ", bdma_src_string[debug_msg->src_sel]);
                str += scnprintf(str, end - str, "%-8s ", bdma_dst_string[debug_msg->dst_sel]);
            }
            else
            {
                str += scnprintf(str, end - str, "%-8s ", "NOUSE");
                str += scnprintf(str, end - str, "%-8s ", "NOUSE");
            }
            str += scnprintf(str, end - str, "%-16s ", debug_msg->status ? "BUZY" : "IDLE");
            str += scnprintf(str, end - str, "\n");
        }

        for (i = 0; i < spline_len; i++)
        {
            str += scnprintf(str, end - str, "-");
        }
        str += scnprintf(str, end - str, "\n");

        if (debug_msg)
        {
            CamOsMemRelease((void *)debug_msg);
        }
    }

    if (debug_options & DUMP_REG)
    {
        for (id = 0; id < BDMA_CH_NUM; id++)
        {
            if (!bdma_ctrl[id].init)
            {
                continue;
            }
            base = (unsigned int *)bdma_ctrl[id].hal.base;
            str += scnprintf(str, end - str, "[%#lx] %s\n", (unsigned long)base, bdma_ctrl[id].name);
            for (i = 0; i < 32; i++)
            {
                if ((i == 0) || ((i % 8) == 0))
                {
                    str += scnprintf(str, end - str, "%02x:", i);
                }

                str += scnprintf(str, end - str, " 0x%04x", *(base + i));

                if (((i + 1) % 8) == 0)
                {
                    str += scnprintf(str, end - str, "\n");
                }
            }
        }
    }

    return (str - buf);
}
static DEVICE_ATTR(debug, 0644, sgs_bdma_debug_show, sgs_bdma_debug_store);
#endif
#endif

static bdma_impl_irqreturn_t drv_bdma_interrupt(int irq, void *priv)
{
    struct drv_bdma *channel_ctrl = (struct drv_bdma *)priv;

    if (hal_bdma_check_int(&channel_ctrl->hal))
    {
        hal_bdma_clear_int(&channel_ctrl->hal);

        if (CamOsAtomicCompareAndSwap(&channel_ctrl->busy, 1, 0) != 1)
        {
            return BDMA_IMPL_IRQ_HANDLED;
        }

        if (channel_ctrl->param->eDstSel == BDMA_DST_CRC && channel_ctrl->param->pstCrcst)
        {
            channel_ctrl->param->pstCrcst->seedvalue = hal_bdma_get_crc_result(&channel_ctrl->hal);
        }

        if (channel_ctrl->param->eDstSel == BDMA_DST_SEARCH && channel_ctrl->param->pstSearchst)
        {
            channel_ctrl->param->pstSearchst->patternaddr = hal_bdma_get_search_result(&channel_ctrl->hal);
        }

        if (channel_ctrl->param->pfTxCbFunc)
        {
            channel_ctrl->param->pfTxCbFunc(channel_ctrl->param->pTxCbParm);
        }

        BDMA_IMPL_SEMAPHORE_UP(&channel_ctrl->sem);
    }

    return BDMA_IMPL_IRQ_HANDLED;
}

bdma_err drv_bdma_initialize(u8 channel)
{
    u32            bdma_irq  = 0;
    ss_phys_addr_t bdma_base = 0;

    if (channel >= BDMA_CH_NUM)
    {
        return BDMA_ERROR;
    }

    if (!bdma_ctrl[channel].init)
    {
        if (bdma_impl_get_channel_info(channel, &bdma_base, &bdma_irq))
        {
            return BDMA_ERROR;
        }

        bdma_ctrl[channel].irq         = bdma_irq;
        bdma_ctrl[channel].hal.base    = (void *)(unsigned long)bdma_base;
        bdma_ctrl[channel].hal.channel = channel;

        BDMA_IMPL_SEMAPHORE_INIT(&bdma_ctrl[channel].sem, 1);

        CamOsSnprintf(bdma_ctrl[channel].name, sizeof(bdma_ctrl[channel].name), "bdma%d", channel);

        bdma_ctrl[channel].param = CamOsMemAlloc(sizeof(bdma_param));
        if (!bdma_ctrl[channel].param)
        {
            CamOsPrintf("[%s] CamOsMemAlloc Fail\r\n", __FUNCTION__);
            return BDMA_ERROR;
        }

        if (0
            != BDMA_IMPL_REQUEST_IRQ(bdma_ctrl[channel].irq, drv_bdma_interrupt, (const char *)bdma_ctrl[channel].name,
                                     (void *)&bdma_ctrl[channel]))
        {
            CamOsPrintf(KERN_EMERG "[%s] Failed to requset interrupt[%d] for BDMA channel(%d)\r\n", __FUNCTION__,
                        bdma_ctrl[channel].irq, channel);
            if (bdma_ctrl[channel].param)
            {
                CamOsMemRelease((void *)bdma_ctrl[channel].param);
                bdma_ctrl[channel].param = NULL;
            }
            return BDMA_ERROR;
        }

        bdma_ctrl[channel].init = TRUE;
    }

#if defined(CAM_OS_LINUX_KERNEL)
#ifdef CONFIG_BDMA_DEBUG
    if (!bdma_debug_dev)
    {
        bdma_debug_dev = device_create(msys_get_sysfs_class(), NULL, MKDEV(0, 0), NULL, "bdma");
        if (IS_ERR(bdma_debug_dev))
        {
            CamOsPrintf("[%s] fail to create debug dev\n", __func__);
        }
        else
        {
            device_create_file(bdma_debug_dev, &dev_attr_debug);
        }
    }
#endif
#endif

    return BDMA_PROC_DONE;
}

bdma_err drv_bdma_uninitialize(u8 channel)
{
    if (channel >= BDMA_CH_NUM)
    {
        return BDMA_ERROR;
    }

    if (!bdma_ctrl[channel].init)
    {
        return BDMA_NO_INIT;
    }

    CamOsMemRelease(bdma_ctrl[channel].param);
    BDMA_IMPL_FREE_IRQ(bdma_ctrl[channel].irq, (void *)&bdma_ctrl[channel]);
    BDMA_IMPL_SEMAPHORE_DEINIT(&bdma_ctrl[channel].sem);
    bdma_ctrl[channel].init = FALSE;

    return BDMA_PROC_DONE;
}

bdma_err drv_bdma_transfer(u8 channel, bdma_param *param)
{
    s8  ret           = 0;
    u8  timeout       = true;
    s64 timeout_value = 5000; // 5sec
#if defined(CAM_OS_LINUX_KERNEL)
#if LINUX_VERSION_CODE < KERNEL_VERSION(4, 14, 0)
    ktime_t start_time = BDMA_IMPL_GET_TIME;
#else
    s64 start_time = BDMA_IMPL_GET_TIME;
#endif
#else
    s64 start_time = BDMA_IMPL_GET_TIME;
#endif

    struct drv_bdma *channel_ctrl = NULL;

    if (channel >= BDMA_CH_NUM)
    {
        return BDMA_ERROR;
    }

    if (!bdma_ctrl[channel].init)
    {
        return BDMA_NO_INIT;
    }

    channel_ctrl = &bdma_ctrl[channel];
    BDMA_IMPL_SEMAPHORE_DOWN(&channel_ctrl->sem);

    memcpy(channel_ctrl->param, param, sizeof(bdma_param));
    CamOsAtomicSet(&channel_ctrl->busy, param->bIntMode ? 1 : 0);

    hal_bdma_set_irq(&channel_ctrl->hal, param->bIntMode);

    ret = hal_bdma_transfer(&channel_ctrl->hal, channel_ctrl->param);

    if (ret != HAL_BDMA_PROC_DONE)
    {
        CamOsAtomicSet(&channel_ctrl->busy, 0);
        BDMA_IMPL_SEMAPHORE_UP(&channel_ctrl->sem);
        return BDMA_ERROR;
    }

    if (!channel_ctrl->param->bIntMode)
    {
        while (BDMA_IMPL_TIME_DIFF(BDMA_IMPL_GET_TIME, start_time) < timeout_value)
        {
            // Check done
            if (hal_bdma_check_done(&channel_ctrl->hal))
            {
                timeout = false;
                break;
            }
        }

        // Clear done
        if (!timeout)
        {
            hal_bdma_clear_done(&channel_ctrl->hal);
        }

        BDMA_IMPL_SEMAPHORE_UP(&channel_ctrl->sem);

        if (timeout)
        {
            CamOsPrintf("Wait BDMA Done Fail\r\n");
            return BDMA_POLLING_TIMEOUT;
        }
    }

    return BDMA_PROC_DONE;
}

void drv_bdma_abort(u8 channel, bdma_param *param)
{
    struct drv_bdma *channel_ctrl;

    if (channel >= BDMA_CH_NUM || !bdma_ctrl[channel].init)
    {
        return;
    }

    channel_ctrl = &bdma_ctrl[channel];
    if (memcmp(channel_ctrl->param, param, sizeof(bdma_param)))
    {
        return;
    }

    if (CamOsAtomicCompareAndSwap(&channel_ctrl->busy, 1, 0) == 1)
    {
        hal_bdma_stop(&channel_ctrl->hal);
        BDMA_IMPL_SEMAPHORE_UP(&channel_ctrl->sem);
    }
}

bdma_err drv_bdma_hw_direct_run(u8 channel, bdma_param *param)
{
    s8  ret           = 0;
    u8  timeout       = true;
    s64 timeout_value = 5000; // 5sec
#if defined(CAM_OS_LINUX_KERNEL)
#if LINUX_VERSION_CODE < KERNEL_VERSION(4, 14, 0)
    ktime_t start_time = BDMA_IMPL_GET_TIME;
#else
    s64 start_time = BDMA_IMPL_GET_TIME;
#endif
#else
    s64 start_time = BDMA_IMPL_GET_TIME;
#endif

    struct drv_bdma *channel_ctrl = NULL;

    if (channel >= BDMA_CH_NUM)
    {
        return BDMA_ERROR;
    }

    if (!bdma_ctrl[channel].init)
    {
        return BDMA_NO_INIT;
    }

    while (BDMA_IMPL_TIME_DIFF(BDMA_IMPL_GET_TIME, start_time) < timeout_value)
    {
        // Check done
        if (hal_bdma_check_state(&bdma_ctrl[channel].hal) == 1)
        {
            timeout = false;
            break;
        }
    }

    channel_ctrl = &bdma_ctrl[channel];
    memcpy(channel_ctrl->param, param, sizeof(bdma_param));

    hal_bdma_set_irq(&channel_ctrl->hal, 0);

    ret = hal_bdma_transfer(&channel_ctrl->hal, channel_ctrl->param);

    if (ret != HAL_BDMA_PROC_DONE)
    {
        return BDMA_ERROR;
    }

#if defined(CAM_OS_LINUX_KERNEL)
#if LINUX_VERSION_CODE < KERNEL_VERSION(4, 14, 0)
    start_time = BDMA_IMPL_GET_TIME;
#else
    start_time     = BDMA_IMPL_GET_TIME;
#endif
#else
    start_time     = BDMA_IMPL_GET_TIME;
#endif

    while (BDMA_IMPL_TIME_DIFF(BDMA_IMPL_GET_TIME, start_time) < timeout_value)
    {
        // Check done
        if (hal_bdma_check_done(&channel_ctrl->hal))
        {
            timeout = false;
            break;
        }
    }

    // Clear done
    if (!timeout)
        hal_bdma_clear_done(&channel_ctrl->hal);

    if (timeout)
    {
        CamOsPrintf("Wait BDMA Done Fail\r\n");
        return BDMA_POLLING_TIMEOUT;
    }

    return BDMA_PROC_DONE;
}

void drv_bdma_reset(void)
{
    u8 ch;

    for (ch = 0; ch < BDMA_CH_NUM; ch++)
    {
        if (bdma_ctrl[ch].init)
        {
            BDMA_IMPL_SEMAPHORE_DOWN(&bdma_ctrl[ch].sem);
        }
    }

    hal_bdma_reset();

    for (ch = 0; ch < BDMA_CH_NUM; ch++)
    {
        if (bdma_ctrl[ch].init)
        {
            BDMA_IMPL_SEMAPHORE_UP(&bdma_ctrl[ch].sem);
        }
    }
}

EXPORT_SYMBOL_GPL(drv_bdma_initialize);
EXPORT_SYMBOL_GPL(drv_bdma_uninitialize);
EXPORT_SYMBOL_GPL(drv_bdma_transfer);
EXPORT_SYMBOL_GPL(drv_bdma_abort);
EXPORT_SYMBOL_GPL(drv_bdma_reset);
EXPORT_SYMBOL_GPL(drv_bdma_hw_direct_run);
