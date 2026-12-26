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

#include <cam_os_wrapper.h>

#ifdef CAM_OS_RTK
#include "drv_camclk_Api.h"
#ifdef CONFIG_SYSDESC_SUPPORT
#include <drv_sysdesc.h>
#endif
#elif defined(CAM_OS_LINUX_KERNEL)
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include "drv_clk.h"
#endif
#include <linux/device.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/device.h>
#include <ms_msys.h>
#ifdef CONFIG_SGS_CLK_MEASURE
#include <hal_clk_measure.h>
#endif
#ifdef CONFIG_HWIP_DEBUG
#include <linux/slab.h>
#endif

static struct device *debug_dev;
static dev_t          debug_devt;

void *drv_clk_get(void *dev, u16 index)
{
#ifdef CAM_OS_RTK
    u16   size            = 0;
    u16   remainder       = 0;
    u16   camclk_name[16] = {0};
    u16   camclk_list[20];
    void *clk_handler = NULL;
    u16   dev_id      = *(int *)dev;

    if (dev_id >= SYSDESC_DEV_MIN && dev_id <= SYSDESC_DEV_MAX)
    {
        MDrv_SysDesc_GetElementCount(dev_id, SYSDESC_PRO_camclk_u16, &size, &remainder);
        if (size == 0)
        {
            return NULL;
        }
        MDrv_SysDesc_Read_MultiTypes(dev_id, SYSDESC_PRO_camclk_u16, (void *)camclk_list, sizeof(u16),
                                     sizeof(u16) * size);
        CamOsSnprintf((char *)camclk_name, sizeof(camclk_name), "Dev%d_%d", dev_id, index);
        if (CamClkRegister((u8 *)camclk_name, camclk_list[index], &clk_handler) != 0)
        {
            return NULL;
        }
    }

    return clk_handler;
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *sgs_clk;
    void *      clk_handler = NULL;

    sgs_clk     = of_clk_get((struct device_node *)dev, index);
    clk_handler = (void *)sgs_clk;
    return clk_handler;
#endif
    return NULL;
}

s32 drv_clk_prepare(void *clk_handler)
{
#ifdef CAM_OS_RTK
    return CAM_OS_OK;
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *clk = (struct clk *)clk_handler;
    return clk_prepare(clk);
#endif
    return CAM_OS_FAIL;
}

s32 drv_clk_enable(void *clk_handler)
{
#ifdef CAM_OS_RTK
    return CamClkSetOnOff(clk_handler, 1);
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *clk = (struct clk *)clk_handler;
    return clk_enable(clk);
#endif
    return CAM_OS_FAIL;
}

s32 drv_clk_prepare_enable(void *clk_handler)
{
#ifdef CAM_OS_RTK
    u32 ret;
    ret = drv_clk_prepare(clk_handler);
    ret = drv_clk_enable(clk_handler);
    return ret;
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *clk = (struct clk *)clk_handler;
    return clk_prepare_enable(clk);
#endif
    return CAM_OS_FAIL;
}

s32 drv_clk_is_enabled(void *clk_handler)
{
#ifdef CAM_OS_RTK
    u8 enable;
    CamClkGetOnOff(clk_handler, &enable);
    if (enable)
    {
        return 1;
    }
    else
    {
        return 0;
    }
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *clk = (struct clk *)clk_handler;
    return __clk_is_enabled(clk);
#endif
    return CAM_OS_FAIL;
}

s32 drv_clk_set_rate(void *clk_handler, unsigned long rate)
{
#ifdef CAM_OS_RTK
    CAMCLK_Set_Attribute clk_cfg;
    CAMCLK_SETRATE_ROUNDUP(clk_cfg, rate);
    return CamClkAttrSet(clk_handler, &clk_cfg);
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *clk = (struct clk *)clk_handler;
    return clk_set_rate(clk, rate);
#endif
    return CAM_OS_FAIL;
}

u32 drv_clk_get_rate(void *clk_handler)
{
#ifdef CAM_OS_RTK
    CAMCLK_Handler *pCfg = (CAMCLK_Handler *)clk_handler;
    return CamClkRateGet(pCfg->u32ClkId);
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *clk = (struct clk *)clk_handler;
    return clk_get_rate(clk);
#endif
    return 0;
}

