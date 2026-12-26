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
/*
 * Copyright (c) 2014, Mentor Graphics Corporation
 * Copyright (c) 2015 Xilinx, Inc.
 * Copyright (c) 2016 Freescale Semiconductor, Inc.
 * Copyright 2016 NXP
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 * 3. Neither the name of the copyright holder nor the names of its
 *    contributors may be used to endorse or promote products derived from this
 *    software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include "rpmsg_compiler.h"
#include "rpmsg_lite.h"
#include "rpmsg_platform.h"
#include "rpmsg_queue.h"
#include "rpmsg_stat.h"

// static int rpmsg_lite_instance_first_init = 1;
static struct rpmsg_lite_instance *rpmsg_lite_global_instance[RL_MAX_INSTANCE] = {0};
static struct llist *              global_rl_inner_endpoints[RL_MAX_INSTANCE]  = {0};

RL_PACKED_BEGIN
/*!
 * Common header for all rpmsg messages.
 * Every message sent/received on the rpmsg bus begins with this header.
 */
struct rpmsg_std_hdr
{
    uint32_t src;      /*!< source endpoint address */
    uint32_t dst;      /*!< destination endpoint address */
    uint32_t reserved; /*!< reserved for future use */
    uint16_t len;      /*!< length of payload (in bytes) */
    uint16_t flags;    /*!< message flags */
} RL_PACKED_END;

RL_PACKED_BEGIN
/*!
 * Common message structure.
 * Contains the header and the payload.
 */
struct rpmsg_std_msg
{
    struct rpmsg_std_hdr hdr;     /*!< RPMsg message header */
    unsigned char        data[1]; /*!< bytes of message payload data */
} RL_PACKED_END;

/* rpmsg_std_hdr contains a reserved field,
 * this implementation of RPMSG uses this reserved
 * field to hold the idx and totlen of the buffer
 * not being returned to the vring in the receive
 * callback function. This way, the no-copy API
 * can use this field to return the buffer later.
 */
struct rpmsg_hdr_reserved
{
    unsigned short rfu; /* reserved for future usage */
    unsigned short idx;
};

/* Interface which is used to interact with the virtqueue layer,
 * a different interface is used, when the local processor is the MASTER
 * and when it is the REMOTE.
 */
struct virtqueue_ops
{
    void (*vq_tx)(struct virtqueue *vq, void *buffer, uint32_t len, unsigned short idx);
    void *(*vq_tx_alloc)(struct virtqueue *vq, uint32_t *len, unsigned short *idx);
    void *(*vq_rx)(struct virtqueue *vq, uint32_t *len, unsigned short *idx);
    void (*vq_rx_free)(struct virtqueue *vq, void *buffer, uint32_t len, unsigned short idx);
};

/*!
 * Structure describing the local inner instance
 * of RPMSG lite communication stack and
 * holds all runtime variables needed internally
 * by the stack.
 */
struct rpmsg_lite_inner_instance
{
    struct virtqueue *           rvq;                /*!< receive virtqueue */
    struct virtqueue *           tvq;                /*!< transmit virtqueue */
    struct llist *               rl_inner_endpoints; /*!< linked list of endpoints */
    LOCK *                       lock;               /*!< local RPMsg Lite mutex lock */
    unsigned int                 link_state;         /*!< state of the link, up/down*/
    char *                       sh_mem_base;        /*!< base address of the shared memory */
    unsigned int                 sh_mem_remaining;   /*!< remaining free bytes of shared memory */
    unsigned int                 sh_mem_total;       /*!< total size of shared memory */
    struct virtqueue_ops const * vq_ops;             /*!< ops functions table pointer */
    CamOsTsem_t                  linkup_sem;
    struct rpmsg_virtqueue_stat *stat;

#if defined(RL_USE_STATIC_API) && (RL_USE_STATIC_API == 1)
    struct vq_static_context vq_ctxt[2];
#endif
};

/*!
 * RPMsg Lite Instance structure
 */
struct rpmsg_lite_instance
{
    struct rpmsg_lite_inner_instance *inner;        /*!< inner instance */
    struct llist *                    rl_endpoints; /*!< linked list of endpoints */
    int                               status;       /*!< status of instance, 0:not ready 1:ready */
    CamOsMutex_t                      mutex;
};

/*!
 * RPMsg Lite Inner Endpoint structure
 */
struct rpmsg_lite_inner_endpoint
{
    unsigned long  addr;       /*!< endpoint address */
    rl_ept_rx_cb_t rx_cb;      /*!< ISR callback function */
    void *         rx_cb_data; /*!< ISR callback data */
    void *         rfu;        /*!< reserved for future usage */
    /* 16 bytes aligned on 32bit architecture */
};

/* Zero-Copy extension macros */
#define RPMSG_STD_MSG_FROM_BUF(buf) ((struct rpmsg_std_msg *)((char *)(buf)-offsetof(struct rpmsg_std_msg, data)))

#if (!RL_BUFFER_COUNT) || (RL_BUFFER_COUNT & (RL_BUFFER_COUNT - 1))
#error "RL_BUFFER_COUNT must be power of two (2, 4, ...)"
#endif

/* Buffer is formed by payload and struct rpmsg_std_hdr */
#define RL_BUFFER_SIZE (RL_BUFFER_PAYLOAD_SIZE + 16)

#if (!RL_BUFFER_SIZE) || (RL_BUFFER_SIZE & (RL_BUFFER_SIZE - 1))
#error \
    "RL_BUFFER_SIZE must be power of two (256, 512, ...)"\
       "RL_BUFFER_PAYLOAD_SIZE must be equal to (240, 496, 1008, ...) [2^n - 16]."
#endif

static int rpmsg_lite_inner_deinit(struct rpmsg_lite_inner_instance *rpmsg_lite_dev_inner);
static struct rpmsg_lite_inner_instance *rpmsg_lite_remote_init_inner(void *shmem_addr,
                                                                      void (*virtqueue_notify_cb)(struct virtqueue *),
                                                                      void (*vq_dis_irq)(void), void (*vq_en_irq)(void),
                                                                      int link_id, uint32_t init_flags);
static struct rpmsg_lite_inner_endpoint *rpmsg_lite_create_inner_ept(struct rpmsg_lite_instance *rpmsg_lite_dev,
                                                                     unsigned long addr, rl_ept_rx_cb_t rx_cb,
                                                                     void *rx_cb_data);
static int                               rpmsg_lite_destroy_inner_ept(struct rpmsg_lite_instance *      rpmsg_lite_dev,
                                                                      struct rpmsg_lite_inner_endpoint *rl_ept_inner);

int rpmsg_lite_wait_for(struct rpmsg_lite_instance *rpmsg_lite_dev)
{
    CamOsTsemDown(&rpmsg_lite_dev->inner->linkup_sem);
    if (!rpmsg_lite_is_link_up(rpmsg_lite_dev))
    {
        CamOsTsemUp(&rpmsg_lite_dev->inner->linkup_sem);
        return -1;
    }
    CamOsTsemUp(&rpmsg_lite_dev->inner->linkup_sem);
    return 0;
}

int rpmsg_lite_wait_for_timeout(struct rpmsg_lite_instance *rpmsg_lite_dev, unsigned int timeout_msec)
{
    if (CamOsTsemTimedDown(&rpmsg_lite_dev->inner->linkup_sem, timeout_msec) != CAM_OS_OK)
    {
        return -1;
    }
    if (!rpmsg_lite_is_link_up(rpmsg_lite_dev))
    {
        CamOsTsemUp(&rpmsg_lite_dev->inner->linkup_sem);
        return -1;
    }
    CamOsTsemUp(&rpmsg_lite_dev->inner->linkup_sem);
    return 0;
}

