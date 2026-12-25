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

#ifndef _MACHINE_SYSTEM_H
#define _MACHINE_SYSTEM_H

/*
 * Linux requires the ALIGN to 0x1000(4KB) instead of 0x80
 */
#ifndef VRING_ALIGN
#define VRING_ALIGN (0x1000)
#endif

/* contains pool of descriptors and two circular buffers */
#ifndef VRING_SIZE
#define VRING_SIZE (0x3000)
#endif

#ifndef RL_MAX_DELAY
#define RL_MAX_DELAY (0xFFFFFFFF)
#endif

/* size of shared memory + 2*VRING size */
#define RL_VRING_OVERHEAD (2 * VRING_SIZE)

#define RL_GET_VQ_ID(core_id, queue_id) (((queue_id)&0x1) | (((core_id) << 1) & 0xFFFFFFFE))
#define RL_GET_LINK_ID(id)              (((id)&0xFFFFFFFE) >> 1)
#define RL_GET_Q_ID(id)                 ((id)&0x1)

#define RL_PLATFORM_SGS_LINK_ID     (0)
#define RL_PLATFORM_HIGHEST_LINK_ID (8)
#define RL_MAX_INSTANCE             (RL_PLATFORM_HIGHEST_LINK_ID + 1)
#define RL_MAX_VQ_ID                (2 * RL_MAX_INSTANCE)
#define RL_GET_BASE_VQ_ID(link_id)  (2 * (link_id))

/* platform interrupt related functions */
int  platform_init_interrupt(int vector_id, void *isr_data);
int  platform_deinit_interrupt(int vector_id);
int  platform_interrupt_enable(unsigned int vector_id);
int  platform_interrupt_disable(unsigned int vector_id);
int  platform_in_isr(void);
void rpmsg_platform_notify(int vector_id);

/* platform low-level time-delay (busy loop) */
void platform_time_delay(int num_msec);

/* platform memory functions */
void          platform_map_mem_region(unsigned int va, unsigned int pa, unsigned int size, unsigned int flags);
void          platform_cache_all_flush_invalidate(void);
void          platform_cache_disable(void);
unsigned long platform_vatopa(void *addr);
void *        platform_patova(unsigned long addr);

/* platform init/deinit */
int  platform_init(void);
int  platform_deinit(void);
void rpmsg_handler(void);

#endif /* _MACHINE_SYSTEM_H */
