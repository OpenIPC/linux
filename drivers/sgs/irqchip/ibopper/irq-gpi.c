/*
 * irq-gpi.c- Sgs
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
#include <asm/mach/irq.h>
#include <linux/irqchip/arm-gic.h>
#include <linux/irqchip.h>
#include <linux/irqdesc.h>

#include <dt-bindings/interrupt-controller/arm-gic.h>

#include "irqs.h"
#include "registers.h"

#include "ms_platform.h"
#include "ms_types.h"

#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/interrupt.h>

#define CASCADE_NO_IRQ (0xFFFFFFFF)

struct sgs_gpi
{
    U16                gpi_polarity[(GPI_FIQ_NUM + 15) >> 4];
    U16                gpi_edge[(GPI_FIQ_NUM + 15) >> 4];
    U16                gpi_mask[(GPI_FIQ_NUM + 15) >> 4];
    U16                gpic_polarity[(GPI_GPIC_NUM + 15) >> 4];
    U16                gpic_mask[(GPI_GPIC_NUM + 15) >> 4];
    u32                parent_gpi_hwirq;
    u32                parent_gpi_virq;
    struct irq_domain *domain;
};

static struct sgs_gpi sgs_gpi_data;

static void sgs_gpi_irq_ack(struct irq_data *d)
{
    U16 gpi_irq;

    gpi_irq = d->hwirq;
    pr_debug("[%s] hw:%d\n", __FUNCTION__, gpi_irq);

    if (gpi_irq >= 0 && gpi_irq < (GPI_GPIC_START + GPI_GPIC_NUM))
    {
        if (gpi_irq < GPI_GPIC_START)
        {
            SETREG16((BASE_REG_GPI_INT_PA + REG_ID_0C + (gpi_irq / 16) * 4), (1 << (gpi_irq % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register make ensure the previous write command was compeleted
        }
        else
        {
            SETREG16((BASE_REG_GPI_INT_PA + REG_ID_5B + ((gpi_irq - GPI_GPIC_START) / 16) * 4),
                     (1 << ((gpi_irq - GPI_GPIC_START) % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register make ensure the previous write command was compeleted
        }
    }
    else
    {
        pr_err("[%s] Unknown hwirq %lu\n", __func__, d->hwirq);
        return;
    }
}

static void sgs_gpi_irq_eoi(struct irq_data *d)
{
    U16 gpi_irq;

    gpi_irq = d->hwirq;
    pr_debug("[%s] hw:%d\n", __FUNCTION__, gpi_irq);

    if (gpi_irq >= 0 && gpi_irq < (GPI_GPIC_START + GPI_GPIC_NUM))
    {
        if (gpi_irq < GPI_GPIC_START)
        {
            SETREG16((BASE_REG_GPI_INT_PA + REG_ID_0C + (gpi_irq / 16) * 4), (1 << (gpi_irq % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register make ensure the previous write command was compeleted
        }
        else
        {
            SETREG16((BASE_REG_GPI_INT_PA + REG_ID_5B + ((gpi_irq - GPI_GPIC_START) / 16) * 4),
                     (1 << ((gpi_irq - GPI_GPIC_START) % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register make ensure the previous write command was compeleted
        }
    }
    else
    {
        pr_err("[%s] Unknown hwirq %lu\n", __func__, d->hwirq);
        return;
    }
}

static void sgs_gpi_irq_mask(struct irq_data *d)
{
    U16 gpi_irq;

    gpi_irq = d->hwirq;
    pr_debug("[%s] hw:%d \n", __FUNCTION__, gpi_irq);

    if (gpi_irq >= 0 && gpi_irq < (GPI_GPIC_START + GPI_GPIC_NUM))
    {
        if (gpi_irq < GPI_GPIC_START)
        {
            SETREG16((BASE_REG_GPI_INT_PA + REG_ID_00 + (gpi_irq / 16) * 4), (1 << (gpi_irq % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register make ensure the previous write command was compeleted
        }
        else
        {
            SETREG16((BASE_REG_GPI_INT_PA + REG_ID_59 + ((gpi_irq - GPI_GPIC_START) / 16) * 4),
                     (1 << ((gpi_irq - GPI_GPIC_START) % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register make ensure the previous write command was compeleted
        }
    }
    else
    {
        pr_err("[%s] Unknown hwirq %lu\n", __func__, d->hwirq);
        return;
    }
}

static void sgs_gpi_irq_unmask(struct irq_data *d)
{
    U16 gpi_irq;

    gpi_irq = d->hwirq;
    pr_debug("[%s] hw:%d \n", __FUNCTION__, gpi_irq);

    sgs_gpi_irq_ack(d);
    if (gpi_irq >= 0 && gpi_irq < (GPI_GPIC_START + GPI_GPIC_NUM))
    {
        if (gpi_irq < GPI_GPIC_START)
        {
            CLRREG16((BASE_REG_GPI_INT_PA + REG_ID_00 + (gpi_irq / 16) * 4), (1 << (gpi_irq % 16)));
        }
        else
        {
            CLRREG16((BASE_REG_GPI_INT_PA + REG_ID_59 + ((gpi_irq - GPI_GPIC_START) / 16) * 4),
                     (1 << ((gpi_irq - GPI_GPIC_START) % 16)));
        }
    }
    else
    {
        pr_err("[%s] Unknown hwirq %lu\n", __func__, d->hwirq);
        return;
    }
}

static int sgs_gpi_irq_set_type(struct irq_data *d, unsigned int type)
{
    U16 gpi_irq;
    pr_debug("%s %d type:0x%08x\n", __FUNCTION__, __LINE__, type);

    gpi_irq = d->hwirq;

    if (gpi_irq >= 0 && gpi_irq < (GPI_GPIC_START + GPI_GPIC_NUM))
    {
        switch (type)
        {
            case IRQ_TYPE_EDGE_FALLING:
                if (gpi_irq < GPI_GPIC_START)
                {
                    SETREG16((BASE_REG_GPI_INT_PA + REG_ID_12 + (gpi_irq / 16) * 4), (1 << (gpi_irq % 16)));
                    CLRREG16((BASE_REG_GPI_INT_PA + REG_ID_45 + (gpi_irq / 16) * 4), (1 << (gpi_irq % 16)));
                    CLRREG16((BASE_REG_GPI_INT_PA + REG_ID_4B + (gpi_irq / 16) * 4), (1 << (gpi_irq % 16)));
                }
                else
                {
                    SETREG16((BASE_REG_GPI_INT_PA + REG_ID_5C + ((gpi_irq - GPI_GPIC_START) / 16) * 4),
                             (1 << ((gpi_irq - GPI_GPIC_START) % 16)));
                }
                break;
            case IRQ_TYPE_EDGE_RISING:
                if (gpi_irq < GPI_GPIC_START)
                {
                    CLRREG16((BASE_REG_GPI_INT_PA + REG_ID_12 + (gpi_irq / 16) * 4), (1 << (gpi_irq % 16)));
                    CLRREG16((BASE_REG_GPI_INT_PA + REG_ID_45 + (gpi_irq / 16) * 4), (1 << (gpi_irq % 16)));
                    CLRREG16((BASE_REG_GPI_INT_PA + REG_ID_4B + (gpi_irq / 16) * 4), (1 << (gpi_irq % 16)));
                }
                else
                {
                    CLRREG16((BASE_REG_GPI_INT_PA + REG_ID_5C + ((gpi_irq - GPI_GPIC_START) / 16) * 4),
                             (1 << ((gpi_irq - GPI_GPIC_START) % 16)));
                }
                break;
            case IRQ_TYPE_EDGE_BOTH:
                if (gpi_irq < GPI_GPIC_START)
                {
                    SETREG16((BASE_REG_GPI_INT_PA + REG_ID_45 + (gpi_irq / 16) * 4), (1 << (gpi_irq % 16)));
                    CLRREG16((BASE_REG_GPI_INT_PA + REG_ID_4B + (gpi_irq / 16) * 4), (1 << (gpi_irq % 16)));
                }
                else
                {
                    return -EINVAL;
                }
                break;
            case IRQ_TYPE_LEVEL_LOW:
                if (gpi_irq < GPI_GPIC_START)
                {
                    SETREG16((BASE_REG_GPI_INT_PA + REG_ID_12 + (gpi_irq / 16) * 4), (1 << (gpi_irq % 16)));
                    SETREG16((BASE_REG_GPI_INT_PA + REG_ID_4B + (gpi_irq / 16) * 4), (1 << (gpi_irq % 16)));
                }
                else
                {
                    return -EINVAL;
                }
                break;
            case IRQ_TYPE_LEVEL_HIGH:
                if (gpi_irq < GPI_GPIC_START)
                {
                    CLRREG16((BASE_REG_GPI_INT_PA + REG_ID_12 + (gpi_irq / 16) * 4), (1 << (gpi_irq % 16)));
                    SETREG16((BASE_REG_GPI_INT_PA + REG_ID_4B + (gpi_irq / 16) * 4), (1 << (gpi_irq % 16)));
                }
                else
                {
                    return -EINVAL;
                }
                break;
            default:
                return -EINVAL;
        }
    }
    else
    {
        pr_err("[%s] Unknown hwirq %lu\n", __func__, d->hwirq);
        return -EINVAL;
    }

    return 0;
}

/**
 * For linux, there are two features of "lazy disable" and "delayed interrupt disable" which meaning:
 * 1)only disabled current interrupt in software layer and maintain unmasked in hardware layer when an interrupt
 * triggered; 2)mask current interrupt in hardware layer if the current interrupt triggered once when it's status is
 * disabled in software layer; 3)check whether need to retrigger the interrupt and retrigger it or not; There are two
 * retrigger methods of hardware retrigger implemented by "xxx_INTC retrigger" and software retrigger implemented by
 * "resend_tasklet", and the two methods use infomation in linux 4.9/5.10 is:
 *
 * linux version   INTC_name       retrigger_method
 * 4.9.227         GPI_INTC        resend_tasklet
 * 4.9.227         MS_MSIN_INTC    resend_tasklet
 * 4.9.227         GIC_INTC        gic_retrigger
 *
 * 5.10.61         GPI_INTC        not support irq-retrigger, need modify, use resend_tasklet
 * 5.10.61         MS_MAIN_INTC    gic_retrigger
 * 5.10.61         GIC_INTC        gic_retrigger
 *
 * So, add an irq_retrigger interface to make GPI_INTC's irq-retrigger branch to resend_tasklet.
 */