int rpmsg_lite_get_instance_vq_nentries(struct rpmsg_lite_instance *rpmsg_lite_dev)
{
    return rpmsg_lite_dev->inner->rvq->vq_nentries;
}

unsigned long rpmsg_lite_get_endpoint_addr(struct rpmsg_lite_endpoint *ept)
{
    return ept->inner->addr;
}

int rpmsg_lite_instance_is_ready(struct rpmsg_lite_instance *rpmsg_lite_dev)
{
    return rpmsg_lite_dev->status;
}

/*!
 * @brief
 * Create a new rpmsg endpoint, which can be used
 * for communication.
 *
 * @param rpmsg_lite_dev    RPMsg Lite instance
 * @param addr              Local endpoint address
 *
 * @return       RL_NULL if not found, node pointer containing the ept on success
 *
 */
static struct llist *rpmsg_lite_get_endpoint_inner_from_addr(struct rpmsg_lite_inner_instance *rpmsg_lite_dev_inner,
                                                             unsigned long                     addr)
{
    struct llist *rl_ept_lut_head;

    rl_ept_lut_head = rpmsg_lite_dev_inner->rl_inner_endpoints;
    while (rl_ept_lut_head)
    {
        struct rpmsg_lite_inner_endpoint *rl_ept = (struct rpmsg_lite_inner_endpoint *)rl_ept_lut_head->data;
        if (rl_ept->addr == addr)
        {
            return rl_ept_lut_head;
        }
        rl_ept_lut_head = rl_ept_lut_head->next;
    }
    return RL_NULL;
}

static struct llist *rpmsg_lite_get_endpoint_from_addr(struct rpmsg_lite_instance *rpmsg_lite_dev, unsigned long addr)
{
    struct llist *rl_ept_lut_head;

    rl_ept_lut_head = rpmsg_lite_dev->rl_endpoints;
    while (rl_ept_lut_head)
    {
        struct rpmsg_lite_endpoint *rl_ept = (struct rpmsg_lite_endpoint *)rl_ept_lut_head->data;
        if (rl_ept->inner->addr == addr)
        {
            return rl_ept_lut_head;
        }
        rl_ept_lut_head = rl_ept_lut_head->next;
    }
    return RL_NULL;
}

#define dump_buff_size 300
void rpmsg_lite_dump_ept(struct rpmsg_lite_instance *rpmsg_lite_dev)
{
    struct llist *rl_ept_lut_head;
    char          buff[dump_buff_size];
    int           n;
    if (!rpmsg_lite_dev)
    {
        return;
    }
    n = snprintf(buff, dump_buff_size, "rpmsg_lite ept list:");
    env_lock_mutex(rpmsg_lite_dev->inner->lock);
    rl_ept_lut_head = rpmsg_lite_dev->inner->rl_inner_endpoints;
    while (rl_ept_lut_head)
    {
        struct rpmsg_lite_inner_endpoint *rl_ept = (struct rpmsg_lite_inner_endpoint *)rl_ept_lut_head->data;
        n += snprintf(buff + n, dump_buff_size - n, " 0x%x", (int)rl_ept->addr);
        rl_ept_lut_head = rl_ept_lut_head->next;
    }
    env_unlock_mutex(rpmsg_lite_dev->inner->lock);
    snprintf(buff + n, dump_buff_size - n, "\n");
    env_print("%s", buff);
}

int rpmsg_lite_get_ept_num(struct rpmsg_lite_instance *rpmsg_lite_dev)
{
    struct llist *rl_ept_lut_head;
    int           ret = 0;
    if (!rpmsg_lite_dev)
    {
        return 0;
    }
    env_lock_mutex(rpmsg_lite_dev->inner->lock);
    rl_ept_lut_head = rpmsg_lite_dev->inner->rl_inner_endpoints;
    while (rl_ept_lut_head)
    {
        ret++;
        rl_ept_lut_head = rl_ept_lut_head->next;
    }
    env_unlock_mutex(rpmsg_lite_dev->inner->lock);
    return ret;
}

void *rpmsg_lite_get_ept_rx_cb_data(struct rpmsg_lite_endpoint *ept)
{
    return ept->inner->rx_cb_data;
}

static void rpmsg_lite_rebuild_endpoint_list(struct rpmsg_lite_instance *rpmsg_lite_dev)
{
#ifdef CAM_OS_RTK
    struct llist * rl_ept_lut_head;
    unsigned long  addr;
    rl_ept_rx_cb_t rx_cb;
    void *         rx_cb_data;

    CamOsMutexLock(&rpmsg_lite_dev->mutex);

    rl_ept_lut_head = rpmsg_lite_dev->rl_endpoints;

    while (rl_ept_lut_head)
    {
        struct rpmsg_lite_endpoint *rl_ept = (struct rpmsg_lite_endpoint *)rl_ept_lut_head->data;
        addr                               = rl_ept->inner->addr;
        rx_cb                              = rl_ept->inner->rx_cb;
        rx_cb_data                         = rl_ept->inner->rx_cb_data;
        rpmsg_queue_rebuild_inner(rpmsg_lite_dev, (rpmsg_queue_handle)rl_ept->inner->rx_cb_data);
        rpmsg_lite_destroy_inner_ept(rpmsg_lite_dev, rl_ept->inner);
        rl_ept->inner = rpmsg_lite_create_inner_ept(rpmsg_lite_dev, addr, rx_cb, rx_cb_data);
        env_queue_mutex_unlock((rpmsg_queue_handle)rl_ept->inner->rx_cb_data);
        rl_ept_lut_head = rl_ept_lut_head->next;
    }
    CamOsMutexUnlock(&rpmsg_lite_dev->mutex);
#else
    if (rpmsg_lite_get_ept_num(rpmsg_lite_dev) != 0)
    {
        env_print("rpmsg_lite error: there are epts not destroyed when deinit!!\n");
    }
#endif
    return;
}

struct virtqueue *rpsmg_lite_get_vq(struct rpmsg_lite_instance *rpmsg_lite_dev, int i)
{
    if (rpmsg_lite_dev == 0 || rpmsg_lite_dev->inner == 0)
        return 0;
    return i == 0 ? rpmsg_lite_dev->inner->rvq : rpmsg_lite_dev->inner->tvq;
}

/***************************************************************
   mmm    mm   m      m      mmmmm    mm     mmm  m    m  mmmm
 m"   "   ##   #      #      #    #   ##   m"   " #  m"  #"   "
 #       #  #  #      #      #mmmm"  #  #  #      #m#    "#mmm
 #       #mm#  #      #      #    #  #mm#  #      #  #m      "#
  "mmm" #    # #mmmmm #mmmmm #mmmm" #    #  "mmm" #   "m "mmm#"
****************************************************************/

/*!
 * @brief
 * Called when remote side calls virtqueue_kick()
 * at its transmit virtqueue.
 * In this callback, the buffer is read-out
 * of the rvq and user callback is called.
 *
 * @param vq  Virtqueue affected by the kick
 *
 */
