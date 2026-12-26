/*
 * drv_riscv_virtio.c - Sgs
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
/*
 * drv_riscv_virtio.c
 */

#include <linux/clk.h>
#include <linux/err.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/notifier.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_device.h>
#include <linux/of_irq.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include "rpmsg_lite.h"
#include "rpmsg_ns.h"
#include "rpmsg_lite_dev.h"
#include <linux/arm-smccc.h>
#include <linux/smp.h>
#include <linux/delay.h>
#include <linux/version.h>
#include <linux/kthread.h>

#include "ms_platform.h"
#include "registers.h"
#include "drv_dualos.h"
#include "rpmsg_dualos.h"
#include "cam_inter_os.h"
#include "irqs.h"
#include "drv_riscv.h"

#define RTOS_BUF_SIZE 0x001C0000

typedef struct
{
    unsigned int arg0_l;
    unsigned int arg0_h;
    unsigned int arg1_l;
    unsigned int arg1_h;
    unsigned int arg2_l;
    unsigned int arg2_h;
    unsigned int arg3_l;
    unsigned int arg3_h;
    unsigned int ret_l;
    unsigned int ret_h;
} interos_call_mbox_args_t;

struct sgs_riscv_virtio_vproc
{
    char *       rproc_name;
    struct mutex lock;
    int          vdev_nums;
#define MAX_VDEV_NUMS 1
    struct sgs_virdev ivdev[MAX_VDEV_NUMS];
    bool              active;
};

struct sgs_riscv_virtio_mbox
{
    struct blocking_notifier_head notifier;
};

static struct sgs_riscv_virtio_mbox rpmsg_mbox;

static struct sgs_riscv_virtio_vproc sgs_riscv_virtio_vproc;

static u32 in_idx, out_idx;

/*
 * For now, allocate 256 buffers of 512 bytes for each side. each buffer
 * will then have 16B for the msg header and 496B for the payload.
 * This will require a total space of 256KB for the buffers themselves, and
 * 3 pages for every vring (the size of the vring depends on the number of
 * buffers it supports).
 */
#define RPMSG_NUM_BUFS   (512)
#define RPMSG_BUF_SIZE   (512)
#define RPMSG_BUFS_SPACE (RPMSG_NUM_BUFS * RPMSG_BUF_SIZE)

/*
 * The alignment between the consumer and producer parts of the vring.
 * Note: this is part of the "wire" protocol. If you change this, you need
 * to update your BIOS image as well
 */
#define RPMSG_VRING_ALIGN (4096)

/* With 256 buffers, our vring will occupy 3 pages */
#define RPMSG_RING_SIZE ((DIV_ROUND_UP(vring_size(RPMSG_NUM_BUFS / 2, RPMSG_VRING_ALIGN), PAGE_SIZE)) * PAGE_SIZE)

#define to_sgs_virdev(vd)    container_of(vd, struct sgs_virdev, vdev)
#define to_sgs_rpdev(vd, id) container_of(vd, struct sgs_riscv_virtio_vproc, ivdev[id])

irqreturn_t sgs_riscv_virtio_isr(int irq, void *param)
{
    struct sgs_riscv_virtio_vproc *vproc = &sgs_riscv_virtio_vproc;

    /*
     * Clear the BIT0 of specific mailbox register to tell remote side that
     * this interrupt had triggered the local isr.
     */
    CLRREG16(GET_REG_ADDR(BASE_REG_MAILBOX_PA, 0x12), BIT0);

    ++in_idx;
    dsb(sy);
    wake_up_all(&vproc->ivdev[0].wq);
    return IRQ_HANDLED;
}

#define RISCV_VIRTIO_WAIT_TIMEOUT 1000000 // 1s

static struct mutex sgs_riscv_virtio_notify_mutex;
static int          sgs_riscv_virtio_notify_mutex_inited = 0;

static void sgs_riscv_reset_notify_state(void)
{
    CLRREG16(GET_REG_ADDR(BASE_REG_PM_INTR_CTRL_PA, 0x05), BIT7);
    SETREG16(GET_REG_ADDR(BASE_REG_PM_INTR_CTRL_PA, 0x0D), BIT7);
    SETREG16(GET_REG_ADDR(BASE_REG_PM_INTR_CTRL_PA, 0x05), BIT7);
}