static int sgs_gpi_irq_retrigger(struct irq_data *d)
{
    /* return error number(for irq_retrigger, 0:fail, 1:success) to make the judge of function try_retrigger() failed */
    return 0;
}

struct irq_chip sgs_gpi_chip = {
    .name          = "SGS_GPI_INTC",
    .irq_ack       = sgs_gpi_irq_ack,
    .irq_eoi       = sgs_gpi_irq_eoi,
    .irq_mask      = sgs_gpi_irq_mask,
    .irq_unmask    = sgs_gpi_irq_unmask,
    .irq_set_type  = sgs_gpi_irq_set_type,
    .irq_retrigger = sgs_gpi_irq_retrigger,
};

static void sgs_gpi_handle_irq(struct irq_desc *desc)
{
    unsigned int     i;
    unsigned int     cascade_irq = CASCADE_NO_IRQ;
    struct irq_chip *chip        = irq_desc_get_chip(desc);
    unsigned int     virq        = desc->irq_data.irq;
    unsigned int     final_status;

    for (i = GPI_FIQ_START; i < GPI_FIQ_END; i += 16)
    {
        final_status = INREG16(BASE_REG_GPI_INT_PA + REG_ID_30 + (i / 16) * 4);
        if (final_status)
        {
            cascade_irq = 0;
            while (!((final_status >> cascade_irq) & 0x1))
            {
                cascade_irq++;
            }
            cascade_irq += i;
            goto handle_int;
        }
    }

    final_status = INREG16(BASE_REG_GPI_INT_PA + REG_ID_5D) & 0x3;
    if (final_status)
    {
        cascade_irq = 0;
        while (!((final_status >> cascade_irq) & 0x1))
        {
            cascade_irq++;
        }
        cascade_irq += GPI_GPIC_START;
        goto handle_int;
    }

    if (CASCADE_NO_IRQ == cascade_irq)
    {
        pr_err("[%s:%d] error final_status:%d 0x%04X virq:%d\n", __FUNCTION__, __LINE__, cascade_irq, final_status,
               virq);
        dump_stack();
        goto err;
    }

handle_int:
    virq = irq_find_mapping(sgs_gpi_data.domain, cascade_irq);
    if (!virq)
    {
        pr_err("[%s] err %d cascade_irq:%d\n", __FUNCTION__, __LINE__, cascade_irq);
        dump_stack();
        goto err;
    }

    pr_debug("%s %d final_status:%d 0x%04X virq:%d\n", __FUNCTION__, __LINE__, cascade_irq, final_status, virq);
    chained_irq_enter(chip, desc);
    generic_handle_irq(virq);
    chained_irq_exit(chip, desc);
    return;
err:
    chained_irq_enter(chip, desc);
    chained_irq_exit(chip, desc);
    return;
}

