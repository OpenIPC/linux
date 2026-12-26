/*
 * irq_pm_main.c - Sgs
 *
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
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
#include <linux/init.h>
#include <linux/io.h>
#include <linux/irqchip/chained_irq.h>
#include <linux/irqdomain.h>
#include <linux/of.h>
#include <linux/syscore_ops.h>
#ifndef CONFIG_ARM64
#include <asm/mach/irq.h>
#endif
#include <linux/irqchip/arm-gic.h>
#include <linux/irqchip.h>
#include <linux/irqdesc.h>
#include <dt-bindings/interrupt-controller/arm-gic.h>
#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/interrupt.h>

#include "irqs.h"
#include "pmsleep-irqs.h"
#include "registers.h"
#include "ms_platform.h"
#include "ms_types.h"

/*
 * struct sgs_pm_main_intc_priv - private pm main interrupt controller data
 * @irq_mask: irq mask
 * @fiq_mask: fiq mask
 * @irq_polarity: irq polarity
 * @fiq_polarity: fiq polarity
 * @parent_hwirq_irq: parent hardware irq
 * @parent_hwirq_fiq: parent hardware fiq
 * @domain: irq domain object
 */
struct sgs_pm_main_intc_priv
{
    u16                irq_mask[(PMSLEEP_IRQ_NR) >> 4];
    u16                fiq_mask[(PMSLEEP_FIQ_NR) >> 4];
    u16                irq_polarity[(PMSLEEP_IRQ_NR) >> 4];
    u16                fiq_polarity[(PMSLEEP_FIQ_NR) >> 4];
    u32                parent_hwirq_irq;
    u32                parent_hwirq_fiq;
    struct irq_domain *domain;
};

static struct sgs_pm_main_intc_priv sgs_pm_main_intc_priv_data;
static DEFINE_SPINLOCK(sgs_pm_main_intc_lock);

static void sgs_pm_main_intc_ack(struct irq_data *data)
{
    s16 sgs_fiq;

    sgs_fiq = data->hwirq;

    if (sgs_fiq >= 0 && sgs_fiq < PMSLEEP_FIQ_END)
    {
        SETREG16_BIT_OP((BASE_REG_PM_INTR_CTRL_PA + REG_ID_0C + (sgs_fiq / 16) * 4), (1 << (sgs_fiq % 16)));
        INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
    }
    else
    {
        pr_err("[%s] Unknown hwirq %lu, sgs_fiq %d\n", __FUNCTION__, data->hwirq, sgs_fiq);
        return;
    }

    if (data && data->chip && data->parent_data && data->parent_data->chip->irq_ack)
    {
        irq_chip_ack_parent(data);
    }
}

static void sgs_pm_main_intc_eoi(struct irq_data *data)
{
    s16 sgs_fiq;

    sgs_fiq = data->hwirq;

    if (sgs_fiq >= 0 && sgs_fiq < PMSLEEP_FIQ_END)
    {
        SETREG16_BIT_OP((BASE_REG_PM_INTR_CTRL_PA + REG_ID_0C + (sgs_fiq / 16) * 4), (1 << (sgs_fiq % 16)));
        INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
    }
    else if (sgs_fiq >= PMSLEEP_IRQ_END)
    {
        pr_err("[%s] Unknown hwirq %lu, sgs_fiq %d\n", __FUNCTION__, data->hwirq, sgs_fiq);
        return;
    }

    irq_chip_eoi_parent(data);
}

static void sgs_pm_main_intc_mask(struct irq_data *data)
{
    s16 sgs_irq;
    s16 sgs_fiq;

    sgs_irq = data->hwirq - PMSLEEP_FIQ_NR;
    sgs_fiq = data->hwirq;

    if (sgs_fiq >= 0 && sgs_fiq < PMSLEEP_FIQ_END)
    {
        SETREG16_BIT_OP((BASE_REG_PM_INTR_CTRL_PA + REG_ID_04 + (sgs_fiq / 16) * 4), (1 << (sgs_fiq % 16)));
        INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
    }
    else if (sgs_irq >= 0 && sgs_irq < PMSLEEP_IRQ_NR)
    {
        SETREG16_BIT_OP((BASE_REG_PM_INTR_CTRL_PA + REG_ID_14 + (sgs_irq / 16) * 4), (1 << (sgs_irq % 16)));
        INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
    }
    else
    {
        pr_err("[%s] Unknown hwirq %lu\n", __FUNCTION__, data->hwirq);
        return;
    }
}

