#include <linux/random.h>
#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <linux/platform_device.h>
#include <linux/dma-mapping.h>
#include "gzip_proc.h"
#include "gzip_dbg.h"
#include "gzip_main.h"
#include "gzip_drv.h"
#include "gzip_platform.h"
#include "gzip_sample.h"
#include <plat/efuse_protected.h>
#include <plat/hardware.h>
#include <plat/nvt_gzip_proc.h>
#include <linux/soc/nvt/fmem.h>
#include <linux/scatterlist.h>
#include <crypto/skcipher.h>
#if defined(CONFIG_NVT_IVOT_PLAT_NS02302)
#include <plat/top.h>
#endif
//============================================================================
// Define
//============================================================================
#define MAX_CMD_LENGTH 30
#define MAX_ARG_NUM     6

#define DBG_TEST_EN (0)

//============================================================================
// Declaration
//============================================================================
typedef struct proc_cmd {
	char cmd[MAX_CMD_LENGTH];
	int (*execute)(PMODULE_INFO pdrv, unsigned char argc, char **argv);
} PROC_CMD, *PPROC_CMD;

//============================================================================
// Global variable
//============================================================================
PGZIP_DRV_INFO pdrv_gzip_info_data;
extern unsigned int gz_uncompress(PGZIP_DRV_INFO pdrv_info, unsigned char  *in, unsigned char  *out, dma_addr_t data_src_addr, dma_addr_t data_dst_addr, UINT32 insize, UINT32 *outsize);
//============================================================================
// Function define
//============================================================================


//=============================================================================
// proc "Custom Command" file operation functions
//=============================================================================


#include <linux/slab.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/buffer_head.h>

static int nvt_otp_proc_show(struct seq_file *sfile, void *v)
{
	seq_printf(sfile, "\nUsage\n");
	seq_printf(sfile, "\necho [command] > /proc/nvt_gzip_op/gzip\n\n");
	seq_printf(sfile, "[command]    =>\n");
	seq_printf(sfile, "             => sample1 (gzip sample example-1)\n");
	return 0;
}
static int nvt_gzip_proc_help_open(struct inode *inode, struct file *file)
{
	return single_open(file, nvt_otp_proc_show, PDE_DATA(inode));
}

static ssize_t nvt_gzip_proc_cmd_read(struct file *fp, char __user *ubuf, size_t cnt, loff_t *ppos)
{
	int ret = 0;
	int len;
	char kbuf[32];
	UINT32 h, l;
//	BOOL    avl = FALSE;

	//pr_info("nvt_check_available_proc_cmd_read cnt = [%d]\r\n", cnt);

	if (!*ppos) {
//		pr_info("Check linrary nane [%s]\r\n", library_name);
		//avl = efuse_check_available(library_name);
		h = 0;
		l = 0;
		if (efuse_get_unique_id(&l, &h) < 0) {
			pr_err("unique ID[0x%08x][0x%08x] error\r\n", (int)h, (int)l);
			h = 0;
			l = 0;
			sprintf(kbuf, "%08x%08x\n", h, l);
		} else {
			sprintf(kbuf, "%08x%08x\n", h, l);
		}

		len = strlen(kbuf);
		if (clear_user((void *)ubuf, cnt)) {
			printk(KERN_ERR "clear error\n");
			return -EIO;
		}
		//ret = simple_read_from_buffer((char __user *)ubuf,cnt,ppos,kbuf,strlen(kbuf));
		ret = copy_to_user(ubuf, kbuf, len);
//		pr_info("efuse_unid %s ubuf %s len = %d\r\n", kbuf, ubuf, len);
		*ppos += len;
		return len;

	}

	return ret;
}