static void rpmsg_lite_rx_callback(struct virtqueue *vq)
{
    struct rpmsg_std_msg *            rpmsg_msg;
    uint32_t                          len;
    unsigned short                    idx;
    struct rpmsg_lite_inner_endpoint *ept;
    int                               cb_ret;
    struct llist *                    node;
    struct rpmsg_hdr_reserved *       rsvd;
    struct rpmsg_lite_inner_instance *rpmsg_lite_dev_inner = (struct rpmsg_lite_inner_instance *)vq->priv;

    RL_ASSERT(rpmsg_lite_dev_inner != NULL);

    /* Process the received data from remote node */
    rpmsg_msg = (struct rpmsg_std_msg *)rpmsg_lite_dev_inner->vq_ops->vq_rx(rpmsg_lite_dev_inner->rvq, &len, &idx);

    while (rpmsg_msg)
    {
        node = rpmsg_lite_get_endpoint_inner_from_addr(rpmsg_lite_dev_inner, rpmsg_msg->hdr.dst);

        cb_ret = RL_RELEASE;
        if (node != RL_NULL)
        {
            ept = (struct rpmsg_lite_inner_endpoint *)node->data;
            if (ept->rx_cb)
            {
                cb_ret = ept->rx_cb(rpmsg_msg->data, rpmsg_msg->hdr.len, rpmsg_msg->hdr.src, ept->rx_cb_data);
            }
        }
        if (cb_ret == RL_HOLD)
        {
            rsvd      = (struct rpmsg_hdr_reserved *)&rpmsg_msg->hdr.reserved;
            rsvd->idx = idx;
        }
        else
        {
            rpmsg_lite_dev_inner->vq_ops->vq_rx_free(rpmsg_lite_dev_inner->rvq, rpmsg_msg, len, idx);
            virtqueue_kick(rpmsg_lite_dev_inner->rvq);
        }
        rpmsg_msg = (struct rpmsg_std_msg *)rpmsg_lite_dev_inner->vq_ops->vq_rx(rpmsg_lite_dev_inner->rvq, &len, &idx);
    }
}

/*!
 * @brief
 * Called when remote side calls virtqueue_kick()
 * at its receive virtqueue.
 *
 * @param vq  Virtqueue affected by the kick
 *
 */
static void rpmsg_lite_tx_callback(struct virtqueue *vq)
{
    struct rpmsg_lite_inner_instance *rpmsg_lite_dev_inner = (struct rpmsg_lite_inner_instance *)vq->priv;

    RL_ASSERT(rpmsg_lite_dev_inner != NULL);
    if (rpmsg_lite_dev_inner->link_state == 0)
    {
        rpmsg_lite_dev_inner->link_state = 1;
        CamOsTsemUp(&rpmsg_lite_dev_inner->linkup_sem);
    }
}

/****************************************************************************

 m    m  mmmm         m    m   mm   mm   m mmmm   m      mmmmm  mm   m   mmm
 "m  m" m"  "m        #    #   ##   #"m  # #   "m #        #    #"m  # m"   "
  #  #  #    #        #mmmm#  #  #  # #m # #    # #        #    # #m # #   mm
  "mm"  #    #        #    #  #mm#  #  # # #    # #        #    #  # # #    #
   ##    #mm#"        #    # #    # #   ## #mmm"  #mmmmm mm#mm  #   ##  "mmm"
            #
 In case this processor has the REMOTE role
*****************************************************************************/
/*!
 * @brief
 * Places buffer on the virtqueue for consumption by the other side.
 *
 * @param vq      Virtqueue to use
 * @param buffer  Buffer pointer
 * @param len     Buffer length
 * @idx           Buffer index
 *
 * @return Status of function execution
 *
 */
static void vq_tx_remote(struct virtqueue *tvq, void *buffer, uint32_t len, unsigned short idx)
{
    int status;
    rpmsg_stat_count_inc(tvq);
    rpmsg_stat_max_buf(tvq, len);
    status = virtqueue_add_consumed_buffer(tvq, idx, len);
    RL_ASSERT(status == VQUEUE_SUCCESS); /* must success here */
    env_iounmap(buffer, len);
    /* As long as the length of the virtqueue ring buffer is not shorter
     * than the number of buffers in the pool, this function should not fail.
     * This condition is always met, so we don't need to return anything here */
}

/*!
 * @brief
 * Provides buffer to transmit messages.
 *
 * @param vq      Virtqueue to use
 * @param len     Length of returned buffer
 * @param idx     Buffer index
 *
 * return Pointer to buffer.
 */
static void *vq_tx_alloc_remote(struct virtqueue *tvq, uint32_t *len, unsigned short *idx)
{
    void *pa = virtqueue_get_available_buffer(tvq, idx, len);
    rpmsg_stat_min_level(tvq);
    return env_ioremap(pa, tvq->offset_pa_to_va, *len);
}

/*!
 * @brief
 * Retrieves the received buffer from the virtqueue.
 *
 * @param vq   Virtqueue to use
 * @param len  Size of received buffer
 * @param idx  Index of buffer
 *
 * @return  Pointer to received buffer
 *
 */
static void *vq_rx_remote(struct virtqueue *rvq, uint32_t *len, unsigned short *idx)
{
    void *pa;
    rpmsg_stat_max_level(rvq);
    pa = virtqueue_get_available_buffer(rvq, idx, len);
    return env_ioremap(pa, rvq->offset_pa_to_va, *len);
}

/*!
 * @brief
 * Places the used buffer back on the virtqueue.
 *
 * @param vq   Virtqueue to use
 * @param len  Size of received buffer
 * @param idx  Index of buffer
 *
 */
static void vq_rx_free_remote(struct virtqueue *rvq, void *buffer, uint32_t len, unsigned short idx)
{
    int status;
#if defined(RL_CLEAR_USED_BUFFERS) && (RL_CLEAR_USED_BUFFERS == 1)
    env_memset(buffer, 0x00, len);
#endif
    rpmsg_stat_count_inc(rvq);
    rpmsg_stat_max_buf(rvq, len);

    status = virtqueue_add_consumed_buffer(rvq, idx, len);
    env_iounmap(buffer, len);

    RL_ASSERT(status == VQUEUE_SUCCESS); /* must success here */
                                         /* As long as the length of the virtqueue ring buffer is not shorter
                                          * than the number of buffers in the pool, this function should not fail.
                                          * This condition is always met, so we don't need to return anything here */
}

/****************************************************************************

 m    m  mmmm         m    m   mm   mm   m mmmm   m      mmmmm  mm   m   mmm
 "m  m" m"  "m        #    #   ##   #"m  # #   "m #        #    #"m  # m"   "
  #  #  #    #        #mmmm#  #  #  # #m # #    # #        #    # #m # #   mm
  "mm"  #    #        #    #  #mm#  #  # # #    # #        #    #  # # #    #
   ##    #mm#"        #    # #    # #   ## #mmm"  #mmmmm mm#mm  #   ##  "mmm"
            #
 In case this processor has the MASTER role
*****************************************************************************/

/*!
 * @brief
 * Places buffer on the virtqueue for consumption by the other side.
 *
 * @param vq      Virtqueue to use
 * @param buffer  Buffer pointer
 * @param len     Buffer length
 * @idx           Buffer index
 *
 * @return Status of function execution
 *
 */
static void vq_tx_master(struct virtqueue *tvq, void *buffer, uint32_t len, unsigned short idx)
{
    int status;
    status = virtqueue_add_buffer(tvq, idx);
    RL_ASSERT(status == VQUEUE_SUCCESS); /* must success here */
    env_iounmap(buffer, len);
    /* As long as the length of the virtqueue ring buffer is not shorter
     * than the number of buffers in the pool, this function should not fail.
     * This condition is always met, so we don't need to return anything here */
}

/*!
 * @brief
 * Provides buffer to transmit messages.
 *
 * @param vq      Virtqueue to use
 * @param len     Length of returned buffer
 * @param idx     Buffer index
 *
 * return Pointer to buffer.
 */
static void *vq_tx_alloc_master(struct virtqueue *tvq, uint32_t *len, unsigned short *idx)
{
    void *pa = virtqueue_get_buffer(tvq, len, idx);
    return env_ioremap(pa, tvq->offset_pa_to_va, *len);
}

