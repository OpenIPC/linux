#ifndef __MODULE_GZ_DRV_H__
#define __MODULE_GZ_DRV_H__
#include <linux/io.h>
#include <linux/spinlock.h>
#include <linux/semaphore.h>
#include <linux/interrupt.h>
#include <linux/completion.h>
#include <linux/clk.h>
#include <linux/soc/nvt/nvt_type.h>
#include <linux/soc/nvt/rcw_macro.h>
#define MODULE_IRQ_NUM          1
#define MODULE_REG_NUM          2
#define MODULE_CLK_NUM          1

#define WRITE_REG(VALUE, ADDR)  iowrite32(VALUE, ADDR)
#define READ_REG(ADDR)          ioread32(ADDR)

typedef enum {
	INT_EN_COMPLETE     = (1 << 0),
	INT_EN_CRC_ERR      = (1 << 1),
	INT_EN_SIZE_ERR     = (1 << 2),
	INT_EN_DISTANCE_ERR = (1 << 3),


	INT_EN_CODE_ERR     = (1 << 4),
	INT_EN_MEM_ERR      = (1 << 5),
	INT_EN_EOF_ERR      = (1 << 6),
	INT_EN_HEADER_ERR   = (1 << 7),


	INT_EN_DST_SIZE_ERR = (1 << 8),

} GZIP_INT_EN;


typedef struct module_info {
	struct completion cmd_complete;
	struct semaphore xxx_sem;
	struct clk *pclk[MODULE_CLK_NUM];
	struct tasklet_struct xxx_tasklet;
	void __iomem *io_addr[MODULE_REG_NUM];
	int iinterrupt_id[MODULE_IRQ_NUM];
	wait_queue_head_t xxx_wait_queue;
	spinlock_t xxx_spinlock;
} MODULE_INFO, *PMODULE_INFO;

typedef struct _NVTPACK_BFC_HDR {
	unsigned int uiFourCC;    ///< FourCC = BCL1
	unsigned int uiAlgorithm; ///< algorithm always is 9
	unsigned int uiSizeUnComp;///< big endian uncompressed size
	unsigned int uiSizeComp;  ///< big endian compressed size
} NVTPACK_BFC_HDR;

#ifndef MAKEFOURCC
#define MAKEFOURCC(ch0, ch1, ch2, ch3) ((unsigned int)(unsigned char)(ch0) | ((unsigned int)(unsigned char)(ch1) << 8) | ((unsigned int)(unsigned char)(ch2) << 16) | ((unsigned int)(unsigned char)(ch3) << 24 ))
#endif

#ifndef uswap_32
#define uswap_32(x) \
	((((x) & 0xff000000) >> 24) | \
	 (((x) & 0x00ff0000) >>  8) | \
	 (((x) & 0x0000ff00) <<  8) | \
	 (((x) & 0x000000ff) << 24))
#endif

#ifndef be32_to_cpu
#define be32_to_cpu(x)     uswap_32(x)
#endif

int nvt_gzip_drv_open(PMODULE_INFO pmodule_info, unsigned char if_id);
int nvt_gzip_drv_release(PMODULE_INFO pmodule_info, unsigned char if_id);
int nvt_gzip_drv_init(PMODULE_INFO pmodule_info);
int nvt_gzip_drv_remove(PMODULE_INFO pmodule_info);
int nvt_gzip_drv_suspend(MODULE_INFO *pmodule_info);
int nvt_gzip_drv_resume(MODULE_INFO *pmodule_info);
int nvt_gzip_drv_ioctl(unsigned char if_id, MODULE_INFO *pmodule_info, unsigned int cmd, unsigned long argc);

#endif