u32 drv_clk_round_rate(void *clk_handler, unsigned long rate)
{
#ifdef CAM_OS_RTK
    CAMCLK_Handler *     pCfg = (CAMCLK_Handler *)clk_handler;
    CAMCLK_Set_Attribute clk_cfg;
    clk_cfg.eRoundType        = CAMCLK_ROUNDRATE_ROUND;
    clk_cfg.attribute.u32Rate = rate;
    return CamClkRoundRateGet(pCfg, &clk_cfg);
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *clk = (struct clk *)clk_handler;
    return clk_round_rate(clk, rate);
#endif
    return 0;
}

s32 drv_clk_set_parent(void *clk_handler, void *clk_handler_parent)
{
#ifdef CAM_OS_RTK
    CAMCLK_Set_Attribute set_cfg;
    CAMCLK_Handler *     pcfg;
    pcfg = (CAMCLK_Handler *)clk_handler_parent;
    CAMCLK_SETPARENT(set_cfg, pcfg->u32ClkId);
    return CamClkAttrSet(clk_handler, &set_cfg);
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *clk        = (struct clk *)clk_handler;
    struct clk *clk_parent = (struct clk *)clk_handler_parent;
    return clk_set_parent(clk, clk_parent);
#endif
    return CAM_OS_FAIL;
}

void *drv_clk_get_parent(void *clk_handler)
{
#ifdef CAM_OS_RTK
    CAMCLK_Get_Attribute get_cfg;
    void *               clk_handler_parent;
    CAMCLK_Handler *     pCfg = (CAMCLK_Handler *)clk_handler;
    CamClkAttrGet(clk_handler, &get_cfg);
    clk_handler_parent = (void *)pCfg->Parent_handler[get_cfg.u32CurrentShift];
    return clk_handler_parent;
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *clk = (struct clk *)clk_handler;
    struct clk *clk_parent;
    clk_parent = clk_get_parent(clk);
    return (void *)clk_parent;
#endif
    return NULL;
}

u32 drv_clk_get_num_parents(void *clk_handler)
{
#ifdef CAM_OS_RTK
    CAMCLK_Get_Attribute get_cfg;
    CamClkAttrGet(clk_handler, &get_cfg);
    return get_cfg.u32NodeCount;
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *clk = (struct clk *)clk_handler;
    return clk_hw_get_num_parents(__clk_get_hw(clk));
#endif
    return 0;
}

void *drv_clk_get_parent_by_index(void *clk_handler, u16 index)
{
#ifdef CAM_OS_RTK
    void *          clk_handler_parent;
    CAMCLK_Handler *pCfg = (CAMCLK_Handler *)clk_handler;
    clk_handler_parent   = (void *)pCfg->Parent_handler[index];
    return clk_handler_parent;
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *clk = (struct clk *)clk_handler;
    struct clk *clk_parent;
    void *      clk_handler_parent;
    clk_parent         = clk_hw_get_parent_by_index(__clk_get_hw(clk), index)->clk;
    clk_handler_parent = (void *)clk_parent;
    return clk_handler_parent;
#endif
    return NULL;
}

void drv_clk_unprepare(void *clk_handler)
{
#ifdef CAM_OS_RTK
    return;
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *clk = (struct clk *)clk_handler;
    clk_unprepare(clk);
#endif
}

void drv_clk_disable(void *clk_handler)
{
#ifdef CAM_OS_RTK
    CamClkSetOnOff(clk_handler, 0);
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *clk = (struct clk *)clk_handler;
    clk_disable(clk);
#endif
}

void drv_clk_disable_unprepare(void *clk_handler)
{
#ifdef CAM_OS_RTK
    drv_clk_disable(clk_handler);
    drv_clk_unprepare(clk_handler);
    return;
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *clk = (struct clk *)clk_handler;
    clk_disable_unprepare(clk);
#endif
}

void drv_clk_put(void *clk_handler)
{
#ifdef CAM_OS_RTK
    CamClkUnregister(clk_handler);
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *clk = (struct clk *)clk_handler;
    clk_put(clk);
#endif
}

