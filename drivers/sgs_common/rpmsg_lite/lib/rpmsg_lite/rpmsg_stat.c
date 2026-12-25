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

#include "rpmsg_stat.h"
#include "string.h"

#define DATA_CACHE_ENTRY_SIZE 64 // 64 bytes per data cache

ss_phys_addr_t gRpmsgBufAddrPa = 0;

struct rpmsg_virtqueue_stat *rpmsg_stat_alloc(void)
{
    struct rpmsg_virtqueue_stat *ret;
    gRpmsgBufAddrPa =
        CamOsContiguousMemAlloc(CAM_OS_ALIGN_UP(sizeof(struct rpmsg_virtqueue_stat), DATA_CACHE_ENTRY_SIZE));
    if (gRpmsgBufAddrPa == 0)
        CamOsPanic("Failed to allocate rpmsg share memory!\n");

    ret = CamOsMemMap(gRpmsgBufAddrPa, sizeof(struct rpmsg_virtqueue_stat), 0);
    memset(ret, 0, sizeof(struct rpmsg_virtqueue_stat));
    return ret;
}

void rpmsg_stat_free(struct rpmsg_virtqueue_stat *stat)
{
    CamOsMemUnmap(stat, sizeof(struct rpmsg_virtqueue_stat));
    CamOsContiguousMemRelease(gRpmsgBufAddrPa);
}

void rpmsg_stat_count_inc(struct virtqueue *vq)
{
    struct virtqueue_stat *vq_stat = vq->stat;
    vq_stat->count++;
}

void rpmsg_stat_max_buf(struct virtqueue *vq, u32 len)
{
    struct virtqueue_stat *vq_stat = vq->stat;
    vq_stat->max_buf               = CAM_OS_MAX(vq_stat->max_buf, len);
}

void rpmsg_stat_max_level(struct virtqueue *vq)
{
    struct virtqueue_stat *vq_stat = vq->stat;
    vq_stat->msg_level =
        CAM_OS_MAX(vq_stat->msg_level, (vq->vq_ring.avail->idx - vq->vq_available_idx + (1 << 16)) % (1 << 16));
    vq_stat->msg_level_mask |= (1 << (vq_stat->msg_level / (vq->vq_nentries / 32)));
}

void rpmsg_stat_min_level(struct virtqueue *vq)
{
    struct virtqueue_stat *vq_stat = vq->stat;
    vq_stat->msg_level =
        CAM_OS_MIN(vq_stat->msg_level, (vq->vq_ring.avail->idx - vq->vq_available_idx + (1 << 16)) % (1 << 16));
    vq_stat->msg_level_mask &= ~(1 << (vq_stat->msg_level / (vq->vq_nentries / 32)));
}
