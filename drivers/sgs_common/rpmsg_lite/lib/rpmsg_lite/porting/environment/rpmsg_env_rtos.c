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

/**************************************************************************
 * FILE NAME
 *
 *       freertos_env.c
 *
 *
 * DESCRIPTION
 *
 *       This file is FreeRTOS Implementation of env layer for OpenAMP.
 *
 *
 **************************************************************************/

#include "sys_arch_timer.h"
#include "sys_MsWrapper_cus_os_util.h"
#include "cam_os_wrapper.h"
#include "rpmsg_env.h"
#include "rpmsg_platform.h"
#include "rpmsg_lite.h"
#include "virtqueue.h"
#include "rpmsg_compiler.h"

#include <stdlib.h>
#include <string.h>

static int  env_init_counter = 0;
CamOsTsem_t env_sema;

/* Max supported ISR counts */
#define ISR_COUNT (8)
/*!
 * Structure to keep track of registered ISR's.
 */
struct isr_info
{
    void *data;
};
static struct isr_info isr_table[ISR_COUNT];

typedef struct
{
    CamOsSpinlock_t lock;
    int             length;       // capacity of queue
    int             element_size; // size of element
    int             front;        // current head
    int             rear;         // current tail
    int             size;         // current number of elements
    void *          data;         // pointer to array of elements
    int             destroy_flag; // destroy flag of queue
    CamOsTsem_t     semlock;
} util_inner_queue_t;

typedef struct
{
    util_inner_queue_t *inner;
    CamOsMutex_t        mutex;
    int                 refcnt;
} util_queue_t;

/*!
 * env_in_isr
 *
 * @returns - true, if currently in ISR
 *
 */
static int env_in_isr(void)
{
    return platform_in_isr();
}

static util_inner_queue_t *util_inner_queue_create(int length, int element_size)
{
    util_inner_queue_t *inner_uqueue;

    inner_uqueue = (util_inner_queue_t *)CamOsMemAlloc(sizeof(util_inner_queue_t));
    if (inner_uqueue == NULL)
        return NULL;

    inner_uqueue->length       = length;
    inner_uqueue->element_size = element_size;
    inner_uqueue->front        = 0;
    inner_uqueue->rear         = -1;
    inner_uqueue->size         = 0;

    inner_uqueue->data = (void *)CamOsMemCalloc(length, element_size);
    if (inner_uqueue->data == NULL)
    {
        CamOsMemRelease(inner_uqueue);
        return NULL;
    }

    inner_uqueue->destroy_flag = 0;

    CamOsSpinInit(&inner_uqueue->lock);
    CamOsTsemInit(&inner_uqueue->semlock, 0);
    return inner_uqueue;
}

static int util_inner_queue_delete(void *queue)
{
    util_inner_queue_t *inner_uqueue = (util_inner_queue_t *)queue;

    if (inner_uqueue == NULL)
        return -1;

    if (inner_uqueue->data != NULL)
        CamOsMemRelease(inner_uqueue->data);

    CamOsTsemDeinit(&inner_uqueue->semlock);
    CamOsMemRelease(inner_uqueue);
    return 0;
}

static util_queue_t *util_queue_create(int length, int element_size)
{
    util_queue_t *      uqueue;
    util_inner_queue_t *inner_uqueue;

    inner_uqueue = util_inner_queue_create(length, element_size);
    if (inner_uqueue == NULL)
        return NULL;

    uqueue = (util_queue_t *)CamOsMemAlloc(sizeof(util_queue_t));
    if (uqueue == NULL)
    {
        util_inner_queue_delete(inner_uqueue);
        return NULL;
    }

    uqueue->inner = inner_uqueue;
    CamOsMutexInit(&uqueue->mutex);
    uqueue->refcnt = 0;

    return uqueue;
}

static int util_queue_empty(void *queue)
{
    util_queue_t *uqueue = (util_queue_t *)queue;

    if (uqueue == NULL || uqueue->inner == NULL)
        return -1;
    else if (uqueue->inner->size == 0)
        return 1;
    else
        return 0;
}