static void sgs_pm_main_intc_unmask(struct irq_data *data)
{
    s16 sgs_irq;
    s16 sgs_fiq;

    sgs_irq = data->hwirq - PMSLEEP_FIQ_NR;
    sgs_fiq = data->hwirq;

    if (sgs_fiq >= 0 && sgs_fiq < PMSLEEP_FIQ_END)
    {
        CLRREG16_BIT_OP((BASE_REG_PM_INTR_CTRL_PA + REG_ID_04 + (sgs_fiq / 16) * 4), (1 << (sgs_fiq % 16)));
        INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
    }
    else if (sgs_irq >= 0 && sgs_irq < PMSLEEP_IRQ_NR)
    {
        CLRREG16_BIT_OP((BASE_REG_PM_INTR_CTRL_PA + REG_ID_14 + (sgs_irq / 16) * 4), (1 << (sgs_irq % 16)));
        INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
    }
    else
    {
        pr_err("[%s] Unknown hwirq %lu\n", __FUNCTION__, data->hwirq);
        return;
    }

    irq_chip_unmask_parent(data);
}

static int sgs_pm_main_intc_set_type(struct irq_data *data, unsigned int flow_type)
{
    s16 sgs_irq;
    s16 sgs_fiq;

    if ((flow_type & IRQ_TYPE_EDGE_BOTH) == IRQ_TYPE_EDGE_BOTH)
    {
        pr_err("Not support IRQ_TYPE_EDGE_BOTH mode 0x%x\n", flow_type);
        return 0;
    }

    sgs_irq = data->hwirq - PMSLEEP_FIQ_NR;
    sgs_fiq = data->hwirq;

    if (sgs_fiq >= 0 && sgs_fiq < PMSLEEP_FIQ_END)
    {
        if (flow_type & IRQ_TYPE_EDGE_FALLING)
            SETREG16_BIT_OP((BASE_REG_PM_INTR_CTRL_PA + REG_ID_08 + (sgs_fiq / 16) * 4), (1 << (sgs_fiq % 16)));
        else
            CLRREG16_BIT_OP((BASE_REG_PM_INTR_CTRL_PA + REG_ID_08 + (sgs_fiq / 16) * 4), (1 << (sgs_fiq % 16)));
    }
    else if (sgs_irq >= 0 && sgs_irq < PMSLEEP_IRQ_END)
    {
        if (flow_type & IRQ_TYPE_LEVEL_LOW)
            SETREG16_BIT_OP((BASE_REG_PM_INTR_CTRL_PA + REG_ID_18 + (sgs_irq / 16) * 4), (1 << (sgs_irq % 16)));
        else
            CLRREG16_BIT_OP((BASE_REG_PM_INTR_CTRL_PA + REG_ID_18 + (sgs_irq / 16) * 4), (1 << (sgs_irq % 16)));
    }
    else
    {
        pr_err("[%s] Unknown hwirq %lu\n", __FUNCTION__, data->hwirq);
        return -EINVAL;
    }

    irq_chip_set_type_parent(data, flow_type);

    return 0;
}

static struct irq_chip sgs_pm_main_intc_irqchip = {
    .name         = "SGS_PM_MAIN_INTC",
    .irq_ack      = sgs_pm_main_intc_ack,
    .irq_eoi      = sgs_pm_main_intc_eoi,
    .irq_mask     = sgs_pm_main_intc_mask,
    .irq_unmask   = sgs_pm_main_intc_unmask,
    .irq_set_type = sgs_pm_main_intc_set_type,
};