u32 drv_clk_get_num_in_dev_node(void *dev)
{
    u32 count;
#ifdef CAM_OS_RTK
    u16 size      = 0;
    u16 remainder = 0;
    u16 dev_id    = *(int *)dev;
    if (dev_id >= SYSDESC_DEV_MIN && dev_id <= SYSDESC_DEV_MAX)
    {
        MDrv_SysDesc_GetElementCount(dev_id, SYSDESC_PRO_camclk_u16, &size, &remainder);
    }
    count = size;
    return count;
#elif defined(CAM_OS_LINUX_KERNEL)
    count = of_count_phandle_with_args((struct device_node *)dev, "clocks", "#clock-cells");
    if (count < 0)
    {
        return 0;
    }
    return count;
#endif
    return 0;
}

s32 drv_clk_get_od_shift(void *clk_handler)
{
#ifdef CAM_OS_RTK
    CAMCLK_Handler *pcfg;
    if (CamClkOdShiftGet(clk_handler))
    {
        return CAM_OS_FAIL;
    }
    else
    {
        pcfg = (CAMCLK_Handler *)clk_handler;
        return pcfg->u8OdShift;
    }
#elif defined(CAM_OS_LINUX_KERNEL)
    u32                   od_shift;
    struct clk *          clk       = (struct clk *)clk_handler;
    struct clk_composite *composite = to_clk_composite(__clk_get_hw(clk));
    struct clk_mux_info * hw        = to_clk_mux_info(composite->mux_hw);
    od_shift                        = composite->mux_hw ? hw->od_shift : 0;
    return od_shift;
#endif
    return CAM_OS_FAIL;
}

int drv_clk_set_dfs_config(void *clk_handler, u8 numerator, u8 denominator)
{
#ifdef CAM_OS_RTK
    CAMCLK_Handler *pcfg;
    pcfg                = (CAMCLK_Handler *)clk_handler;
    pcfg->u8Numerator   = numerator;
    pcfg->u8Denominator = denominator;
    CamClkDfsConfigSet(clk_handler);
    return CAM_OS_OK;
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *            clk       = (struct clk *)clk_handler;
    struct clk_composite *  composite = to_clk_composite(__clk_get_hw(clk));
    struct clk_dfs_divider *hw        = to_clk_dfs_div(composite->rate_hw);
    if (composite->rate_hw && hw->reg)
    {
        hw->dfs_num = numerator;
        hw->dfs_den = denominator;
        clk_prepare_enable(clk);
        clk_dfs_set_config(hw);
        clk_disable_unprepare(clk);
        return CAM_OS_OK;
    }
    return CAM_OS_FAIL;
#endif
    return CAM_OS_FAIL;
}
EXPORT_SYMBOL(drv_clk_set_dfs_config);

int drv_clk_get_dfs_config(void *clk_handler, u8 *numerator, u8 *denominator)
{
#ifdef CAM_OS_RTK
    CAMCLK_Handler *pcfg;
    CamClkDfsConfigGet(clk_handler);
    pcfg         = (CAMCLK_Handler *)clk_handler;
    *numerator   = pcfg->u8Numerator;
    *denominator = pcfg->u8Denominator;
    return CAM_OS_OK;
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *            clk       = (struct clk *)clk_handler;
    struct clk_composite *  composite = to_clk_composite(__clk_get_hw(clk));
    struct clk_dfs_divider *hw        = to_clk_dfs_div(composite->rate_hw);
    if (composite->rate_hw && hw->reg)
    {
        *numerator   = hw->dfs_num;
        *denominator = hw->dfs_den;
        return CAM_OS_OK;
    }
    return CAM_OS_FAIL;
#endif
    return CAM_OS_FAIL;
}

int drv_clk_set_max_rate(void *clk_handler, unsigned long rate)
{
#ifdef CAM_OS_RTK
    CamClkMaxRateSet(clk_handler, rate);
    return CAM_OS_OK;
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *clk = (struct clk *)clk_handler;
    clk_hw_set_rate_range(__clk_get_hw(clk), 0, rate);
    return CAM_OS_OK;
#endif
    return CAM_OS_FAIL;
}

