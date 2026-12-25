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

#include <drv_fsp_qspi_os_impl.h>

#if defined(CAM_OS_RTK)
typedef struct
{
    u32 regbase;
    u16 regbanksize;
} __attribute__((__packed__)) reg_desc_t;

static const char *fsp_qspi_impl_get_sysdesc_dev(u8 id)
{
    switch (id)
    {
#ifdef SYSDESC_DEV_fsp_qspi0
        case 0:
            return SYSDESC_DEV_fsp_qspi0;
#endif
#ifdef SYSDESC_DEV_fsp_qspi1
        case 1:
            return SYSDESC_DEV_fsp_qspi1;
#endif
        default:
            return NULL;
    }
}
#endif

s8 fsp_qspi_impl_get_bus_info(u8 bus, struct fsp_qspi_bus *bus_info)
{
#if defined(__KERNEL__)
    struct device_node *np;
    struct resource     resource;

    bus_info->engine = -1;

    for_each_compatible_node(np, NULL, "sgs,fsp-qspi")
    {
        if (!of_property_read_u32(np, "engine", &bus_info->engine) && bus_info->engine == bus)
        {
            break;
        }
    }

    if (bus_info->engine != bus)
    {
        return -1;
    }

    bus_info->dev = np;

    if (of_address_to_resource(np, 0, &resource))
    {
        return -1;
    }

    bus_info->fsp_base = IO_ADDRESS((unsigned long)resource.start);

    if (of_address_to_resource(np, 1, &resource))
    {
        return -1;
    }

    bus_info->qspi_base = IO_ADDRESS((unsigned long)resource.start);

    if (of_property_read_u32(np, "cs-num", &bus_info->cs_num))
    {
        return -1;
    }

    if (of_property_read_u32(np, "dma", &bus_info->dma_enable))
    {
        bus_info->dma_enable = 1;
        drv_bdma_initialize(0);
    }

    bus_info->irq_num = irq_of_parse_and_map(np, 0);
    if (bus_info->irq_num != 0)
    {
        bus_info->fsp_interrupt_enable = 1;
    }
    else
    {
        bus_info->fsp_interrupt_enable = 0;
    }

    bus_info->bdma_interrupt_enable = 1;

    return 0;
#elif defined(CAM_OS_RTK)
    u8         id     = 0;
    u8         engine = -1;
    u8         cs_num;
    u8         dma;
    reg_desc_t sRegdesc[2];
    u16        u16Size      = 0;
    u16        u16Remainder = 0;
    s32        ret          = 0;

    memset(sRegdesc, 0, sizeof(reg_desc_t) * 2);

    while (NULL != fsp_qspi_impl_get_sysdesc_dev(id))
    {
        ret = MDrv_SysDesc_Read_U8(fsp_qspi_impl_get_sysdesc_dev(id), SYSDESC_PRO_engine_u8, &engine);
        if (ret)
        {
            FSP_QSPI_IMPL_LOG_ERR("fsp_qspi: fail to get engine_u8 property from sysdesc\n");
            return -1;
        }

        bus_info->engine = engine;

        if (engine == bus)
            break;

        id++;
    }

    if (engine != bus)
        return -1;

    ret = MDrv_SysDesc_GetElementCount(fsp_qspi_impl_get_sysdesc_dev(id), SYSDESC_PRO_reg_u32_u16, &u16Size,
                                       &u16Remainder);
    ret = MDrv_SysDesc_Read_MultiTypes(fsp_qspi_impl_get_sysdesc_dev(id), SYSDESC_PRO_reg_u32_u16, (void *)sRegdesc,
                                       sizeof(reg_desc_t), sizeof(reg_desc_t) * u16Size);

    if (ret)
    {
        FSP_QSPI_IMPL_LOG_ERR("fsp_qspi: fail to get fsp_qspi reg_u32_16 property from sysdesc\n");
        return -1;
    }

    bus_info->fsp_base  = (ss_phys_addr_t)sRegdesc[0].regbase;
    bus_info->qspi_base = (ss_phys_addr_t)sRegdesc[1].regbase;

    ret = MDrv_SysDesc_Read_U8(fsp_qspi_impl_get_sysdesc_dev(id), SYSDESC_PRO_cs_num_u8, &cs_num);
    if (ret)
    {
        FSP_QSPI_IMPL_LOG_ERR("fsp_qspi: fail to get cs_num_u8 property from sysdesc\n");
        return -1;
    }

    bus_info->cs_num = cs_num;

    ret = MDrv_SysDesc_Read_U8(fsp_qspi_impl_get_sysdesc_dev(id), SYSDESC_PRO_dma_u8, &dma);
    if (ret)
    {
        dma = 0;
    }

    bus_info->dma_enable            = dma;
    bus_info->bdma_interrupt_enable = 0;
    bus_info->fsp_interrupt_enable  = 0;

    return 0;
#endif
}

