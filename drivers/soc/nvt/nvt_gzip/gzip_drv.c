#include <linux/wait.h>
#include <linux/param.h>
#include <linux/sched.h>
#include <linux/interrupt.h>
#include <linux/uaccess.h>
#include <linux/clk.h>
#include <linux/platform_device.h>
#include <linux/dma-mapping.h>
#include "gzip_drv.h"
#include "gzip_main.h"
#include "gzip_dbg.h"
#include "gzip_platform.h"



/*===========================================================================*/
/* Function declaration                                                      */
/*===========================================================================*/
#if (GZIP_CLK_DEBUG)
extern void __iomem *nvt_clk_ptr;
#endif

/*===========================================================================*/
/* Define                                                                    */
/*===========================================================================*/
typedef irqreturn_t (*irq_handler_t)(int, void *);

/*===========================================================================*/
/* Global variable                                                           */
/*===========================================================================*/

/*===========================================================================*/
/* Function define                                                           */
/*===========================================================================*/

#if (0) // Not necessary
int nvt_otp_drv_open(PMODULE_INFO pmodule_info, unsigned char if_id)
{
	nvt_dbg(IND, "%d\n", if_id);

	/* Add HW Moduel initial operation here when the device file opened*/

	return 0;
}


int nvt_otp_drv_release(PMODULE_INFO pmodule_info, unsigned char if_id)
{
	nvt_dbg(IND, "%d\n", if_id);

	/* Add HW Moduel release operation here when device file closed */

	return 0;
}
#endif
int nvt_gzip_drv_init(MODULE_INFO *pmodule_info)
{
	int err = 0;

//	init_waitqueue_head(&pmodule_info->xxx_wait_queue);
//	spin_lock_init(&pmodule_info->xxx_spinlock);
//	sema_init(&pmodule_info->xxx_sem, 1);
//	init_completion(&pmodule_info->xxx_completion);
//	tasklet_init(&pmodule_info->xxx_tasklet, nvt_ddr_arb_drv_do_tasklet, (unsigned long)pmodule_info);

	/* allocate graphic resource here */
	gzip_platform_create_resource(pmodule_info);

	//printk("%s: resource done\r\n", __func__);


	/* initial clock here */

	/* Add HW Module initialization here when driver loaded */



	/* Add error handler here */

	return err;
}

int nvt_gzip_drv_remove(MODULE_INFO *pmodule_info)
{


	/* Add HW Moduel release operation here*/

	/* release OS resources */
	gzip_platform_release_resource();


	return 0;
}
/**
     gzip un-compress

     gzip un-compress
     @note (Optional)

     @param[in]  in       source address(physical address)
     @param[in]  out      destination address(physical address)
     @param[in]  insize   in source file size
     @param[out] outsize  out source file size
     @return de-compress size
     Example: (Optional)
     @code
     {
        // Example for calling foo()
     }
     @endcode
*/
/**
    Invert endianess of input word


    @param[in] a    input word

    @return translated word
*/
static UINT32 invertEndian(UINT32 a)
{
	return __builtin_bswap32(a);
}

