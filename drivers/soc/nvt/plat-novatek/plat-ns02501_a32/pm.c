/*
    NVT Power Management function

    Copyright   Novatek Microelectronics Corp. 2025.  All rights reserved.
 */
#include <linux/init.h>
#include <linux/module.h>
#include <linux/suspend.h>
#include <linux/syscore_ops.h>
#include <linux/errno.h>
#include <linux/slab.h>
#include <linux/psci.h>
#include <linux/arm-smccc.h>
#include <linux/io.h>
#include <linux/irqchip/arm-gic.h>
#include <linux/of.h>
#include <linux/of_fdt.h>
#include <linux/libfdt.h>
#include <linux/of_address.h>
#include <linux/soc/nvt/nvt-info.h>
#include <uapi/linux/psci.h>
#include <asm/suspend.h>
#include <asm/barrier.h>
#include "plat/hardware.h"
#include "s2_firmware.h"

#define DRIVER_VERSION  "1.1.00"

// nvt_pm_dbg_info bit define
// 0: log on (defaut log on)
// 1: mem checksum
// 2: heavyload 1st read
// 3: gpio toggle for signal trigger (JTAG TDI)
// 4: dram request check
unsigned int nvt_pm_dbg_info = 0x10000001;
unsigned int nvt_pm_func_mode = 2;
unsigned int nvt_pm_ddr_clock = 933;
module_param_named(nvt_pm_func_mode, nvt_pm_func_mode, int, S_IRUGO | S_IWUSR);
module_param_named(nvt_pm_ddr_clock, nvt_pm_ddr_clock, int, S_IRUGO | S_IWUSR);
module_param_named(nvt_pm_dbg_info, nvt_pm_dbg_info, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(nvt_pm_func_mode, "power down mode"); //0:pd3   1:ddr clock change    2:s3
MODULE_PARM_DESC(nvt_pm_ddr_clock, "DDR clock dyanamic change level");
MODULE_PARM_DESC(nvt_pm_dbg_info, "NVT pm debug message enable");

enum ns02501_board_types {
	TPYE_NS02501_533_BOARD,
};

static unsigned long nvt_resume_time_start = 0;
static unsigned long nvt_resume_time_end = 0;
static unsigned long nvt_board_533 = 0;
static int ipe_sram_shutdown = 0;
unsigned long nvt_wakeup_int_padding = 0;

extern int nvt_cpu_suspend(unsigned long);


static int nvt_load_s2_firmware(void)
{
	unsigned int value;

	value = readl(NVT_CG_BASE_VIRT + 0x18);
	value &= ~(1 << 2);
	writel(value, NVT_CG_BASE_VIRT + 0x18);
	
	value = readl(NVT_SRAM_BASE_VIRT);
	ipe_sram_shutdown = ((value >> 13) & 0x1);
	value &= ~(1 << 13);
	writel(value, NVT_SRAM_BASE_VIRT);

	memcpy((void *)NVT_IPE_SRAM_BASE_VIRT, (const void *)&s2_02501_firmware, NVT_02501_S2_FIRMWARE_LEN);

	return 0;
}


static int nvt_check_current_board(void)
{
	void *fdt = initial_boot_params;
	int offset;

	offset = fdt_path_offset(fdt,"/mmc@f0420000");
	if (offset < 0) {
		return -1;
	}
	return TPYE_NS02501_533_BOARD;
}

static int nvt_suspend(void)
{
	return 0;
}

static void nvt_resume(void)
{
	return;
}

static struct syscore_ops nvt_syscore_ops = {
	.suspend = nvt_suspend,
	.resume = nvt_resume,
};

int nvt_pm_enter(suspend_state_t state)
{
	switch (state) {
		case PM_SUSPEND_STANDBY:
			pr_info("STANDBY...\n");
			cpu_do_idle();
			break;
		case PM_SUSPEND_MEM:
			pr_info("SUSPEND MEM...\n");
			cpu_suspend(0, nvt_cpu_suspend);
			pr_info("A");
			break;
		default:
			return -EINVAL;
	}

	return 0;
}

EXPORT_SYMBOL_GPL(nvt_pm_enter);

int nvt_pm_set_wakeup_int_padding(void)
{
	nvt_wakeup_int_padding = 1;
	return 0;
}
EXPORT_SYMBOL_GPL(nvt_pm_set_wakeup_int_padding);

static int nvt_pm_valid(suspend_state_t state)
{
	switch (state) {
	case PM_SUSPEND_STANDBY:
	case PM_SUSPEND_MEM:
		return 1;
	default:
		return 0;
	}
}

int nvt_pm_prepare(void)
{
	int ret = 0;
	unsigned int value;
	unsigned int cfe_code = NVT_CFE_CODE_BASE_VIRT;

	nvt_load_s2_firmware();

	if (nvt_board_533)
		writel(0x1,(void __iomem *) (NVT_IPE_SRAM_BASE_VIRT+0x10));

	if (nvt_pm_func_mode == 2) {
		writel(0xff,(void __iomem *) (NVT_CG_BASE_VIRT+0xd0));

		// CFE RESET
		value = readl(NVT_CG_BASE_VIRT + 0x88);
		value &= ~(1 << 21);
		writel(value, NVT_CG_BASE_VIRT + 0x88);

		value = readl(NVT_CG_BASE_VIRT + 0x88);
		value |= (1 << 21);
		writel(value, NVT_CG_BASE_VIRT + 0x88);

		// release CFE SRAM shutdown
		value = readl(NVT_SRAM_BASE_VIRT);
		value &= ~(1 << 8);
		writel(value, NVT_SRAM_BASE_VIRT);
		// set CFE code
		// polling cg dummy to 2
		writel(0x1, 				(void __iomem *)(cfe_code));
		writel(0x07000000|0x0200d0, (void __iomem *)(cfe_code+=0x4));
		writel(0x2, 				(void __iomem *)(cfe_code+=0x4));
		writel(0x06000000|0x0200d0, (void __iomem *)(cfe_code+=0x4));
		writel(0x1, 				(void __iomem *)(cfe_code+=0x4));
		writel(0x06000000|0x0200d0, (void __iomem *)(cfe_code+=0x4));
		writel(0x2, 				(void __iomem *)(cfe_code+=0x4));
		writel(0x07000000|0x0200d0, (void __iomem *)(cfe_code+=0x4));
		// power off
		writel(0x100000,			(void __iomem *)(cfe_code+=0x4));
		writel(0x03000000|0x07002c, (void __iomem *)(cfe_code+=0x4));
		writel(0x100000,			(void __iomem *)(cfe_code+=0x4));
		writel(0x03000000|0x07004c, (void __iomem *)(cfe_code+=0x4));
		// CPU_RSTN
		writel(0x1,					(void __iomem *)(cfe_code+=0x4));
		writel(0x04000000|0x020080, (void __iomem *)(cfe_code+=0x4));
		// PDx_RSTN
		writel(0x807,				(void __iomem *)(cfe_code+=0x4));
		writel(0x04000000|0x02008c, (void __iomem *)(cfe_code+=0x4));
		// polling cg wake man to 1
		writel(0x80, 				(void __iomem *)(cfe_code+=0x4));
		writel(0x07000000|0x0200a0, (void __iomem *)(cfe_code+=0x4));
		// power on
		writel(0x100000,			(void __iomem *)(cfe_code+=0x4));
		writel(0x03000000|0x07006c, (void __iomem *)(cfe_code+=0x4));
		// delay 2ms
		writel(0x5dc0,				(void __iomem *)(cfe_code+=0x4));
		writel(0x05000000, 			(void __iomem *)(cfe_code+=0x4));
		// polling cg dummy to 3
		writel(0x3, 				(void __iomem *)(cfe_code+=0x4));
		writel(0x07000000|0x0200d0, (void __iomem *)(cfe_code+=0x4));
		// clear cg wake man & status
		writel(0x80, 				(void __iomem *)(cfe_code+=0x4));
		writel(0x04000000|0x0200a0, (void __iomem *)(cfe_code+=0x4));
		writel(0x8, 				(void __iomem *)(cfe_code+=0x4));
		writel(0x03000000|0x0200a0, (void __iomem *)(cfe_code+=0x4));
		// clear remap
		writel(0x1, 				(void __iomem *)(cfe_code+=0x4));
		writel(0x04000000|0x010020, (void __iomem *)(cfe_code+=0x4));
		// PDx_RSTN
		writel(0x807, 				(void __iomem *)(cfe_code+=0x4));
		writel(0x03000000|0x02008c, (void __iomem *)(cfe_code+=0x4));
		// CPU_RSTN
		writel(0x1,					(void __iomem *)(cfe_code+=0x4));
		writel(0x03000000|0x020080, (void __iomem *)(cfe_code+=0x4));
		// end
		writel(0x00000000,			(void __iomem *)(cfe_code+=0x4));
		writel(0xff000000, 			(void __iomem *)(cfe_code+=0x4));

		// set APB to FLL48 for S2
		value = readl(NVT_CG_BASE_VIRT + 0x10);
		value &= ~(0x3 << 8);
		writel(value, NVT_CG_BASE_VIRT + 0x10);

		//trigger cfe
		writel(0x1, NVT_CFE_BASE_VIRT);
	}

	// set debug info for sram code
	writel(nvt_pm_dbg_info,(void __iomem *) (NVT_IPE_SRAM_BASE_VIRT+0x7FFC));

	return ret;
}

void nvt_pm_finish(void)
{
	return;
}

void nvt_pm_wake(void)
{
	unsigned int value;

	nvt_resume_time_start = nvt_get_time();

	value = readl(NVT_CG_BASE_VIRT + 0x18);
	value |= (1 << 2);
	writel(value, NVT_CG_BASE_VIRT + 0x18);
	
	if (ipe_sram_shutdown) {
		value = readl(NVT_SRAM_BASE_VIRT);
		value |= (1 << 13);
		writel(value, NVT_SRAM_BASE_VIRT);
	}

	if (nvt_pm_func_mode == 2) {
		// check & clear CFE done
		if (readl(NVT_CFE_BASE_VIRT + 0x10) & 0x1){
			writel(0x1, NVT_CFE_BASE_VIRT + 0x10);
		}
		// set APB to 120MHz for S2
		value = readl(NVT_CG_BASE_VIRT + 0x10);
		value |= (0x3 << 8);
		writel(value, NVT_CG_BASE_VIRT + 0x10);
	}

	return;
}

void nvt_pm_end(void)
{
	nvt_resume_time_end = nvt_get_time();

	nvt_wakeup_int_padding = 0;

	if((nvt_pm_dbg_info&0x1) == 0x1 ){
		pr_info("%s: Total resume time(us) %ld \n", __func__, nvt_resume_time_end - nvt_resume_time_start);
	}

	return;
}
EXPORT_SYMBOL_GPL(nvt_pm_end);

static const struct platform_suspend_ops nvt_pm_ops = {
	.valid      = nvt_pm_valid,
	.enter      = nvt_pm_enter,
	.prepare    = nvt_pm_prepare,
	.finish     = nvt_pm_finish,
	.wake       = nvt_pm_wake,
	.end        = nvt_pm_end,
};

static int __init nvt_pm_init(void)
{
	suspend_set_ops(&nvt_pm_ops);
	register_syscore_ops(&nvt_syscore_ops);

	if (nvt_check_current_board() == TPYE_NS02501_533_BOARD) {
		nvt_board_533 = 1;
	}

	nvt_pm_func_mode = nvt_get_suspend_mode() ? 2:0;

	return 0;
}

void nvt_print_char_virt_c(int c)
{
	volatile unsigned long *addr = NVT_UART1_BASE_VIRT;

	*addr = c;
}
EXPORT_SYMBOL_GPL(nvt_print_char_virt_c);

device_initcall(nvt_pm_init);
MODULE_VERSION(DRIVER_VERSION);

