/*
 * sgs_lh_rtos_virtio.c- Sgs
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
 * sgs_lh_rtos_virtio.c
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
#include <linux/dma-mapping.h>

#include "ms_platform.h"
#include "registers.h"
#include "drv_dualos.h"
#include "cam_inter_os.h"
#include <asm/smp_plat.h>

#ifdef CONFIG_ARM_GIC_V3
#include <asm/cputype.h>
#include <linux/irqchip/arm-gic-v3.h>
#endif

#include <linux/fs.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>

#define TARGET_BITS_CORE0 (1 << 16)
#define TARGET_BITS_CORE1 (1 << 17)
#define NSATT_BITS_GROUP0 (0 << 15)
#define NSATT_BITS_GROUP1 (1 << 15)
#define SGIINTID_BITS_08  (8)
#define SGIINTID_BITS_09  (9)
#define SGIINTID_BITS_10  (10)
#define SGIINTID_BITS_11  (11)
#define SGIINTID_BITS_15  (15)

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

struct sgs_lh_rtos_virtio_vproc
{
    char *       rproc_name;
    struct mutex lock;
    int          vdev_nums;
#define MAX_VDEV_NUMS 1
    struct sgs_virdev ivdev[MAX_VDEV_NUMS];
};

struct sgs_lh_rtos_virtio_mbox
{
    const char *                  name;
    struct blocking_notifier_head notifier;
};

static struct sgs_lh_rtos_virtio_mbox rpmsg_mbox = {
    .name = "rtos",
};

static struct sgs_lh_rtos_virtio_vproc sgs_lh_rtos_virtio_vprocs[] = {
    {
        .rproc_name = "rtos",
    },
};

static u32 in_idx, out_idx;
#if defined(CONFIG_RPMSG_USE_SGI_TO_REPLACE_SMC_ON_GICV3)
static u32 rtos_core_id = 0;
#endif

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
#define to_sgs_rpdev(vd, id) container_of(vd, struct sgs_lh_rtos_virtio_vproc, ivdev[id])

extern void recode_timestamp(int mark, const char *name);

static unsigned long sgs_lh_rtos_virtio_smc(u32 type)
{
    struct arm_smccc_res res;

    arm_smccc_smc(type, 0, 0, 0, 0, 0, 0, 0, &res);
    return res.a0;
}

void sgs_lh_rtos_virtio_reroute_smc(void)
{
    sgs_lh_rtos_virtio_smc(INTEROS_SC_L2R_RPMSG_NOTIFY);
}

void sgs_lh_rtos_virtio_isr(int irq)
{
    struct sgs_lh_rtos_virtio_vproc *vproc = &sgs_lh_rtos_virtio_vprocs[0];

    // printk("sgs_lh_rtos_virtio_isr() get int [%d]\r\n", irq);

    ++in_idx;
    dsb(sy);
    wake_up_all(&vproc->ivdev[0].wq);
}

#ifdef CONFIG_ARM_GIC_V3
#define MPIDR_TO_SGI_AFFINITY(cluster_id, level) \
    (MPIDR_AFFINITY_LEVEL(cluster_id, level) << ICC_SGI1R_AFFINITY_##level##_SHIFT)

static void _arm_gic_reg_write_ICC_SGI1R_u64(u64 val)
{
    asm volatile(" mcrr     p15, 0, %0, %1, c12\n\t" ::"r"((val)&0xFFFFFFFF), "r"((val) >> 32) : "memory", "cc");
}
#else // CONFIG_ARM_GIC_V2
#define GICD_SGIR         0x0F00
#define GICD_BASE         0xF4001000
#define GICD_WRITEL(a, v) (*(volatile unsigned int *)(u32)(GICD_BASE + a) = (v))
#endif

static void sgs_lh_rtos_virtio_send_ipi(int cpu, int int_id)
{
#ifdef CONFIG_ARM_GIC_V3
    u64 cluster_id = 0;
    u16 tgt_list   = ((1 << cpu) & 0xFFFF);
    u64 val        = 0;

    val =
        (MPIDR_TO_SGI_AFFINITY(cluster_id, 3) | MPIDR_TO_SGI_AFFINITY(cluster_id, 2) | int_id << ICC_SGI1R_SGI_ID_SHIFT
         | MPIDR_TO_SGI_AFFINITY(cluster_id, 1) | tgt_list << ICC_SGI1R_TARGET_LIST_SHIFT);

    _arm_gic_reg_write_ICC_SGI1R_u64(val);
#else // CONFIG_ARM_GIC_V2
    GICD_WRITEL(GICD_SGIR, (1 << (cpu + 16)) | (1 << 15) | int_id);
#endif
}

/* kick the remote processor, and let it know which virtqueue to poke at */
static void sgs_lh_rtos_virtio_notify_cpu(int cpu)
{
#if defined(CONFIG_SMP)

#ifdef CONFIG_ARM_GIC_V3
#if defined(CONFIG_RPMSG_USE_SGI_TO_REPLACE_SMC_ON_GICV3)
    sgs_lh_rtos_virtio_send_ipi(cpu, IPI_NR_LINUX_2_RTOS_RPMSG);
#else
    if (cpu == 0x0)
        sgs_lh_rtos_virtio_smc(INTEROS_SC_L2R_RPMSG_NOTIFY);
    else // Linux core0 handle this interrupt and reroute SMC to RTOS
        sgs_lh_rtos_virtio_send_ipi(0x0, IPI_NR_LINUX_2_RTOS_RPMSG);
#endif
#else // CONFIG_ARM_GIC_V2
    if (cpu == 0x0)
        sgs_lh_rtos_virtio_smc(INTEROS_SC_L2R_RPMSG_NOTIFY);
    else // Linux core0 handle this interrupt and reroute SMC to RTOS
        sgs_lh_rtos_virtio_send_ipi(0x0, IPI_NR_LINUX_2_RTOS_RPMSG);
#endif

#elif defined(CONFIG_SGS_AMP)

#ifdef CONFIG_ARM_GIC_V3
    sgs_lh_rtos_virtio_send_ipi(0x1, IPI_NR_LINUX_2_RTOS_RPMSG);
#else // CONFIG_ARM_GIC_V2, Linux send SMC to MON FW (secure mode) and trigger sending SGI to RTOS
    struct arm_smccc_res res;
    arm_smccc_smc(INTEROS_SC_L2R_CALL, TARGET_BITS_CORE1, NSATT_BITS_GROUP0, SGIINTID_BITS_15, 0, 0, 0, 0, &res);
#endif

#else // LH

#ifdef CONFIG_ARM_GIC_V3
#if defined(CONFIG_RPMSG_USE_SGI_TO_REPLACE_SMC_ON_GICV3)
    sgs_lh_rtos_virtio_send_ipi(rtos_core_id, IPI_NR_LINUX_2_RTOS_RPMSG);
#else
    sgs_lh_rtos_virtio_smc(INTEROS_SC_L2R_RPMSG_NOTIFY);
#endif
#else // CONFIG_ARM_GIC_V2
    sgs_lh_rtos_virtio_smc(INTEROS_SC_L2R_RPMSG_NOTIFY);
#endif

#endif
}