/*!
 * @brief
 * Retrieves the received buffer from the virtqueue.
 *
 * @param vq   Virtqueue to use
 * @param len  Size of received buffer
 * @param idx  Index of buffer
 *
 * @return  Pointer to received buffer
 *
 */
static void *vq_rx_master(struct virtqueue *rvq, uint32_t *len, unsigned short *idx)
{
    void *pa = virtqueue_get_buffer(rvq, len, idx);
    return env_ioremap(pa, rvq->offset_pa_to_va, *len);
}

/*!
 * @brief
 * Places the used buffer back on the virtqueue.
 *
 * @param vq   Virtqueue to use
 * @param len  Size of received buffer
 * @param idx  Index of buffer
 *
 */
static void vq_rx_free_master(struct virtqueue *rvq, void *buffer, uint32_t len, unsigned short idx)
{
    int status;
#if defined(RL_CLEAR_USED_BUFFERS) && (RL_CLEAR_USED_BUFFERS == 1)
    env_memset(buffer, 0x00, len);
#endif
    status = virtqueue_add_buffer(rvq, idx);
    RL_ASSERT(status == VQUEUE_SUCCESS); /* must success here */
    env_iounmap(buffer, len);
    /* As long as the length of the virtqueue ring buffer is not shorter
     * than the number of buffers in the pool, this function should not fail.
     * This condition is always met, so we don't need to return anything here */
}

/* Interface used in case this processor is MASTER */
static const struct virtqueue_ops master_vq_ops = {
    vq_tx_master,
    vq_tx_alloc_master,
    vq_rx_master,
    vq_rx_free_master,
};

/* Interface used in case this processor is REMOTE */
static const struct virtqueue_ops remote_vq_ops = {
    vq_tx_remote,
    vq_tx_alloc_remote,
    vq_rx_remote,
    vq_rx_free_remote,
};

void rpmsg_lite_notify_mask(struct rpmsg_lite_instance *rpmsg_lite_dev, unsigned char tx, unsigned char mask)
{
    if (tx)
        virtqueue_kick_mask(rpmsg_lite_dev->inner->rvq, mask);
    else
        virtqueue_kick_mask(rpmsg_lite_dev->inner->tvq, mask);
}

/*************************************************

 mmmmmm mmmmm mmmmmmm        mm   m mmmmmmm     m
 #      #   "#   #           #"m  # #     #  #  #
 #mmmmm #mmm#"   #           # #m # #mmmmm" #"# #
 #      #        #           #  # # #      ## ##"
 #mmmmm #        #           #   ## #mmmmm #   #

**************************************************/
struct rpmsg_lite_inner_endpoint *rpmsg_lite_create_inner_ept(struct rpmsg_lite_instance *rpmsg_lite_dev,
                                                              unsigned long addr, rl_ept_rx_cb_t rx_cb,
                                                              void *rx_cb_data)
{
    struct rpmsg_lite_inner_endpoint *rl_ept_inner;
    struct llist *                    node;
    unsigned int                      i;

    env_lock_mutex(rpmsg_lite_dev->inner->lock);
    {
        if (addr == RL_ADDR_ANY)
        {
            /* find lowest free address */
            for (i = 1; i < 0xFFFFFFFF; i++)
            {
                if (rpmsg_lite_get_endpoint_inner_from_addr(rpmsg_lite_dev->inner, i) == RL_NULL)
                {
                    addr = i;
                    break;
                }
            }
            if (addr == RL_ADDR_ANY)
            {
                /* no address is free, cannot happen normally */
                env_unlock_mutex(rpmsg_lite_dev->inner->lock);
                return RL_NULL;
            }
        }
        else
        {
            if (rpmsg_lite_get_endpoint_inner_from_addr(rpmsg_lite_dev->inner, addr) != RL_NULL)
            {
                /* Already exists! */
                env_unlock_mutex(rpmsg_lite_dev->inner->lock);
                return RL_NULL;
            }
        }

        rl_ept_inner = env_allocate_memory(sizeof(struct rpmsg_lite_inner_endpoint));
        if (!rl_ept_inner)
        {
            env_unlock_mutex(rpmsg_lite_dev->inner->lock);
            return RL_NULL;
        }
        node = env_allocate_memory(sizeof(struct llist));
        if (!node)
        {
            env_free_memory(rl_ept_inner);
            env_unlock_mutex(rpmsg_lite_dev->inner->lock);
            return RL_NULL;
        }

        env_memset(rl_ept_inner, 0x00, sizeof(struct rpmsg_lite_inner_endpoint));

        rl_ept_inner->addr       = addr;
        rl_ept_inner->rx_cb      = rx_cb;
        rl_ept_inner->rx_cb_data = rx_cb_data;

        node->data = rl_ept_inner;

        add_to_list((struct llist **)&rpmsg_lite_dev->inner->rl_inner_endpoints, node);
    }
    env_unlock_mutex(rpmsg_lite_dev->inner->lock);

    return rl_ept_inner;
}

struct rpmsg_lite_endpoint *rpmsg_lite_create_ept(struct rpmsg_lite_instance *rpmsg_lite_dev, unsigned long addr,
                                                  rl_ept_rx_cb_t rx_cb, void *rx_cb_data)
{
    struct rpmsg_lite_endpoint *      rl_ept;
    struct rpmsg_lite_inner_endpoint *rl_ept_inner;
    struct llist *                    node;

    if (!rpmsg_lite_dev)
    {
        return RL_NULL;
    }

    rl_ept_inner = rpmsg_lite_create_inner_ept(rpmsg_lite_dev, addr, rx_cb, rx_cb_data);
    if (!rl_ept_inner)
    {
        return RL_NULL;
    }

    rl_ept = env_allocate_memory(sizeof(struct rpmsg_lite_endpoint));
    if (!rl_ept)
    {
        rpmsg_lite_destroy_inner_ept(rpmsg_lite_dev, rl_ept_inner);
        return RL_NULL;
    }

    rl_ept->inner = rl_ept_inner;

    node = env_allocate_memory(sizeof(struct llist));
    if (!node)
    {
        env_free_memory(rl_ept);
        rpmsg_lite_destroy_inner_ept(rpmsg_lite_dev, rl_ept_inner);
        return RL_NULL;
    }

    node->data = rl_ept;

    add_to_list((struct llist **)&rpmsg_lite_dev->rl_endpoints, node);
    return rl_ept;
}
/*************************************************

 mmmmmm mmmmm mmmmmmm        mmmm   mmmmmm m
 #      #   "#   #           #   "m #      #
 #mmmmm #mmm#"   #           #    # #mmmmm #
 #      #        #           #    # #      #
 #mmmmm #        #           #mmm"  #mmmmm #mmmmm

**************************************************/

int rpmsg_lite_destroy_inner_ept(struct rpmsg_lite_instance *      rpmsg_lite_dev,
                                 struct rpmsg_lite_inner_endpoint *rl_ept_inner)
{
    struct llist *node;

    if (!rl_ept_inner)
    {
        return RL_ERR_PARAM;
    }

    env_lock_mutex(rpmsg_lite_dev->inner->lock);
    node = rpmsg_lite_get_endpoint_inner_from_addr(rpmsg_lite_dev->inner, rl_ept_inner->addr);
    if (node)
    {
        remove_from_list((struct llist **)&rpmsg_lite_dev->inner->rl_inner_endpoints, node);
        env_unlock_mutex(rpmsg_lite_dev->inner->lock);
        env_free_memory(node);
        env_free_memory(rl_ept_inner);
        return RL_SUCCESS;
    }
    else
    {
        env_unlock_mutex(rpmsg_lite_dev->inner->lock);
        return RL_ERR_PARAM;
    }
}

