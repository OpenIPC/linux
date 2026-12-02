#ifndef __MODULE_GZ_PLATFORM_H_
#define __MODULE_GZ_PLATFORM_H__

#if (defined __UITRON || defined __ECOS)
#include <mach/fmem.h>
#elif defined(__FREERTOS)
#include <kwrap/semaphore.h>
#include <kwrap/flag.h>
#include <kwrap/spinlock.h>
#include <kwrap/nvt_type.h>
#include <kwrap/task.h>
#include <string.h>
#include "rcw_macro.h"
#include "io_address.h"
#include "dma_protected.h"
#include "cache_protected.h"
#include "interrupt.h"
//#include "ddr_arb_dbg.h"
#define _EMULATION_             (0) // no emu macro in linux
// manually defined here
#define _FPGA_EMULATION_    (0)
#define _EMULATION_ON_CPU2_ (0)
#define DRV_SUPPORT_IST     (1)

#define DDR_ARB_BOTTOMHALF_KTHREAD  (0)
#define DDR_ARB_BOTTOMHALF_TASKLET  (1)
#define DDR_ARB_BOTTOMHALF_SEL      (DDR_ARB_BOTTOMHALF_TASKLET)

#define DMA_PRI_BIT_MASK        (0x03)

#else
#include <mach/rcw_macro.h>
#include <linux/soc/nvt/nvt_type.h>
#include "gzip_drv.h"
#include "gzip_dbg.h"
typedef void(*POWERON_EFUSE)(void);
typedef void(*POWERDOWN_EFUSE)(void);
extern void __iomem *IOADDR_GZIP_REG_BASE;
extern void __iomem *DDR_CTRL_REG_BASE_ADDR;
extern void __iomem *TOP_CTRL_REG_BASE_ADDR;
extern unsigned long top_reg_addr;

#define GZIP_SETREG(ofs, value)         OUTW(IOADDR_GZIP_REG_BASE + (ofs),(value))
#define GZIP_GETREG(ofs)                INW(IOADDR_GZIP_REG_BASE + ofs)

#define CLRREG32(x, y)                  OUTW((x), INW(x) & ~(y))
#define SETREG32(x, y)                  OUTW((x), INW(x) | (y))

#define GZIP_CTRL_REG_OFS               0x00
#define GZIP_CFG_REG_OFS                0x04
#define GZIP_INTEN_REG_OFS              0x10
#define GZIP_INTSTS_REG_OFS             0x14
#define GZIP_SRC_DMA_ADDRESS_REG_OFS    0x20
#define GZIP_DST_DMA_ADDRESS_REG_OFS    0x28
#define GZIP_SRC_SIZE_REG_OFS           0x30
#define GZIP_DST_SIZE_REG_OFS           0x38
#define GZIP_DST_SIZE_LIMIT_REG_OFS     0x3C

#define GZIP_EN                         (1<<0)
#define GZIP_TRIG                       (1<<1)
#define GZIP_DST_SIZE_LIMIT_EN          (1<<2)


extern ER gzip_platform_sem_wait(void);
extern ER gzip_platform_sem_signal(void);
extern unsigned long gzip_platform_spin_lock(void);
extern void gzip_platform_spin_unlock(unsigned long flags);
extern void gzip_platform_delay_ms(UINT32 ms);
//extern void gzip_platform_register_poweron_efuse_callback(POWERON_EFUSE poweron_efuse);
//extern void gzip_platform_register_powerdown_efuse_callback(POWERON_EFUSE powerdown_efuse);
//Inhouse test
//extern void powerup_efuse(void) ;
//extern void powerdown_efuse(void);

#if !(defined __UITRON || defined __ECOS)
#if defined __FREERTOS
//extern void otp_platform_create_resource(void);
#else
extern void gzip_platform_create_resource(MODULE_INFO *pmodule_info);
extern void gzip_platform_release_resource(void);
#endif
#endif

#endif
#endif