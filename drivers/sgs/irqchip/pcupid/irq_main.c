/*
 * irq_main.c - Sgs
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
#include "registers.h"
#include "ms_platform.h"
#include "ms_types.h"

/*         _ _ _ _ _ _ _ _ _ _                  */
/*        |                   |                 */
/*        |    SS_FIQ (32)    |                 */
/*        |_ _ _ _ _ _ _ _ _ _| sgs_fiq       */
/*        |                   |                 */
/*        |    SS_IRQ (128)   |                 */
/*        |_ _ _ _ _ _ _ _ _ _| sgs_irq       */
/*        |                   |                 */
/*        | ARM_INTERNAL (32) |                 */
/*        |_ _ _ _ _ _ _ _ _ _| gic_spi         */
/*        |                   |                 */
/*        |      PPI (16)     |                 */
/*        |_ _ _ _ _ _ _ _ _ _|                 */
/*        |                   |                 */
/*        |      SGI (16)     |                 */
/*        |_ _ _ _ _ _ _ _ _ _|                 */
/*                                              */

#ifdef CONFIG_PM_SLEEP
/*
 * struct sgs_main_intc_priv - private main interrupt controller data
 * @irq_mask: irq mask
 * @fiq_mask: fiq mask
 * @irq_polarity: irq polarity
 * @fiq_polarity: fiq polarity
 */
struct sgs_main_intc_priv
{
    u16 irq_mask[(GIC_SPI_SS_IRQ_NR) >> 4];
    u16 fiq_mask[(GIC_SPI_SS_FIQ_NR) >> 4];
    u16 irq_polarity[(GIC_SPI_SS_IRQ_NR) >> 4];
    u16 fiq_polarity[(GIC_SPI_SS_FIQ_NR) >> 4];
};

static struct sgs_main_intc_priv sgs_main_intc_priv_data;
#endif // CONFIG_PM_SLEEP

static void sgs_main_intc_ack(struct irq_data *data)
{
    s16 sgs_fiq;

    sgs_fiq = data->hwirq - GIC_SPI_ARM_INTERNAL_NR - GIC_SPI_SS_IRQ_NR;

    if (sgs_fiq >= 0 && sgs_fiq < GIC_SPI_SS_FIQ_NR)
    {
        SETREG16_BIT_OP((BASE_REG_INTR_CTRL0_0_PA + REG_ID_4C + (sgs_fiq / 16) * 4), (1 << (sgs_fiq % 16)));
        INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
    }
    else if (sgs_fiq >= GIC_SPI_SS_FIQ_NR)
    {
        pr_err("[%s] Unknown hwirq %lu, sgs_fiq %d\n", __FUNCTION__, data->hwirq, sgs_fiq);
        return;
    }

    if (data && data->chip && data->parent_data && data->parent_data->chip->irq_ack)
    {
        irq_chip_ack_parent(data);
    }
}

static void sgs_main_intc_eoi(struct irq_data *data)
{
    s16 sgs_fiq;

    sgs_fiq = data->hwirq - GIC_SPI_ARM_INTERNAL_NR - GIC_SPI_SS_IRQ_NR;

    if (sgs_fiq >= 0 && sgs_fiq < GIC_SPI_SS_FIQ_NR)
    {
        SETREG16_BIT_OP((BASE_REG_INTR_CTRL0_0_PA + REG_ID_4C + (sgs_fiq / 16) * 4), (1 << (sgs_fiq % 16)));
        INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
    }
    else if (sgs_fiq >= GIC_SPI_SS_FIQ_NR)
    {
        pr_err("[%s] Unknown hwirq %lu, sgs_fiq %d\n", __FUNCTION__, data->hwirq, sgs_fiq);
        return;
    }

    irq_chip_eoi_parent(data);
}