int rpmsg_lite_destroy_ept(struct rpmsg_lite_instance *rpmsg_lite_dev, struct rpmsg_lite_endpoint *rl_ept)
{
    struct llist *node;

    if (!rpmsg_lite_dev)
    {
        return RL_ERR_PARAM;
    }

    if (!rl_ept)
    {
        return RL_ERR_PARAM;
    }

    node = rpmsg_lite_get_endpoint_from_addr(rpmsg_lite_dev, rl_ept->inner->addr);
    if (node)
    {
        remove_from_list((struct llist **)&rpmsg_lite_dev->rl_endpoints, node);
        env_free_memory(node);
    }

    rpmsg_lite_destroy_inner_ept(rpmsg_lite_dev, rl_ept->inner);
    env_free_memory(rl_ept);

    return RL_SUCCESS;
}

/******************************************

mmmmmmm m    m          mm   mmmmm  mmmmm
   #     #  #           ##   #   "#   #
   #      ##           #  #  #mmm#"   #
   #     m""m          #mm#  #        #
   #    m"  "m        #    # #      mm#mm

*******************************************/

int rpmsg_lite_is_link_up(struct rpmsg_lite_instance *rpmsg_lite_dev)
{
    unsigned int ret;

    if (!rpmsg_lite_dev)
    {
        return 0;
    }

    ret = rpmsg_lite_dev->inner->link_state;

    return ret;
}

/*!
 * @brief
 * Internal function to format a RPMsg compatible
 * message and sends it
 *
 * @param rpmsg_lite_dev    RPMsg Lite instance
 * @param src               Local endpoint address
 * @param dst               Remote endpoint address
 * @param data              Payload buffer
 * @param size              Size of payload, in bytes
 * @param flags             Value of flags field
 * @param timeout           Timeout in ms, 0 if nonblocking
 *
 * @return  Status of function execution, RL_SUCCESS on success
 *
 */
int rpmsg_lite_format_message(struct rpmsg_lite_instance *rpmsg_lite_dev, unsigned long src, unsigned long dst,
                              char *data, unsigned long size, int flags, unsigned long timeout)
{
    struct rpmsg_std_msg *rpmsg_msg;
    void *                buffer;
    unsigned short        idx;
    unsigned long         tick_count = 0;
    uint32_t              buff_len;

    if (!rpmsg_lite_dev)
    {
        return RL_ERR_PARAM;
    }

    if (!data)
    {
        return RL_ERR_PARAM;
    }

    if (!rpmsg_lite_dev->inner->link_state)
    {
        return RL_NOT_READY;
    }

    /* Lock the device to enable exclusive access to virtqueues */
    env_lock_mutex(rpmsg_lite_dev->inner->lock);
    /* Get rpmsg buffer for sending message. */
    buffer = rpmsg_lite_dev->inner->vq_ops->vq_tx_alloc(rpmsg_lite_dev->inner->tvq, &buff_len, &idx);
    env_unlock_mutex(rpmsg_lite_dev->inner->lock);

    if (!buffer && !timeout)
    {
        return RL_ERR_NO_MEM;
    }

    while (!buffer)
    {
        env_sleep_msec(RL_MS_PER_INTERVAL);
        env_lock_mutex(rpmsg_lite_dev->inner->lock);
        buffer = rpmsg_lite_dev->inner->vq_ops->vq_tx_alloc(rpmsg_lite_dev->inner->tvq, &buff_len, &idx);
        env_unlock_mutex(rpmsg_lite_dev->inner->lock);
        tick_count += RL_MS_PER_INTERVAL;
        if ((tick_count >= timeout) && (!buffer))
        {
            return RL_ERR_NO_MEM;
        }
    }

    rpmsg_msg = (struct rpmsg_std_msg *)buffer;

    /* Initialize RPMSG header. */
    rpmsg_msg->hdr.dst   = dst;
    rpmsg_msg->hdr.src   = src;
    rpmsg_msg->hdr.len   = size;
    rpmsg_msg->hdr.flags = flags;

    /* Copy data to rpmsg buffer. */
    env_memcpy(rpmsg_msg->data, data, size);

    env_lock_mutex(rpmsg_lite_dev->inner->lock);
    /* Enqueue buffer on virtqueue. */
    rpmsg_lite_dev->inner->vq_ops->vq_tx(rpmsg_lite_dev->inner->tvq, buffer, buff_len, idx);
    /* Let the other side know that there is a job to process. */
    virtqueue_kick(rpmsg_lite_dev->inner->tvq);
    env_unlock_mutex(rpmsg_lite_dev->inner->lock);

    return RL_SUCCESS;
}

int rpmsg_lite_send(struct rpmsg_lite_instance *rpmsg_lite_dev, struct rpmsg_lite_endpoint *ept, unsigned long dst,
                    char *data, unsigned long size, unsigned long timeout)
{
    int ret;

    if (!ept)
    {
        return RL_ERR_PARAM;
    }

    // FIXME : may be just copy the data size equal to buffer length and Tx it.
    if (size > RL_BUFFER_PAYLOAD_SIZE)
    {
        return RL_ERR_BUFF_SIZE;
    }

    if (!rpmsg_lite_instance_is_ready(rpmsg_lite_dev))
    {
        return RL_NOT_READY;
    }

    env_queue_increase_refcnt((rpmsg_queue_handle)ept->inner->rx_cb_data);

    ret = rpmsg_lite_format_message(rpmsg_lite_dev, ept->inner->addr, dst, data, size, RL_NO_FLAGS, timeout);

    env_queue_decrease_refcnt((rpmsg_queue_handle)ept->inner->rx_cb_data);

    return ret;
}

#if defined(RL_API_HAS_ZEROCOPY) && (RL_API_HAS_ZEROCOPY == 1)

void *rpmsg_lite_alloc_tx_buffer(struct rpmsg_lite_instance *rpmsg_lite_dev, unsigned long *size, unsigned long timeout)
{
    struct rpmsg_std_msg *     rpmsg_msg;
    struct rpmsg_hdr_reserved *reserved = RL_NULL;
    void *                     buffer;
    unsigned short             idx;
    unsigned int               tick_count = 0;

    if (!size)
        return NULL;

    if (!rpmsg_lite_dev->inner->link_state)
    {
        *size = 0;
        return NULL;
    }

    /* Lock the device to enable exclusive access to virtqueues */
    env_lock_mutex(rpmsg_lite_dev->inner->lock);
    /* Get rpmsg buffer for sending message. */
    buffer = rpmsg_lite_dev->inner->vq_ops->vq_tx_alloc(rpmsg_lite_dev->inner->tvq, (uint32_t *)size, &idx);
    *size  = *(uint32_t *)size;
    env_unlock_mutex(rpmsg_lite_dev->inner->lock);

    if (!buffer && !timeout)
    {
        *size = 0;
        return NULL;
    }

    while (!buffer)
    {
        env_sleep_msec(RL_MS_PER_INTERVAL);
        env_lock_mutex(rpmsg_lite_dev->inner->lock);
        buffer = rpmsg_lite_dev->inner->vq_ops->vq_tx_alloc(rpmsg_lite_dev->inner->tvq, (uint32_t *)size, &idx);
        *size  = *(uint32_t *)size;
        env_unlock_mutex(rpmsg_lite_dev->inner->lock);
        tick_count += RL_MS_PER_INTERVAL;
        if ((tick_count >= timeout) && (!buffer))
        {
            *size = 0;
            return NULL;
        }
    }

    rpmsg_msg = (struct rpmsg_std_msg *)buffer;

    /* keep idx and totlen information for nocopy tx function */
    reserved      = (struct rpmsg_hdr_reserved *)&rpmsg_msg->hdr.reserved;
    reserved->idx = idx;

    /* return the maximum payload size */
    *size -= sizeof(struct rpmsg_std_hdr);

    return rpmsg_msg->data;
}

