/*
 * irq_gpi.c - Sgs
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
#include <linux/delay.h>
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

#include "gpi-irqs.h"
#include "registers.h"
#include "ms_platform.h"
#include "ms_types.h"
#include "gpio.h"

#define CASCADE_NO_IRQ (0xFFFFFFFF)

/*
 * Because GPI_FIQ_NR and GPI_GPIC_NR may be not an integer multiple of 16,
 * we need use (GPI_FIQ_NR + 15) >> 4 and (GPI_GPIC_NR + 15) >> 4 to make
 * sure that there are enough space to store the information of GPI_FIQ and
 * GPI_GPIC.
 */
struct sgs_gpi_intc_priv
{
    u16                gpi_mask[(GPI_FIQ_NR + 15) >> 4];
    u16                gpi_polarity[(GPI_FIQ_NR + 15) >> 4];
    u16                gpi_edge[(GPI_FIQ_NR + 15) >> 4];
    u16                gpic_mask[(GPI_GPIC_NR + 15) >> 4];
    u16                gpic_polarity[(GPI_GPIC_NR + 15) >> 4];
    u32                parent_gpi_hwirq;
    u32                parent_gpi_virq;
    struct irq_domain *domain;
#ifdef CONFIG_SGS_RISCV
    unsigned long *bitmap;
    spinlock_t     bitmap_lock;
#endif
};

static struct sgs_gpi_intc_priv sgs_gpi_intc_priv_data;
static DEFINE_SPINLOCK(sgs_gpi_intc_lock);

#ifdef CONFIG_SGS_RISCV
#define HWSEMAPH_TIMEOUT (1 * 1000 * 1000) // microsecond

// FIXME: using hardcoded reg_sema_0
static inline int sgs_gpi_hwsemaph_lock(void)
{
    int timeout = HWSEMAPH_TIMEOUT;
    int ret     = 0;

    while (1)
    {
        OUTREG16(GET_REG_ADDR(BASE_REG_SEMAPH_PA, 0x0), 0x1);
        if (INREG16(GET_REG_ADDR(BASE_REG_SEMAPH_PA, 0x0)) == 0x1)
            break;

        if (timeout <= 0)
        {
            ret = -1;
            break;
        }

        udelay(1000);
        timeout -= 1000;
    }

    return ret;
}

static inline void sgs_gpi_hwsemaph_unlock(void)
{
    OUTREG16(GET_REG_ADDR(BASE_REG_SEMAPH_PA, 0x0), 0x0);
}

static inline int sgs_gpi_intc_test_bitmap(irq_hw_number_t hwirq)
{
    unsigned long flags;
    int           ret;

    spin_lock_irqsave(&sgs_gpi_intc_priv_data.bitmap_lock, flags);
    ret = test_bit(hwirq, sgs_gpi_intc_priv_data.bitmap);
    spin_unlock_irqrestore(&sgs_gpi_intc_priv_data.bitmap_lock, flags);

    return ret;
}

static inline void sgs_gpi_intc_set_bitmap(irq_hw_number_t hwirq, unsigned n)
{
    unsigned long flags;

    spin_lock_irqsave(&sgs_gpi_intc_priv_data.bitmap_lock, flags);
    bitmap_set(sgs_gpi_intc_priv_data.bitmap, hwirq, n);
    spin_unlock_irqrestore(&sgs_gpi_intc_priv_data.bitmap_lock, flags);
}

static inline void sgs_gpi_intc_clr_bitmap(irq_hw_number_t hwirq, unsigned n)
{
    unsigned long flags;

    spin_lock_irqsave(&sgs_gpi_intc_priv_data.bitmap_lock, flags);
    bitmap_clear(sgs_gpi_intc_priv_data.bitmap, hwirq, n);
    spin_unlock_irqrestore(&sgs_gpi_intc_priv_data.bitmap_lock, flags);
}