static int util_queue_full(void *queue)
{
    util_queue_t *uqueue = (util_queue_t *)queue;

    if (uqueue == NULL || uqueue->inner == NULL)
        return -1;
    else if (uqueue->inner->size == uqueue->inner->length)
        return 1;
    else
        return 0;
}

static int util_queue_rebuild_inner(void *queue, int length, int element_size)
{
    util_queue_t *uqueue = (util_queue_t *)queue;

    if (uqueue == NULL || uqueue->inner == NULL)
        return -1;

    util_inner_queue_delete(uqueue->inner);

    uqueue->inner = util_inner_queue_create(length, element_size);
    if (uqueue->inner == NULL)
        return -1;

    return 0;
}

static int util_queue_delete(void *queue)
{
    util_queue_t *uqueue = (util_queue_t *)queue;

    if (uqueue == NULL || uqueue->inner == NULL)
        return -1;

    util_inner_queue_delete(uqueue->inner);

    CamOsMutexDestroy(&uqueue->mutex);
    CamOsMemRelease(uqueue);
    return 0;
}

static int util_queue_size(void *queue)
{
    int           size;
    util_queue_t *uqueue = (util_queue_t *)queue;

    if (uqueue == NULL || uqueue->inner == NULL)
        return 0;

    CamOsSpinLockIrqSave(&uqueue->inner->lock);
    size = uqueue->inner->size;
    CamOsSpinUnlockIrqRestore(&uqueue->inner->lock);
    return size;
}

static int util_queue_put(void *queue, void *msg, unsigned int timeout_ms)
{
    int           ret    = 0;
    util_queue_t *uqueue = (util_queue_t *)queue;

    if (uqueue == NULL || uqueue->inner == NULL)
        return 0;

    do
    {
        CamOsSpinLockIrqSave(&uqueue->inner->lock);
        if (!util_queue_full(uqueue))
        {
            void *pRear;

            uqueue->inner->rear = (uqueue->inner->rear + 1) % uqueue->inner->length;
            pRear               = uqueue->inner->data + uqueue->inner->element_size * uqueue->inner->rear;
            memcpy(pRear, msg, uqueue->inner->element_size);
            uqueue->inner->size++;
            CamOsSpinUnlockIrqRestore(&uqueue->inner->lock);
            CamOsTsemUp(&uqueue->inner->semlock);
            ret = 1;
            break;
        }
        else
        {
            CamOsSpinUnlockIrqRestore(&uqueue->inner->lock);
            if (timeout_ms <= 0 || env_in_isr())
                break;

            CamOsMsSleep(1);
        }
    } while (timeout_ms-- > 0);

    return ret;
}

static int util_queue_get(void *queue, void *msg, unsigned int timeout_ms)
{
    int           ret    = 0;
    util_queue_t *uqueue = (util_queue_t *)queue;

    if (uqueue == NULL || uqueue->inner == NULL)
        return 0;

    if (!env_in_isr())
    {
        CamOsTsemTimedDown(&uqueue->inner->semlock, timeout_ms);
    }
    else
    {
        CamOsPanic("util_queue_get in isr");
    }

    CamOsSpinLockIrqSave(&uqueue->inner->lock);
    if (uqueue->inner->destroy_flag)
    {
        CamOsSpinUnlockIrqRestore(&uqueue->inner->lock);
        /*
         * The regular step to stop the rpmsg worker thread is first call
         * rpmsg_queue_set_destroy_flag_and_wakeup(), and then call
         * CamOsThreadStop(). The purpose of calling sleep() here is to give
         * system a chance to execute CamOsThreadStop() in some extreme cases.
         */
        CamOsUsSleep(1);
        return 0;
    }

    if (!util_queue_empty(uqueue))
    {
        void *pFront;

        pFront = uqueue->inner->data + uqueue->inner->element_size * uqueue->inner->front;
        memcpy(msg, pFront, uqueue->inner->element_size);
        uqueue->inner->front = (uqueue->inner->front + 1) % uqueue->inner->length;
        uqueue->inner->size--;
        ret = 1;
    }
    CamOsSpinUnlockIrqRestore(&uqueue->inner->lock);

    return ret;
}