int rpmsg_lite_send_nocopy(struct rpmsg_lite_instance *rpmsg_lite_dev, struct rpmsg_lite_endpoint *ept,
                           unsigned long dst, void *data, unsigned long size)
{
    struct rpmsg_std_msg *     rpmsg_msg;
    unsigned long              src;
    struct rpmsg_hdr_reserved *reserved = RL_NULL;

    if (!ept || !data)
    {
        return RL_ERR_PARAM;
    }

    if (size > RL_BUFFER_PAYLOAD_SIZE)
    {
        return RL_ERR_BUFF_SIZE;
    }

    if (!rpmsg_lite_dev->inner->link_state)
    {
        return RL_NOT_READY;
    }

    src = ept->inner->addr;

    rpmsg_msg = RPMSG_STD_MSG_FROM_BUF(data);

    /* Initialize RPMSG header. */
    rpmsg_msg->hdr.dst   = dst;
    rpmsg_msg->hdr.src   = src;
    rpmsg_msg->hdr.len   = size;
    rpmsg_msg->hdr.flags = RL_NO_FLAGS;

    reserved = (struct rpmsg_hdr_reserved *)&rpmsg_msg->hdr.reserved;

    env_lock_mutex(rpmsg_lite_dev->inner->lock);
    /* Enqueue buffer on virtqueue. */
    rpmsg_lite_dev->inner->vq_ops->vq_tx(
        rpmsg_lite_dev->inner->tvq, (void *)rpmsg_msg,
        (unsigned long)virtqueue_get_buffer_length(rpmsg_lite_dev->inner->tvq, reserved->idx), reserved->idx);
    /* Let the other side know that there is a job to process. */
    virtqueue_kick(rpmsg_lite_dev->inner->tvq);
    env_unlock_mutex(rpmsg_lite_dev->inner->lock);

    return RL_SUCCESS;
}

/******************************************

 mmmmm  m    m          mm   mmmmm  mmmmm
 #   "#  #  #           ##   #   "#   #
 #mmmm"   ##           #  #  #mmm#"   #
 #   "m  m""m          #mm#  #        #
 #    " m"  "m        #    # #      mm#mm

 *******************************************/

int rpmsg_lite_release_rx_buffer(struct rpmsg_lite_instance *rpmsg_lite_dev, void *rxbuf)
{
    struct rpmsg_std_msg *     rpmsg_msg;
    struct rpmsg_hdr_reserved *reserved = RL_NULL;

    if (!rpmsg_lite_dev)
    {
        return RL_ERR_PARAM;
    }
    if (!rxbuf)
    {
        return RL_ERR_PARAM;
    }

    rpmsg_msg = RPMSG_STD_MSG_FROM_BUF(rxbuf);

    /* Get the pointer to the reserved field that contains buffer size and the index */
    reserved = (struct rpmsg_hdr_reserved *)&rpmsg_msg->hdr.reserved;

    env_lock_mutex(rpmsg_lite_dev->inner->lock);

    /* Return used buffer, with total length (header length + buffer size). */
    rpmsg_lite_dev->inner->vq_ops->vq_rx_free(rpmsg_lite_dev->inner->rvq, rpmsg_msg,
                                              virtqueue_get_buffer_length(rpmsg_lite_dev->inner->rvq, reserved->idx),
                                              reserved->idx);

    env_unlock_mutex(rpmsg_lite_dev->inner->lock);
    virtqueue_kick(rpmsg_lite_dev->inner->rvq);

    return RL_SUCCESS;
}

#endif /* RL_API_HAS_ZEROCOPY */

/******************************

 mmmmm  mm   m mmmmm mmmmmmm
   #    #"m  #   #      #
   #    # #m #   #      #
   #    #  # #   #      #
 mm#mm  #   ## mm#mm    #

 *****************************/

struct rpmsg_lite_instance *rpmsg_create_outer(int link_id, struct rpmsg_lite_inner_instance *rpmsg_lite_dev_inner)
{
    struct rpmsg_lite_instance *rpmsg_lite_dev;
    if (rpmsg_lite_global_instance[link_id] == 0)
    {
        rpmsg_lite_dev = env_allocate_memory(sizeof(struct rpmsg_lite_instance));
        if (!rpmsg_lite_dev)
        {
            rpmsg_lite_inner_deinit(rpmsg_lite_dev_inner);
            return RL_NULL;
        }
        CamOsMutexInit(&rpmsg_lite_dev->mutex);
        rpmsg_lite_global_instance[link_id] = rpmsg_lite_dev;
        rpmsg_lite_dev->inner               = rpmsg_lite_dev_inner;
        rpmsg_lite_dev->rl_endpoints        = NULL;
    }
    else
    {
        rpmsg_lite_dev        = rpmsg_lite_global_instance[link_id];
        rpmsg_lite_dev->inner = rpmsg_lite_dev_inner;
        rpmsg_lite_rebuild_endpoint_list(rpmsg_lite_dev);
    }
    rpmsg_lite_dev->status = 1;
    return rpmsg_lite_dev;
}

