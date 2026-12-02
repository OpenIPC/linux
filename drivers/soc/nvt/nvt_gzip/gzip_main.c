#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/platform_device.h>
#include <linux/fs.h>
#include <linux/interrupt.h>
#include <linux/vmalloc.h>
#include <linux/slab.h>
#include <linux/sched.h>
#include <linux/io.h>
#include <linux/of_device.h>
#include <linux/kdev_t.h>
#include <linux/clk.h>
#include <asm/signal.h>
//#include <kwrap/dev.h>

//#include "otp_platform.h"
#include "gzip_drv.h"
//#include "ddr_arb_reg.h"
#include "gzip_main.h"
#include "gzip_proc.h"
#include "gzip_dbg.h"
#include "gzip_platform.h"

//=============================================================================
//Module parameter : Set module parameters when insert the module
//=============================================================================
#ifdef DEBUG
unsigned int gzip_debug_level = NVT_DBG_ERR;
module_param_named(gzip_debug_level, gzip_debug_level, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(gzip_debug_level, "Debug message level");
#endif



//=============================================================================
// Global variable
//=============================================================================
static struct of_device_id gzip_match_table[] = {
	{   .compatible = "nvt,nvt_gzip"},
	{}
};

//=============================================================================
// function declaration
//=============================================================================
static int nvt_gzip_probe(struct platform_device *pdev);
static int nvt_gzip_remove(struct platform_device *pdev);
int __init nvt_gzip_module_init(void);
void __exit nvt_gzip_module_exit(void);

//=============================================================================
// function define
//=============================================================================
static irqreturn_t gzip_irq(int irq, void *devid)
{
	GZIP_DRV_INFO *pdrv_info;
	uint32_t    ui_status;
	uint32_t    int_sts;
	pdrv_info = (GZIP_DRV_INFO *)devid;


	ui_status = GZIP_GETREG(GZIP_INTSTS_REG_OFS);
	pdrv_info->gzip_int_status |= ui_status;
	int_sts = (ui_status & GZIP_GETREG(GZIP_INTEN_REG_OFS));

	GZIP_SETREG(GZIP_INTSTS_REG_OFS, ui_status);

	if (ui_status & INT_EN_CRC_ERR) {
		nvt_dbg(ERR, "0x%.8x(CRC)\r\n", (int)(ui_status & INT_EN_CRC_ERR));
	}

	if (ui_status & INT_EN_SIZE_ERR) {
		nvt_dbg(ERR, "0x%.8x(EN_Size)\r\n", (int)(ui_status & INT_EN_SIZE_ERR));
	}

	if (ui_status & INT_EN_DISTANCE_ERR) {
		nvt_dbg(ERR, "0x%.8x(EN_DISTANCE)\r\n", (int)(ui_status & INT_EN_DISTANCE_ERR));
	}

	if (ui_status & INT_EN_CODE_ERR) {
		nvt_dbg(ERR, "0x%.8x(EN_CODE)\r\n", (int)(ui_status & INT_EN_CODE_ERR));
	}

	if (ui_status & INT_EN_MEM_ERR) {
		nvt_dbg(ERR, "0x%.8x(EN_MEM)\r\n", (int)(ui_status & INT_EN_MEM_ERR));
	}

	if (ui_status & INT_EN_EOF_ERR) {
		nvt_dbg(ERR, "0x%.8x(EOF)\r\n", (int)(ui_status & INT_EN_EOF_ERR));
	}

	if (ui_status & INT_EN_HEADER_ERR) {
		nvt_dbg(ERR, "0x%.8x(Header)\r\n", (int)(ui_status & INT_EN_HEADER_ERR));
	}

	if (ui_status & INT_EN_DST_SIZE_ERR) {
		nvt_dbg(ERR, "0x%.8x(DST_SIZE)\r\n", (int)(ui_status & INT_EN_DST_SIZE_ERR));
	}
	complete(pdrv_info->cmd_complete);

	return IRQ_HANDLED;
}

int gzip_wait_complete(GZIP_DRV_INFO *pdrv_info)
{
	struct platform_device *pdev;
	MODULE_INFO module_info;
	u32 ret = 0;
	module_info = pdrv_info->module_info;
	pdev = pdrv_info->pdev;
	// Use interrupt to wait command.
	ret = wait_for_completion_timeout(pdrv_info->cmd_complete, 4 * HZ);

	if (ret == 0) {
		ret = GZIP_GETREG(GZIP_INTSTS_REG_OFS);
		dev_err(&pdev->dev, "wait timeout with status 0x%x\n", ret);
		return -EINTR;
	}
	return E_OK;
}

#if (0) //Not necessary
static int nvt_otp_open(struct inode *inode, struct file *file)
{
	OTP_DRV_INFO *pdrv_info;

	pdrv_info = container_of(inode->i_cdev, OTP_DRV_INFO, cdev);

	pdrv_info = container_of(inode->i_cdev, OTP_DRV_INFO, cdev);
	file->private_data = pdrv_info;

	if (nvt_otp_drv_open(&pdrv_info->module_info, MINOR(inode->i_rdev))) {
		nvt_dbg(ERR, "failed to open driver\n");
		return -1;
	}

	return 0;
}

static int nvt_otp_release(struct inode *inode, struct file *file)
{
	OTP_DRV_INFO *pdrv_info;

	pdrv_info = container_of(inode->i_cdev, OTP_DRV_INFO, cdev);
	nvt_otp_drv_release(&pdrv_info->module_info, MINOR(inode->i_rdev));
	return 0;
}
#endif
#if 0
static long nvt_otp_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	struct inode *inode;
	POTP_DRV_INFO pdrv;

	inode = file_inode(filp);
	pdrv = filp->private_data;

	return nvt_otp_drv_ioctl(MINOR(inode->i_rdev), &pdrv->module_info, cmd, arg);
}
#endif