static ssize_t nvt_gzip_proc_cmd_write(struct file *file, const char __user *buf, size_t size, loff_t *off)
{
	int len = size;
	char cmd_line[MAX_CMD_LENGTH];
	char *cmdstr = cmd_line;
	const char delimiters[] = {' ', 0x0A, 0x0D, '\0'};
	char *argv[MAX_ARG_NUM] = {0};
	unsigned char ucargc = 0;

	struct platform_device *pdev;
	GZIP_DRV_INFO *pdrv_info;

	dma_addr_t  data_dst_addr;
	dma_addr_t  data_src_addr;

	pdrv_info = ((struct seq_file *)(file->private_data))->private;
	pdev = pdrv_info->pdev;

	nvt_dbg(IND, "%s\n", pdev->name);

	/*check command length*/
	if ((!len) || (len > (MAX_CMD_LENGTH - 1))) {
		pr_err("Command length is too long or 0!\n");
		goto ERR_OUT;
	}

	/*copy command string from user space*/
	if (copy_from_user(cmd_line, buf, len)) {
		goto ERR_OUT;
	}

	cmd_line[len - 1] = '\0';

	printk("CMD:%s\n", cmd_line);

	/*parse command string*/
	for (ucargc = 0; ucargc < MAX_ARG_NUM; ucargc++) {
		argv[ucargc] = strsep(&cmdstr, delimiters);

		if (argv[ucargc] == NULL) {
			break;
		}
	}

	if (ucargc < 1) {
		pr_err("NULL command error\n");
		goto ERR_OUT;
	}
	//Now Support RFC-1950@zlib
	//Out buffer MUST >= 3 x in buffer size
	if (!strcmp(argv[0], "sample1")) {
		unsigned char  *data_buff_src;
		unsigned char  *data_buff_dst;

		int bfc_src_size = sizeof(alice29_txt_bfc);
		int bfc_dst_size = bfc_src_size * 3 + 512;
		int bfc_dst_unzip_size = 0;


		dev_info(&pdev->dev, "bfc source buffer size = %dB\n", bfc_src_size);
		dev_info(&pdev->dev, "bfc   dest buffer size = %dB\n", bfc_dst_size);

		data_buff_src = dma_alloc_coherent(&pdev->dev, bfc_src_size, &data_src_addr, GFP_KERNEL);

		if (data_buff_src == NULL) {
			dev_info(&pdev->dev, "failed to allocate dma buffer\n");
			dma_free_coherent(&pdev->dev, bfc_src_size, data_buff_src, data_src_addr);
			return -ENOMEM;
		} //else {
		//dev_info(&pdev->dev, "dma src buffer va: %x, pa: 0x%x\n", data_buff_src, data_src_addr);
		//}

		data_buff_dst = dma_alloc_coherent(&pdev->dev, bfc_dst_size, &data_dst_addr, GFP_KERNEL);

		if (data_buff_dst == NULL) {
			dev_info(&pdev->dev, "failed to allocate dma buffer\n");
			//kfree(info->data_buff);
			dma_free_coherent(&pdev->dev, bfc_dst_size, data_buff_dst, data_dst_addr);
			return -ENOMEM;
		} //else {
		//dev_info(&pdev->dev, "dma dst buffer va: %x, pa: 0x%x\n", data_buff_dst, data_dst_addr);
		//}


		memcpy((void *)data_buff_src, alice29_txt_bfc, bfc_src_size);
		/*
			data_buff_src	: VA
			data_buff_dst	: VA
			data_src_addr	: PA
			data_dst_addr	: PA
			bfc_src_size	: src buf size
			bfc_dst_size	: dst buf size point

		*/
		bfc_dst_unzip_size = gz_uncompress(pdrv_info, data_buff_src, data_buff_dst, data_src_addr, data_dst_addr, bfc_src_size, &bfc_dst_size);

		pr_info("sample1 = bfc_dst_unzip_size = %d ", bfc_dst_unzip_size);
		if (memcmp((void *)data_buff_dst, alice29_txt, bfc_dst_unzip_size) == 0) {
			pr_info("=> success\n");
		} else {
			pr_info("=>    fail\n");
		}
		dma_free_coherent(&pdev->dev, bfc_src_size, data_buff_src, data_src_addr);
		dma_free_coherent(&pdev->dev, bfc_dst_size, data_buff_dst, data_dst_addr);
	}
ERR_OUT:
	return size;
}