static void util_queue_set_destroy_flag_and_wakeup(void *queue)
{
    util_queue_t *uqueue = (util_queue_t *)queue;

    if (uqueue == NULL || uqueue->inner == NULL)
        return;

    CamOsSpinLockIrqSave(&uqueue->inner->lock);
    uqueue->inner->destroy_flag = 1;
    CamOsSpinUnlockIrqRestore(&uqueue->inner->lock);
    CamOsTsemUp(&uqueue->inner->semlock);
}

static void util_queue_mutex_lock(void *queue)
{
    util_queue_t *uqueue = (util_queue_t *)queue;

    if (uqueue == NULL)
        return;

    CamOsMutexLock(&uqueue->mutex);
}

static void util_queue_mutex_unlock(void *queue)
{
    util_queue_t *uqueue = (util_queue_t *)queue;

    if (uqueue == NULL)
        return;

    CamOsMutexUnlock(&uqueue->mutex);
}

static int util_queue_get_refcnt(void *queue)
{
    util_queue_t *uqueue = (util_queue_t *)queue;

    if (uqueue == NULL)
        return -1;

    return uqueue->refcnt;
}

static void util_queue_increase_refcnt(void *queue)
{
    util_queue_t *uqueue = (util_queue_t *)queue;

    if (uqueue == NULL)
        return;

    CamOsMutexLock(&uqueue->mutex);
    uqueue->refcnt++;
    CamOsMutexUnlock(&uqueue->mutex);
}

static void util_queue_decrease_refcnt(void *queue)
{
    util_queue_t *uqueue = (util_queue_t *)queue;

    if (uqueue == NULL)
        return;

    CamOsMutexLock(&uqueue->mutex);
    uqueue->refcnt--;
    CamOsMutexUnlock(&uqueue->mutex);
}

/*!
 * env_init
 *
 * Initializes OS/BM environment.
 *
 */
int env_init(void)
{
    int retval;
    // verify 'env_init_counter'
    RL_ASSERT(env_init_counter >= 0);
    if (env_init_counter < 0)
    {
        return -1;
    }
    env_init_counter++;
    // multiple call of 'env_init' - return ok
    if (env_init_counter <= 1)
    {
        // first call
        CamOsTsemInit(&env_sema, 0);
        memset(isr_table, 0, sizeof(isr_table));
        retval = platform_init();
        CamOsTsemUp(&env_sema);

        return retval;
    }
    else
    {
        /* Get the semaphore and then return it,
         * this allows for platform_init() to block
         * if needed and other tasks to wait for the
         * blocking to be done.
         * This is in ENV layer as this is ENV specific.*/
        CamOsTsemTimedDown(&env_sema, RL_MAX_DELAY);
        CamOsTsemUp(&env_sema);
        return 0;
    }
}

/*!
 * env_deinit
 *
 * Uninitializes OS/BM environment.
 *
 * @returns - execution status
 */
int env_deinit(void)
{
    int retval;

    // verify 'env_init_counter'
    RL_ASSERT(env_init_counter > 0);
    if (env_init_counter <= 0)
    {
        return -1;
    }

    // counter on zero - call platform deinit
    env_init_counter--;
    // multiple call of 'env_deinit' - return ok
    if (env_init_counter <= 0)
    {
        // last call
        memset(isr_table, 0, sizeof(isr_table));
        retval = platform_deinit();
        CamOsTsemDeinit(&env_sema);

        return retval;
    }
    else
    {
        return 0;
    }
}

/*!
 * env_allocate_memory - implementation
 *
 * @param size
 */
void *env_allocate_memory(unsigned int size)
{
    return (void *)CamOsMemAlloc(size);
}

/*!
 * env_free_memory - implementation
 *
 * @param ptr
 */