int drv_clk_clr_dfs(void *clk_handler)
{
    int ret = CAM_OS_OK;
#ifdef CAM_OS_RTK
    CamClkDfsConfigClr(clk_handler);
    return ret;
#elif defined(CAM_OS_LINUX_KERNEL)
    struct clk *          clk       = (struct clk *)clk_handler;
    struct clk_composite *composite = to_clk_composite(__clk_get_hw(clk));
    struct clk_mux_info * hw        = to_clk_mux_info(composite->mux_hw);
    if (composite->mux_hw && hw->dfs_div.reg)
    {
        clk_prepare_enable(clk);
        drv_clk_dfs_clr_cfg(&hw->dfs_div);
        clk_disable_unprepare(clk);
    }
    else
    {
        ret = CAM_OS_FAIL;
    }
    return ret;
#endif
    ret = CAM_OS_FAIL;
    return ret;
}

#ifdef CONFIG_HWIP_DEBUG
static int clk_hw_get_parent_index_backport(struct clk_hw *hw)
{
    int            i           = 0;
    const char *   parent_name = NULL;
    struct clk_hw *parent_hw   = NULL;
    parent_hw                  = clk_hw_get_parent(hw);
    if (!parent_hw)
        return -ENOENT;

    parent_name = clk_hw_get_name(parent_hw);
    for (i = 0; i < clk_hw_get_num_parents(hw); i++)
    {
        if (!strcmp(parent_name, clk_hw_get_name(clk_hw_get_parent_by_index(hw, i))))
            return i;
    }

    return -EINVAL;
}

#define PER_LINE_SIZE     119
#define CLK_DBG_DATA_SIZE 0x8000

static char *clk_dbg_data;
static u32   clk_dbg_length;