/* kick the remote processor, and let it know which virtqueue to poke at */
static bool sgs_riscv_virtio_notify(struct virtqueue *vq)
{
    u32 timeout = 0;

    mutex_lock(&sgs_riscv_virtio_notify_mutex);
    // wait for remote side to clear previous interrupt state
    while ((INREG16(GET_REG_ADDR(BASE_REG_PM_INTR_CTRL_PA, 0x05)) & BIT7)
           || (INREG16(GET_REG_ADDR(BASE_REG_PM_INTR_CTRL_PA, 0x0D)) & BIT7))
    {
        udelay(1);
        timeout++;
        if (timeout > RISCV_VIRTIO_WAIT_TIMEOUT)
        {
            pr_warn("wait remote clear previous interrupt timeout\n");
            goto out;
        }
    }
    // clear HST1(CA35) to HST0(RISCV) register
    OUTREG32(GET_REG_ADDR(BASE_REG_PM_INTR_CPUINT_PA, 0x01), 0x0);
    // set the BIT0 of specific mailbox register for synchronization
    SETREG16(GET_REG_ADDR(BASE_REG_MAILBOX_PA, 0x11), BIT0);
    // set HST1 to HST0 register
    OUTREG32(GET_REG_ADDR(BASE_REG_PM_INTR_CPUINT_PA, 0x01), 0x1);
    // read a register to ensure that the previous write command was compeleted
    INREG16(BASE_REG_MAILBOX_PA);
    /*
     * Wait for the BIT0 of specific mailbox register to be cleared, which means that
     * this interrupt had triggered the isr of remote side.
     */
    timeout = 0;
    while (INREG16(GET_REG_ADDR(BASE_REG_MAILBOX_PA, 0x11)) & BIT0)
    {
        udelay(1);
        timeout++;
        if (timeout > RISCV_VIRTIO_WAIT_TIMEOUT)
        {
            pr_warn("wait remote clear interrupt timeout\n");
            goto out;
        }
    }

out:
    mutex_unlock(&sgs_riscv_virtio_notify_mutex);
    return true;
}

static int sgs_riscv_virtio_callback(struct notifier_block *this, unsigned long index, void *data)
{
    env_isr(RL_GET_BASE_VQ_ID((int)index));
    env_isr(RL_GET_BASE_VQ_ID((int)index) + 1);

    return NOTIFY_DONE;
}

static int sgs_riscv_virtio_register_nb(struct notifier_block *nb)
{
    if (nb == NULL)
        return -EINVAL;

    blocking_notifier_chain_register(&(rpmsg_mbox.notifier), nb);

    return 0;
}

static int sgs_riscv_virtio_unregister_nb(struct notifier_block *nb)
{
    if (nb == NULL)
        return -EINVAL;

    blocking_notifier_chain_unregister(&(rpmsg_mbox.notifier), nb);

    return 0;
}

u64 get_frame_buff_pa(void)
{
    return drv_riscv_get_ram_base() + RTOS_BUF_SIZE;
}

static void *sgs_riscv_virtio_alloc_buffer(void *vdev, size_t size)
{
    void *bufs_va;
    u64   bufs_pa;

    bufs_pa = get_frame_buff_pa();
    bufs_va = ioremap_wc(bufs_pa, size);

    if (!bufs_va)
    {
        return NULL;
    }

    memset(bufs_va, 0, size);

    pr_info("alloc buffers: va 0x%px, pa 0x%llx, size=0x%zx\n", bufs_va, bufs_pa, size);
    return bufs_va;
}

#define SHARE_SIZE (0x6000)
static u64 sgs_riscv_virtio_share_area;

static int rpmsg_irq_handler(void *arg)
{
    u32                            idx;
    struct sgs_riscv_virtio_vproc *vproc = (struct sgs_riscv_virtio_vproc *)arg;

    DEFINE_WAIT(wait);
    while (1)
    {
        if (kthread_should_stop())
            break;

        prepare_to_wait(&vproc->ivdev[0].wq, &wait, TASK_UNINTERRUPTIBLE);
        idx = in_idx;
        if (idx == out_idx)
            schedule_timeout(60 * HZ);
        finish_wait(&vproc->ivdev[0].wq, &wait);

        while (out_idx != idx)
        {
            blocking_notifier_call_chain(&(rpmsg_mbox.notifier), vproc->ivdev[0].rpmsg_lite_link_id, NULL);
            out_idx++;
        }
    }
    return 0;
}

static void virtqueue_notify(struct virtqueue *vq)
{
    sgs_riscv_virtio_notify(vq);
}

void sgs_riscv_irq_disable(void)
{
    disable_irq(sgs_riscv_virtio_vproc.ivdev[0].virq_num);
}

void sgs_riscv_irq_enable(void)
{
    enable_irq(sgs_riscv_virtio_vproc.ivdev[0].virq_num);
}

