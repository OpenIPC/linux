/*
 * drv_riscv_virtio.h- Sgs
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
#ifndef DRV_RISCV_VIRTIO_H
#define DRV_RISCV_VIRTIO_H

#include <linux/platform_device.h>
#include "virtqueue.h"

int sgs_riscv_virtio_shm_init(void);
int sgs_riscv_virtio_wait_alive(u32 msec);
int sgs_riscv_register_virtio(struct platform_device *pdev);

int  sgs_riscv_unregister_virtio(void);
int  sgs_riscv_unregister_virtio_early(void);
int  sgs_riscv_unregister_virtio_late(void);
bool sgs_riscv_virtio_notify(struct virtqueue *vq);

#endif