static bool sgs_lh_rtos_virtio_notify(struct virtqueue *vq)
{
    static void *notify_lock = 0;
    if (get_rtkinfo() && get_rtkinfo()->has_dead)
        return false;

    if (notify_lock == 0)
        env_create_mutex(&notify_lock, 1);
    env_lock_mutex(notify_lock);
#if defined(CONFIG_SMP)
#if defined(CONFIG_RPMSG_USE_SGI_TO_REPLACE_SMC_ON_GICV3)
    sgs_lh_rtos_virtio_notify_cpu(rtos_core_id);
#else
    int cpu = get_cpu();
    sgs_lh_rtos_virtio_notify_cpu(cpu);
    put_cpu();
#endif
#elif defined(CONFIG_SGS_AMP)
    sgs_lh_rtos_virtio_notify_cpu(1);
#else
    sgs_lh_rtos_virtio_notify_cpu(0);
#endif
    env_unlock_mutex(notify_lock);
    return true;
}

static int sgs_lh_rtos_virtio_callback(struct notifier_block *this, unsigned long index, void *data)
{
    // printk("rpmsg sgs_lh_rtos_virtio_callback in, index=%ld\n", index);
    env_isr(RL_GET_BASE_VQ_ID((int)index));
    env_isr(RL_GET_BASE_VQ_ID((int)index) + 1);

    return NOTIFY_DONE;
}