struct rpmsg_lite_inner_instance *rpmsg_lite_master_init_inner(void *vring_shmem_addr, size_t vring_shmem_length,
                                                               void *frame_shmem_addr_va, size_t frame_shmem_length,
                                                               unsigned long frame_shmem_addr_pa,
                                                               void (*virtqueue_notify_cb)(struct virtqueue *),
                                                               void (*vq_dis_irq)(void), void (*vq_en_irq)(void),
                                                               int link_id, uint32_t init_flags)
{
    int status;
    void (*callback[2])(struct virtqueue *);
    const char *                      vq_names[2];
    struct vring_alloc_info           ring_info;
    struct virtqueue *                vqs[2];
    void *                            buffer;
    int                               idx, j;
    struct rpmsg_lite_inner_instance *rpmsg_lite_dev = NULL;

    if (RL_VRING_OVERHEAD > vring_shmem_length || vring_shmem_addr == 0)
    {
        return NULL;
    }

    if ((2 * RL_BUFFER_COUNT) > ((RL_WORD_ALIGN_DOWN(frame_shmem_length)) / RL_BUFFER_SIZE) || frame_shmem_addr_va == 0)
    {
        return NULL;
    }

    if (link_id > RL_PLATFORM_HIGHEST_LINK_ID)
    {
        return NULL;
    }

#if defined(RL_USE_STATIC_API) && (RL_USE_STATIC_API == 1)
    if (!static_context)
    {
        return NULL;
    }
    rpmsg_lite_dev = static_context;
#else
    rpmsg_lite_dev = env_allocate_memory(sizeof(struct rpmsg_lite_instance));
    if (!rpmsg_lite_dev)
    {
        return NULL;
    }
#endif

    env_memset(rpmsg_lite_dev, 0, sizeof(struct rpmsg_lite_instance));

    status = env_init();
    if (status != RL_SUCCESS)
    {
#if !(defined(RL_USE_STATIC_API) && (RL_USE_STATIC_API == 1))
        env_free_memory(rpmsg_lite_dev);
#endif
        return NULL;
    }

    /*
     * Since device is RPMSG Remote so we need to manage the
     * shared buffers. Create shared memory pool to handle buffers.
     */
    rpmsg_lite_dev->sh_mem_base      = frame_shmem_addr_va;
    rpmsg_lite_dev->sh_mem_remaining = (RL_WORD_ALIGN_DOWN(frame_shmem_length)) / RL_BUFFER_SIZE;
    rpmsg_lite_dev->sh_mem_total     = rpmsg_lite_dev->sh_mem_remaining;

    /* Initialize names and callbacks*/
    vq_names[0]            = "rx_vq";
    vq_names[1]            = "tx_vq";
    callback[0]            = rpmsg_lite_rx_callback;
    callback[1]            = rpmsg_lite_tx_callback;
    rpmsg_lite_dev->vq_ops = &master_vq_ops;

    /* Create virtqueue for each vring. */
    for (idx = 0; idx < 2; idx++)
    {
        ring_info.phy_addr =
            (void *)((unsigned long)vring_shmem_addr + (unsigned long)((idx == 0) ? (0) : (VRING_SIZE)));
        ring_info.align     = VRING_ALIGN;
        ring_info.num_descs = RL_BUFFER_COUNT;

        env_memset((void *)ring_info.phy_addr, 0x00, vring_size(ring_info.num_descs, ring_info.align));

#if defined(RL_USE_STATIC_API) && (RL_USE_STATIC_API == 1)
        status = virtqueue_create_static(RL_GET_VQ_ID(link_id, idx), (char *)vq_names[idx], &ring_info, callback[idx],
                                         virtqueue_notify_cb, &vqs[idx],
                                         (struct vq_static_context *)&rpmsg_lite_dev->vq_ctxt[idx]);
#else
        status = virtqueue_create(RL_GET_VQ_ID(link_id, idx), (char *)vq_names[idx], &ring_info, callback[idx],
                                  virtqueue_notify_cb, &vqs[idx]);
#endif /* RL_USE_STATIC_API */

        if (status == RL_SUCCESS)
        {
            /* Initialize vring control block in virtqueue. */
            vq_ring_init(vqs[idx]);

            /* Disable callbacks - will be enabled by the application
             * once initialization is completed.
             */
            virtqueue_disable_cb(vqs[idx]);
        }
        else
        {
#if !(defined(RL_USE_STATIC_API) && (RL_USE_STATIC_API == 1))
            env_free_memory(rpmsg_lite_dev);
#endif
            return NULL;
        }

        /* virtqueue has reference to the RPMsg Lite instance */
        vqs[idx]->priv                 = (void *)rpmsg_lite_dev;
        vqs[idx]->offset_pa_to_va      = (unsigned long)frame_shmem_addr_va - (unsigned long)frame_shmem_addr_pa;
        vqs[idx]->vq_disable_interrupt = vq_dis_irq;
        vqs[idx]->vq_enable_interrupt  = vq_en_irq;
    }

    status = env_create_mutex((LOCK *)&rpmsg_lite_dev->lock, 1);
    if (status != RL_SUCCESS)
    {
#if !(defined(RL_USE_STATIC_API) && (RL_USE_STATIC_API == 1))
        env_free_memory(rpmsg_lite_dev);
#endif
        return NULL;
    }

    // FIXME - a better way to handle this , tx for master is rx for remote and vice versa.
    rpmsg_lite_dev->tvq = vqs[1];
    rpmsg_lite_dev->rvq = vqs[0];

    for (j = 0; j < 2; j++)
    {
        for (idx = 0; ((idx < vqs[j]->vq_nentries) && (idx < rpmsg_lite_dev->sh_mem_total)); idx++)
        {
            /* Initialize TX virtqueue buffers for remote device */
            buffer = rpmsg_lite_dev->sh_mem_remaining
                         ? (rpmsg_lite_dev->sh_mem_base
                            + RL_BUFFER_SIZE * (rpmsg_lite_dev->sh_mem_total - rpmsg_lite_dev->sh_mem_remaining--))
                         : (RL_NULL);

            RL_ASSERT(buffer);

            env_memset(buffer, 0x00, RL_BUFFER_SIZE);
            // map va to pa
            buffer = (void *)(buffer - frame_shmem_addr_va + frame_shmem_addr_pa);
            if (vqs[j] == rpmsg_lite_dev->rvq)
            {
                status = virtqueue_fill_avail_buffers(vqs[j], buffer, RL_BUFFER_SIZE);
            }
            else if (vqs[j] == rpmsg_lite_dev->tvq)
            {
                status = virtqueue_fill_used_buffers(vqs[j], buffer, RL_BUFFER_SIZE);
            }
            else
            {
                RL_ASSERT(0); /* should not happen */
            }

            if (status != RL_SUCCESS)
            {
                /* Clean up! */
                env_delete_mutex(rpmsg_lite_dev->lock);
#if !(defined(RL_USE_STATIC_API) && (RL_USE_STATIC_API == 1))
                env_free_memory(rpmsg_lite_dev);
#endif
                return NULL;
            }
        }
    }

    /* Install ISRs */
    platform_init_interrupt(rpmsg_lite_dev->rvq->vq_queue_index, rpmsg_lite_dev->rvq);
    platform_init_interrupt(rpmsg_lite_dev->tvq->vq_queue_index, rpmsg_lite_dev->tvq);
    vq_disable_interrupt(rpmsg_lite_dev->rvq);
    vq_disable_interrupt(rpmsg_lite_dev->tvq);
    rpmsg_lite_dev->link_state = 1;
    vq_enable_interrupt(rpmsg_lite_dev->rvq);
    vq_enable_interrupt(rpmsg_lite_dev->tvq);

    CamOsTsemInit(&rpmsg_lite_dev->linkup_sem, 1);
    /*
     * the kick is moved out of master init, it is after creating ns now.
     */
    // virtqueue_kick(rpmsg_lite_dev->rvq);
    return rpmsg_lite_dev;
}

struct rpmsg_lite_instance *rpmsg_lite_master_init(void *vring_shmem_addr, size_t vring_shmem_length,
                                                   void *frame_shmem_addr_va, size_t frame_shmem_length,
                                                   unsigned long frame_shmem_addr_pa,
                                                   void (*virtqueue_notify_cb)(struct virtqueue *),
                                                   void (*vq_dis_irq)(void), void (*vq_en_irq)(void), int link_id,
                                                   uint32_t init_flags)
{
    struct rpmsg_lite_inner_instance *rpmsg_lite_dev_inner = rpmsg_lite_master_init_inner(
        vring_shmem_addr, vring_shmem_length, frame_shmem_addr_va, frame_shmem_length, frame_shmem_addr_pa,
        virtqueue_notify_cb, vq_dis_irq, vq_en_irq, link_id, init_flags);
    return rpmsg_lite_dev_inner == 0 ? RL_NULL : rpmsg_create_outer(link_id, rpmsg_lite_dev_inner);
}

void rpmsg_stat_init(struct rpmsg_lite_inner_instance *rpmsg_lite_dev)
{
    rpmsg_lite_dev->tvq->stat                 = &rpmsg_lite_dev->stat->vq_stat[0];
    rpmsg_lite_dev->tvq->stat->msg_level      = rpmsg_lite_dev->tvq->vq_nentries;
    rpmsg_lite_dev->tvq->stat->msg_level_mask = 0xFFFFFFFF;

    rpmsg_lite_dev->rvq->stat = &rpmsg_lite_dev->stat->vq_stat[1];
}