static void drv_clk_info(void)
{
    u32                    idx     = 0;
    u32                    clk_num = 0;
    u32                    len     = 0;
    u16                    reg_val;
    u16                    mask_val;
    u16                    parent_idx;
    u16                    hw_parent_idx;
    u8                     parent_num;
    u8                     numerator;
    u8                     denominator;
    int                    ret;
    char                   buffer[PER_LINE_SIZE - 1];
    char *                 tag;
    const char *           parent_name;
    const char *           compatible;
    struct clk *           clk;
    struct clk_hwip_debug *clk_debug;
    struct device_node *   clk_os_manage_node = NULL;
    struct clk_composite * composite          = NULL;
    struct clk_mux_info *  mux_info           = NULL;

    memset(buffer, '-', PER_LINE_SIZE - 2);
    buffer[PER_LINE_SIZE - 2] = '\0';
    tag                       = "<<";

    len = snprintf(clk_dbg_data + len, PER_LINE_SIZE * sizeof(char), "%s\n", buffer);
    len +=
        snprintf(clk_dbg_data + len, PER_LINE_SIZE * sizeof(char), "%-26s %-7s %-10s %-10s %-26s %-10s %-10s %-11s\n",
                 " ", "enable", " ", "dfs", "parent", "hardware", "hardware", "reg");
    len +=
        snprintf(clk_dbg_data + len, PER_LINE_SIZE * sizeof(char), "%-26s %-7s %-10s %-10s %-26s %-10s %-10s %-11s\n",
                 "clk", "cnt", "rate", "(dfs/32)", "[idx]name", "enable", "parent", "(val|mask)");
    len += snprintf(clk_dbg_data + len, PER_LINE_SIZE * sizeof(char), "%s\n", buffer);

    clk_os_manage_node = of_find_compatible_node(NULL, NULL, "sgs,clk-os-manage");
    clk_num            = of_count_phandle_with_args(clk_os_manage_node, "clocks", "#clock-cells");
    clk_debug          = kzalloc(clk_num * sizeof(struct clk_hwip_debug), GFP_KERNEL);

    for (idx = 0; idx < clk_num; idx++)
    {
        clk                        = of_clk_get(clk_os_manage_node, idx);
        clk_debug[idx].clk_hw      = __clk_get_hw(clk);
        clk_debug[idx].clk_name    = __clk_get_name(clk);
        clk_debug[idx].enable_cnt  = __clk_get_enable_count(clk);
        clk_debug[idx].prepare_cnt = clk_debug[idx].enable_cnt;
        clk_debug[idx].rate        = clk_get_rate(clk);
        parent_num                 = clk_hw_get_num_parents(clk_debug[idx].clk_hw);
        of_property_read_string(of_find_node_by_name(NULL, clk_debug[idx].clk_name), "compatible", &compatible);

        strncpy(clk_debug[idx].dfs_info, "0", sizeof(clk_debug[idx].dfs_info));
        strncpy(clk_debug[idx].parent_info, "-", sizeof(clk_debug[idx].parent_info));
        strncpy(clk_debug[idx].hw_enable, "-", sizeof(clk_debug[idx].hw_enable));
        strncpy(clk_debug[idx].hw_parent, "-", sizeof(clk_debug[idx].hw_parent));
        strncpy(clk_debug[idx].hw_reg, "-", sizeof(clk_debug[idx].hw_reg));

        if (!strcmp(compatible, "sgs,composite-clock"))
        {
            composite   = to_clk_composite(clk_debug[idx].clk_hw);
            parent_idx  = clk_hw_get_parent_index_backport(clk_debug[idx].clk_hw);
            parent_name = __clk_get_name(clk_get_parent(clk));
            if (parent_num > 1)
            {
                ret = drv_clk_get_dfs_config(clk, &numerator, &denominator);
                if (!ret)
                {
                    snprintf(clk_debug[idx].dfs_info, sizeof(clk_debug[idx].dfs_info), "%d/32",
                             32 / denominator * numerator);
                }
                mux_info = to_clk_mux_info(composite->mux_hw);
                if (mux_info->glitch)
                {
                    mask_val =
                        (mux_info->mask << 2) | (BIT(2) - 1) | ((1 << mux_info->glitch) >> (mux_info->shift - 2));
                }
                else
                {
                    mask_val = (mux_info->mask << 2) | (BIT(2) - 1);
                }
                reg_val = ((*(volatile u16 *)mux_info->reg) >> (mux_info->shift - 2)) & mask_val;

                if (mux_info->glitch)
                {
                    if ((*(volatile u16 *)mux_info->reg) & (1 << mux_info->glitch))
                    {
                        hw_parent_idx = (u16)((reg_val & ~((1 << mux_info->glitch) >> (mux_info->shift - 2))) >> 2);
                    }
                    else
                    {
                        hw_parent_idx = mux_info->mask + 1;
                    }
                }
                else
                {
                    hw_parent_idx = (u16)(reg_val >> 2);
                }

                snprintf(clk_debug[idx].hw_parent, sizeof(hw_parent_idx), "%d", hw_parent_idx);

                if (parent_idx != hw_parent_idx)
                {
                    strncat(clk_debug[idx].hw_parent, tag, sizeof(clk_debug[idx].hw_parent));
                }
                snprintf(clk_debug[idx].hw_reg, sizeof(clk_debug[idx].hw_reg), "0x%x | 0x%x", reg_val, mask_val);
            }
            if (composite->gate_hw != NULL && to_clk_gate(composite->gate_hw)->bit_idx != 0xFF)
            {
                if (__clk_is_enabled(clk))
                {
                    strncpy(clk_debug[idx].hw_enable, "Y", sizeof(clk_debug[idx].hw_enable));
                }
                else
                {
                    strncpy(clk_debug[idx].hw_enable, "N", sizeof(clk_debug[idx].hw_enable));
                }
            }
            else
            {
                strncpy(clk_debug[idx].hw_enable, "-", sizeof(clk_debug[idx].hw_enable));
            }
            parent_idx = clk_hw_get_parent_index_backport(clk_debug[idx].clk_hw);
        }
        else if (!strcmp(compatible, "sgs,complex-clock"))
        {
            if (__clk_is_enabled(clk))
            {
                strncpy(clk_debug[idx].hw_enable, "Y", sizeof(clk_debug[idx].hw_enable));
            }
            else
            {
                strncpy(clk_debug[idx].hw_enable, "N", sizeof(clk_debug[idx].hw_enable));
            }
            parent_idx  = clk_hw_get_parent_index_backport(clk_debug[idx].clk_hw);
            parent_name = __clk_get_name(clk_get_parent(clk));
        }
        else if (!strcmp(compatible, "fixed-factor-clock"))
        {
            parent_idx  = clk_hw_get_parent_index_backport(clk_debug[idx].clk_hw);
            parent_name = __clk_get_name(clk_get_parent(clk));
        }
        else
        {
            parent_name = "-";
            parent_idx  = 0;
        }
        if (clk_debug[idx].enable_cnt > 0 && !strcmp(clk_debug[idx].hw_enable, "N"))
        {
            strncat(clk_debug[idx].hw_enable, tag, sizeof(clk_debug[idx].hw_enable));
        }
        else if (clk_debug[idx].enable_cnt == 0 && !strcmp(clk_debug[idx].hw_enable, "Y"))
        {
            strncat(clk_debug[idx].hw_enable, tag, sizeof(clk_debug[idx].hw_enable));
        }

        snprintf(clk_debug[idx].parent_info, sizeof(clk_debug[idx].parent_info), "[%d]%s", parent_idx, parent_name);

        len += snprintf(
            clk_dbg_data + len, PER_LINE_SIZE * sizeof(char), "%-26s %-7d %-10ld %-10s %-26s %-10s %-10s %-11s\n",
            clk_debug[idx].clk_name, clk_debug[idx].enable_cnt, clk_debug[idx].rate, clk_debug[idx].dfs_info,
            clk_debug[idx].parent_info, clk_debug[idx].hw_enable, clk_debug[idx].hw_parent, clk_debug[idx].hw_reg);

        clk_put(clk);
    }

    of_node_put(clk_os_manage_node);
    kfree(clk_debug);
    clk_dbg_data[len + 1] = '\n';
    clk_dbg_length        = len + 1;
}