int sgs_lh_rtos_virtio_register_nb(const char *name, struct notifier_block *nb)
{
    if ((name == NULL) || (nb == NULL))
        return -EINVAL;

    if (!strcmp(rpmsg_mbox.name, name))
        blocking_notifier_chain_register(&(rpmsg_mbox.notifier), nb);
    else
        return -ENOENT;

    return 0;
}

int sgs_lh_rtos_virtio_unregister_nb(const char *name, struct notifier_block *nb)
{
    if ((name == NULL) || (nb == NULL))
        return -EINVAL;

    if (!strcmp(rpmsg_mbox.name, name))
        blocking_notifier_chain_unregister(&(rpmsg_mbox.notifier), nb);
    else
        return -ENOENT;

    return 0;
}

static const struct of_device_id sgs_lh_rtos_virtio_dt_ids[] = {{
                                                                    .compatible = "sgs,sgs-lh-rtos-virtio",
                                                                },
                                                                {/* sentinel */}};
MODULE_DEVICE_TABLE(of, sgs_lh_rtos_virtio_dt_ids);

#define SHARE_SIZE (0x6000)
#ifdef CONFIG_ARM_LPAE
static u64 sgs_lh_rtos_virtio_share_area;
static u64 sgs_lh_rtos_stat;
#else
static u32 sgs_lh_rtos_virtio_share_area;
static u32 sgs_lh_rtos_stat;
#endif
void *get_vring_shmem(struct platform_device *pdev)
{
    struct resource *res;
    void *           ret = 0;

    res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
    if (!res && sgs_lh_rtos_virtio_share_area != 0x0)
    {
        res = request_mem_region(sgs_lh_rtos_virtio_share_area, SHARE_SIZE, "rpmsg");
    }
    if (res)
    {
        ret = resource_size(res) < RPMSG_RING_SIZE * 2 ? 0 : ioremap_wc(res->start, RPMSG_RING_SIZE * 2);
    }
    return ret;
}

static int rpmsg_irq_handler(void *arg)
{
    u32                              idx;
    struct sgs_lh_rtos_virtio_vproc *vproc = (struct sgs_lh_rtos_virtio_vproc *)arg;

    DEFINE_WAIT(wait);
    while (1)
    {
        if (kthread_should_stop())
            break;

        prepare_to_wait(&vproc->ivdev[0].wq, &wait, TASK_UNINTERRUPTIBLE);
        idx = in_idx;
        if (idx == out_idx)
            schedule();
        finish_wait(&vproc->ivdev[0].wq, &wait);

        while (out_idx != idx)
        {
            blocking_notifier_call_chain(&(rpmsg_mbox.notifier), vproc->ivdev[0].rpmsg_lite_link_id, NULL);
            out_idx++;
        }
    }
    return 0;
}

extern const struct vring *virtqueue_get_vring(struct virtqueue *vq);

static int virtio_stat_show(struct seq_file *m, void *v)
{
    struct sgs_lh_rtos_virtio_vproc *rpdev = (struct sgs_lh_rtos_virtio_vproc *)m->private;
    u32                              i, j;
    struct virtqueue *               vq;

    for (i = 0; i < MAX_VDEV_NUMS; i++)
    {
        const struct vring *         vring = NULL;
        struct rpmsg_virtqueue_stat *stat  = rpdev->ivdev[i].stat;

        seq_printf(m, "data buf phy addr: 0x%x\n", (u32)rpdev->ivdev[i].frame_buff);
        seq_printf(m, "total data buf size: %u\n", RPMSG_BUFS_SPACE);
        seq_printf(m, "data buf num: %u\n", RPMSG_NUM_BUFS);

        for (j = 0; j < 2; j++)
        {
            vq    = rpsmg_lite_get_vq(rpdev->ivdev[i].rpmsg_lite_dev, j);
            vring = virtqueue_get_vring(vq);
            seq_printf(m, "master %s virtqueue:\n", vq->vq_name);
            seq_printf(m, "\tvring num: %u\n", vring->num);
            seq_printf(m, "\tmax data buffer: %u\n", stat->vq_stat[j].max_buf);
            seq_printf(m, "\tdata count: %u\n", stat->vq_stat[j].count);
            seq_printf(m, "\tvring index:\n");
            seq_printf(m, "\t\tavail_idx\tlast_avail_idx\tlevel\tlevel_mask\n");
            seq_printf(m, "\t\t%u\t\t%u\t\t%u\t0x%X\n", vring->avail->idx, stat->vq_stat[j].last_avail_idx,
                       stat->vq_stat[j].msg_level, stat->vq_stat[j].msg_level_mask);
            seq_printf(m, "\t\tused_idx\tlast_used_idx\n");
            seq_printf(m, "\t\t%u\t\t%u\n", vring->used->idx, vq->vq_used_cons_idx);
        }
    }

    return 0;
}