void fsp_qspi_impl_clk_prepare(struct fsp_qspi_bus *bus_info)
{
#if defined(__KERNEL__)
    u32                 num_parent;
    struct device_node *np = bus_info->dev;
    struct clk_hw *     parent_clk_hw;
    struct clk *        fsp_qspi_clk;

    bus_info->fsp_qspi_clk  = NULL;
    bus_info->spi_nonpm_clk = NULL;
    bus_info->spi_pll_clk   = NULL;

    fsp_qspi_clk = of_clk_get(np, 0);
    if (!IS_ERR_OR_NULL(fsp_qspi_clk))
    {
        num_parent              = clk_hw_get_num_parents(__clk_get_hw(fsp_qspi_clk));
        parent_clk_hw           = clk_hw_get_parent_by_index(__clk_get_hw(fsp_qspi_clk), 0);
        bus_info->spi_nonpm_clk = (void *)parent_clk_hw->clk;
        if (IS_ERR_OR_NULL(bus_info->spi_nonpm_clk))
        {
            FSP_QSPI_IMPL_LOG_ERR("fsp_qspi: fail to get spi nonpm clk\n");
        }

        if (num_parent == 2)
        {
            parent_clk_hw         = clk_hw_get_parent_by_index(__clk_get_hw(fsp_qspi_clk), 1);
            bus_info->spi_pll_clk = (void *)parent_clk_hw->clk;
            if (IS_ERR_OR_NULL(bus_info->spi_pll_clk))
            {
                FSP_QSPI_IMPL_LOG_ERR("fsp_qspi: fail to get spi pll clk\n");
            }
        }

        clk_prepare_enable(fsp_qspi_clk);

        bus_info->fsp_qspi_clk = (void *)fsp_qspi_clk;
    }

    return;
#elif defined(CAM_OS_RTK)

#endif
}

void fsp_qspi_impl_clk_unprepare(struct fsp_qspi_bus *bus_info)
{
#if defined(CAM_OS_LINUX_KERNEL)
    if (!IS_ERR(bus_info->fsp_qspi_clk))
    {
        clk_disable_unprepare((struct clk *)bus_info->fsp_qspi_clk);
        clk_put((struct clk *)bus_info->fsp_qspi_clk);
    }
#elif defined(CAM_OS_RTK)

#endif
}

void fsp_qspi_impl_set_rate(struct fsp_qspi_bus *bus_info, u32 rate, u8 spi_pll_en)
{
#if defined(CAM_OS_LINUX_KERNEL)
    if (spi_pll_en)
    {
        if (bus_info->spi_pll_clk)
        {
            clk_set_parent((struct clk *)bus_info->fsp_qspi_clk, (struct clk *)bus_info->spi_pll_clk);
            clk_set_rate((struct clk *)bus_info->spi_pll_clk, (rate * 1000000));
        }
        else
        {
            printk(KERN_ERR "spi pll no exist!!!\n");
        }
    }
    else
    {
        if (rate == 86)
        {
            rate = rate * 1000000 + 400000;
        }
        else
        {
            rate = rate * 1000000;
        }
        clk_set_parent((struct clk *)bus_info->fsp_qspi_clk, (struct clk *)bus_info->spi_nonpm_clk);
        clk_set_rate((struct clk *)bus_info->spi_nonpm_clk, rate);
    }
#elif defined(CAM_OS_RTK)

#endif
}

u8 fsp_qspi_impl_count_bits(u32 x)
{
    u8 i = 0;

    while (x)
    {
        i++;
        x >>= 1;
    }

    return (i - 1);
}

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FSP_QSPI_DEBUG
int fsp_qspi_impl_long_print(char *str)
{
    const char *line_start = str;
    const char *line_end;

    while ((line_end = strstr(line_start, "\n")) != NULL)
    {
        FSP_QSPI_IMPL_LOG_INFO("%.*s\n", (int)(line_end - line_start), line_start);
        line_start = line_end + 1;
    }

    if (*line_start != '\0')
    {
        FSP_QSPI_IMPL_LOG_INFO(KERN_INFO "%s\n", line_start);
    }

    return 0;
}
#endif
#endif