#if (0) //Not necessary
struct file_operations nvt_otp_fops = {
	.owner   = THIS_MODULE,
	.open    = nvt_otp_open,
	.release = nvt_otp_release,
//	.unlocked_ioctl = nvt_otp_ioctl,
	.llseek  = no_llseek,
};
#endif

static int nvt_gzip_probe(struct platform_device *pdev)
{
	GZIP_DRV_INFO *pdrv_info;
	const struct of_device_id *match;
	int irq;
	int ret = 0;
	int loop;


	nvt_dbg(IND, "%s\n", pdev->name);

	match = of_match_device(gzip_match_table, &pdev->dev);
	if (!match) {
		nvt_dbg(ERR, "Platform device not found \n");
		return -EINVAL;
	}

	pdrv_info = kzalloc(sizeof(GZIP_DRV_INFO), GFP_KERNEL);
	if (!pdrv_info) {
		nvt_dbg(ERR, "failed to allocate memory\n");
		return -ENOMEM;
	}


	for (loop = 0 ; loop < MODULE_REG_NUM ; loop++) {
		pdrv_info->presource[loop] = platform_get_resource(pdev, IORESOURCE_MEM, loop);
		if (pdrv_info->presource[loop] == NULL) {
			nvt_dbg(ERR, "No IO memory resource defined:%d -> %d\n", loop, MODULE_REG_NUM);
			ret = -ENODEV;
			goto FAIL_FREE_BUF;
		}
	}

	for (loop = 0 ; loop < MODULE_REG_NUM ; loop++) {
		nvt_dbg(IND, "%d. resource:0x%x size:0x%x\n", loop, (int)pdrv_info->presource[loop]->start, (int)resource_size(pdrv_info->presource[loop]));
		if (!request_mem_region(pdrv_info->presource[loop]->start, resource_size(pdrv_info->presource[loop]), pdev->name)) {
			nvt_dbg(ERR, "failed to request memory resource%d\n", loop);
#if (MODULE_REG_NUM > 1)
			for (; loop > 0 ;) {
				loop -= 1;
				release_mem_region(pdrv_info->presource[loop]->start, resource_size(pdrv_info->presource[loop]));
			}
#endif
			ret = -ENODEV;
			goto FAIL_FREE_BUF;
		}
	}

	for (loop = 0 ; loop < MODULE_REG_NUM ; loop++) {
		pdrv_info->module_info.io_addr[loop] = ioremap(pdrv_info->presource[loop]->start, resource_size(pdrv_info->presource[loop]));
		if (pdrv_info->module_info.io_addr[loop] == NULL) {
			nvt_dbg(ERR, "ioremap() failed in module%d\n", loop);
#if (MODULE_REG_NUM > 1)
			for (; loop > 0 ;) {
				loop -= 1;
				iounmap(pdrv_info->module_info.io_addr[loop]);
			}
#endif
			ret = -ENODEV;
			goto FAIL_FREE_RES;
		}
	}

	irq = platform_get_irq(pdev, 0);
	if (irq < 0) {
		dev_err(&pdev->dev, "no irq resource: %d\n", irq);
		return irq;
	}

	nvt_dbg(IND, "gzip irq %d\n", irq);

	ret = request_irq(irq, gzip_irq, IRQF_SHARED | IRQF_TRIGGER_HIGH, pdev->name, pdrv_info);
	if (ret) {
		dev_err(&pdev->dev, "request_irq fail\n");
		return ret;
	}

#if (0)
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
#endif
	}