static int virtio_stat_open(struct inode *inode, struct file *file)
{
    return single_open(file, virtio_stat_show, PDE_DATA(inode));
}

static const struct proc_ops proc_virtio_stat_operations = {
    .proc_open    = virtio_stat_open,
    .proc_read    = seq_read,
    .proc_lseek   = seq_lseek,
    .proc_release = seq_release,
};

static int virtio_notify_open(struct inode *inode, struct file *file)
{
    return single_open(file, NULL, PDE_DATA(inode));
}

static ssize_t virtio_notify_write(struct file *file, const char __user *buf, size_t len, loff_t *pos)
{
    char code[128] = {0};

    if (len > sizeof(code))
    {
        printk(KERN_ERR "command len is too long!\n");
        return len;
    }

    if (!len)
    {
        return len;
    }

    if (copy_from_user(code, buf, len))
    {
        return -EFAULT;
    }
    code[len - 1] = '\0';

    if (!strncmp(code, "master", 6))
    {
        sgs_lh_rtos_virtio_send_ipi(0, IPI_NR_RTOS_2_LINUX_RPMSG);
    }
    else if (!strncmp(code, "remote", 6))
    {
        sgs_lh_rtos_virtio_send_ipi(rtos_core_id, IPI_NR_LINUX_2_RTOS_RPMSG);
    }
    else
    {
        printk(KERN_ERR "command error!\n");
    }

    return len;
}

static const struct proc_ops proc_notify_operations = {
    .proc_open    = virtio_notify_open,
    .proc_read    = seq_read,
    .proc_write   = virtio_notify_write,
    .proc_lseek   = seq_lseek,
    .proc_release = seq_release,
};

static int set_virtio_stat_proc(struct sgs_lh_rtos_virtio_vproc *rpdev)
{
    struct resource *      res;
    struct proc_dir_entry *base_dir = NULL;

    if (sgs_lh_rtos_stat != 0)
    {
        res = request_mem_region(sgs_lh_rtos_stat,
                                 CAM_OS_ALIGN_UP(sizeof(struct rpmsg_virtqueue_stat), CamOsGetCacheLineSize()),
                                 "virtio stat");
        if (res)
        {
            rpdev->ivdev[0].stat = (struct rpmsg_virtqueue_stat *)ioremap_wc(res->start, resource_size(res));
            base_dir             = proc_mkdir("rpmsg_debug", NULL);
            if (base_dir)
            {
                proc_create_data("virtio", 0444, base_dir, &proc_virtio_stat_operations, rpdev);
            }
        }
        else
        {
            return -ENOMEM;
        }
    }

    if (base_dir)
    {
        proc_create_data("notify", 0444, base_dir, &proc_notify_operations, rpdev);
    }
    return 0;
}

static void virtqueue_notify(struct virtqueue *vq)
{
    sgs_lh_rtos_virtio_notify(vq);
}

void sgs_lh_irq_disable(void) {}

void sgs_lh_irq_enable(void) {}