static int sgs_gpi_irq_domain_translate(struct irq_domain *domain, struct irq_fwspec *fwspec, unsigned long *hwirq,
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

static int sgs_gpi_irq_domain_alloc(struct irq_domain *domain, unsigned int virq, unsigned int nr_irqs, void *data)
{
    struct irq_fwspec *fwspec = data;
    irq_hw_number_t    hwirq;
    unsigned int       i;

    if (fwspec->param_count != 1)
        return -EINVAL;

    hwirq = fwspec->param[0];

    for (i = 0; i < nr_irqs; i++)
    {
        irq_domain_set_info(domain, virq + i, hwirq + i, &sgs_gpi_chip, NULL, handle_edge_irq, NULL, NULL);
        pr_debug("[%s] hw:%d -> v:%d\n", __FUNCTION__, (unsigned int)hwirq + i, virq + i);
        /*
         * GPIOs don't have an equivalent interrupt in the parent
         * controller (ms_main_intc), so its interrupt hierarchy
         * stops at the gpi level
         */
        if (domain->parent)
            irq_domain_disconnect_hierarchy(domain->parent, virq + i);
    }

    return 0;
}

static void sgs_gpi_irq_domain_free(struct irq_domain *domain, unsigned int virq, unsigned int nr_irqs)
{
    unsigned int i;

    for (i = 0; i < nr_irqs; i++)
    {
        struct irq_data *d = irq_domain_get_irq_data(domain, virq + i);
        irq_domain_reset_irq_data(d);
    }
}

struct irq_domain_ops sgs_gpi_irq_domain_ops = {
    .translate = sgs_gpi_irq_domain_translate,
    .alloc     = sgs_gpi_irq_domain_alloc,
    .free      = sgs_gpi_irq_domain_free,
};

#ifdef CONFIG_PM_SLEEP
static int sgs_gpi_suspend(void)
{
    unsigned int i, num;

    num = (GPI_FIQ_NUM + 15) >> 4;
    for (i = 0; i < num; i++)
    {
        sgs_gpi_data.gpi_polarity[i] = INREG16(BASE_REG_GPI_INT_PA + REG_ID_12 + (i << 2));
        sgs_gpi_data.gpi_edge[i]     = INREG16(BASE_REG_GPI_INT_PA + REG_ID_45 + (i << 2));
        sgs_gpi_data.gpi_mask[i]     = INREG16(BASE_REG_GPI_INT_PA + REG_ID_00 + (i << 2));
    }

    num = (GPI_GPIC_NUM + 15) >> 4;
    for (i = 0; i < num; i++)
    {
        sgs_gpi_data.gpic_polarity[i] = INREG16(BASE_REG_GPI_INT_PA + REG_ID_5C + (i << 2));
        sgs_gpi_data.gpic_mask[i]     = INREG16(BASE_REG_GPI_INT_PA + REG_ID_59 + (i << 2));
    }

    pr_debug("sgs_gpi_suspend\n\n");
    return 0;
}

static void sgs_gpi_resume(void)
{
    unsigned int i, num;

    num = (GPI_FIQ_NUM + 15) >> 4;
    for (i = 0; i < num; i++)
    {
        SETREG16(BASE_REG_GPI_INT_PA + REG_ID_0C + (i << 2), 0xFFFF);
        OUTREG16(BASE_REG_GPI_INT_PA + REG_ID_12 + (i << 2), sgs_gpi_data.gpi_polarity[i]);
        OUTREG16(BASE_REG_GPI_INT_PA + REG_ID_45 + (i << 2), sgs_gpi_data.gpi_edge[i]);
        OUTREG16(BASE_REG_GPI_INT_PA + REG_ID_00 + (i << 2), sgs_gpi_data.gpi_mask[i]);
    }

    num = (GPI_GPIC_NUM + 15) >> 4;
    for (i = 0; i < num; i++)
    {
        SETREG16(BASE_REG_GPI_INT_PA + REG_ID_5B + (i << 2), 0xFFFF);
        OUTREG16(BASE_REG_GPI_INT_PA + REG_ID_5C + (i << 2), sgs_gpi_data.gpic_polarity[i]);
        OUTREG16(BASE_REG_GPI_INT_PA + REG_ID_59 + (i << 2), sgs_gpi_data.gpic_mask[i]);
    }

    pr_debug("sgs_gpi_resume\n\n");
}

struct syscore_ops sgs_gpi_syscore_ops = {
    .suspend = sgs_gpi_suspend,
    .resume  = sgs_gpi_resume,
};
#endif

static int __init sgs_gpi_init(struct device_node *np, struct device_node *interrupt_parent)
{
    int                    parent_gpi_virtirq = 0;
    struct irq_domain *    parent_domain;
    struct of_phandle_args irq_handle = {0};

    if (!interrupt_parent)
    {
        pr_err("%s: %s no parent\n", __func__, np->name);
        return -ENODEV;
    }

    pr_err("%s: np->name=%s, parent=%s\n", __func__, np->name, interrupt_parent->name);

    parent_domain = irq_find_host(interrupt_parent);
    if (!parent_domain)
    {
        pr_err("%s: %s unable to obtain parent domain\n", __func__, np->name);
        return -ENXIO;
    }

    sgs_gpi_data.domain =
        irq_domain_add_hierarchy(parent_domain, 0, GPI_FIQ_NUM + GPI_GPIC_NUM, np, &sgs_gpi_irq_domain_ops, NULL);

    if (!sgs_gpi_data.domain)
    {
        pr_err("%s: %s allocat domain fail\n", __func__, np->name);
        return -ENOMEM;
    }

    if (of_irq_parse_one(np, 0, &irq_handle))
    {
        pr_err("%s: %s of_irq_parse_one fail\n", __func__, np->name);
        return -EINVAL;
    }
    sgs_gpi_data.parent_gpi_hwirq = irq_handle.args[1];

    parent_gpi_virtirq = irq_create_of_mapping(&irq_handle);

    if (!parent_gpi_virtirq)
    {
        pr_err("Get irq err from DTS\n");
        return -EPROBE_DEFER;
    }
    sgs_gpi_data.parent_gpi_virq = parent_gpi_virtirq;

    irq_set_chained_handler_and_data(parent_gpi_virtirq, sgs_gpi_handle_irq, sgs_gpi_data.domain);
#ifdef CONFIG_PM_SLEEP
    register_syscore_ops(&sgs_gpi_syscore_ops);
#endif
    return 0;
}

IRQCHIP_DECLARE(sgs_gpi_intc, "sgs,gpi-intc", sgs_gpi_init);