long IOFUNC_GZIP_UNCOMPRESSED(struct file *file,  unsigned int cmd, unsigned long user_arg)
{
	struct platform_device *pdev;
	GZIP_DRV_INFO *pdrv_info;
	NVT_GZIP_IOARG_UNCOMPRESS cur_arg = {0};
	int dst_size;

	void * src_buffer_va;
	void * dst_buffer_va;

	pdrv_info = ((struct seq_file *)(file->private_data))->private;
	pdev = pdrv_info->pdev;

	if(copy_from_user(&cur_arg,(void *)user_arg, sizeof(cur_arg))) {
		return -EFAULT;
	}

	src_buffer_va = phys_to_virt((phys_addr_t)cur_arg.physical_data_buffer_addr_src);
	dst_buffer_va = phys_to_virt((phys_addr_t)cur_arg.physical_data_buffer_addr_dst);

	dst_size = * cur_arg.bfc_dst_size;
	dst_size = gz_uncompress(pdrv_info, src_buffer_va, dst_buffer_va, cur_arg.physical_data_buffer_addr_src, cur_arg.physical_data_buffer_addr_dst, cur_arg.bfc_src_size, &dst_size);


	if(dst_size > 0) {
		pr_info("=> success uncompress size = %d\n", (int)dst_size);
		* cur_arg.bfc_dst_size = dst_size;
	} else {
		pr_info("=>    fail\n");
	}

	if (copy_to_user((void *)user_arg, (void *)&cur_arg, sizeof(cur_arg))) {
		return -EFAULT;
	}

	return 0;
}

static long nvt_gzip_cmd_ioctl(struct file *file,  unsigned int cmd, unsigned long user_arg)
{
	long ret = 0;

	if(_IOC_TYPE(cmd) != NVTGZIP_IOC_MAGIC)
		return -ENOTTY;

	switch (cmd) {
	case NVT_GZIP_IOCMD_UNCOMPRESS_ID:
		ret = IOFUNC_GZIP_UNCOMPRESSED(file, cmd, user_arg);
		break;

	default:
		pr_err("Unknown IOCMD 0x%08X\n", (u32)cmd);
		ret = -EINVAL;
		break;
	}

	return ret;
}

static struct proc_ops proc_gzip_fops = {
	.proc_open      = nvt_gzip_proc_help_open,
	.proc_release   = single_release,
	.proc_read      = nvt_gzip_proc_cmd_read,
	.proc_lseek     = seq_lseek,
	.proc_ioctl 	= nvt_gzip_cmd_ioctl,
	.proc_write     = nvt_gzip_proc_cmd_write
};

int nvt_gzip_proc_init(PGZIP_DRV_INFO pdrv_info)
{
	int ret = 0;
	struct proc_dir_entry *pmodule_root = NULL;
	struct proc_dir_entry *pentry = NULL;

	pmodule_root = proc_mkdir("nvt_gzip_op", NULL);
	if (pmodule_root == NULL) {
		nvt_dbg(ERR, "failed to create Module root\n");
		ret = -EINVAL;
		goto remove_root;
	}

	pdrv_info->pproc_gzip_root = pmodule_root;

	pentry = proc_create_data("gzip", S_IRUGO | S_IXUGO, pmodule_root, &proc_gzip_fops, (void *)pdrv_info);

	if (pentry == NULL) {
		nvt_dbg(ERR, "failed to create proc otp!\n");
		ret = -EINVAL;
		goto remove_cmd;
	}
	pdrv_info->pproc_gzip_entry = pentry;

	return ret;

remove_cmd:
	proc_remove(pdrv_info->pproc_gzip_entry);
remove_root:
	proc_remove(pdrv_info->pproc_gzip_root);
	return ret;
}

int nvt_gzip_proc_remove(PGZIP_DRV_INFO pdrv_info)
{
	proc_remove(pdrv_info->pproc_gzip_entry);
	proc_remove(pdrv_info->pproc_gzip_root);
	return 0;
}
