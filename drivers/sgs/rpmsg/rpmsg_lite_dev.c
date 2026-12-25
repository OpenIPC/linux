/*
 * rpmsg_lite_dev.c - Sgs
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

#include "linux/slab.h"
#include "rpmsg_lite.h"
#include "rpmsg_ns.h"
#include "rpmsg_lite_dev.h"
#include "rpmsg_dualos.h"

int rpmsg_dualos_probe(struct rpmsg_device *rpdev);

rpmsg_endpoint_t *rpmsg_create_ept(struct rpmsg_device *rpdev, rpmsg_rx_cb_t cb, void *priv,
                                   struct rpmsg_channel_info chinfo)
{
    struct virtio_rpmsg_channel *vch;
    rpmsg_endpoint_t *           ept;
    if (WARN_ON(!rpdev))
        return NULL;
    vch = container_of(rpdev, struct virtio_rpmsg_channel, rpdev);

    ept = rpmsg_lite_create_ept(vch->vrp, chinfo.src, cb, priv);

    if (ept == NULL)
    {
        pr_err("rpmsg_lite create ept outter fail, addr = %x!!\n", chinfo.src);
    }
    else
    {
        ept->instance_dev = (void *)rpdev;
    }

    return ept;
}

struct rpmsg_lite_instance *get_instance_from_ept(rpmsg_endpoint_t *ept)
{
    struct virtio_rpmsg_channel *vch;
    struct rpmsg_device *        rpdev;

    if (ept == 0)
        return 0;
    rpdev = (struct rpmsg_device *)ept->instance_dev;
    vch   = container_of(rpdev, struct virtio_rpmsg_channel, rpdev);
    return vch->vrp;
}

void rpmsg_destroy_ept(rpmsg_endpoint_t *ept)
{
    if (ept)
    {
        rpmsg_lite_destroy_ept(get_instance_from_ept(ept), ept);
    }
}

int rpmsg_sendto(rpmsg_endpoint_t *ept, void *data, int len, u32 dst)
{
    if (!ept)
        return -RL_ERR_PARAM;

    return rpmsg_lite_send(get_instance_from_ept(ept), ept, dst, data, len, 100);
}

int rpmsg_trysendto(rpmsg_endpoint_t *ept, void *data, int len, u32 dst)
{
    if (!ept)
        return -RL_ERR_PARAM;

    return rpmsg_lite_send(get_instance_from_ept(ept), ept, dst, data, len, 0);
}

__poll_t rpmsg_poll(rpmsg_endpoint_t *ept, struct file *filp, poll_table *wait)
{
    return 0;
}

void rpmsg_ns_cb(unsigned int new_ept, const char *new_ept_name, unsigned long flags, void *user_data)
{
    struct virtio_rpmsg_channel *vch;
    struct rpmsg_device *        rpdev;
    struct sgs_virdev *          virdev   = (struct sgs_virdev *)user_data;
    struct rpmsg_lite_instance * instance = virdev->rpmsg_lite_dev;

    int ret;
    int type   = virdev->vendor >> 16;
    int dev_id = virdev->vendor & 0xffff;

    pr_info("rpmsg_lite got ns pkt, dst = 0x%x, name=%s\n", new_ept, new_ept_name);

    if (strcmp(new_ept_name, "rpmsg_dualos"))
    {
        pr_info("ept name is %s, not rpmsg_dualos, do not create device for it\n", new_ept_name);
        return;
    }
    ret = dualos_rpmsg_wait_remote_device(type, dev_id, 0);
    if (dualos_rpmsg_find_device(type, dev_id, new_ept_name, new_ept, RPMSG_ADDR_ANY))
    {
        pr_err("ns pkt dst = 0x%x, name=%s exist!! can not create it again!", new_ept, new_ept_name);
        return;
    }

    vch = kzalloc(sizeof(*vch), GFP_KERNEL);
    if (!vch)
        return;

    /* Link the channel to our vrp */
    vch->vrp = instance;

    /* Assign public information to the rpmsg_device */
    rpdev      = &vch->rpdev;
    rpdev->dst = new_ept;
    rpdev->ept = rpmsg_lite_create_ept(instance, RPMSG_ADDR_ANY, NULL, NULL);
    rpdev->src = rpmsg_lite_get_endpoint_addr(rpdev->ept);
    strncpy(rpdev->id.name, new_ept_name, RPMSG_NAME_SIZE);
    rpdev->max_payload_length = RL_BUFFER_PAYLOAD_SIZE;

#if defined(CONFIG_ARCH_SGS)
    rpdev->type   = type;
    rpdev->dev_id = dev_id;
#endif
    ret = rpmsg_dualos_probe(rpdev);
}