int gz_uncompress(PGZIP_DRV_INFO pdrv_info, unsigned char  *in, unsigned char  *out, dma_addr_t data_src_addr, dma_addr_t data_dst_addr, UINT32 insize, UINT32 *outsize)
{
	unsigned long flag;
	UINT32 gz_size;
	UINT32 uiReg;
	int ret = 0;
	UINT32  isBFC = 0;

	UINT32 size_comp_le;
	UINT32 size_uncomp_le;
	UINT32 out_size_limit;
	NVTPACK_BFC_HDR *pBfc;


	struct platform_device *pdev;

	UINT32 fourcc = *(UINT32 *)(in + insize - 4);
	pdev = pdrv_info->pdev;

	pdrv_info->gzip_int_status = 0;


	if (fourcc == MAKEFOURCC('F', 'O', 'O', 'T')) {
		UINT8 padding_size = *(UINT8 *)(in + insize - 5);
		insize -= padding_size;
	}


	pBfc = (NVTPACK_BFC_HDR *)in;

	if (pBfc->uiFourCC == MAKEFOURCC('B', 'C', 'L', '1')) {
		if ((cpu_to_be32(pBfc->uiAlgorithm) & 0xFF) != 12) {
			dev_err(&pdev->dev, "zip compress != 12(zlib) => %d\n", (cpu_to_be32(pBfc->uiAlgorithm) & 0xFF));
			return -1;
		} else {
			size_comp_le = invertEndian(pBfc->uiSizeComp);
			size_uncomp_le = invertEndian(pBfc->uiSizeUnComp);
			isBFC = 1;
			insize = size_comp_le;
			dev_err(&pdev->dev, "compress(%d)B / uncompress(%d)B\n", size_comp_le, size_uncomp_le);
		}
	}
	if (isBFC == 1) {
		if (* outsize < size_uncomp_le) {
			dev_err(&pdev->dev, "out buffer size(%d)B MUST >= un compress buffer(%d)B size\n", *outsize, size_uncomp_le);
			return -1;
		}
		out_size_limit = PTR_ALIGN(size_uncomp_le, 64);
		dev_info(&pdev->dev, "size_uncomp_le = %d(B), output limit = %d(B)\n", size_uncomp_le, out_size_limit);
		if (out_size_limit > * outsize) {
			out_size_limit = PTR_ALIGN(* outsize, 64);
			dev_info(&pdev->dev, "size_uncomp_le = %d(B), * outsize = %d(B), output limit = %d(B)\n", size_uncomp_le, * outsize, out_size_limit);
		}
	} else {
		if (* outsize < 3 * insize) {
			dev_err(&pdev->dev, "out buffer size(%d)B MUST >= 3 x in buffer(%d)B size\n", *outsize, 3 * insize);
			return -1;
		}
		out_size_limit = PTR_ALIGN(* outsize, 64);
		dev_info(&pdev->dev, "* outsize = %d(B), output limit = %d(B)\n", * outsize, out_size_limit);
	}

	//64 Bytes align
	//dev_info(&pdev->dev, "out buffer size = (%d)(B) limit out buffer size(64B align) = %d\n", *outsize, out_size_limit);
	pdrv_info->clk = devm_clk_get(&pdev->dev, NULL);
	if (IS_ERR(pdrv_info->clk)) {
		dev_err(&pdev->dev, "clk_get fail\n");
		return PTR_ERR(pdrv_info->clk);
	}
	ret = clk_prepare_enable(pdrv_info->clk);
	if (ret) {
		clk_disable_unprepare(pdrv_info->module_info.pclk[0]);
		dev_err(&pdev->dev, "clk_prepare_enable fail\n");
		return ret;
	} else {
#if (GZIP_CLK_DEBUG)
		pr_err("%s: %s found\n", __func__, dev_name(&pdev->dev));
		pr_err("0xF0020078     bit[11] 0x%08x\n", READ_REG(nvt_clk_ptr + 0x78));
		pr_err("0xF0020028 bit[13..12] 0x%08x\n", READ_REG(nvt_clk_ptr + 0x28));
		pr_err("0xF002008C     bit[ 7] 0x%08x\n", READ_REG(nvt_clk_ptr + 0x8C));
		pr_err("0xF00200B4     bit[31] 0x%08x\n", READ_REG(nvt_clk_ptr + 0xB4));
		pr_err("            out buffer 0x%08x\n", (UINT32)out);
#endif
	}


	flag = gzip_platform_spin_lock();
	GZIP_SETREG(GZIP_INTEN_REG_OFS, 0x000001FF);
	GZIP_SETREG(GZIP_INTSTS_REG_OFS, 0xFFFFFFFF);

	GZIP_SETREG(GZIP_DST_SIZE_LIMIT_REG_OFS, out_size_limit);

	uiReg = GZIP_GETREG(GZIP_CTRL_REG_OFS);
	uiReg |= GZIP_DST_SIZE_LIMIT_EN;
	GZIP_SETREG(GZIP_CTRL_REG_OFS, uiReg);
	uiReg |= GZIP_EN;
	GZIP_SETREG(GZIP_CTRL_REG_OFS, uiReg);

	if ((UINT32)in & 0x3) {
		nvt_dbg(ERR, "in addr not word align 0x%08x\n", (UINT32)in);
		return -1;
	}
	SETREG32(DDR_CTRL_REG_BASE_ADDR + 0x8000 + 0x20, (1 << 26));
	CLRREG32(TOP_CTRL_REG_BASE_ADDR + 0x20, (0x7 << 20));


	//<<<CPUflushWriteCache((UINT32)in, insize);
	if (isBFC == 1) {
#if (GZIP_CLK_DEBUG)
		pr_err("source = 0x%08x, bypass header = 0x%08x\n", data_src_addr, (UINT32)(data_src_addr + sizeof(NVTPACK_BFC_HDR)));
#endif
		GZIP_SETREG(GZIP_SRC_DMA_ADDRESS_REG_OFS, (UINT32)(data_src_addr + sizeof(NVTPACK_BFC_HDR)));
		GZIP_SETREG(GZIP_DST_DMA_ADDRESS_REG_OFS, (UINT32)data_dst_addr);
		GZIP_SETREG(GZIP_SRC_SIZE_REG_OFS, insize);
	} else {
		GZIP_SETREG(GZIP_SRC_DMA_ADDRESS_REG_OFS, (UINT32)data_src_addr);
		GZIP_SETREG(GZIP_DST_DMA_ADDRESS_REG_OFS, (UINT32)data_dst_addr);
		GZIP_SETREG(GZIP_SRC_SIZE_REG_OFS, insize);
	}

	// gzip_setConfig(GZIP_CFG_HEADER_DISABLE, gzip_info->bHeader_disable);
	// gzip_setConfig(GZIP_CFG_FOOTER_DISABLE, gzip_info->bFooter_disable);
	// gzip_setConfig(GZIP_CFG_IS1950, gzip_info->is1950);
	// Header : disable
	// Footer : disable
	// is1950 : TRUE
	GZIP_SETREG(GZIP_CFG_REG_OFS, 0x4);

	// Trigger
	uiReg = GZIP_GETREG(GZIP_CTRL_REG_OFS);
	uiReg |= GZIP_TRIG;
	GZIP_SETREG(GZIP_CTRL_REG_OFS, uiReg);

	gzip_platform_spin_unlock(flag);
	// Polling down
	//while (!(GZIP_GETREG(GZIP_INTSTS_REG_OFS) & (0x1 << 0)))
	//  ;
	gzip_wait_complete(pdrv_info);

	if (pdrv_info->gzip_int_status & INT_EN_CRC_ERR) {
		dev_err(&pdev->dev, "0x%.8x(CRC error)\n", (pdrv_info->gzip_int_status & INT_EN_CRC_ERR));
		return -1;
	}

	if (pdrv_info->gzip_int_status & INT_EN_SIZE_ERR) {
		dev_err(&pdev->dev, "0x%.8x(Size error)\n", (pdrv_info->gzip_int_status & INT_EN_SIZE_ERR));
		return -1;
	}

	if (pdrv_info->gzip_int_status & INT_EN_DISTANCE_ERR) {
		dev_err(&pdev->dev, "0x%.8x(EN_DISTANCE)\n", (pdrv_info->gzip_int_status & INT_EN_DISTANCE_ERR));
		return -1;
	}

	if (pdrv_info->gzip_int_status & INT_EN_CODE_ERR) {
		dev_err(&pdev->dev, "0x%.8x(EN_CODE)\n", (pdrv_info->gzip_int_status & INT_EN_CODE_ERR));
		return -1;
	}

	if (pdrv_info->gzip_int_status & INT_EN_MEM_ERR) {
		dev_err(&pdev->dev, "0x%.8x(EN_MEM)\n", (pdrv_info->gzip_int_status & INT_EN_MEM_ERR));
		return -1;
	}

	if (pdrv_info->gzip_int_status & INT_EN_EOF_ERR) {
		dev_err(&pdev->dev, "0x%.8x(EOF)\n", (pdrv_info->gzip_int_status & INT_EN_EOF_ERR));
		return -1;
	}

	if (pdrv_info->gzip_int_status & INT_EN_HEADER_ERR) {
		dev_err(&pdev->dev, "0x%.8x(Header)\n", (pdrv_info->gzip_int_status & INT_EN_HEADER_ERR));
		return -1;
	}

	if (pdrv_info->gzip_int_status & INT_EN_DST_SIZE_ERR) {
		dev_err(&pdev->dev, "0x%.8x(DST_SIZE)\n", (pdrv_info->gzip_int_status & INT_EN_DST_SIZE_ERR));
		return -1;
	}

	gz_size = GZIP_GETREG(GZIP_DST_SIZE_REG_OFS);
	clk_disable_unprepare(pdrv_info->module_info.pclk[0]);
	* outsize = gz_size;

	return gz_size;
}