void sgs_gpi_intc_mask_arm(void)
{
    unsigned long   flags;
    irq_hw_number_t hwirq;

    spin_lock_irqsave(&sgs_gpi_intc_priv_data.bitmap_lock, flags);
    for (hwirq = GPI_FIQ_START; hwirq < GPI_FIQ_END; hwirq++)
    {
        if (test_bit(hwirq, sgs_gpi_intc_priv_data.bitmap))
        {
            SETREG16_BIT_OP((BASE_REG_GPI_INT_PA + REG_ID_00 + (hwirq / 16) * 4), (1 << (hwirq % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
        }
    }
    spin_unlock_irqrestore(&sgs_gpi_intc_priv_data.bitmap_lock, flags);
}

void sgs_gpi_intc_mask_riscv(void)
{
    unsigned long   flags;
    irq_hw_number_t hwirq;

    spin_lock_irqsave(&sgs_gpi_intc_priv_data.bitmap_lock, flags);
    for (hwirq = GPI_FIQ_START; hwirq < GPI_FIQ_END; hwirq++)
    {
        if (!test_bit(hwirq, sgs_gpi_intc_priv_data.bitmap))
        {
            SETREG16_BIT_OP((BASE_REG_GPI_INT_PA + REG_ID_00 + (hwirq / 16) * 4), (1 << (hwirq % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
        }
    }
    spin_unlock_irqrestore(&sgs_gpi_intc_priv_data.bitmap_lock, flags);
}
#else
static inline int sgs_gpi_hwsemaph_lock(void)
{
    return 0;
}
static inline void sgs_gpi_hwsemaph_unlock(void) {}
static inline int  sgs_gpi_intc_test_bitmap(irq_hw_number_t hwirq)
{
    return 1;
}
static inline void sgs_gpi_intc_set_bitmap(irq_hw_number_t hwirq, unsigned n) {}
static inline void sgs_gpi_intc_clr_bitmap(irq_hw_number_t hwirq, unsigned n) {}

inline void sgs_gpi_intc_mask_arm(void) {}
inline void sgs_gpi_intc_mask_riscv(void) {}
#endif

static void sgs_gpi_intc_ack(struct irq_data *data)
{
    u16 sgs_gpi_fiq;

    sgs_gpi_fiq = data->hwirq;

    pr_debug("[%s] hw:%d\n", __FUNCTION__, sgs_gpi_fiq);

    if (sgs_gpi_fiq >= 0 && sgs_gpi_fiq < GPI_GPIC_END)
    {
        if (sgs_gpi_fiq < GPI_FIQ_END)
        {
            SETREG16_BIT_OP((BASE_REG_GPI_INT_PA + REG_ID_20 + (sgs_gpi_fiq / 16) * 4), (1 << (sgs_gpi_fiq % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
        }
        else
        {
            SETREG16_BIT_OP((BASE_REG_GPI_INT2_PA + REG_ID_7A + ((sgs_gpi_fiq - GPI_GPIC_START) / 16) * 4),
                            (1 << ((sgs_gpi_fiq - GPI_GPIC_START) % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
        }
    }
    else
    {
        pr_err("[%s] Unknown hwirq %lu\n", __FUNCTION__, data->hwirq);
        return;
    }
}

static void sgs_gpi_intc_eoi(struct irq_data *data)
{
    u16 sgs_gpi_fiq;

    sgs_gpi_fiq = data->hwirq;

    pr_debug("[%s] hw:%d\n", __FUNCTION__, sgs_gpi_fiq);

    if (sgs_gpi_fiq >= 0 && sgs_gpi_fiq < GPI_GPIC_END)
    {
        if (sgs_gpi_fiq < GPI_FIQ_END)
        {
            SETREG16_BIT_OP((BASE_REG_GPI_INT_PA + REG_ID_20 + (sgs_gpi_fiq / 16) * 4), (1 << (sgs_gpi_fiq % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
        }
        else
        {
            SETREG16_BIT_OP((BASE_REG_GPI_INT2_PA + REG_ID_7A + ((sgs_gpi_fiq - GPI_GPIC_START) / 16) * 4),
                            (1 << ((sgs_gpi_fiq - GPI_GPIC_START) % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
        }
    }
    else
    {
        pr_err("[%s] Unknown hwirq %lu\n", __FUNCTION__, data->hwirq);
        return;
    }
}

static void sgs_gpi_intc_mask(struct irq_data *data)
{
    u16 sgs_gpi_fiq;
    int ret;

    sgs_gpi_fiq = data->hwirq;

    pr_debug("[%s] hw:%d \n", __FUNCTION__, sgs_gpi_fiq);

    ret = sgs_gpi_hwsemaph_lock();
    if (ret < 0)
        panic("[%s] error %d \n", __FUNCTION__, ret);

    if (sgs_gpi_fiq >= 0 && sgs_gpi_fiq < GPI_GPIC_END)
    {
        if (sgs_gpi_fiq < GPI_FIQ_END)
        {
            SETREG16_BIT_OP((BASE_REG_GPI_INT_PA + REG_ID_00 + (sgs_gpi_fiq / 16) * 4), (1 << (sgs_gpi_fiq % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
        }
        else
        {
            SETREG16_BIT_OP((BASE_REG_GPI_INT2_PA + REG_ID_78 + ((sgs_gpi_fiq - GPI_GPIC_START) / 16) * 4),
                            (1 << ((sgs_gpi_fiq - GPI_GPIC_START) % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
        }
    }
    else
    {
        sgs_gpi_hwsemaph_unlock();
        pr_err("[%s] Unknown hwirq %lu\n", __FUNCTION__, data->hwirq);
        return;
    }
    sgs_gpi_hwsemaph_unlock();
}

static void sgs_gpi_intc_unmask(struct irq_data *data)
{
    u16 sgs_gpi_fiq;
    int ret;

    sgs_gpi_fiq = data->hwirq;

    pr_debug("[%s] hw:%d \n", __FUNCTION__, sgs_gpi_fiq);

    ret = sgs_gpi_hwsemaph_lock();
    if (ret < 0)
        panic("[%s] error %d \n", __FUNCTION__, ret);

    sgs_gpi_intc_ack(data);

    if (sgs_gpi_fiq >= 0 && sgs_gpi_fiq < GPI_GPIC_END)
    {
        if (sgs_gpi_fiq < GPI_FIQ_END)
        {
            CLRREG16_BIT_OP((BASE_REG_GPI_INT_PA + REG_ID_00 + (sgs_gpi_fiq / 16) * 4), (1 << (sgs_gpi_fiq % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
        }
        else
        {
            CLRREG16_BIT_OP((BASE_REG_GPI_INT2_PA + REG_ID_78 + ((sgs_gpi_fiq - GPI_GPIC_START) / 16) * 4),
                            (1 << ((sgs_gpi_fiq - GPI_GPIC_START) % 16)));
            INREG16(BASE_REG_MAILBOX_PA); // read a register to ensure the previous write command was compeleted
        }
    }
    else
    {
        sgs_gpi_hwsemaph_unlock();
        pr_err("[%s] Unknown hwirq %lu\n", __FUNCTION__, data->hwirq);
        return;
    }
    sgs_gpi_hwsemaph_unlock();
}

static int sgs_gpi_intc_set_type(struct irq_data *data, unsigned int type)
{
    u16 sgs_gpi_fiq;
    int ret;

    pr_debug("[%s:%d] type:0x%08x\n", __FUNCTION__, __LINE__, type);

    sgs_gpi_fiq = data->hwirq;

    ret = sgs_gpi_hwsemaph_lock();
    if (ret < 0)
        panic("[%s] error %d \n", __FUNCTION__, ret);

    if (sgs_gpi_fiq >= 0 && sgs_gpi_fiq < GPI_GPIC_END)
    {
        switch (type)
        {
            case IRQ_TYPE_EDGE_FALLING:
                if (sgs_gpi_fiq < GPI_FIQ_END)
                {
                    SETREG16_BIT_OP((BASE_REG_GPI_INT_PA + REG_ID_30 + (sgs_gpi_fiq / 16) * 4),
                                    (1 << (sgs_gpi_fiq % 16)));
                    CLRREG16_BIT_OP((BASE_REG_GPI_INT_PA + REG_ID_40 + (sgs_gpi_fiq / 16) * 4),
                                    (1 << (sgs_gpi_fiq % 16)));
                    CLRREG16_BIT_OP((BASE_REG_GPI_INT2_PA + REG_ID_20 + (sgs_gpi_fiq / 16) * 4),
                                    (1 << (sgs_gpi_fiq % 16)));
                }
                else
                {
                    SETREG16_BIT_OP((BASE_REG_GPI_INT2_PA + REG_ID_7B + ((sgs_gpi_fiq - GPI_GPIC_START) / 16) * 4),
                                    (1 << ((sgs_gpi_fiq - GPI_GPIC_START) % 16)));
                }
                break;
            case IRQ_TYPE_EDGE_RISING:
                if (sgs_gpi_fiq < GPI_FIQ_END)
                {
                    CLRREG16_BIT_OP((BASE_REG_GPI_INT_PA + REG_ID_30 + (sgs_gpi_fiq / 16) * 4),
                                    (1 << (sgs_gpi_fiq % 16)));
                    CLRREG16_BIT_OP((BASE_REG_GPI_INT_PA + REG_ID_40 + (sgs_gpi_fiq / 16) * 4),
                                    (1 << (sgs_gpi_fiq % 16)));
                    CLRREG16_BIT_OP((BASE_REG_GPI_INT2_PA + REG_ID_20 + (sgs_gpi_fiq / 16) * 4),
                                    (1 << (sgs_gpi_fiq % 16)));
                }
                else
                {
                    CLRREG16_BIT_OP((BASE_REG_GPI_INT2_PA + REG_ID_7B + ((sgs_gpi_fiq - GPI_GPIC_START) / 16) * 4),
                                    (1 << ((sgs_gpi_fiq - GPI_GPIC_START) % 16)));
                }
                break;
            case IRQ_TYPE_EDGE_BOTH:
                if (sgs_gpi_fiq < GPI_FIQ_END)
                {
                    SETREG16_BIT_OP((BASE_REG_GPI_INT_PA + REG_ID_40 + (sgs_gpi_fiq / 16) * 4),
                                    (1 << (sgs_gpi_fiq % 16)));
                    CLRREG16_BIT_OP((BASE_REG_GPI_INT2_PA + REG_ID_20 + (sgs_gpi_fiq / 16) * 4),
                                    (1 << (sgs_gpi_fiq % 16)));
                }
                else
                {
                    goto error;
                }
                break;
            case IRQ_TYPE_LEVEL_LOW:
                if (sgs_gpi_fiq < GPI_FIQ_END)
                {
                    SETREG16_BIT_OP((BASE_REG_GPI_INT_PA + REG_ID_30 + (sgs_gpi_fiq / 16) * 4),
                                    (1 << (sgs_gpi_fiq % 16)));
                    SETREG16_BIT_OP((BASE_REG_GPI_INT2_PA + REG_ID_20 + (sgs_gpi_fiq / 16) * 4),
                                    (1 << (sgs_gpi_fiq % 16)));
                }
                else
                {
                    goto error;
                }
                break;
            case IRQ_TYPE_LEVEL_HIGH:
                if (sgs_gpi_fiq < GPI_FIQ_END)
                {
                    CLRREG16_BIT_OP((BASE_REG_GPI_INT_PA + REG_ID_30 + (sgs_gpi_fiq / 16) * 4),
                                    (1 << (sgs_gpi_fiq % 16)));
                    SETREG16_BIT_OP((BASE_REG_GPI_INT2_PA + REG_ID_20 + (sgs_gpi_fiq / 16) * 4),
                                    (1 << (sgs_gpi_fiq % 16)));
                }
                else
                {
                    goto error;
                }
                break;
            default:
                goto error;
        }
    }
    else
    {
        pr_err("[%s] Unknown hwirq %lu\n", __FUNCTION__, data->hwirq);
        goto error;
    }

    sgs_gpi_hwsemaph_unlock();
    return 0;

error:
    sgs_gpi_hwsemaph_unlock();
    return -EINVAL;
}

/*
 * For Linux 5.10, GPI_INTC don't support hardware retrigger method. We need implement
 * the irq_retrigger interface and return failure to the caller to trigger software
 * retrigger method.
 */
static int sgs_gpi_intc_retrigger(struct irq_data *data)
{
    // for irq_retrigger, 0:fail, 1:success
    return 0;
}

struct irq_chip sgs_gpi_intc_chip = {
    .name          = "SGS_GPI_INTC",
    .irq_ack       = sgs_gpi_intc_ack,
    .irq_eoi       = sgs_gpi_intc_eoi,
    .irq_mask      = sgs_gpi_intc_mask,
    .irq_unmask    = sgs_gpi_intc_unmask,
    .irq_set_type  = sgs_gpi_intc_set_type,
    .irq_retrigger = sgs_gpi_intc_retrigger,
};

static void sgs_gpi_intc_handle_irq(struct irq_desc *desc)
{
    unsigned int     i, j;
    unsigned int     cascade_irq = CASCADE_NO_IRQ;
    struct irq_chip *chip        = irq_desc_get_chip(desc);
    unsigned int     virq        = desc->irq_data.irq;
    unsigned int     final_status;

    spin_lock(&sgs_gpi_intc_lock);
    for (i = GPI_FIQ_START; i < GPI_FIQ_END; i += 16)
    {
        final_status = INREG16(BASE_REG_GPI_INT_PA + REG_ID_50 + (i / 16) * 4);
        if (final_status)
        {
            j = 0;
            while (!((final_status >> j) & 0x1))
            {
                j++;
            }
            j += i;

            if (sgs_gpi_intc_test_bitmap(j))
            {
                cascade_irq = j;
                spin_unlock(&sgs_gpi_intc_lock);
                goto handle_int;
            }
        }
    }

    final_status = INREG16(BASE_REG_GPI_INT2_PA + REG_ID_7C) & 0x3;
    if (final_status)
    {
        cascade_irq = 0;
        while (!((final_status >> cascade_irq) & 0x1))
        {
            cascade_irq++;
        }
        cascade_irq += GPI_GPIC_START;
        spin_unlock(&sgs_gpi_intc_lock);
        goto handle_int;
    }
    spin_unlock(&sgs_gpi_intc_lock);

    if (CASCADE_NO_IRQ == cascade_irq)
    {
#ifdef CONFIG_SGS_RISCV
        goto err;
#else
        pr_err("[%s:%d] error final_status:%d 0x%04X virq:%d\n", __FUNCTION__, __LINE__, cascade_irq, final_status,
               virq);
        dump_stack();
        goto err;
#endif
    }

handle_int:
    virq = irq_find_mapping(sgs_gpi_intc_priv_data.domain, cascade_irq);
    if (!virq)
    {
        pr_err("[%s] err %d cascade_irq:%d\n", __FUNCTION__, __LINE__, cascade_irq);
        dump_stack();
        goto err;
    }

    pr_debug("[%s:%d] final_status:%d 0x%04X virq:%d\n", __FUNCTION__, __LINE__, cascade_irq, final_status, virq);

    chained_irq_enter(chip, desc);
    generic_handle_irq(virq);
    chained_irq_exit(chip, desc);
    return;

err:
    chained_irq_enter(chip, desc);
    chained_irq_exit(chip, desc);
    return;
}

static int sgs_gpi_intc_domain_translate(struct irq_domain *domain, struct irq_fwspec *fwspec, unsigned long *hwirq,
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

static int sgs_gpi_intc_domain_alloc(struct irq_domain *domain, unsigned int virq, unsigned int nr_irqs, void *data)
{
    unsigned int       i;
    irq_hw_number_t    hwirq;
    struct irq_fwspec *fwspec = data;

    if (fwspec->param_count != 1)
        return -EINVAL;

    hwirq = fwspec->param[0];

    sgs_gpi_intc_set_bitmap(hwirq, nr_irqs);
    for (i = 0; i < nr_irqs; i++)
    {
        irq_domain_set_info(domain, virq + i, hwirq + i, &sgs_gpi_intc_chip, NULL, handle_edge_irq, NULL, NULL);
        pr_debug("[%s] hw:%d -> v:%d\n", __FUNCTION__, (unsigned int)hwirq + i, virq + i);
        /*
         * GPIOs don't have an equivalent interrupt in the parent
         * controller (sgs_main_intc), so its interrupt hierarchy
         * stops at the gpi level
         */
        if (domain->parent)
            irq_domain_disconnect_hierarchy(domain->parent, virq + i);
    }

    return 0;
}

static void sgs_gpi_intc_domain_free(struct irq_domain *domain, unsigned int virq, unsigned int nr_irqs)
{
    unsigned int i;

    for (i = 0; i < nr_irqs; i++)
    {
        struct irq_data *data = irq_domain_get_irq_data(domain, virq + i);
        irq_domain_reset_irq_data(data);
        sgs_gpi_intc_clr_bitmap(data->hwirq, 1);
    }
}

struct irq_domain_ops sgs_gpi_intc_domain_ops = {
    .translate = sgs_gpi_intc_domain_translate,
    .alloc     = sgs_gpi_intc_domain_alloc,
    .free      = sgs_gpi_intc_domain_free,
};

#ifdef CONFIG_PM_SLEEP
static int sgs_gpi_intc_suspend(void)
{
    unsigned int i, num;

    num = (GPI_FIQ_NR + 15) >> 4;
    for (i = 0; i < num; i++)
    {
        sgs_gpi_intc_priv_data.gpi_mask[i]     = INREG16(BASE_REG_GPI_INT_PA + REG_ID_00 + (i << 2));
        sgs_gpi_intc_priv_data.gpi_polarity[i] = INREG16(BASE_REG_GPI_INT_PA + REG_ID_30 + (i << 2));
        sgs_gpi_intc_priv_data.gpi_edge[i]     = INREG16(BASE_REG_GPI_INT_PA + REG_ID_40 + (i << 2));
    }

    num = (GPI_GPIC_NR + 15) >> 4;
    for (i = 0; i < num; i++)
    {
        sgs_gpi_intc_priv_data.gpic_mask[i]     = INREG16(BASE_REG_GPI_INT2_PA + REG_ID_78 + (i << 2));
        sgs_gpi_intc_priv_data.gpic_polarity[i] = INREG16(BASE_REG_GPI_INT2_PA + REG_ID_7B + (i << 2));
    }

    pr_debug("sgs_gpi_intc_suspend\n\n");

    return 0;
}

static void sgs_gpi_intc_resume(void)
{
    unsigned int i, num;

    num = (GPI_FIQ_NR + 15) >> 4;
    for (i = 0; i < num; i++)
    {
        OUTREG16(BASE_REG_GPI_INT_PA + REG_ID_20 + (i << 2), 0xFFFF);
        OUTREG16(BASE_REG_GPI_INT_PA + REG_ID_00 + (i << 2), sgs_gpi_intc_priv_data.gpi_mask[i]);
        OUTREG16(BASE_REG_GPI_INT_PA + REG_ID_30 + (i << 2), sgs_gpi_intc_priv_data.gpi_polarity[i]);
        OUTREG16(BASE_REG_GPI_INT_PA + REG_ID_40 + (i << 2), sgs_gpi_intc_priv_data.gpi_edge[i]);
    }

    num = (GPI_GPIC_NR + 15) >> 4;
    for (i = 0; i < num; i++)
    {
        OUTREG16(BASE_REG_GPI_INT2_PA + REG_ID_7A + (i << 2), 0xFFFF);
        OUTREG16(BASE_REG_GPI_INT2_PA + REG_ID_78 + (i << 2), sgs_gpi_intc_priv_data.gpic_mask[i]);
        OUTREG16(BASE_REG_GPI_INT2_PA + REG_ID_7B + (i << 2), sgs_gpi_intc_priv_data.gpic_polarity[i]);
    }

    pr_debug("sgs_gpi_intc_resume\n\n");
}

struct syscore_ops sgs_gpi_intc_syscore_ops = {
    .suspend = sgs_gpi_intc_suspend,
    .resume  = sgs_gpi_intc_resume,
};
#endif

static int __init sgs_gpi_intc_init(struct device_node *np, struct device_node *interrupt_parent)
{
    int                    parent_gpi_virtirq = 0;
    struct irq_domain *    parent_domain;
    struct of_phandle_args irq_handle = {0};

    if (!interrupt_parent)
    {
        pr_err("%s: %s no parent\n", __FUNCTION__, np->name);
        return -ENODEV;
    }

    pr_err("%s: np->name=%s, parent=%s\n", __FUNCTION__, np->name, interrupt_parent->name);

#ifdef CONFIG_SGS_RISCV
    sgs_gpi_intc_priv_data.bitmap = kzalloc(BITS_TO_LONGS(GPIO_NR) * sizeof(long), GFP_KERNEL);
    if (!sgs_gpi_intc_priv_data.bitmap)
    {
        pr_err("%s: %s failed to allocate mem for bitmap\n", __FUNCTION__, np->name);
        return -ENOMEM;
    }
    spin_lock_init(&sgs_gpi_intc_priv_data.bitmap_lock);
#endif

    parent_domain = irq_find_host(interrupt_parent);
    if (!parent_domain)
    {
        pr_err("%s: %s unable to obtain parent domain\n", __FUNCTION__, np->name);
        return -ENXIO;
    }

    sgs_gpi_intc_priv_data.domain =
        irq_domain_add_hierarchy(parent_domain, 0, GPI_GPIC_END, np, &sgs_gpi_intc_domain_ops, NULL);

    if (!sgs_gpi_intc_priv_data.domain)
    {
        pr_err("%s: %s allocate domain fail\n", __FUNCTION__, np->name);
        return -ENOMEM;
    }

    if (of_irq_parse_one(np, 0, &irq_handle))
    {
        pr_err("%s: %s of_irq_parse_one fail\n", __func__, np->name);
        return -EINVAL;
    }
    sgs_gpi_intc_priv_data.parent_gpi_hwirq = irq_handle.args[1];

    parent_gpi_virtirq = irq_create_of_mapping(&irq_handle);

    if (!parent_gpi_virtirq)
    {
        pr_err("Get irq err from DTS\n");
        return -EPROBE_DEFER;
    }
    sgs_gpi_intc_priv_data.parent_gpi_virq = parent_gpi_virtirq;

    irq_set_chained_handler_and_data(parent_gpi_virtirq, sgs_gpi_intc_handle_irq, sgs_gpi_intc_priv_data.domain);

#ifdef CONFIG_PM_SLEEP
    register_syscore_ops(&sgs_gpi_intc_syscore_ops);
#endif

    return 0;
}

IRQCHIP_DECLARE(sgs_gpi_intc, "sgs,gpi-intc", sgs_gpi_intc_init);
