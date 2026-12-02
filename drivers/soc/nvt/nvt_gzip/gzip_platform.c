


#if defined __UITRON || defined __ECOS

#include "ddr_arb.h"
#include "interrupt.h"
#include "top.h"
#include "dma.h"
static const DRV_SEM v_sem[] = {SEMID_ARB};

#elif defined(__FREERTOS)
#include <kwrap/error_no.h>
#include <kwrap/semaphore.h>
#include <kwrap/nvt_type.h>
#include <kwrap/flag.h>
#include <kwrap/spinlock.h>

#include <kwrap/task.h>
#include <string.h>
#include "rcw_macro.h"
#include "io_address.h"
#include "dma_protected.h"
#include "cache_protected.h"
#include "interrupt.h"
#include <efuse_protected.h>
static BOOL is_create = FALSE;

static SEM_HANDLE *v_sem[1];
static SEM_HANDLE SEMID_OTP;
static vk_spinlock_t    v_gzip_spin_locks;
#else
#include "gzip_platform.h"
#include <linux/semaphore.h>
#include <linux/spinlock.h>
#include <linux/delay.h>

#include <linux/soc/nvt/fmem.h>
#include <linux/gpio.h>
#include <plat/nvt-gpio.h>
#include <linux/timekeeping.h>
void __iomem *IOADDR_GZIP_REG_BASE;
void __iomem *DDR_CTRL_REG_BASE_ADDR;
void __iomem *TOP_CTRL_REG_BASE_ADDR;
static struct semaphore gzip_sem;
static spinlock_t v_gzip_spin_locks;
#endif

#if defined(CONFIG_NVT_IVOT_PLAT_NS02302) || defined(CONFIG_NVT_IVOT_PLAT_NS02402)
#include <plat/top.h>
UINT32 efuse_ext_field = 0;
#endif

ER gzip_platform_sem_wait(void)
{
#if defined __UITRON || defined __ECOS
	return wai_sem(v_sem[0]);
#elif defined(__FREERTOS)
	return SEM_WAIT(*v_sem[0]);
#else
	down(&gzip_sem);
	return E_OK;
#endif
}

ER gzip_platform_sem_signal(void)
{
#if defined __UITRON || defined __ECOS
	return sig_sem(v_sem[0]);
#elif defined(__FREERTOS)
	SEM_SIGNAL(*v_sem[0]);
	return E_OK;
#else
	up(&gzip_sem);
	return E_OK;
#endif
}

unsigned long gzip_platform_spin_lock(void)
{
#if defined __UITRON || defined __ECOS
	loc_cpu();
#elif defined(__FREERTOS)
	unsigned long flags;
	vk_spin_lock_irqsave(&v_gzip_spin_locks, flags);
	return flags;
#else
	unsigned long flags;
	spin_lock_irqsave(&v_gzip_spin_locks, flags);
	return flags;
#endif
}

void gzip_platform_spin_unlock(unsigned long flags)
{
#if defined __UITRON || defined __ECOS
	unl_cpu();
#elif defined(__FREERTOS)
	vk_spin_unlock_irqrestore(&v_gzip_spin_locks, flags);
#else
	spin_unlock_irqrestore(&v_gzip_spin_locks, flags);
#endif
}


void gzip_platform_delay_ms(UINT32 ms)
{
#if defined __UITRON || defined __ECOS
	Delay_DelayMs(ms);
#elif defined __FREERTOS
	vos_task_delay_ms(ms);
#else
	msleep(ms);
#endif
}
#if defined __FREERTOS
void gzip_platform_create_resource(void)
#else
void gzip_platform_create_resource(MODULE_INFO *pmodule_info)
#endif
{
#if defined __FREERTOS
	if (!is_create) {
		SEM_CREATE(SEMID_GZIP, 1);
		v_sem[0] = &SEMID_GZIP;
		is_create = 1;
	}
#else
	IOADDR_GZIP_REG_BASE = pmodule_info->io_addr[0];
	DDR_CTRL_REG_BASE_ADDR = pmodule_info->io_addr[1];
	TOP_CTRL_REG_BASE_ADDR = (void __iomem *)top_reg_addr;

	init_completion(&pmodule_info->cmd_complete);
	sema_init(&gzip_sem, 1);
	spin_lock_init(&v_gzip_spin_locks);
#endif
}

void gzip_platform_release_resource(void)
{
#if defined __FREERTOS
	SEM_DESTROY(SEMID_OTP);
#endif
}
