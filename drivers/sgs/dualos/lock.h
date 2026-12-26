/*
 * lock.h- Sgs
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

#ifdef _LINUX_
#ifdef CONFIG_SGS_AMP
#define DUALOS_LOCK_INIT  AMP_LOCK_INIT()
#define DUALOS_LOCK(id)   AMP_LOCK(id)
#define DUALOS_UNLOCK(id) AMP_UNLOCK(id)
#endif
#ifdef CONFIG_LH_RTOS
#include <linux/irqflags.h>
#ifdef CONFIG_SMP
#define DUALOS_LOCK_INIT AMP_LOCK_INIT()
#define DUALOS_LOCK(id)          \
    do                           \
    {                            \
        if (get_cpu() == 0)      \
        {                        \
            local_fiq_disable(); \
        }                        \
        AMP_LOCK(id);            \
    } while (0)
#define DUALOS_UNLOCK(id)            \
    do                               \
    {                                \
        AMP_UNLOCK(id);              \
        if (smp_processor_id() == 0) \
        {                            \
            local_fiq_enable();      \
        }                            \
        put_cpu();                   \
    } while (0)
#else
#define DUALOS_LOCK_INIT
#define DUALOS_LOCK(id)   local_fiq_disable()
#define DUALOS_UNLOCK(id) local_fiq_enable()
#endif
#endif
#else // RTOS
#ifdef __ENABLE_AMP__
#define DUALOS_LOCK_INIT AMP_LOCK_INIT()
#define DUALOS_LOCK      AMP_LOCK()
#define DUALOS_UNLOCK    AMP_UNLOCK()
#else
#define DUALOS_LOCK_INIT
#define DUALOS_LOCK
#define DUALOS_UNLOCK
#endif
#endif