#endif

#if 0
	//Dynamic to allocate Device ID
	if (vos_alloc_chrdev_region(&pdrv_info->dev_id, MODULE_MINOR_COUNT, MODULE_NAME)) {
		nvt_dbg(ERR, "Can't get device ID\n");
		ret = -ENODEV;
		goto FAIL_FREE_REMAP;
	}

	//nvt_dbg(IND, "DevID Major:%d minor:%d\n", MAJOR(pdrv_info->dev_id), MINOR(pdrv_info->dev_id));


	/* Register character device for the volume */
	cdev_init(&pdrv_info->cdev, &nvt_otp_fops);
	pdrv_info->cdev.owner = THIS_MODULE;

	if (cdev_add(&pdrv_info->cdev, pdrv_info->dev_id, MODULE_MINOR_COUNT)) {
		nvt_dbg(ERR, "Can't add cdev\n");
		ret = -ENODEV;
		goto FAIL_CDEV;
	}

	pdrv_info->pmodule_class = class_create(THIS_MODULE, MODULE_NAME);
	if (IS_ERR(pdrv_info->pmodule_class)) {
		nvt_dbg(ERR, "failed in creating class.\n");
		ret = -ENODEV;
		goto FAIL_CDEV;
	}

	/* register your own device in sysfs, and this will cause udev to create corresponding device node */
	for (loop = 0 ; loop < (MODULE_MINOR_COUNT) ; loop++) {
		pdrv_info->pdevice[loop] = device_create(pdrv_info->pmodule_class, NULL
								   , MKDEV(MAJOR(pdrv_info->dev_id), (loop + MINOR(pdrv_info->dev_id))), NULL
								   , MODULE_NAME"%d", loop);

		if (IS_ERR(pdrv_info->pdevice[loop])) {
			nvt_dbg(ERR, "failed in creating device%d.\n", loop);

#if (MODULE_MINOR_COUNT > 1)
			for (; loop > 0 ; loop--) {
				device_unregister(pdrv_info->pdevice[loop - 1]);
			}
#endif
			ret = -ENODEV;
			goto FAIL_CLASS;
		}
	}