struct rpmsg_lite_inner_instance *rpmsg_lite_remote_init_inner(void *shmem_addr,
                                                               void (*virtqueue_notify_cb)(struct virtqueue *),
                                                               void (*vq_dis_irq)(void), void (*vq_en_irq)(void),
                                                               int link_id, uint32_t init_flags)
{
    int status;
    void (*callback[2])(struct virtqueue *);
    const char *                      vq_names[2];
    struct vring_alloc_info           ring_info;
    struct virtqueue *                vqs[2];
    int                               idx;
    struct rpmsg_lite_inner_instance *rpmsg_lite_dev_inner = NULL;

    if (link_id > RL_PLATFORM_HIGHEST_LINK_ID)
    {
        return NULL;
    }

    if (!shmem_addr)
    {
        return NULL;
    }

    rpmsg_lite_dev_inner = env_allocate_memory(sizeof(struct rpmsg_lite_inner_instance));
    if (!rpmsg_lite_dev_inner)
    {
        return NULL;
    }

    env_memset(rpmsg_lite_dev_inner, 0, sizeof(struct rpmsg_lite_inner_instance));

    rpmsg_lite_dev_inner->rl_inner_endpoints = global_rl_inner_endpoints[link_id];

    status = env_init();
    if (status != RL_SUCCESS)
    {
        env_free_memory(rpmsg_lite_dev_inner);
        return NULL;
    }

    vq_names[0]                  = "tx_vq"; /* swapped in case of remote */
    vq_names[1]                  = "rx_vq";
    callback[0]                  = rpmsg_lite_tx_callback;
    callback[1]                  = rpmsg_lite_rx_callback;
    rpmsg_lite_dev_inner->vq_ops = &remote_vq_ops;

    /* Create virtqueue for each vring. */
    for (idx = 0; idx < 2; idx++)
    {
        ring_info.phy_addr  = (void *)((unsigned long)shmem_addr + (unsigned long)((idx == 0) ? (0) : (VRING_SIZE)));
        ring_info.align     = VRING_ALIGN;
        ring_info.num_descs = RL_BUFFER_COUNT;

        status = virtqueue_create(RL_GET_VQ_ID(link_id, idx), (char *)vq_names[idx], &ring_info, callback[idx],
                                  virtqueue_notify_cb, &vqs[idx]);

        if (status != RL_SUCCESS)
        {
            env_free_memory(rpmsg_lite_dev_inner);
            return NULL;
        }

        /* virtqueue has reference to the RPMsg Lite instance */
        vqs[idx]->priv = (void *)rpmsg_lite_dev_inner;
    }

    status = env_create_mutex((LOCK *)&rpmsg_lite_dev_inner->lock, 1);
    if (status != RL_SUCCESS)
    {
        env_free_memory(rpmsg_lite_dev_inner);
        return NULL;
    }

    // FIXME - a better way to handle this , tx for master is rx for remote and vice versa.
    rpmsg_lite_dev_inner->tvq = vqs[0];
    rpmsg_lite_dev_inner->rvq = vqs[1];

    /* Install ISRs */
    platform_init_interrupt(rpmsg_lite_dev_inner->rvq->vq_queue_index, rpmsg_lite_dev_inner->rvq);
    platform_init_interrupt(rpmsg_lite_dev_inner->tvq->vq_queue_index, rpmsg_lite_dev_inner->tvq);
    vq_disable_interrupt(rpmsg_lite_dev_inner->rvq);
    vq_disable_interrupt(rpmsg_lite_dev_inner->tvq);
    rpmsg_lite_dev_inner->link_state = 0;
    vq_enable_interrupt(rpmsg_lite_dev_inner->rvq);
    vq_enable_interrupt(rpmsg_lite_dev_inner->tvq);

    rpmsg_lite_dev_inner->stat = rpmsg_stat_alloc();
    rpmsg_stat_init(rpmsg_lite_dev_inner);

    CamOsTsemInit(&rpmsg_lite_dev_inner->linkup_sem, 0);

    return rpmsg_lite_dev_inner;
}

struct rpmsg_lite_instance *rpmsg_lite_remote_init(void *shmem_addr, void (*virtqueue_notify_cb)(struct virtqueue *),
                                                   void (*vq_dis_irq)(void), void (*vq_en_irq)(void), int link_id,
                                                   uint32_t init_flags)
{
    struct rpmsg_lite_inner_instance *rpmsg_lite_dev_inner;

    rpmsg_lite_dev_inner =
        rpmsg_lite_remote_init_inner(shmem_addr, virtqueue_notify_cb, vq_dis_irq, vq_en_irq, link_id, init_flags);
    return rpmsg_lite_dev_inner == 0 ? RL_NULL : rpmsg_create_outer(link_id, rpmsg_lite_dev_inner);
}

/*******************************************

 mmmm   mmmmmm mmmmm  mm   m mmmmm mmmmmmm
 #   "m #        #    #"m  #   #      #
 #    # #mmmmm   #    # #m #   #      #
 #    # #        #    #  # #   #      #
 #mmm"  #mmmmm mm#mm  #   ## mm#mm    #

********************************************/

static int rpmsg_lite_inner_deinit(struct rpmsg_lite_inner_instance *rpmsg_lite_dev_inner)
{
    if (!rpmsg_lite_dev_inner)
    {
        return RL_ERR_PARAM;
    }

    if (!(rpmsg_lite_dev_inner->rvq && rpmsg_lite_dev_inner->tvq && rpmsg_lite_dev_inner->lock))
    {
        /* ERROR - trying to initialize uninitialized RPMSG? */
        RL_ASSERT((rpmsg_lite_dev_inner->rvq && rpmsg_lite_dev_inner->tvq && rpmsg_lite_dev_inner->lock));
        return RL_ERR_PARAM;
    }

    global_rl_inner_endpoints[RL_GET_LINK_ID(rpmsg_lite_dev_inner->tvq->vq_queue_index)] =
        rpmsg_lite_dev_inner->rl_inner_endpoints;

    CamOsTsemDeinit(&rpmsg_lite_dev_inner->linkup_sem);
    vq_disable_interrupt(rpmsg_lite_dev_inner->rvq);
    vq_disable_interrupt(rpmsg_lite_dev_inner->tvq);
    rpmsg_lite_dev_inner->link_state = 0;
    vq_enable_interrupt(rpmsg_lite_dev_inner->rvq);
    vq_enable_interrupt(rpmsg_lite_dev_inner->tvq);

    platform_deinit_interrupt(rpmsg_lite_dev_inner->rvq->vq_queue_index);
    platform_deinit_interrupt(rpmsg_lite_dev_inner->tvq->vq_queue_index);

#if defined(RL_USE_STATIC_API) && (RL_USE_STATIC_API == 1)
    virtqueue_free_static(rpmsg_lite_dev_inner->rvq);
    virtqueue_free_static(rpmsg_lite_dev_inner->tvq);
#else
    virtqueue_free(rpmsg_lite_dev_inner->rvq);
    virtqueue_free(rpmsg_lite_dev_inner->tvq);
#endif /* RL_USE_STATIC_API */

    env_delete_mutex(rpmsg_lite_dev_inner->lock);

    if (rpmsg_lite_dev_inner->stat != 0)
        rpmsg_stat_free(rpmsg_lite_dev_inner->stat);

#if !(defined(RL_USE_STATIC_API) && (RL_USE_STATIC_API == 1))
    env_free_memory(rpmsg_lite_dev_inner);
#endif /* RL_USE_STATIC_API */

    env_deinit();

    return RL_SUCCESS;
}

int rpmsg_lite_deinit(struct rpmsg_lite_instance *rpmsg_lite_dev)
{
    struct llist *rl_ept_lut_head;

    CamOsMutexLock(&rpmsg_lite_dev->mutex);

    rpmsg_lite_dev->status = 0;
    rl_ept_lut_head        = rpmsg_lite_dev->rl_endpoints;
    while (rl_ept_lut_head)
    {
        struct rpmsg_lite_endpoint *rl_ept = (struct rpmsg_lite_endpoint *)rl_ept_lut_head->data;
        env_queue_disable(rl_ept->inner->rx_cb_data);
        rl_ept_lut_head = rl_ept_lut_head->next;
    }

    rpmsg_lite_inner_deinit(rpmsg_lite_dev->inner);

    CamOsMutexUnlock(&rpmsg_lite_dev->mutex);

    return RL_SUCCESS;
}