static int sgs_lh_rtos_virtio_probe(struct platform_device *pdev)
{
    int                 i, j, ret = 0;
    struct device_node *np       = pdev->dev.of_node;
    dma_addr_t          bufs_dma = 0;
    int                 link_id  = 1;
    unsigned long       fram_buff_pa;

    BLOCKING_INIT_NOTIFIER_HEAD(&(rpmsg_mbox.notifier));

    pr_info("RPMSG is ready for cross core communication!\n");

    for (i = 0; i < ARRAY_SIZE(sgs_lh_rtos_virtio_vprocs); i++)
    {
        struct sgs_lh_rtos_virtio_vproc *rpdev = &sgs_lh_rtos_virtio_vprocs[i];

        ret = of_property_read_u32_index(np, "vdev-nums", i, &rpdev->vdev_nums);
        if (ret)
            rpdev->vdev_nums = 1;
        if (rpdev->vdev_nums > MAX_VDEV_NUMS)
        {
            pr_err("vdev-nums exceed the max %d\n", MAX_VDEV_NUMS);
            return -EINVAL;
        }

        if (strcmp(rpdev->rproc_name, "rtos"))
        {
            pr_err("No remote rtos processor.\n");
            return -ENODEV;
        }

        set_virtio_stat_proc(rpdev);

        for (j = 0; j < rpdev->vdev_nums; j++)
        {
            pr_debug("%s rpdev%d vdev%d\n", __func__, i, rpdev->vdev_nums);
            rpdev->ivdev[j].vendor             = (RPMsg_Device_LH_RTOS << 16) | 0x0;
            rpdev->ivdev[j].rpmsg_lite_link_id = link_id++;
            init_waitqueue_head(&rpdev->ivdev[j].wq);
#if defined(CONFIG_SMP) && defined(CONFIG_RPMSG_USE_SGI_TO_REPLACE_SMC_ON_GICV3)
            rpdev->ivdev[j].task = kthread_create_on_cpu(rpmsg_irq_handler, rpdev, 0 /*rtos_core_id*/, "rpmsg_irq/1");
#else
            rpdev->ivdev[j].task = kthread_create(rpmsg_irq_handler, rpdev, "rpmsg_irq/%d", j);
#endif
            if (IS_ERR(rpdev->ivdev[j].task))
            {
                pr_err("%s failed to create irq worker for vdev %d:%d, err %ld", __func__, i, j,
                       PTR_ERR(rpdev->ivdev[j].task));
                return PTR_ERR(rpdev->ivdev[j].task);
            }
            set_user_nice(rpdev->ivdev[j].task, MIN_NICE);
            wake_up_process(rpdev->ivdev[j].task);
            rpdev->ivdev[j].nb.notifier_call = sgs_lh_rtos_virtio_callback;
            sgs_lh_rtos_virtio_register_nb(rpdev->rproc_name, &rpdev->ivdev[j].nb);

            rpdev->ivdev[j].frame_buff = dma_alloc_coherent(pdev->dev.parent, RPMSG_BUFS_SPACE, &bufs_dma, GFP_KERNEL);
            rpdev->ivdev[j].vring_buff = get_vring_shmem(pdev);
            fram_buff_pa               = CamOsMemVirtToPhys(rpdev->ivdev[j].frame_buff);
            printk("rpmsg fram buff=0x%x, vring buff=0x%x, fram buff pa=%lx", (int)rpdev->ivdev[j].frame_buff,
                   (int)rpdev->ivdev[j].vring_buff, fram_buff_pa);
            rpdev->ivdev[j].rpmsg_lite_dev = rpmsg_lite_master_init(
                rpdev->ivdev[j].vring_buff, RL_VRING_OVERHEAD, rpdev->ivdev[j].frame_buff, RPMSG_BUFS_SPACE,
                (unsigned long)fram_buff_pa, virtqueue_notify, sgs_lh_irq_disable, sgs_lh_irq_enable,
                rpdev->ivdev[j].rpmsg_lite_link_id, RL_NO_FLAGS);
            if (rpdev->ivdev[j].rpmsg_lite_dev == 0)
                if (ret)
                {
                    kthread_stop(rpdev->ivdev[j].task);
                    pr_err("%s failed to register rpdev: %d\n", __func__, ret);
                    return ret;
                }

            rpdev->ivdev[j].ns_handle =
                rpmsg_ns_bind(rpdev->ivdev[j].rpmsg_lite_dev, rpmsg_ns_cb, (void *)rpdev->ivdev);
            /*
             * Let the remote device know that Master is ready for
             * communication.
             */
            virtqueue_notify(0);
            pr_info("rpmsg_lite link id: %d finish init!!\n", rpdev->ivdev[j].rpmsg_lite_link_id);
        }
    }
    return ret;
}

static int disable_rtos_virtio = 0;
#if 1
static int __init disable_rtos_virtio_func(char *str)
{
    disable_rtos_virtio = simple_strtol(str, NULL, 10);
    return 0;
}
// early_param("disable_rtos_virtio", disable_rtos_virtio_func);
early_param("disable_rtos", disable_rtos_virtio_func);
#else
module_param(disable_rtos_virtio, int, 0644);
MODULE_PARM_DESC(disable_rtos_virtio, "Disable RTOS IPC");
#endif
static struct platform_driver sgs_lh_rtos_virtio_driver = {
    .driver =
        {
            .owner          = THIS_MODULE,
            .name           = "sgs-lh-rtos-virtio",
            .of_match_table = sgs_lh_rtos_virtio_dt_ids,
        },
    .probe = sgs_lh_rtos_virtio_probe,
};