#endif
	ret = nvt_gzip_proc_init(pdrv_info);
	if (ret) {
		nvt_dbg(ERR, "failed in creating proc.\n");
		goto FAIL_FREE_RES;
	}

	ret = nvt_gzip_drv_init(&pdrv_info->module_info);

	pdrv_info->pdev = pdev;

	pdrv_info->cmd_complete = &pdrv_info->module_info.cmd_complete;

	platform_set_drvdata(pdev, pdrv_info);
	if (ret) {
		nvt_dbg(ERR, "failed in creating drvdata.\n");
		goto FAIL_DRV_INIT;
	}

	return ret;

FAIL_DRV_INIT:
	nvt_gzip_proc_remove(pdrv_info);

#if 0
FAIL_DEV:
	for (loop = 0 ; loop < (MODULE_MINOR_COUNT) ; loop++) {
		device_unregister(pdrv_info->pdevice[loop]);
	}

FAIL_CLASS:
	class_destroy(pdrv_info->pmodule_class);


FAIL_CDEV:
	cdev_del(&pdrv_info->cdev);
	vos_unregister_chrdev_region(pdrv_info->dev_id, MODULE_MINOR_COUNT);


FAIL_FREE_REMAP:
	for (loop = 0 ; loop < MODULE_REG_NUM ; loop++) {
		iounmap(pdrv_info->module_info.io_addr[loop]);
	}
#endif
FAIL_FREE_RES:
	for (loop = 0 ; loop < MODULE_REG_NUM ; loop++) {
		release_mem_region(pdrv_info->presource[loop]->start, resource_size(pdrv_info->presource[loop]));
	}

FAIL_FREE_BUF:
	kfree(pdrv_info);
	pdrv_info = NULL;
	return ret;

	nvt_dbg(IND, "%s\n", pdev->name);
	return 0;

}


static int nvt_gzip_remove(struct platform_device *pdev)
{
	GZIP_DRV_INFO *pdrv_info;
	unsigned char ucloop;

	nvt_dbg(IND, "nvt_gzip_remove\n");

	pdrv_info = platform_get_drvdata(pdev);
	nvt_gzip_drv_remove(&pdrv_info->module_info);
	nvt_gzip_proc_remove(pdrv_info);

	//Not register device
#if (0)
	for (ucloop = 0 ; ucloop < (MODULE_MINOR_COUNT) ; ucloop++) {
		device_unregister(pdrv_info->pdevice[ucloop]);
	}
#endif
	for (ucloop = 0 ; ucloop < MODULE_REG_NUM ; ucloop++) {
		iounmap(pdrv_info->module_info.io_addr[ucloop]);
	}
	for (ucloop = 0 ; ucloop < MODULE_REG_NUM ; ucloop++) {
		release_mem_region(pdrv_info->presource[ucloop]->start, resource_size(pdrv_info->presource[ucloop]));
	}
	kfree(pdrv_info);
	pdrv_info = NULL;

	return 0;
}


static struct platform_driver nvt_gzip_driver = {
	.driver = {
		.name   = "nvt_gzip",
		.owner = THIS_MODULE,
		.of_match_table = gzip_match_table,
	},
	.probe      = nvt_gzip_probe,
	.remove     = nvt_gzip_remove,
};

int __init nvt_gzip_module_init(void)
{
	int ret;

	nvt_dbg(WRN, "\n");

	printk("nvt_gzip_module_init\r\n");

	ret = platform_driver_register(&nvt_gzip_driver);

	return 0;
}

void __exit nvt_gzip_module_exit(void)
{
	nvt_dbg(WRN, "\n");
	platform_driver_unregister(&nvt_gzip_driver);
}


arch_initcall(nvt_gzip_module_init);
//module_init(nvt_otp_module_init);
module_exit(nvt_gzip_module_exit);

MODULE_AUTHOR("Novatek Corp.");
MODULE_DESCRIPTION("nvt gzip driver");
MODULE_LICENSE("GPL");
MODULE_VERSION("1.00.001");
