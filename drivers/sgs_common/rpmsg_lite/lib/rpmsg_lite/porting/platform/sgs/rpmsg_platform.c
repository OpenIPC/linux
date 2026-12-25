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

#include <string.h>
#include "rpmsg_platform.h"
#include "rpmsg_env.h"

//#include "drv_dualos.h"
#include "cam_os_wrapper.h"
//#include "cam_inter_os.h"

//#include "ms_platform.h"
//#include "registers.h"

#ifdef CONFIG_CPU_ARCH_RISCV
#include "riscv_intc.h"
#endif

static int   isr_counter     = 0;
static int   disable_counter = 0;
static void *lock;

int platform_init_interrupt(int vq_id, void *isr_data)
{
    /* Register ISR to environment layer */
    env_register_isr(vq_id, isr_data);

    env_lock_mutex(lock);

    RL_ASSERT(0 <= isr_counter);
    isr_counter++;

    env_unlock_mutex(lock);

    return 0;
}

int platform_deinit_interrupt(int vq_id)
{
    env_lock_mutex(lock);

    RL_ASSERT(0 < isr_counter);
    isr_counter--;

    /* Unregister ISR from environment layer */
    env_unregister_isr(vq_id);

    env_unlock_mutex(lock);

    return 0;
}

void rpmsg_platform_notify(int vq_id) {}

/*
 * RPMSG Interrrupt handler
 */
void rpmsg_handler(void)
{
    /*
     * To simplfy the design, We don't known which virtqueue triggers
     * the interrupt, so let's iterate all the virtqueues.
     */
    env_isr(0);
    env_isr(1);

    return;
}

/**
 * platform_time_delay
 *
 * @param num_msec Delay time in ms.
 *
 * This is not an accurate delay, it ensures at least num_msec passed when return.
 */
void platform_time_delay(int num_msec)
{
    CamOsMsSleep(num_msec);
}

/**
 * platform_in_isr
 *
 * Return whether CPU is processing IRQ
 *
 * @return True for IRQ, false otherwise.
 *
 */
int platform_in_isr(void)
{
    return CamOsInInterrupt() == CAM_OS_OK;
}

/**
 * platform_interrupt_enable
 *
 * Enable peripheral-related interrupt with passed priority and type.
 *
 * @param vq_id Vector ID that need to be converted to IRQ number
 * @param trigger_type IRQ active level
 * @param trigger_type IRQ priority
 *
 * @return vq_id. Return value is never checked..
 *
 */
int platform_interrupt_enable(unsigned int vq_id)
{
    RL_ASSERT(0 < disable_counter);

    disable_counter--;
    if (!disable_counter)
    {
        // not used
    }
    return vq_id;
}

/**
 * platform_interrupt_disable
 *
 * Disable peripheral-related interrupt.
 *
 * @param vq_id Vector ID that need to be converted to IRQ number
 *
 * @return vq_id. Return value is never checked.
 *
 */
int platform_interrupt_disable(unsigned int vq_id)
{
    RL_ASSERT(0 <= disable_counter);

    if (!disable_counter)
    {
        // not used
    }

    disable_counter++;
    return vq_id;
}

/**
 * platform_map_mem_region
 *
 * Dummy implementation
 *
 */
void platform_map_mem_region(unsigned int vrt_addr, unsigned int phy_addr, unsigned int size, unsigned int flags) {}

/**
 * platform_cache_all_flush_invalidate
 *
 * Dummy implementation
 *
 */
void platform_cache_all_flush_invalidate(void) {}

/**
 * platform_cache_disable
 *
 * Dummy implementation
 *
 */
void platform_cache_disable(void) {}

/**
 * platform_vatopa
 *
 * Dummy implementation
 *
 */
unsigned long platform_vatopa(void *addr)
{
    // return ((unsigned long)MsVA2PA(addr));
    return (unsigned long)addr;
}

/**
 * platform_patova
 *
 * Dummy implementation
 *
 */
void *platform_patova(unsigned long addr)
{
    // return ((void *)MsPA2VA((void *)addr));
    return (void *)addr;
}

/**
 * platform_init
 *
 * platform/environment init
 */
int platform_init(void)
{
    /* Create lock used in multi-instanced RPMsg */
    env_create_mutex(&lock, 1);

    return 0;
}

/**
 * platform_deinit
 *
 * platform/environment deinit process
 */
int platform_deinit(void)
{
    /* Delete lock used in multi-instanced RPMsg */
    env_delete_mutex(lock);
    lock = NULL;
    return 0;
}