static int __init sgs_lh_rtos_virtio_init(void)
{
    int ret;

    if (disable_rtos_virtio)
    {
        pr_info("RTOS RPMSG disabled - not registering driver");
        return 0;
    }

    ret = platform_driver_register(&sgs_lh_rtos_virtio_driver);
    if (ret)
        pr_err("Unable to initialize lh-rtos-virtio driver\n");
    else
        pr_info("sgs lh-rtos-virtio driver is registered.\n");

    return ret;
}

static void sgs_lh_rtos_virtio_init_kick_linkup(void)
{
#ifdef CONFIG_ARM_GIC_V3
#if defined(CONFIG_SGS_AMP)
    sgs_lh_rtos_virtio_send_ipi(0x1, IPI_NR_LINUX_2_RTOS_RPMSG);
#else // LH or SMPLH
#if defined(CONFIG_RPMSG_USE_SGI_TO_REPLACE_SMC_ON_GICV3)
    int cpu_idx = 0;
    for (cpu_idx = 0; cpu_idx < CONFIG_NR_CPUS; cpu_idx++)
        sgs_lh_rtos_virtio_send_ipi(cpu_idx, IPI_NR_LINUX_2_RTOS_RPMSG);
#else
// NOP
#endif
#endif
#else // CONFIG_ARM_GIC_V2
#if defined(CONFIG_SGS_AMP)
    struct arm_smccc_res res;
    arm_smccc_smc(INTEROS_SC_L2R_CALL, TARGET_BITS_CORE1, NSATT_BITS_GROUP0, SGIINTID_BITS_15, 0, 0, 0, 0, &res);
#else // LH or SMPLH
    // NOP
#endif
#endif
}

static int __init sgs_lh_rtos_virtio_shm_init_by_ipi(void)
{
    interos_call_mbox_args_t *ptr_mbox_args;
    u32                       marker = 0;
    int                       count;

    ptr_mbox_args         = (interos_call_mbox_args_t *)(BASE_REG_MAILBOX_PA + BK_REG(0x60) + IO_OFFSET);
    ptr_mbox_args->arg0_l = 0;
    ptr_mbox_args->arg0_h = 0;
    ptr_mbox_args->ret_l  = 0;
    ptr_mbox_args->ret_h  = 0;
#if !defined(CONFIG_LINUX_ON_SGS_HYPERVISOR)
    // Send Linux main HW core ID to RTOS
    ptr_mbox_args->arg3_l = cpu_logical_map(0);
#endif
    sgs_lh_rtos_virtio_init_kick_linkup();
#ifdef CONFIG_SGS_PROFILING_TIME
    recode_timestamp(__LINE__, "rpmsg_shm_linkup");
#endif
    printk(KERN_INFO "[virtio] notify rpmsg shm linkup\n");
    for (count = 0; count < 10; count++)
    {
        udelay(10);
        marker = (ptr_mbox_args->arg0_h << 16) + ptr_mbox_args->arg0_l;
        if (marker == 0xf3f2f1f0)
            break;
    }

    count = 10000;
    while (marker != 0xf3f2f1f0 && count > 0)
    {
        marker = (ptr_mbox_args->arg0_h << 16) + ptr_mbox_args->arg0_l;
        if (marker == 0xf3f2f1f0)
            break;
        sgs_lh_rtos_virtio_init_kick_linkup();
        udelay(1000);
        --count;
    }

    if (marker == 0xf3f2f1f0)
    {
#ifdef CONFIG_ARM_LPAE
#ifdef CONFIG_MIU0_AT_1000000000
        sgs_lh_rtos_virtio_share_area = (u64)(u32)((ptr_mbox_args->ret_h << 16) + ptr_mbox_args->ret_l) + 0xFE0000000;
        sgs_lh_rtos_stat              = (u64)(u32)((ptr_mbox_args->arg2_h << 16) + ptr_mbox_args->arg2_l) + 0xFE0000000;
#else
        sgs_lh_rtos_virtio_share_area = (u64)(u32)((ptr_mbox_args->ret_h << 16) + ptr_mbox_args->ret_l);
        sgs_lh_rtos_stat              = (u64)(u32)((ptr_mbox_args->arg2_h << 16) + ptr_mbox_args->arg2_l);
#endif
#else
        sgs_lh_rtos_virtio_share_area = (u32)((ptr_mbox_args->ret_h << 16) + ptr_mbox_args->ret_l);
        sgs_lh_rtos_stat = (u32)((ptr_mbox_args->arg2_h << 16) + ptr_mbox_args->arg2_l);
#endif
#if defined(CONFIG_RPMSG_USE_SGI_TO_REPLACE_SMC_ON_GICV3)
#if defined(CONFIG_LINUX_ON_SGS_HYPERVISOR)
        rtos_core_id = signal_hyp(HYPERCALL_FID_VM_QUERY, HYPERCALL_SUBCMD_VM_QUERY_RTOS_MASTER, 0, 0);
#else
        rtos_core_id                  = (u32)ptr_mbox_args->arg3_l;
#endif
        // printk(KERN_INFO "rtos_core_id = %u\n", rtos_core_id);
#endif
#ifdef CONFIG_SGS_PROFILING_TIME
        recode_timestamp(__LINE__, "rpmsg_shm_init");
#endif
        ptr_mbox_args->arg0_l = 0xffff;
    }
    else
    {
        printk(KERN_ERR "[virtio] failed to get address of rpmsg share area\n");
        disable_rtos_virtio           = 1;
        sgs_lh_rtos_virtio_share_area = 0x0;
        return 0;
    }

#ifdef CONFIG_ARM_LPAE
    printk(KERN_INFO "[virtio] address of rpmsg share area:0x%llx,%lu\n", sgs_lh_rtos_virtio_share_area,
           RPMSG_RING_SIZE);
#else
    printk(KERN_INFO "[virtio] address of rpmsg share area:0x%x,%lu\n", sgs_lh_rtos_virtio_share_area, RPMSG_RING_SIZE);
#endif
    return 0;
}

