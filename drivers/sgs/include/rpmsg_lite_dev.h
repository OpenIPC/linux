/*
 * rpmsg_lite_dev.h - Sgs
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

#ifndef _LINUX_RPMSG_LITE_DEV_H
#define _LINUX_RPMSG_LITE_DEV_H
#include <linux/mod_devicetable.h>
#include <linux/device.h>
#include <linux/poll.h>

#include "rpmsg_lite.h"
#include "rpmsg_ns.h"

#ifdef CONFIG_ARCH_SGS
typedef enum rpmsg_device_type_e
{
    Rpmsg_Device_RC_PORT,
    Rpmsg_Device_EP_PORT,
    Rpmsg_Device_SHM,
    RPMsg_Device_CA7,
    RPMsg_Device_DSP,
    RPMsg_Device_LH_RTOS,
    RPMsg_Device_RISCV,
    Rpmsg_Device_UNKNOWN = 255,
} rpmsg_device_type_t;
#endif

struct rpmsg_device
{
    // struct device               dev;
    struct rpmsg_device_id      id;
    u32                         src;
    u32                         dst;
    struct rpmsg_lite_endpoint *ept;
    bool                        announce;
    // struct list_head list;

    // const struct rpmsg_device_ops *ops;

#ifdef CONFIG_ARCH_SGS
    int                 max_payload_length;
    rpmsg_device_type_t type;
    int                 dev_id;
#endif
};

/**
 * struct rpmsg_driver - rpmsg driver struct
 * @drv: underlying device driver
 * @id_table: rpmsg ids serviced by this driver
 * @probe: invoked when a matching rpmsg channel (i.e. device) is found
 * @remove: invoked when the rpmsg channel is removed
 * @callback: invoked when an inbound message is received on the channel
 * @signals: invoked when a serial signal change is received on the channel
 */
struct rpmsg_driver
{
    struct device_driver          drv;
    const struct rpmsg_device_id *id_table;
    int (*probe)(struct rpmsg_device *dev);
    void (*remove)(struct rpmsg_device *dev);
    int (*callback)(struct rpmsg_device *, void *, int, void *, u32);
    int (*signals)(struct rpmsg_device *rpdev, void *priv, u32 old, u32 new);
};

struct virtio_rpmsg_channel
{
    struct rpmsg_device rpdev;

    struct rpmsg_lite_instance *vrp;
};

/**
 * struct rpmsg_channel_info - channel info representation
 * @name: name of service
 * @src: local address
 * @dst: destination address
 */
struct rpmsg_channel_info
{
    char name[RPMSG_NAME_SIZE];
    u32  src;
    u32  dst;
};

struct virtqueue_stat
{
    u32 count;
    u32 max_buf;
    u32 msg_level_mask;
    u16 msg_level;
    u16 last_avail_idx;
};

struct rpmsg_virtqueue_stat
{
    struct virtqueue_stat vq_stat[2];
};

struct sgs_virdev
{
    struct rpmsg_lite_instance * rpmsg_lite_dev;
    int                          rpmsg_lite_link_id;
    unsigned int                 vendor;
    rpmsg_ns_handle              ns_handle;
    void *                       frame_buff;
    void *                       vring_buff;
    struct notifier_block        nb;
    struct rpmsg_virtqueue_stat *stat;

    wait_queue_head_t   wq;
    struct task_struct *task;
    unsigned int        virq_num;
};

void              rpmsg_destroy_ept(rpmsg_endpoint_t *ept);
rpmsg_endpoint_t *rpmsg_create_ept(struct rpmsg_device *rpdev, rpmsg_rx_cb_t cb, void *priv,
                                   struct rpmsg_channel_info chinfo);
int               rpmsg_sendto(rpmsg_endpoint_t *ept, void *data, int len, u32 dst);
int               rpmsg_trysendto(rpmsg_endpoint_t *ept, void *data, int len, u32 dst);
__poll_t          rpmsg_poll(rpmsg_endpoint_t *ept, struct file *filp, poll_table *wait);
void              rpmsg_ns_cb(unsigned int new_ept, const char *new_ept_name, unsigned long flags, void *user_data);

#endif