void env_free_memory(void *ptr)
{
    if (ptr != NULL)
    {
        CamOsMemRelease(ptr);
    }
}

/*!
 *
 * env_memset - implementation
 *
 * @param ptr
 * @param value
 * @param size
 */
void env_memset(void *ptr, int value, unsigned long size)
{
    memset(ptr, value, size);
}

/*!
 *
 * env_memcpy - implementation
 *
 * @param dst
 * @param src
 * @param len
 */
void env_memcpy(void *dst, void const *src, unsigned long len)
{
    memcpy(dst, src, len);
}

/*!
 *
 * env_strcmp - implementation
 *
 * @param dst
 * @param src
 */

int env_strcmp(const char *dst, const char *src)
{
    return strcmp(dst, src);
}

/*!
 *
 * env_strncpy - implementation
 *
 * @param dest
 * @param src
 * @param len
 */
void env_strncpy(char *dest, const char *src, unsigned long len)
{
    strncpy(dest, src, len);
}

/*!
 *
 * env_strncmp - implementation
 *
 * @param dest
 * @param src
 * @param len
 */
int env_strncmp(char *dest, const char *src, unsigned long len)
{
    return strncmp(dest, src, len);
}

/*!
 *
 * env_mb - implementation
 *
 */
void env_mb(void)
{
    MEM_BARRIER();
}

/*!
 * osalr_mb - implementation
 */
void env_rmb(void)
{
    MEM_BARRIER();
}

/*!
 * env_wmb - implementation
 */
void env_wmb(void)
{
    MEM_BARRIER();
}

/*!
 * env_map_vatopa - implementation
 *
 * @param address
 */
unsigned long env_map_vatopa(void *address)
{
    return platform_vatopa(address);
}

/*!
 * env_map_patova - implementation
 *
 * @param address
 */
void *env_map_patova(unsigned long address)
{
    return platform_patova(address);
}

unsigned long env_map_desc_to_local_pa(unsigned long address)
{
#if defined(__INFINITY7__) && defined(__CORTEX_A7__)
    return (address)-hal_get_dram_offset();
#elif ((defined(__PIONEER5__) || defined(__PCUPID__)) && defined(CONFIG_CPU_ARCH_RISCV))
    return (address)-hal_get_dram_offset() - hal_get_miu_base_offset();
#else
    return address;
#endif
}

unsigned long env_map_local_pa_to_desc(unsigned long address)
{
    // this is used in master, when master put addr to desc. it is not used in remote
    return address;
}

void *env_ioremap(void *pa, unsigned long offset, int size)
{
    return CamOsMemMap((uintptr_t)pa, size, 0);
}

void env_iounmap(void *addr, int size)
{
    CamOsMemUnmap(addr, size);
}
/*!
 * env_create_mutex
 *
 * Creates a mutex with the given initial count.
 *
 */
int env_create_mutex(void **lock, int count)
{
    *lock = (void *)CamOsMemAlloc(sizeof(CamOsTsem_t));
    if (*lock)
    {
        CamOsTsemInit(*lock, count);
        return 0;
    }
    else
    {
        return -1;
    }
}

/*!
 * env_delete_mutex
 *
 * Deletes the given lock
 *
 */
void env_delete_mutex(void *lock)
{
    if (lock)
    {
        CamOsTsemDeinit(lock);
        CamOsMemRelease(lock);
    }
}

/*!
 * env_lock_mutex
 *
 * Tries to acquire the lock, if lock is not available then call to
 * this function will suspend.
 */
void env_lock_mutex(void *lock)
{
    CamOsTsem_t *sem = (CamOsTsem_t *)lock;
    if (!env_in_isr())
    {
        CamOsTsemTimedDown(sem, RL_MAX_DELAY);
    }
}

/*!
 * env_unlock_mutex
 *
 * Releases the given lock.
 */
void env_unlock_mutex(void *lock)
{
    CamOsTsem_t *sem = (CamOsTsem_t *)lock;
    if (!env_in_isr())
    {
        CamOsTsemUp(sem);
    }
}