static int __init sgs_lh_rtos_virtio_shm_init_by_smc(void)
{
#ifdef CONFIG_ARM_LPAE
#ifdef CONFIG_MIU0_AT_1000000000
    sgs_lh_rtos_virtio_share_area = (u64)(u32)sgs_lh_rtos_virtio_smc(INTEROS_SC_L2R_RPMSG_HANDSHAKE) + 0xFE0000000;
#else
    sgs_lh_rtos_virtio_share_area = (u64)(u32)sgs_lh_rtos_virtio_smc(INTEROS_SC_L2R_RPMSG_HANDSHAKE);
#endif
    printk(KERN_INFO "address of rpmsg share area:0x%llx,%lu\n", sgs_lh_rtos_virtio_share_area, RPMSG_RING_SIZE);
#else
    sgs_lh_rtos_virtio_share_area = (u32)sgs_lh_rtos_virtio_smc(INTEROS_SC_L2R_RPMSG_HANDSHAKE);
    printk(KERN_INFO "address of rpmsg share area:0x%x,%lu\n", sgs_lh_rtos_virtio_share_area, RPMSG_RING_SIZE);
#endif
    return 0;
}

/*
 * Use pure_initcall to make sure that it will be called on CPU0.
 */
int __init sgs_lh_rtos_virtio_shm_init(void)
{
    if (disable_rtos_virtio)
    {
        pr_info("RTOS RPMSG disabled - not registering driver");
        return 0;
    }

#ifdef CONFIG_ARM_GIC_V3
#if defined(CONFIG_RPMSG_USE_SGI_TO_REPLACE_SMC_ON_GICV3)
    sgs_lh_rtos_virtio_shm_init_by_ipi();
#else
#if defined(CONFIG_SGS_AMP)
    sgs_lh_rtos_virtio_shm_init_by_ipi();
#else // LH or SMPLH
    sgs_lh_rtos_virtio_shm_init_by_smc();
#endif
#endif
#else // CONFIG_ARM_GIC_V2
#if defined(CONFIG_SGS_AMP)
    sgs_lh_rtos_virtio_shm_init_by_ipi();
#else // LH or SMPLH
    sgs_lh_rtos_virtio_shm_init_by_smc();
#endif
#endif

    return 0;
}
pure_initcall(sgs_lh_rtos_virtio_shm_init);

MODULE_AUTHOR("SGS");
MODULE_DESCRIPTION("SGS lh-rtos virtio device driver");
MODULE_LICENSE("GPL");
subsys_initcall(sgs_lh_rtos_virtio_init);