int sgs_riscv_register_virtio(struct platform_device *pdev)
{
    struct sgs_riscv_virtio_vproc *rpdev;
    struct device_node *           intr_node;
    struct irq_domain *            intr_domain;
    struct irq_fwspec              fwspec;
    unsigned int                   virq_num;
    int                            ret = 0;

    BLOCKING_INIT_NOTIFIER_HEAD(&(rpmsg_mbox.notifier));

    rpdev = &sgs_riscv_virtio_vproc;
    if (rpdev->active)
    {
        pr_err("%s: virtio is active already!\n", __FUNCTION__);
        return 0;
    }

    intr_node   = of_find_compatible_node(NULL, NULL, "sgs,main-intc");
    intr_domain = irq_find_host(intr_node);
    if (!intr_domain)
        return -ENXIO;

    fwspec.param_count = 3;
    fwspec.param[0]    = 0; // GIC_SPI
    fwspec.param[1]    = INT_FIQ_HST0_TO_HST1;
    fwspec.param[2]    = IRQ_TYPE_EDGE_RISING;
    fwspec.fwnode      = of_node_to_fwnode(intr_node);
    virq_num           = irq_create_fwspec_mapping(&fwspec);

    rpdev->vdev_nums                   = 1;
    rpdev->ivdev[0].vendor             = (RPMsg_Device_RISCV << 16) | 0x0;
    rpdev->ivdev[0].rpmsg_lite_link_id = 0;
    rpdev->ivdev[0].virq_num           = virq_num;
    init_waitqueue_head(&rpdev->ivdev[0].wq);
    rpdev->ivdev[0].task = kthread_create(rpmsg_irq_handler, rpdev, "rpmsg_irq/%d", 0);
    if (IS_ERR(rpdev->ivdev[0].task))
    {
        pr_err("%s failed to create irq worker for vdev %d:%d, err %ld", __func__, 0, 0, PTR_ERR(rpdev->ivdev[0].task));
        return PTR_ERR(rpdev->ivdev[0].task);
    }
    set_user_nice(rpdev->ivdev[0].task, MIN_NICE);
    wake_up_process(rpdev->ivdev[0].task);

    ret = request_irq(virq_num, sgs_riscv_virtio_isr, IRQF_TRIGGER_RISING | IRQF_SHARED, "rtos-rpmsg", rpdev);
    if (ret)
    {
        kthread_stop(rpdev->ivdev[0].task);
        pr_err("%s: register interrupt %d failed\n", __FUNCTION__, INT_FIQ_HST0_TO_HST1);
        return ret;
    }
    irq_set_affinity_hint(virq_num, cpu_online_mask);

    rpdev->ivdev[0].nb.notifier_call = sgs_riscv_virtio_callback;
    sgs_riscv_virtio_register_nb(&rpdev->ivdev[0].nb);

    rpdev->ivdev[0].frame_buff = sgs_riscv_virtio_alloc_buffer(0, RPMSG_BUFS_SPACE);
    rpdev->ivdev[0].vring_buff = (void *)ioremap_wc(sgs_riscv_virtio_share_area, RL_VRING_OVERHEAD);

    rpdev->ivdev[0].rpmsg_lite_dev =
        rpmsg_lite_master_init(rpdev->ivdev[0].vring_buff, RL_VRING_OVERHEAD, rpdev->ivdev[0].frame_buff,
                               RPMSG_BUFS_SPACE, get_frame_buff_pa(), virtqueue_notify, sgs_riscv_irq_disable,
                               sgs_riscv_irq_enable, rpdev->ivdev[0].rpmsg_lite_link_id, RL_NO_FLAGS);
    if (rpdev->ivdev[0].rpmsg_lite_dev == 0)
    {
        kthread_stop(rpdev->ivdev[0].task);
        irq_set_affinity_hint(virq_num, NULL);
        free_irq(virq_num, rpdev);
        pr_err("%s failed to register rpdev: %d\n", __func__, ret);
        return ret;
    }
    rpdev->ivdev[0].ns_handle = rpmsg_ns_bind(rpdev->ivdev[0].rpmsg_lite_dev, rpmsg_ns_cb, (void *)rpdev->ivdev);
    /*
     * Let the remote device know that Master is ready for
     * communication.
     */
    virtqueue_notify(0);

    rpdev->active = true;
    return ret;
}