/*!
 * env_create_sync_lock
 *
 * Creates a synchronization lock primitive. It is used
 * when signal has to be sent from the interrupt context to main
 * thread context.
 */
int env_create_sync_lock(void **lock, int state)
{
    return env_create_mutex(lock, state); /* state=1 .. initially free */
}

/*!
 * env_delete_sync_lock
 *
 * Deletes the given lock
 *
 */
void env_delete_sync_lock(void *lock)
{
    if (lock)
    {
        env_delete_mutex(lock);
    }
}

/*!
 * env_acquire_sync_lock
 *
 * Tries to acquire the lock, if lock is not available then call to
 * this function waits for lock to become available.
 */
void env_acquire_sync_lock(void *lock)
{
    // FIXME
    return;
}

/*!
 * env_release_sync_lock
 *
 * Releases the given lock.
 */
void env_release_sync_lock(void *lock)
{
    // FIXME
    return;
}

/*!
 * env_sleep_msec
 *
 * Suspends the calling thread for given time , in msecs.
 */
void env_sleep_msec(int num_msec)
{
    platform_time_delay(num_msec);
}

/*!
 * env_register_isr
 *
 * Registers interrupt handler data for the given interrupt vector.
 *
 * @param vector_id - virtual interrupt vector number
 * @param data      - interrupt handler data (virtqueue)
 */
void env_register_isr(int vector_id, void *data)
{
    RL_ASSERT(vector_id < ISR_COUNT);
    if (vector_id < ISR_COUNT)
    {
        isr_table[vector_id].data = data;
    }
}

/*!
 * env_unregister_isr
 *
 * Unregisters interrupt handler data for the given interrupt vector.
 *
 * @param vector_id - virtual interrupt vector number
 */
void env_unregister_isr(int vector_id)
{
    RL_ASSERT(vector_id < ISR_COUNT);
    if (vector_id < ISR_COUNT)
    {
        isr_table[vector_id].data = NULL;
    }
}

/*!
 * env_enable_interrupt
 *
 * Enables the given interrupt
 *
 * @param vector_id   - virtual interrupt vector number
 */

void env_enable_interrupt(unsigned int vector_id)
{
    platform_interrupt_enable(vector_id);
}

/*!
 * env_disable_interrupt
 *
 * Disables the given interrupt
 *
 * @param vector_id   - virtual interrupt vector number
 */

void env_disable_interrupt(unsigned int vector_id)
{
    platform_interrupt_disable(vector_id);
}

/*!
 * env_map_memory
 *
 * Enables memory mapping for given memory region.
 *
 * @param pa   - physical address of memory
 * @param va   - logical address of memory
 * @param size - memory size
 * param flags - flags for cache/uncached  and access type
 */

void env_map_memory(unsigned int pa, unsigned int va, unsigned int size, unsigned int flags)
{
    platform_map_mem_region(va, pa, size, flags);
}

/*!
 * env_disable_cache
 *
 * Disables system caches.
 *
 */

void env_disable_cache(void)
{
    platform_cache_all_flush_invalidate();
    platform_cache_disable();
}

/*!
 *
 * env_get_timestamp
 *
 * Returns a 64 bit time stamp.
 *
 *
 */
unsigned long long env_get_timestamp(void)
{
    return arch_timer_get_counter() / (arch_timer_get_cntfrq() / 1000000);
}

/*========================================================= */
/* Util data / functions  */

void env_isr(int vector)
{
    struct isr_info *info;
    RL_ASSERT(vector < ISR_COUNT);
    if (vector < ISR_COUNT)
    {
        info = &isr_table[vector];
        virtqueue_notification((struct virtqueue *)info->data);
    }
}

/*
 * env_create_queue
 *
 * Creates a message queue.
 *
 * @param queue -  pointer to created queue
 * @param length -  maximum number of elements in the queue
 * @param item_size - queue element size in bytes
 *
 * @return - status of function execution
 */