static void sgs_main_intc_mask(struct irq_data *data)
{
    s16 sgs_irq;
    s16 sgs_fiq;

    sgs_irq = data->hwirq - GIC_SPI_ARM_INTERNAL_NR;
    sgs_fiq = data->hwirq - GIC_SPI_ARM_INTERNAL_NR - GIC_SPI_SS_IRQ_NR;

    pr_debug("[%s] hwirq %lu %s=%d\n", __FUNCTION__, data->hwirq, (sgs_fiq >= 0) ? "sgs_fiq" : "sgs_irq",
             (sgs_fiq >= 0) ? sgs_fiq : sgs_irq);

    if (sgs_fiq >= 0 && sgs_fiq < GIC_SPI_SS_FIQ_NR)
    {
        SETREG16_BIT_OP((BASE_REG_INTR_CTRL0_0_PA + REG_ID_44 + (sgs_fiq / 16) * 4), (1 << (sgs_fiq % 16)));
        INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
    }
    else if (sgs_irq >= 0 && sgs_irq < GIC_SPI_SS_IRQ_NR)
    {
        if (sgs_irq >= 0 && sgs_irq < INT_IRQ_BANK2_BASE)
        {
            SETREG16_BIT_OP((BASE_REG_INTR_CTRL0_0_PA + REG_ID_54 + (sgs_irq / 16) * 4), (1 << (sgs_irq % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
        }
        else
        {
            SETREG16_BIT_OP((BASE_REG_INTR_CTRL0_1_PA + REG_ID_54 + ((sgs_irq - INT_IRQ_BANK2_BASE) / 16) * 4),
                            (1 << ((sgs_irq - INT_IRQ_BANK2_BASE) % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
        }
    }
    else
    {
        pr_err("[%s] Unknown hwirq %lu\n", __FUNCTION__, data->hwirq);
        return;
    }

    irq_chip_mask_parent(data);
}

static void sgs_main_intc_unmask(struct irq_data *data)
{
    s16 sgs_irq;
    s16 sgs_fiq;

    sgs_irq = data->hwirq - GIC_SPI_ARM_INTERNAL_NR;
    sgs_fiq = data->hwirq - GIC_SPI_ARM_INTERNAL_NR - GIC_SPI_SS_IRQ_NR;

    pr_debug("[%s] hwirq %lu %s=%d\n", __FUNCTION__, data->hwirq, (sgs_fiq >= 0) ? "sgs_fiq" : "sgs_irq",
             (sgs_fiq >= 0) ? sgs_fiq : sgs_irq);

    if (sgs_fiq >= 0 && sgs_fiq < GIC_SPI_SS_FIQ_NR)
    {
        CLRREG16_BIT_OP((BASE_REG_INTR_CTRL0_0_PA + REG_ID_44 + (sgs_fiq / 16) * 4), (1 << (sgs_fiq % 16)));
        INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
    }
    else if (sgs_irq >= 0 && sgs_irq < GIC_SPI_SS_IRQ_NR)
    {
        if (sgs_irq >= 0 && sgs_irq < INT_IRQ_BANK2_BASE)
        {
            CLRREG16_BIT_OP((BASE_REG_INTR_CTRL0_0_PA + REG_ID_54 + (sgs_irq / 16) * 4), (1 << (sgs_irq % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
        }
        else
        {
            CLRREG16_BIT_OP((BASE_REG_INTR_CTRL0_1_PA + REG_ID_54 + ((sgs_irq - INT_IRQ_BANK2_BASE) / 16) * 4),
                            (1 << ((sgs_irq - INT_IRQ_BANK2_BASE) % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
        }
    }
    else
    {
        pr_err("[%s] Unknown hwirq %lu\n", __FUNCTION__, data->hwirq);
        return;
    }

    irq_chip_unmask_parent(data);
}

#ifdef CONFIG_SMP
static int sgs_main_intc_set_affinity(struct irq_data *data, const struct cpumask *dest, bool force)
{
    // use a very simple implementation here...
    return irq_chip_set_affinity_parent(data, dest, true);
}
#endif

static int sgs_main_intc_set_priority(struct irq_data *data, irqpriority_t priority)
{
    // use a very simple implementation here...
    return irq_chip_set_priority_parent(data, priority);
}

static int sgs_main_intc_set_type(struct irq_data *data, unsigned int flow_type)
{
    s16 sgs_irq;
    s16 sgs_fiq;

    if ((flow_type & IRQ_TYPE_EDGE_BOTH) == IRQ_TYPE_EDGE_BOTH)
    {
        pr_err("Not support IRQ_TYPE_EDGE_BOTH mode 0x%x\n", flow_type);
        return 0;
    }

    sgs_irq = data->hwirq - GIC_SPI_ARM_INTERNAL_NR;
    sgs_fiq = data->hwirq - GIC_SPI_ARM_INTERNAL_NR - GIC_SPI_SS_IRQ_NR;

    if (sgs_fiq >= 0 && sgs_fiq < GIC_SPI_SS_FIQ_NR)
    {
        if (flow_type & IRQ_TYPE_EDGE_FALLING)
            SETREG16_BIT_OP((BASE_REG_INTR_CTRL0_0_PA + REG_ID_48 + (sgs_fiq / 16) * 4), (1 << (sgs_fiq % 16)));
        else
            CLRREG16_BIT_OP((BASE_REG_INTR_CTRL0_0_PA + REG_ID_48 + (sgs_fiq / 16) * 4), (1 << (sgs_fiq % 16)));
    }
    else if (sgs_irq >= 0 && sgs_irq < GIC_SPI_SS_IRQ_NR)
    {
        if (sgs_irq >= 0 && sgs_irq < INT_IRQ_BANK2_BASE)
        {
            // IRQ 0~63 mapping to bank 0x1009
            if (flow_type & IRQ_TYPE_LEVEL_LOW)
                SETREG16_BIT_OP((BASE_REG_INTR_CTRL0_0_PA + REG_ID_58 + (sgs_irq / 16) * 4), (1 << (sgs_irq % 16)));
            else
                CLRREG16_BIT_OP((BASE_REG_INTR_CTRL0_0_PA + REG_ID_58 + (sgs_irq / 16) * 4), (1 << (sgs_irq % 16)));
        }
        else
        {
            // IRQ 64~127 mapping to bank 0x1015
            if (flow_type & IRQ_TYPE_LEVEL_LOW)
                SETREG16_BIT_OP((BASE_REG_INTR_CTRL0_1_PA + REG_ID_58 + ((sgs_irq - INT_IRQ_BANK2_BASE) / 16) * 4),
                                (1 << ((sgs_irq - INT_IRQ_BANK2_BASE) % 16)));
            else
                CLRREG16_BIT_OP((BASE_REG_INTR_CTRL0_1_PA + REG_ID_58 + ((sgs_irq - INT_IRQ_BANK2_BASE) / 16) * 4),
                                (1 << ((sgs_irq - INT_IRQ_BANK2_BASE) % 16)));
        }
    }
    else
    {
        pr_err("[%s] Unknown hwirq %lu\n", __FUNCTION__, data->hwirq);
        return -EINVAL;
    }

    irq_chip_set_type_parent(data, flow_type);

    return 0;
}

static struct irq_chip sgs_main_intc_irqchip = {
    .name         = "SGS_MAIN_INTC",
    .irq_ack      = sgs_main_intc_ack,
    .irq_eoi      = sgs_main_intc_eoi,
    .irq_mask     = sgs_main_intc_mask,
    .irq_unmask   = sgs_main_intc_unmask,
    .irq_set_type = sgs_main_intc_set_type,
#ifdef CONFIG_SMP
    .irq_set_affinity = sgs_main_intc_set_affinity,
#endif
    .irq_set_priority = sgs_main_intc_set_priority,
};

static int sgs_main_intc_domain_translate(struct irq_domain *domain, struct irq_fwspec *fwspec, unsigned long *hwirq,
                                          unsigned int *type)
{
    if (is_of_node(fwspec->fwnode))
    {
        if (fwspec->param_count != 3)
            return -EINVAL;

        /* No PPI should point to this domain */
        if (fwspec->param[0] != 0)
            return -EINVAL;

        *hwirq = fwspec->param[1];
        *type  = fwspec->param[2];
        return 0;
    }

    return -EINVAL;
}

static int sgs_main_intc_domain_alloc(struct irq_domain *domain, unsigned int virq, unsigned int nr_irqs, void *data)
{
    unsigned int       i;
    irq_hw_number_t    hwirq;
    struct irq_fwspec *fwspec = data;
    struct irq_fwspec  parent_fwspec;

    if (fwspec->param_count != 3)
        return -EINVAL; /* Not GIC compliant */

    if (fwspec->param[0] != GIC_SPI)
        return -EINVAL; /* No PPI should point to this domain */

    hwirq = fwspec->param[1];

    for (i = 0; i < nr_irqs; i++)
    {
        irq_domain_set_hwirq_and_chip(domain, virq + i, hwirq + i, &sgs_main_intc_irqchip, NULL);
        pr_debug("[%s] hw:%d -> v:%d\n", __FUNCTION__, (unsigned int)hwirq + i, virq + i);
    }

    parent_fwspec        = *fwspec;
    parent_fwspec.fwnode = domain->parent->fwnode;

    return irq_domain_alloc_irqs_parent(domain, virq, nr_irqs, &parent_fwspec);
}

static void sgs_main_intc_domain_free(struct irq_domain *domain, unsigned int virq, unsigned int nr_irqs)
{
    unsigned int i;

    for (i = 0; i < nr_irqs; i++)
    {
        struct irq_data *data = irq_domain_get_irq_data(domain, virq + i);
        irq_domain_reset_irq_data(data);
    }
}

struct irq_domain_ops sgs_main_intc_domain_ops = {
    .translate = sgs_main_intc_domain_translate,
    .alloc     = sgs_main_intc_domain_alloc,
    .free      = sgs_main_intc_domain_free,
};

#ifdef CONFIG_PM_SLEEP
static int sgs_main_intc_suspend(void)
{
    unsigned int i, num;

    num = (GIC_SPI_SS_IRQ_NR) >> 4;
    for (i = 0; i < num; i++)
    {
        if (i < 4)
        {
            sgs_main_intc_priv_data.irq_mask[i]     = INREG16(BASE_REG_INTR_CTRL0_0_PA + BK_REG(0x54 + i));
            sgs_main_intc_priv_data.irq_polarity[i] = INREG16(BASE_REG_INTR_CTRL0_0_PA + BK_REG(0x58 + i));
        }
        else
        {
            sgs_main_intc_priv_data.irq_mask[i]     = INREG16(BASE_REG_INTR_CTRL0_1_PA + BK_REG(0x54 + (i - 4)));
            sgs_main_intc_priv_data.irq_polarity[i] = INREG16(BASE_REG_INTR_CTRL0_1_PA + BK_REG(0x58 + (i - 4)));
        }
    }
    num = (GIC_SPI_SS_FIQ_NR) >> 4;
    for (i = 0; i < num; i++)
    {
        sgs_main_intc_priv_data.fiq_mask[i]     = INREG16(BASE_REG_INTR_CTRL0_0_PA + REG_ID_44 + (i << 2));
        sgs_main_intc_priv_data.fiq_polarity[i] = INREG16(BASE_REG_INTR_CTRL0_0_PA + REG_ID_48 + (i << 2));
    }

    pr_debug("sgs_main_intc_suspend\n\n");

    return 0;
}

static void sgs_main_intc_resume(void)
{
    unsigned int i, num;

    num = (GIC_SPI_SS_IRQ_NR) >> 4;
    for (i = 0; i < num; i++)
    {
        if (i < 4)
        {
            OUTREG16(BASE_REG_INTR_CTRL0_0_PA + BK_REG(0x54 + i), sgs_main_intc_priv_data.irq_mask[i]);
            OUTREG16(BASE_REG_INTR_CTRL0_0_PA + BK_REG(0x58 + i), sgs_main_intc_priv_data.irq_polarity[i]);
        }
        else
        {
            OUTREG16(BASE_REG_INTR_CTRL0_1_PA + BK_REG(0x54 + (i - 4)), sgs_main_intc_priv_data.irq_mask[i]);
            OUTREG16(BASE_REG_INTR_CTRL0_1_PA + BK_REG(0x58 + (i - 4)), sgs_main_intc_priv_data.irq_polarity[i]);
        }
    }

    num = (GIC_SPI_SS_FIQ_NR) >> 4;
    for (i = 0; i < num; i++)
    {
        OUTREG16(BASE_REG_INTR_CTRL0_0_PA + REG_ID_44 + (i << 2), sgs_main_intc_priv_data.fiq_mask[i]);
        OUTREG16(BASE_REG_INTR_CTRL0_0_PA + REG_ID_48 + (i << 2), sgs_main_intc_priv_data.fiq_polarity[i]);
    }

    pr_debug("sgs_main_intc_resume\n\n");
}

struct syscore_ops sgs_main_intc_syscore_ops = {
    .suspend = sgs_main_intc_suspend,
    .resume  = sgs_main_intc_resume,
};
#endif

static int __init sgs_main_intc_init(struct device_node *np, struct device_node *interrupt_parent)
{
    struct irq_domain *parent_domain, *domain;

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

    domain = irq_domain_add_hierarchy(parent_domain, 0, GIC_SPI_ARM_INTERNAL_NR + GIC_SPI_SS_IRQ_NR + GIC_SPI_SS_FIQ_NR,
                                      np, &sgs_main_intc_domain_ops, NULL);

    if (!domain)
    {
        pr_err("%s: %s allocate domain fail\n", __FUNCTION__, np->name);
        return -ENOMEM;
    }

#ifdef CONFIG_PM_SLEEP
    register_syscore_ops(&sgs_main_intc_syscore_ops);
#endif

    return 0;
}

IRQCHIP_DECLARE(sgs_main_intc, "sgs,main-intc", sgs_main_intc_init);