static void sgs_pm_main_intc_handle_irq(struct irq_desc *desc)
{
    unsigned int     i;
    unsigned int     cascade_irq  = 0xFFFFFFFF;
    unsigned int     virq         = desc->irq_data.irq;
    struct irq_data *parent_data  = NULL;
    struct irq_data *irq_data     = NULL;
    unsigned short   final_status = 0;

    irq_data    = irq_domain_get_irq_data(sgs_pm_main_intc_priv_data.domain, virq);
    parent_data = irq_data->parent_data;

    spin_lock(&sgs_pm_main_intc_lock);
    if (parent_data->hwirq == sgs_pm_main_intc_priv_data.parent_hwirq_fiq)
    {
        for (i = PMSLEEP_FIQ_START; i < PMSLEEP_FIQ_END; i += 16)
        {
            final_status = INREG16(BASE_REG_PM_INTR_CTRL_PA + REG_ID_0C + (i / 16) * 4);
            if (final_status)
            {
                cascade_irq = 0;
                while (!((final_status >> cascade_irq) & 0x1))
                {
                    cascade_irq++;
                }
                cascade_irq += i;
                pr_debug("[%s] Get hwirq:%d, Reg:0x%04x\n", __FUNCTION__, cascade_irq, final_status);
                break;
            }
        }
    }
    else if (parent_data->hwirq == sgs_pm_main_intc_priv_data.parent_hwirq_irq)
    {
        for (i = PMSLEEP_IRQ_START; i < PMSLEEP_IRQ_END; i += 16)
        {
            final_status = INREG16(BASE_REG_PM_INTR_CTRL_PA + REG_ID_1C + ((i - PMSLEEP_IRQ_START) / 16) * 4);
            if (final_status)
            {
                cascade_irq = 0;
                while (!((final_status >> cascade_irq) & 0x1))
                {
                    cascade_irq++;
                }
                cascade_irq += i;
                pr_debug("[%s] Get hwirq:%d, Reg:0x%04x\n", __FUNCTION__, cascade_irq, final_status);
                break;
            }
        }
    }
    spin_unlock(&sgs_pm_main_intc_lock);

    if (cascade_irq == 0xFFFFFFFF)
    {
        pr_err("[%s:%d] error final_status:%d 0x%04X\n", __FUNCTION__, __LINE__, cascade_irq, final_status);
        panic("[%s:%d] invalid cascade_irq:%d\n", __FUNCTION__, __LINE__, cascade_irq);
    }

    virq = irq_find_mapping(sgs_pm_main_intc_priv_data.domain, cascade_irq);
    if (!virq)
        panic("[%s:%d] irq_find_mapping fail!!! cascade_irq:%d\n", __FUNCTION__, __LINE__, cascade_irq);

    pr_debug("[%s:%d] final_status:%d 0x%04X virq:%d\n", __FUNCTION__, __LINE__, cascade_irq, final_status, virq);

    handle_fasteoi_irq(irq_to_desc(virq));
}

static int sgs_pm_main_intc_domain_translate(struct irq_domain *domain, struct irq_fwspec *fwspec, unsigned long *hwirq,
                                             unsigned int *type)
{
    if (is_of_node(fwspec->fwnode))
    {
        if (fwspec->param_count != 1)
            return -EINVAL;

        *hwirq = fwspec->param[0];
        return 0;
    }

    return -EINVAL;
}

static int sgs_pm_main_intc_domain_alloc(struct irq_domain *domain, unsigned int virq, unsigned int nr_irqs, void *data)
{
    unsigned int       i;
    int                ret = 0;
    irq_hw_number_t    hwirq;
    struct irq_fwspec *fwspec = data;
    struct irq_fwspec  parent_fwspec;

    if (fwspec->param_count != 1)
        return -EINVAL;

    hwirq = fwspec->param[0];

    if (hwirq < PMSLEEP_FIQ_END)
    {
        parent_fwspec.param_count = 3;
        parent_fwspec.param[0]    = GIC_SPI;
        parent_fwspec.param[1]    = sgs_pm_main_intc_priv_data.parent_hwirq_fiq;
        parent_fwspec.param[2]    = IRQ_TYPE_EDGE_RISING;
        parent_fwspec.fwnode      = domain->parent->fwnode;
    }
    else if (hwirq < PMSLEEP_IRQ_END)
    {
        parent_fwspec.param_count = 3;
        parent_fwspec.param[0]    = GIC_SPI;
        parent_fwspec.param[1]    = sgs_pm_main_intc_priv_data.parent_hwirq_irq;
        parent_fwspec.param[2]    = IRQ_TYPE_LEVEL_HIGH;
        parent_fwspec.fwnode      = domain->parent->fwnode;
    }
    else
        return -EPERM;

    ret = irq_domain_alloc_irqs_parent(domain, virq, nr_irqs, &parent_fwspec);

    if (ret)
    {
        pr_err("[%s:%d] irq_domain_alloc_irqs_parent fail:%d\n", __FUNCTION__, __LINE__, ret);
        return ret;
    }

    for (i = 0; i < nr_irqs; i++)
    {
        irq_domain_set_info(domain, virq + i, hwirq + i, &sgs_pm_main_intc_irqchip, NULL, sgs_pm_main_intc_handle_irq,
                            NULL, NULL);
        pr_debug("[%s] hw:%d -> v:%d\n", __FUNCTION__, (unsigned int)hwirq + i, virq + i);
    }

    return 0;
}

static void sgs_pm_main_intc_domain_free(struct irq_domain *domain, unsigned int virq, unsigned int nr_irqs)
{
    unsigned int i;

    for (i = 0; i < nr_irqs; i++)
    {
        struct irq_data *data = irq_domain_get_irq_data(domain, virq + i);
        irq_domain_reset_irq_data(data);
    }
}

struct irq_domain_ops sgs_pm_main_intc_domain_ops = {
    .translate = sgs_pm_main_intc_domain_translate,
    .alloc     = sgs_pm_main_intc_domain_alloc,
    .free      = sgs_pm_main_intc_domain_free,
};