int env_create_queue(void **queue, int length, int element_size)
{
    *queue = util_queue_create(length, element_size);
    if (*queue)
    {
        return 0;
    }
    else
    {
        return -1;
    }
}

/*!
 * env_delete_queue
 *
 * Deletes the message queue.
 *
 * @param queue - queue to delete
 */

void env_delete_queue(void *queue)
{
    util_queue_delete(queue);
}

/*!
 * env_queue_rebuild_inner
 *
 * Rebuilds the inner of queue.
 *
 * @param queue -  pointer to queue whose inner need be rebuilt
 * @param length -  maximum number of elements in the queue
 * @param item_size - queue element size in bytes
 *
 * @return - status of function execution
 */
int env_queue_rebuild_inner(void *queue, int length, int element_size)
{
    return util_queue_rebuild_inner(queue, length, element_size);
}

/*!
 * env_put_queue
 *
 * Put an element in a queue.
 *
 * @param queue - queue to put element in
 * @param msg - pointer to the message to be put into the queue
 * @param timeout_ms - timeout in ms
 *
 * @return - status of function execution
 */

int env_put_queue(void *queue, void *msg, int timeout_ms)
{
    return util_queue_put(queue, msg, timeout_ms);
}

/*!
 * env_get_queue
 *
 * Get an element out of a queue.
 *
 * @param queue - queue to get element from
 * @param msg - pointer to a memory to save the message
 * @param timeout_ms - timeout in ms
 *
 * @return - status of function execution
 */

int env_get_queue(void *queue, void *msg, int timeout_ms)
{
    return util_queue_get(queue, msg, timeout_ms);
}

/*!
 * env_queue_set_destroy_flag_and_wakeup
 *
 * Set the destroy flag of queue and then wakeup the queue.
 *
 * @param queue - queue pointer
 */

void env_queue_set_destroy_flag_and_wakeup(void *queue)
{
    util_queue_set_destroy_flag_and_wakeup(queue);
}

/*!
 * env_queue_mutex_lock
 *
 * Acquire the mutex of RPMsg queue handle.
 *
 * @param queue - queue pointer
 */
void env_queue_mutex_lock(void *queue)
{
    util_queue_mutex_lock(queue);
}

/*!
 * env_queue_mutex_unlock
 *
 * Release the mutex of RPMsg queue handle.
 *
 * @param queue - queue pointer
 */
void env_queue_mutex_unlock(void *queue)
{
    util_queue_mutex_unlock(queue);
}

/*!
 * env_queue_get_refcnt
 *
 * Get the reference count of RPMsg queue handle.
 *
 * @param queue - queue pointer
 *
 * @return - reference count of RPMsg queue handle
 */
int env_queue_get_refcnt(void *queue)
{
    return util_queue_get_refcnt(queue);
}

/*!
 * env_queue_increase_refcnt
 *
 * Increase the reference count of RPMsg queue handle.
 *
 * @param queue - queue pointer
 */
void env_queue_increase_refcnt(void *queue)
{
    util_queue_increase_refcnt(queue);
}

/*!
 * env_queue_decrease_refcnt
 *
 * Decrease the reference count of RPMsg queue handle.
 *
 * @param queue - queue pointer
 */
void env_queue_decrease_refcnt(void *queue)
{
    util_queue_decrease_refcnt(queue);
}

void env_queue_disable(void *queue)
{
    int refcnt;

    env_queue_set_destroy_flag_and_wakeup(queue);
    while (1)
    {
        env_queue_mutex_lock(queue);
        refcnt = env_queue_get_refcnt(queue);
        if (refcnt == 0)
            break;
        env_queue_mutex_unlock(queue);
        CamOsMsSleep(1);
    }
}

/*!
 * env_get_current_queue_size
 *
 * Get current queue size.
 *
 * @param queue - queue pointer
 *
 * @return - Number of queued items in the queue
 */

int env_get_current_queue_size(void *queue)
{
    return util_queue_size(queue);
}
