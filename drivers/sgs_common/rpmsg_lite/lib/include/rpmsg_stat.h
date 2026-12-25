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

#ifndef _RPMSG_STAT_H
#define _RPMSG_STAT_H

#if defined(__cplusplus)
extern "C" {
#endif

#include "virtqueue.h"
#include "cam_os_wrapper.h"

//! @addtogroup rpmsg_stat
//! @{

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/*!
 * virtqueue statistics
 */
struct virtqueue_stat
{
    u32 count;
    u32 max_buf;
    u32 msg_level_mask;
    u16 msg_level;
    u16 last_avail_idx;
};

/*!
 * rpmsg statistics
 */
struct rpmsg_virtqueue_stat
{
    struct virtqueue_stat vq_stat[2];
};

struct rpmsg_virtqueue_stat *rpmsg_stat_alloc(void);
void                         rpmsg_stat_free(struct rpmsg_virtqueue_stat *stat);
void                         rpmsg_stat_count_inc(struct virtqueue *vq);
void                         rpmsg_stat_max_buf(struct virtqueue *vq, u32 len);
void                         rpmsg_stat_max_level(struct virtqueue *vq);
void                         rpmsg_stat_min_level(struct virtqueue *vq);

//! @}

#if defined(__cplusplus)
}
#endif

#endif /* _RPMSG_STAT_H */
