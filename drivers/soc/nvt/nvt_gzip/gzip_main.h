#ifndef __MODULE_OTP_MAIN_H__
#define __MODULE_OTP_MAIN_H__
#include <linux/cdev.h>
#include <linux/types.h>
#include "gzip_drv.h"


#define MODULE_MINOR_ID      0
#define MODULE_MINOR_COUNT   1
#define MODULE_NAME          "nvt_gzip"

typedef struct gzip_drv_info {
	MODULE_INFO module_info;
	struct platform_device  *pdev;
	struct class *pmodule_class;
	struct device *pdevice[MODULE_MINOR_COUNT];
	struct resource *presource[MODULE_REG_NUM];
	struct cdev cdev;
	dev_t dev_id;
	struct clk  *clk;

	unsigned char  *data_buff_src;
	unsigned char  *data_buff_dst;

	dma_addr_t  data_dst_addr;
	dma_addr_t  data_src_addr;

	struct completion       *cmd_complete;
	uint32_t                gzip_int_status;

	// proc entries
//	struct proc_dir_entry *pproc_module_root;
//	struct proc_dir_entry *pproc_help_entry;
//	struct proc_dir_entry *pproc_avl_entry;
	struct proc_dir_entry *pproc_gzip_entry;
	struct proc_dir_entry *pproc_gzip_root;
//	struct proc_dir_entry *pproc_dram1_entry;
//	struct proc_dir_entry *pproc_dram2_entry;
//	struct proc_dir_entry *pproc_dram1_heavyload_entry;
//	struct proc_dir_entry *pproc_dram2_heavyload_entry;
} GZIP_DRV_INFO, *PGZIP_DRV_INFO;

int gzip_wait_complete(GZIP_DRV_INFO *pdrv_info);
#endif