static ssize_t clk_summary_read(struct file *file, struct kobject *kobj, struct bin_attribute *attr, char *buf,
                                loff_t off, size_t count)
{
    size_t data_size = 0;

    if (off == 0)
    {
        clk_dbg_data = kmalloc(CLK_DBG_DATA_SIZE, GFP_KERNEL);
        if (!clk_dbg_data)
        {
            pr_err("Failed to allocate memory\n");
            return -ENOMEM;
        }
        clk_dbg_data[CLK_DBG_DATA_SIZE - 1] = '\0';
        drv_clk_info();
    }
    data_size = clk_dbg_length;

    if (off > data_size)
    {
        /* All data has been read */
        kfree(clk_dbg_data);
        return 0;
    }

    /* Calculate the number of bytes remaining to read */
    if (count > data_size - off)
    {
        count = data_size - off;
    }

    /* Copy data from kernel buffer to user space */
    memcpy(buf, clk_dbg_data + off, count);

    /* Returns the number of bytes actually read */
    return count;
}

static const struct bin_attribute clk_summary_attr = {
    .attr =
        {
            .name = "clk_summary",
            .mode = 0444,
        },
    .size = CLK_DBG_DATA_SIZE,
    .read = clk_summary_read,
};

#endif

#ifdef CONFIG_SGS_CLK_MEASURE
static ssize_t measure_clk_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    int     dev_clock = 0;
    int     size      = 0;
    ssize_t resize    = 0;

    do
    {
        size = measure_clk_function(dev_clock, buf);

        dev_clock++;
        buf += size;
        resize += size;
    } while (size);

    return resize;
}
static DEVICE_ATTR(rate, 0444, measure_clk_show, NULL);

#endif

static int __init drv_clk_init(void)
{
#ifdef CONFIG_HWIP_DEBUG
    struct device *dev;
#endif
    int ret = 0;

    alloc_chrdev_region(&debug_devt, 0, 1, "clk");
    debug_dev = device_create(msys_get_sysfs_class(), NULL, debug_devt, NULL, "clk");
    if (IS_ERR(debug_dev))
    {
        pr_err("[%s] fail to create debug dev\n", __func__);
    }

#ifdef CONFIG_HWIP_DEBUG
    dev = device_create(msys_get_sysfs_class(), debug_dev, CAM_DEVICE_MKDEV(0, 0), NULL, "debug");
    /* create sysfs files for clk summary */
    ret = sysfs_create_bin_file(&dev->kobj, &clk_summary_attr);
    if (ret < 0)
    {
        pr_err("Failed to create sysfs bin file\n");
        kfree(clk_dbg_data);
        return ret;
    }
#endif

#ifdef CONFIG_SGS_CLK_MEASURE
    dev = device_create(msys_get_sysfs_class(), debug_dev, CAM_DEVICE_MKDEV(0, 0), NULL, "measure_clk");
    device_create_file(dev, &dev_attr_rate);
#endif

    return ret;
}

subsys_initcall(drv_clk_init);

MODULE_AUTHOR("SGS");
MODULE_DESCRIPTION("SGS CLK driver");
MODULE_LICENSE("GPL");
