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

#ifndef _RPMSG_LITE_H
#define _RPMSG_LITE_H

#if defined(__cplusplus)
extern "C" {
#endif

#include "virtqueue.h"

//! @addtogroup rpmsg_lite
//! @{

/*******************************************************************************
 * Definitions
 ******************************************************************************/

#define RL_VERSION "2.0.0" /*!< Current RPMsg Lite version */

/* Shared memory "allocator" parameters */
#define RL_WORD_SIZE (sizeof(unsigned long))
#define RL_WORD_ALIGN_UP(a)                                                                                \
    (((((unsigned long)a) & (RL_WORD_SIZE - 1)) != 0) ? ((((unsigned long)a) & (~(RL_WORD_SIZE - 1))) + 4) \
                                                      : ((unsigned long)a))
#define RL_WORD_ALIGN_DOWN(a)                                                                        \
    (((((unsigned long)a) & (RL_WORD_SIZE - 1)) != 0) ? (((unsigned long)a) & (~(RL_WORD_SIZE - 1))) \
                                                      : ((unsigned long)a))

/* Definitions for device types , null pointer, etc.*/
#define RL_SUCCESS     (0)
#define RL_NULL        ((void *)0)
#define RL_REMOTE      (0)
#define RL_MASTER      (1)
#define RL_TRUE        (1)
#define RL_FALSE       (0)
#define RL_ADDR_ANY    (0xFFFFFFFF)
#define RPMSG_ADDR_ANY RL_ADDR_ANY
#define RL_RELEASE     (0)
#define RL_HOLD        (1)
#define RL_DONT_BLOCK  (0)
#define RL_BLOCK       (0xFFFFFFFF)

/* Error macros. */
#define RL_ERRORS_BASE   (-5000)
#define RL_ERR_NO_MEM    (RL_ERRORS_BASE - 1)
#define RL_ERR_BUFF_SIZE (RL_ERRORS_BASE - 2)
#define RL_ERR_PARAM     (RL_ERRORS_BASE - 3)
#define RL_ERR_DEV_ID    (RL_ERRORS_BASE - 4)
#define RL_ERR_MAX_VQ    (RL_ERRORS_BASE - 5)
#define RL_ERR_NO_BUFF   (RL_ERRORS_BASE - 6)
#define RL_NOT_READY     (RL_ERRORS_BASE - 7)
#define RL_ALREADY_DONE  (RL_ERRORS_BASE - 8)

/* Init flags */
#define RL_NO_FLAGS (0)

/*! \typedef rl_ept_rx_cb_t
    \brief Receive callback function type.
*/
typedef int (*rl_ept_rx_cb_t)(void *payload, int payload_len, unsigned long src, void *priv);
#define rpmsg_rx_cb_t rl_ept_rx_cb_t

/*!
 * RPMsg Lite Endpoint structure
 */
struct rpmsg_lite_endpoint
{
    struct rpmsg_lite_inner_endpoint *inner;
    void *                            instance_dev;
};

struct rpmsg_lite_endpoint;
struct rpmsg_lite_instance;
typedef struct rpmsg_lite_endpoint rpmsg_endpoint_t;

/*!
 * RPMsg Lite Endpoint static context
 */
#if defined(RL_USE_STATIC_API) && (RL_USE_STATIC_API == 1)
struct rpmsg_lite_ept_static_context
{
    struct rpmsg_lite_endpoint ept;  /*!< memory for endpoint structure */
    struct llist               node; /*!< memory for linked list node structure */
};
#endif

/*******************************************************************************
 * API
 ******************************************************************************/

int  rpmsg_lite_get_ept_num(struct rpmsg_lite_instance *rpmsg_lite_dev);
void rpmsg_lite_dump_ept(struct rpmsg_lite_instance *rpmsg_lite_dev);

/* Exported API functions */

/*!
 *
 * @brief Waits for RPMsg-Lite instance be linked up.
 *
 * @param rpmsg_lite_dev    RPMsg-Lite instance
 *
 * @return Status of function execution, 0 on success.
 *
 */
int rpmsg_lite_wait_for(struct rpmsg_lite_instance *rpmsg_lite_dev);

/*!
 *
 * @brief Waits for RPMsg-Lite instance be linked up.
 *
 * @param rpmsg_lite_dev    RPMsg-Lite instance
 * @param timeout_msec      Integer, wait upto timeout_msec ms
 *
 * @return Status of function execution, 0 on success.
 *
 */
int rpmsg_lite_wait_for_timeout(struct rpmsg_lite_instance *rpmsg_lite_dev, unsigned int timeout_msec);

/*!
 *
 * @brief Gets the number of elements in the virtqueue of RPMsg-Lite instance.
 *
 * @param rpmsg_lite_dev    RPMsg-Lite instance
 *
 * @return The number of elements in the virtqueue of RPMsg-Lite instance.
 *
 */
int rpmsg_lite_get_instance_vq_nentries(struct rpmsg_lite_instance *rpmsg_lite_dev);

/*!
 *
 * @brief Gets the address of endpoint.
 *
 * @param ept               Pointer to endpoint
 *
 * @return The address of endpoint.
 *
 */
unsigned long rpmsg_lite_get_endpoint_addr(struct rpmsg_lite_endpoint *ept);

/*!
 *
 * @brief Gets the status of RPMsg-Lite instance.
 *
 * @param rpmsg_lite_dev    RPMsg-Lite instance
 *
 * @return The status of RPMsg-Lite instance, 1 on ready.
 *
 */
int rpmsg_lite_instance_is_ready(struct rpmsg_lite_instance *rpmsg_lite_dev);

struct virtqueue *rpsmg_lite_get_vq(struct rpmsg_lite_instance *rpmsg_lite_dev, int i);

/*!
 * @brief Initializes the RPMsg-Lite communication stack.
 * Must be called prior to any other RPMSG lite API.
 * To be called by the master side.
 *
 * @param shmem_addr       Shared memory base used for this instance of RPMsg-Lite
 * @param shmem_length     Length of memory area given by previous parameter
 * @param link_id          Link ID used to define the rpmsg-lite instance, see rpmsg_platform.h
 * @param init_flags       Initialization flags
 * @param static_context   RPMsg-Lite preallocated context pointer, used in case of static api (RL_USE_STATIC_API)
 *
 * @return  New RPMsg-Lite instance pointer or NULL.
 *
 */
#if defined(RL_USE_STATIC_API) && (RL_USE_STATIC_API == 1)
struct rpmsg_lite_instance *rpmsg_lite_master_init(void *vring_shmem_addr, size_t vring_shmem_length,
                                                   void *frame_shmem_addr_va, size_t frame_shmem_length,
                                                   unsigned long frame_shmem_addr_pa,
                                                   void (*virtqueue_notify_cb)(struct virtqueue *),
                                                   void (*vq_dis_irq)(void), void (*vq_en_irq)(void), int link_id,
                                                   uint32_t init_flags, struct rpmsg_lite_instance *static_context);
#else
struct rpmsg_lite_instance *rpmsg_lite_master_init(void *vring_shmem_addr, size_t vring_shmem_length,
                                                   void *frame_shmem_addr_va, size_t frame_shmem_length,
                                                   unsigned long frame_shmem_addr_pa,
                                                   void (*virtqueue_notify_cb)(struct virtqueue *),
                                                   void (*vq_dis_irq)(void), void (*vq_en_irq)(void), int link_id,
                                                   uint32_t init_flags);
#endif

/**
 * @brief Initializes the RPMsg-Lite communication stack.
 * Must be called prior to any other RPMsg-Lite API.
 * To be called by the remote side.
 *
 * @param shmem_addr       Shared memory base used for this instance of RPMsg-Lite
 * @param link_id          Link ID used to define the rpmsg-lite instance, see rpmsg_platform.h
 * @param init_flags       Initialization flags
 *
 * @return  New RPMsg-Lite instance pointer or NULL.
 *
 */
#if defined(RL_USE_STATIC_API) && (RL_USE_STATIC_API == 1)
struct rpmsg_lite_instance *rpmsg_lite_remote_init(void *shmem_addr, void (*virtqueue_notify_cb)(struct virtqueue *),
                                                   void (*vq_dis_irq)(void), void (*vq_en_irq)(void), int link_id,
                                                   uint32_t init_flags, struct rpmsg_lite_instance *static_context);
#else
struct rpmsg_lite_instance *rpmsg_lite_remote_init(void *shmem_addr, void (*virtqueue_notify_cb)(struct virtqueue *),
                                                   void (*vq_dis_irq)(void), void (*vq_en_irq)(void), int link_id,
                                                   uint32_t init_flags);
#endif

/*!
 *
 * @brief Deinitialized the RPMsg-Lite communication stack
 * This function always succeeds.
 * rpmsg_lite_init() can be called again after this
 * function has been called.
 *
 * @param rpmsg_lite_dev    RPMsg-Lite instance
 *
 * @return Status of function execution, RL_SUCCESS on success.
 */
int rpmsg_lite_deinit(struct rpmsg_lite_instance *rpmsg_lite_dev);

/*!
 * @brief Create a new rpmsg endpoint, which can be used
 * for communication.
 *
 * @param rpmsg_lite_dev    RPMsg-Lite instance
 * @param addr              Desired address, RL_ADDR_ANY for automatic selection
 * @param rx_cb             Callback function called on receive
 * @param rx_cb_data        Callback data pointer, passed to rx_cb
 * @param ept_context       Endpoint preallocated context pointer, used in case of static api (RL_USE_STATIC_API)
 *
 * @return RL_NULL on error, new endpoint pointer on success.
 *
 */
#if defined(RL_USE_STATIC_API) && (RL_USE_STATIC_API == 1)
struct rpmsg_lite_endpoint *rpmsg_lite_create_ept(struct rpmsg_lite_instance *rpmsg_lite_dev, unsigned long addr,
                                                  rl_ept_rx_cb_t rx_cb, void *rx_cb_data,
                                                  struct rpmsg_lite_ept_static_context *ept_context);
#else
struct rpmsg_lite_endpoint *rpmsg_lite_create_ept(struct rpmsg_lite_instance *rpmsg_lite_dev, unsigned long addr,
                                                  rl_ept_rx_cb_t rx_cb, void *rx_cb_data);
#endif

/*!
 * @brief This function deletes rpmsg endpoint and performs cleanup.
 *
 * @param rpmsg_lite_dev    RPMsg-Lite instance
 * @param rl_ept            Pointer to endpoint to destroy
 *
 */
int rpmsg_lite_destroy_ept(struct rpmsg_lite_instance *rpmsg_lite_dev, struct rpmsg_lite_endpoint *rl_ept);

/*!
 *
 * @brief Sends a message contained in data field of length size
 * to the remote endpoint with address dst.
 * ept->addr is used as source address in the rpmsg header
 * of the message being sent.
 *
 * @param rpmsg_lite_dev    RPMsg-Lite instance
 * @param ept               Sender endpoint
 * @param dst               Remote endpoint address
 * @param data              Payload buffer
 * @param size              Size of payload, in bytes
 * @param timeout           Timeout in ms, 0 if nonblocking
 *
 * @return Status of function execution, RL_SUCCESS on success.
 *
 */
int rpmsg_lite_send(struct rpmsg_lite_instance *rpmsg_lite_dev, struct rpmsg_lite_endpoint *ept, unsigned long dst,
                    char *data, unsigned long size, unsigned long timeout);

/*!
 * @brief Function to get the link state
 *
 * @param rpmsg_lite_dev    RPMsg-Lite instance
 *
 * @return True when link up, false when down.
 *
 */
int rpmsg_lite_is_link_up(struct rpmsg_lite_instance *rpmsg_lite_dev);

#if defined(RL_API_HAS_ZEROCOPY) && (RL_API_HAS_ZEROCOPY == 1)

/*!
 * @brief Releases the rx buffer for future reuse in vring.
 * This API can be called at process context when the
 * message in rx buffer is processed.
 *
 * @param rpmsg_lite_dev    RPMsg-Lite instance
 * @param rxbuf             Rx buffer with message payload
 *
 * @return Status of function execution, RL_SUCCESS on success.
 */
int rpmsg_lite_release_rx_buffer(struct rpmsg_lite_instance *rpmsg_lite_dev, void *rxbuf);

/*!
 * @brief Allocates the tx buffer for message payload.
 *
 * This API can only be called at process context to get the tx buffer in vring. By this way, the
 * application can directly put its message into the vring tx buffer without copy from an application buffer.
 * It is the application responsibility to correctly fill the allocated tx buffer by data and passing correct
 * parameters to the rpmsg_lite_send_nocopy() function to perform data no-copy-send mechanism.
 *
 * @param     rpmsg_lite_dev    RPMsg-Lite instance
 * @param[in] size              Pointer to store maximum payload size available
 * @param[in] timeout           Integer, wait upto timeout ms or not for buffer to become available
 *
 * @return The tx buffer address on success and NULL on failure.
 *
 * @see rpmsg_lite_send_nocopy
 */
void *rpmsg_lite_alloc_tx_buffer(struct rpmsg_lite_instance *rpmsg_lite_dev, unsigned long *size,
                                 unsigned long timeout);

/*!
 * @brief Sends a message in tx buffer allocated by rpmsg_lite_alloc_tx_buffer()
 *
 * This function sends txbuf of length len to the remote dst address,
 * and uses ept->addr as the source address.
 * The application has to take the responsibility for:
 *  1. tx buffer allocation (rpmsg_lite_alloc_tx_buffer())
 *  2. filling the data to be sent into the pre-allocated tx buffer
 *  3. not exceeding the buffer size when filling the data
 *  4. data cache coherency
 *
 * After the rpmsg_lite_send_nocopy() function is issued the tx buffer is no more owned
 * by the sending task and must not be touched anymore unless the rpmsg_lite_send_nocopy()
 * function fails and returns an error.
 *
 * @param rpmsg_lite_dev    RPMsg-Lite instance
 * @param[in] ept           Sender endpoint pointer
 * @param[in] dst           Destination address
 * @param[in] data          TX buffer with message filled
 * @param[in] size          Length of payload
 *
 * @return 0 on success and an appropriate error value on failure.
 *
 * @see rpmsg_lite_alloc_tx_buffer
 */
int rpmsg_lite_send_nocopy(struct rpmsg_lite_instance *rpmsg_lite_dev, struct rpmsg_lite_endpoint *ept,
                           unsigned long dst, void *data, unsigned long size);
#endif /* RL_API_HAS_ZEROCOPY */

/*!
 * @brief Function to mask master notification
 *
 * @param rpmsg_lite_dev    RPMsg-Lite instance
 * @param tx                1: mask master tx notification, 0: mask master rx notification
 * @param mask              1: mask, 0:unmask
 *
 * @return None
 *
 */
void rpmsg_lite_notify_mask(struct rpmsg_lite_instance *rpmsg_lite_dev, unsigned char tx, unsigned char mask);

void *rpmsg_lite_get_ept_rx_cb_data(struct rpmsg_lite_endpoint *ept);

//! @}

#if defined(__cplusplus)
}
#endif

#endif /* _RPMSG_LITE_H */