#ifdef CONFIG_PM_SLEEP
static int sgs_pm_main_intc_suspend(void)
{
    unsigned int i, num;

    num = (PMSLEEP_IRQ_NR) >> 4;
    for (i = 0; i < num; i++)
    {
        sgs_pm_main_intc_priv_data.irq_mask[i]     = INREG16(BASE_REG_PM_INTR_CTRL_PA + REG_ID_14 + (i << 2));
        sgs_pm_main_intc_priv_data.irq_polarity[i] = INREG16(BASE_REG_PM_INTR_CTRL_PA + REG_ID_18 + (i << 2));
    }

    num = (PMSLEEP_FIQ_NR) >> 4;
    for (i = 0; i < num; i++)
    {
        sgs_pm_main_intc_priv_data.fiq_mask[i]     = INREG16(BASE_REG_PM_INTR_CTRL_PA + REG_ID_04 + (i << 2));
        sgs_pm_main_intc_priv_data.fiq_polarity[i] = INREG16(BASE_REG_PM_INTR_CTRL_PA + REG_ID_08 + (i << 2));
    }

    pr_debug("sgs_pm_main_intc_suspend\n\n");

    return 0;
}

static void sgs_pm_main_intc_resume(void)
{
    unsigned int i, num;

    num = (PMSLEEP_IRQ_NR) >> 4;
    for (i = 0; i < num; i++)
    {
        OUTREG16(BASE_REG_PM_INTR_CTRL_PA + REG_ID_14 + (i << 2), sgs_pm_main_intc_priv_data.irq_mask[i]);
        OUTREG16(BASE_REG_PM_INTR_CTRL_PA + REG_ID_18 + (i << 2), sgs_pm_main_intc_priv_data.irq_polarity[i]);
    }

    num = (PMSLEEP_FIQ_NR) >> 4;
    for (i = 0; i < num; i++)
    {
        OUTREG16(BASE_REG_PM_INTR_CTRL_PA + REG_ID_04 + (i << 2), sgs_pm_main_intc_priv_data.fiq_mask[i]);
        OUTREG16(BASE_REG_PM_INTR_CTRL_PA + REG_ID_08 + (i << 2), sgs_pm_main_intc_priv_data.fiq_polarity[i]);
    }

    pr_debug("sgs_pm_main_intc_resume\n\n");
}

struct syscore_ops sgs_pm_main_intc_syscore_ops = {
    .suspend = sgs_pm_main_intc_suspend,
    .resume  = sgs_pm_main_intc_resume,
};
#endif

static int __init sgs_pm_main_intc_init(struct device_node *np, struct device_node *interrupt_parent)
{
    struct irq_domain *    parent_domain;
    struct of_phandle_args oirq;

    if (!interrupt_parent)
    {
        pr_err("%s: %s no parent\n", __FUNCTION__, np->name);
        return -ENODEV;
    }

    pr_err("%s: np->name=%s, parent=%s\n", __FUNCTION__, np->name, interrupt_parent->name);

    parent_domain = irq_find_host(interrupt_parent);
    if (!parent_domain)
    {
        pr_err("%s: %s unable to obtain parent domain\n", __FUNCTION__, np->name);
        return -ENXIO;
    }

    sgs_pm_main_intc_priv_data.domain = irq_domain_add_hierarchy(parent_domain, 0, PMSLEEP_FIQ_NR + PMSLEEP_IRQ_NR, np,
                                                                 &sgs_pm_main_intc_domain_ops, NULL);

    if (!sgs_pm_main_intc_priv_data.domain)
    {
        pr_err("%s: %s allocate domain fail\n", __FUNCTION__, np->name);
        return -ENOMEM;
    }

    if (of_irq_parse_one(np, 0, &oirq))
    {
        pr_err("%s: %s of_irq_parse_one fail\n", __FUNCTION__, np->name);
        return -EINVAL;
    }
    sgs_pm_main_intc_priv_data.parent_hwirq_irq = oirq.args[1];

    if (of_irq_parse_one(np, 1, &oirq))
    {
        pr_err("%s: %s of_irq_parse_one fail\n", __FUNCTION__, np->name);
        return -EINVAL;
    }
    sgs_pm_main_intc_priv_data.parent_hwirq_fiq = oirq.args[1];

#ifdef CONFIG_PM_SLEEP
    register_syscore_ops(&sgs_pm_main_intc_syscore_ops);
#endif

    return 0;
}

IRQCHIP_DECLARE(sgs_pm_main_intc, "sgs,pm-main-intc", sgs_pm_main_intc_init);