int sgs_riscv_unregister_virtio_early(void)
{
    struct sgs_riscv_virtio_vproc *rpdev;
    rpmsg_device_type_t            type;
    int                            dev_id;
    RPMsgDualosRProc_t *           rproc;

    rpdev = &sgs_riscv_virtio_vproc;

    if (!rpdev->active)
        return 0;

    sgs_riscv_virtio_unregister_nb(&rpdev->ivdev[0].nb);

    type   = rpdev->ivdev[0].vendor >> 16;
    dev_id = rpdev->ivdev[0].vendor & 0xffff;

    rproc = RPMsgDualosDestroyRProcPrepare(type, dev_id);
    irq_set_affinity_hint(rpdev->ivdev[0].virq_num, NULL);
    free_irq(rpdev->ivdev[0].virq_num, rpdev);
    kthread_stop(rpdev->ivdev[0].task);
    if (rproc)
        RPMsgDualosDestroyRProc(rproc);

    return 0;
}

int sgs_riscv_unregister_virtio_late(void)
{
    struct sgs_riscv_virtio_vproc *rpdev;
    int                            ept_num;

    rpdev = &sgs_riscv_virtio_vproc;

    if (!rpdev->active)
        return 0;
    rpmsg_ns_unbind(rpdev->ivdev[0].rpmsg_lite_dev, rpdev->ivdev[0].ns_handle);
    ept_num = rpmsg_lite_get_ept_num(rpdev->ivdev[0].rpmsg_lite_dev);
    if (ept_num != 0)
    {
        rpmsg_lite_dump_ept(rpdev->ivdev[0].rpmsg_lite_dev);
        pr_warn("rpmsg_lite deinit, ept num is %d, it should be 0, all ept should be destroyed!!!!\n", ept_num);
        dump_stack();
    }
    rpmsg_lite_deinit(rpdev->ivdev[0].rpmsg_lite_dev);
    iounmap(rpdev->ivdev[0].vring_buff);
    iounmap(rpdev->ivdev[0].frame_buff);

    sgs_riscv_reset_notify_state();
    rpdev->active = false;
    memset(rpdev, 0, sizeof(*rpdev));
    return 0;
}

int sgs_riscv_unregister_virtio(void)
{
    int ret;

    ret = sgs_riscv_unregister_virtio_early();
    if (ret)
        return ret;
    return sgs_riscv_unregister_virtio_late();
}

int sgs_riscv_virtio_wait_alive(u32 msec)
{
    interos_call_mbox_args_t *ptr_mbox_args;
    u32                       marker;
    u32                       timeout = 0;

    ptr_mbox_args = (interos_call_mbox_args_t *)(BASE_REG_MAILBOX_PA + BK_REG(0x60) + IO_OFFSET);

    do
    {
        marker = (ptr_mbox_args->arg0_h << 16) + ptr_mbox_args->arg0_l;
        if (marker == ('L' << 24 | 'I' << 16 | 'V' << 8 | 'E'))
        {
            return 1;
        }

        msleep(10);
        timeout += 10;
    } while (timeout < msec);

    return 0;
}

int sgs_riscv_virtio_shm_init(void)
{
    interos_call_mbox_args_t *ptr_mbox_args;
    u32                       marker;
    int                       count = 100;

    ptr_mbox_args         = (interos_call_mbox_args_t *)(BASE_REG_MAILBOX_PA + BK_REG(0x60) + IO_OFFSET);
    ptr_mbox_args->arg0_l = 0;
    ptr_mbox_args->arg0_h = 0;
    ptr_mbox_args->ret_l  = 0;
    ptr_mbox_args->ret_h  = 0;

    if (sgs_riscv_virtio_notify_mutex_inited == 0)
    {
        mutex_init(&sgs_riscv_virtio_notify_mutex);
        sgs_riscv_virtio_notify_mutex_inited = 1;
    }

    sgs_riscv_virtio_notify(NULL);

    while (count > 0)
    {
        marker = (ptr_mbox_args->arg0_h << 16) + ptr_mbox_args->arg0_l;
        if (marker == 0xf3f2f1f0)
            break;
        udelay(1000);
        --count;
    }

    if (marker == 0xf3f2f1f0)
    {
        u64 ram_base;

        ram_base = drv_riscv_get_ram_base();
        sgs_riscv_virtio_share_area =
            (u32)((ptr_mbox_args->ret_h << 16) + ptr_mbox_args->ret_l) + (ram_base - 0x10000000);
    }
    else
    {
        pr_err("Failed to get address of rpmsg share area\n");
        return -ENODEV;
    }
    printk(KERN_INFO "address of rpmsg share area:0x%llx,0x%x,%lu\n", sgs_riscv_virtio_share_area,
           (u32)((ptr_mbox_args->ret_h << 16) + ptr_mbox_args->ret_l), RPMSG_RING_SIZE);
    return 0;
}
