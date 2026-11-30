/*! **************************************************************************
*   Copyright (c) Novatek Microelectronics Corp., Ltd. All Rights Reserved.
*   \file ntklogo_dev.c
*   \brief source code of logo driver
*
*   Product:   NT72566 Android
*   Purpose:   access to OSD/SYS Register
*****************************************************************************
*/

#include <linux/module.h>
#include <linux/types.h>
#include <linux/fs.h>
#include <linux/errno.h>
#include <linux/mm.h>
#include <linux/sched.h>
#include <linux/init.h>
#include <linux/cdev.h>
#include <asm/io.h>
#include <asm/uaccess.h>
#include <linux/timer.h>
#include <asm/atomic.h>
#include <linux/slab.h>
#include <linux/device.h>
#include <linux/vmalloc.h>
#include <linux/kernel.h>
#include <linux/delay.h>
#include "include/ntklogo_dev.h"
#include "include/logo_utils.h"
//#include <linux/stat.h>
//#include <linux/device.h>

#define NTK_LOGODEV_NAME "ntklogo"
#define TIME_DECODER_CHECK 150000/*UNITS: us*/


static int ntklogo_major = NTKLOGO_MAJOR;

/* memory map structure pointer */
extern MEM_MAP_INFO *g_pstMemMapInfo;

unsigned int g_uiOSD_MEM_OSD_F0;
unsigned int g_uiOSD_MEM_OSD_F1;
unsigned int g_uiOSD_MEM_OSD_F2;
unsigned int g_uiOSD_MEM_OSD_B0;
unsigned int g_uiOSD_MEM_OSD_B1;
unsigned int g_uiOSD_MEM_OSD_B2;

static uint gu32OSDPhyBaseAddr = 0xBBC00000;  /* OSD buffer latest version for 658_TK */
static uint gu32OSDSize = 0x03F00000;  /* OSD buffer SIZE latest version for 658_TK */
static uint gu32FastLogoPlaneID = 1;
static uint gu32SysRegBaseAddr = 0xFA000000;
static uint gu32SysTotalRegSize = 0x05C00000;

typedef struct _SET_REG_PHYADDR_SIZE {
    unsigned int phyAddr;
    unsigned int value;
} SET_REG_PHYADDR_SIZE;

typedef struct _LOGO_VIRMEM_SIZE {
    unsigned char *data;
    unsigned long  size;
} LOGO_VIRMEM_SIZE;

struct ntklogo_dev {
    struct cdev     cdev;
    MEM_MAP_INFO    memMapInfo;
    EN_OSD_PLANE_ID planeId;  /* using planeID */
    struct class *class;
};

module_param(gu32OSDPhyBaseAddr, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(gu32OSDPhyBaseAddr, "OSD Buffer Physical Address");

module_param(gu32OSDSize, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(gu32OSDSize, "OSD Buffer Physical Size");

module_param(gu32FastLogoPlaneID, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(gu32FastLogoPlaneID, "FastLogoPlaneID (1 ~ 3) that not do Init-Procedure.");

module_param(gu32SysRegBaseAddr, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(gu32SysRegBaseAddr, "System Register Physical Address");

module_param(gu32SysTotalRegSize, uint, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(gu32SysTotalRegSize, "System Total Register Physical Szie");

static struct ntklogo_dev *logo_dev;

#define ntklogo_version_string "ntklogo ver 1.0 in kernel 4.9"

struct device * g_device;

static ssize_t ntklogo_version_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	printk("%s\r\n", ntklogo_version_string);
	return 0;
}
static ssize_t ntklogo_parameter_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	printk("OSD Physical Addr : 0x%x\r\n", gu32OSDPhyBaseAddr);
	printk("OSD size : 0x%x\r\n", gu32OSDSize);
	printk("sys register Base Addr : 0x%x\r\n", gu32SysRegBaseAddr);
	printk("sys register size : 0x%x\r\n", gu32SysTotalRegSize);
	return 0;
}

static DEVICE_ATTR(ntklogo_version, S_IRUGO, ntklogo_version_show, NULL);
static DEVICE_ATTR(ntklogo_parameter, S_IRUGO, ntklogo_parameter_show, NULL);


uintptr_t LOGO_BASE_OSD_Phys2Virt(u32 u32RegPhysAddr)
{
	uintptr_t RetVal = 0;

	if (u32RegPhysAddr >= logo_dev->memMapInfo.uiOsdPhyMemAddr &&
	u32RegPhysAddr < logo_dev->memMapInfo.uiOsdPhyMemAddr +
	logo_dev->memMapInfo.uiOsdMemSize) {
		RetVal = logo_dev->memMapInfo.uiOsdVirMemAddr + u32RegPhysAddr - logo_dev->memMapInfo.uiOsdPhyMemAddr;
	} else {
		DEG_PRINTK(KERN_NOTICE "Error! BASE_OSD_Phys2Virt(0x%08x) out of range\n", u32RegPhysAddr);
	}

	return RetVal;
}

unsigned int Logo_GetOsdFbPhyAddr(EN_OSD_PLANE_ID enPlaneID)
{
	if (enPlaneID == EN_OSD_NORMAL_PLANE_ID_1) {
		DEG_PRINTK("EN_OSD_NORMAL_PLANE_ID_1\n");
		return (unsigned int)(g_uiOSD_MEM_OSD_F0);
	} else if (enPlaneID == EN_OSD_NORMAL_PLANE_ID_2) {
		DEG_PRINTK("EN_OSD_NORMAL_PLANE_ID_2\n");
		return (unsigned int)(g_uiOSD_MEM_OSD_F1);
	} else if (enPlaneID == EN_OSD_NORMAL_PLANE_ID_3) {
		DEG_PRINTK("EN_OSD_NORMAL_PLANE_ID_3\n");
		return (unsigned int)(g_uiOSD_MEM_OSD_F2);
	} else {
		DEG_PRINTK("error for plane id selected\n");
		return 0;
	}
}

int ntklogo_open(struct inode *inode, struct file *filp)
{
	struct ntklogo_dev *dev = NULL;
	DEG_PRINTK(KERN_NOTICE "======== ntklogo_open ");
	printk("======== ntklogo_open ========\n");
    /*
	logo_dev->memMapInfo.uiSysPhyMemAddr = gu32SysRegBaseAddr;
	logo_dev->memMapInfo.uiSysMemSize    = gu32SysTotalRegSize;
	logo_dev->memMapInfo.uiOsdPhyMemAddr = gu32OSDPhyBaseAddr;
	logo_dev->memMapInfo.uiOsdMemSize    = gu32OSDSize;
	logo_dev->memMapInfo.uiSysVirMemAddr = ioremap(gu32SysRegBaseAddr, gu32SysTotalRegSize);
	if (logo_dev->memMapInfo.uiSysVirMemAddr == 0) {
		printk(KERN_NOTICE "ioremap Sys Reg Fail\n");
		goto EXIT_LOGO_OPEN;
	}
	logo_dev->memMapInfo.uiOsdVirMemAddr = ioremap(gu32OSDPhyBaseAddr, gu32OSDSize);
	if (logo_dev->memMapInfo.uiOsdVirMemAddr == 0) {
		printk(KERN_NOTICE "ioremap OSD Phy Fail\n");
		goto EXIT_LOGO_OPEN;
	}
	logo_dev->planeId = gu32FastLogoPlaneID;
	printk(KERN_NOTICE "======== cdevdemo_open 0x%x\n", gu32FastLogoPlaneID);
	g_uiOSD_MEM_OSD_F0 = gu32OSDPhyBaseAddr;
	g_uiOSD_MEM_OSD_B0 = (g_uiOSD_MEM_OSD_F0 + OSD_FB0_SIZE);
	g_uiOSD_MEM_OSD_F1 = (g_uiOSD_MEM_OSD_B0 + OSD_FB0_SIZE);
	g_uiOSD_MEM_OSD_B1 = (g_uiOSD_MEM_OSD_F1 + OSD_FB1_SIZE);
	g_uiOSD_MEM_OSD_F2 = (g_uiOSD_MEM_OSD_B1 + OSD_FB1_SIZE);
	g_uiOSD_MEM_OSD_B2 = (g_uiOSD_MEM_OSD_F2 + OSD_FB2_SIZE);
	g_pstMemMapInfo    = &logo_dev->memMapInfo;
    */
	dev                = container_of(inode->i_cdev, struct ntklogo_dev, cdev);
	filp->private_data = dev;
	return 0;
}

int ntklogo_release(struct inode *inode, struct file *filp)
{
    DEG_PRINTK(KERN_NOTICE "======== ntklogo_release ");
    if (logo_dev->memMapInfo.uiSysVirMemAddr != 0) {
		printk(KERN_ERR "======== iounmap ========\n");
		iounmap((volatile void *)logo_dev->memMapInfo.uiSysVirMemAddr);
		logo_dev->memMapInfo.uiSysVirMemAddr = 0;
    }
    if (logo_dev->memMapInfo.uiOsdVirMemAddr != 0) {
		iounmap((volatile void *)logo_dev->memMapInfo.uiOsdVirMemAddr);
		logo_dev->memMapInfo.uiOsdVirMemAddr = 0;
    }

    return 0;
}

static ssize_t ntklogo_read(struct file *filp, char __user *buf, size_t count, loff_t *ppos)
{
    DEG_PRINTK(KERN_NOTICE "======== ntklogo_release ");
    return 0;
}

extern u32 g_uiIVMV_OriValue;

long ntklogo_unlocked_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
    void __user *pArg = NULL;
	int                  iRetVal  = 0;
    u32                  u32Value = 0;
    SET_REG_PHYADDR_SIZE userArg;
    LOGO_VIRMEM_SIZE     logoVirMemAddrSize;
	ST_OSDREG_ADDR stOsdRegAddr;
	ST_ADDR_VIR stOsdRegAddrVir;
	u32 toUser  = 0;
	u32 phyAddr = 0;
	ST_OSD_DISP_WIN_FLIP stDispWinFlip;
	EN_OSD_FORMAT        enFormat        = EN_OSD_FORAMT_ARGB8888;
	EN_OSD_PLANE_ID      enPlaneID       = EN_OSD_PLANE_ID_INVALID;
	u32                  u32BufPhyAddr   = 0;
	u32                  u32FmtHWValue   = 0;
	u32                  u32BytePerPixel = 0;
	u32                  u32Alpha        = 0xFF;
	u32                  u32Stride       = 0;
	u32                  u32ReadOffset   = 0;
	ST_OSD_DISP_WIN *pstDispWin = NULL;
	u32            u32Temp = 0;
	ST_JPG_CMD_BUF CMDbuf;
	u32 u32CMDBufAddr = 0;
	ST_JPG_CMD_BUF *pCMDbuf = NULL;
	u32           Strip_Width = 0;
	u32           count       = 0;
	AGE_TRANSFORM Src;
	const u32 retry_cnt = 500;
	u32 i = 0;
	u32 ipc_ack = 0;
	ST_PWM_BACKLIGHT_LEVEL stPWM;
	ST_I2C_INFO stI2cInfo;
	u8 data[SPI_LEN] = {0x0};
	u8 u8Xor = 0;
	u32 data1[SPI_DATA_WORDS] = {0x0};

	DEG_PRINTK(KERN_NOTICE "======== ntklogo_ioctl\n");

    if (_IOC_TYPE(cmd) != LOGO_IOCTL_BASE)
	    return -EINVAL;
    if (_IOC_NR(cmd) > LOGO_IOCTL_MAX)
	    return -EINVAL;
	pArg = (void __user *)arg;
	switch (cmd) {
	case LOGO_SET_OSD_REG_ADDR:
		{
			DEG_PRINTK("======== mapping osd and reg =======");
			if ((copy_from_user(&stOsdRegAddr, pArg, sizeof(ST_OSDREG_ADDR)) != 0)) {
				return -1;
			}
			logo_dev->memMapInfo.uiSysPhyMemAddr = gu32SysRegBaseAddr  = stOsdRegAddr.gu32SysRegBaseAddr;
			logo_dev->memMapInfo.uiSysMemSize    = gu32SysTotalRegSize = stOsdRegAddr.gu32SysTotalRegSize;
			logo_dev->memMapInfo.uiOsdPhyMemAddr = gu32OSDPhyBaseAddr  = stOsdRegAddr.gu32OSDPhyBaseAddr;
			logo_dev->memMapInfo.uiOsdMemSize    = gu32OSDSize         = stOsdRegAddr.gu32OSDSize;
			logo_dev->memMapInfo.uiSysVirMemAddr = (unsigned long)ioremap(gu32SysRegBaseAddr, gu32SysTotalRegSize);
			if (logo_dev->memMapInfo.uiSysVirMemAddr == 0) {
				printk(KERN_NOTICE "ioremap Sys Reg Fail\n");
				goto EXIT_LOGO_OPEN;
			}
			logo_dev->memMapInfo.uiOsdVirMemAddr = (unsigned long)ioremap(gu32OSDPhyBaseAddr, gu32OSDSize);
			if (logo_dev->memMapInfo.uiOsdVirMemAddr == 0) {
				printk(KERN_NOTICE "ioremap OSD Phy Fail\n");
				goto EXIT_LOGO_OPEN;
			}
			logo_dev->planeId = gu32FastLogoPlaneID = stOsdRegAddr.gu32FastLogoPlaneID;
			g_uiOSD_MEM_OSD_F0 = gu32OSDPhyBaseAddr;
			g_uiOSD_MEM_OSD_B0 = (g_uiOSD_MEM_OSD_F0 + OSD_FB0_SIZE);
			g_uiOSD_MEM_OSD_F1 = (g_uiOSD_MEM_OSD_B0 + OSD_FB0_SIZE);
			g_uiOSD_MEM_OSD_B1 = (g_uiOSD_MEM_OSD_F1 + OSD_FB1_SIZE);
			g_uiOSD_MEM_OSD_F2 = (g_uiOSD_MEM_OSD_B1 + OSD_FB1_SIZE);
			g_uiOSD_MEM_OSD_B2 = (g_uiOSD_MEM_OSD_F2 + OSD_FB2_SIZE);
			g_pstMemMapInfo    = &logo_dev->memMapInfo;

			DEG_PRINTK("======== write ok =======");
			return 0;
			EXIT_LOGO_OPEN:
			if (logo_dev->memMapInfo.uiSysVirMemAddr != 0) {
				iounmap((volatile void *)logo_dev->memMapInfo.uiSysVirMemAddr);
				logo_dev->memMapInfo.uiSysVirMemAddr = 0;
			}

			if (logo_dev->memMapInfo.uiOsdVirMemAddr != 0) {
				iounmap((volatile void *)logo_dev->memMapInfo.uiOsdVirMemAddr);
				logo_dev->memMapInfo.uiOsdVirMemAddr = 0;
			}
			return -1;
		}
		break;
	case LOGO_GET_OSD_REG_ADDR:
		{
			DEG_PRINTK("== get viture address==");
			if ((0 != logo_dev->memMapInfo.uiOsdVirMemAddr) && (0 != logo_dev->memMapInfo.uiSysVirMemAddr)) {
				stOsdRegAddrVir.OsdVir = logo_dev->memMapInfo.uiOsdVirMemAddr;
				stOsdRegAddrVir.RegVir = logo_dev->memMapInfo.uiSysVirMemAddr;
			} else{
				DEG_PRINTK("==Map viture address first! ==");
				return -1;
			}
			if ((copy_to_user(pArg, &stOsdRegAddrVir, sizeof(ST_ADDR_VIR)) != 0)) {
				DEG_PRINTK("==Fail to get viture address ==");
				return -1;
			}
		}
		break;
	case LOGO_SET_SYS_REG_VAL:
		if (copy_from_user(&userArg, pArg, sizeof(SET_REG_PHYADDR_SIZE)) != 0) {
		    iRetVal = -EFAULT;
		    goto EXIT_LOGO_IOCTL;
		}
		DEG_PRINTK(KERN_NOTICE "phyAddr:0x%x,value:0x%x\n", userArg.phyAddr, userArg.value);
		REG_WRITE(userArg.phyAddr, userArg.value);
		DEG_PRINTK(KERN_NOTICE "SET_REGVAL\n");
		break;
	case LOGO_GET_SYS_REG_VAL:
		DEG_PRINTK(KERN_NOTICE "SET_REGVAL\n");
		phyAddr              = arg;
		toUser               = REG_READ(phyAddr);
		DEG_PRINTK(KERN_NOTICE "GET_REGVAL phyAddr:0x%x;toUser:0x%x\n", phyAddr, toUser);
		return toUser;
	case LOGO_OSD_IO_IMG_INFO:
		if (copy_from_user(&logoVirMemAddrSize, pArg, sizeof(logoVirMemAddrSize)) != 0) {
		    iRetVal = -EFAULT;
		    goto EXIT_LOGO_IOCTL;
		}
		DEG_PRINTK("logoVirMemAddrSize data:0x%x,size:0x%x\n", logoVirMemAddrSize.data, logoVirMemAddrSize.size);
		if (copy_from_user((unsigned char *)LOGO_BASE_OSD_Phys2Virt(Logo_GetOsdFbPhyAddr(logo_dev->planeId)),
				   (unsigned char *)logoVirMemAddrSize.data, logoVirMemAddrSize.size) != 0) {
		    iRetVal = -EFAULT;
		    goto EXIT_LOGO_IOCTL;
		}
		break;
	case LOGO_OSD_IO_REG_SET:
		DEG_PRINTK(KERN_NOTICE "LOGO_OSD_IO_REG_SET\n");
		enPlaneID       = logo_dev->planeId;
		u32BufPhyAddr   = Logo_GetOsdFbPhyAddr(enPlaneID);

		if (copy_from_user(&stDispWinFlip, pArg, sizeof(ST_OSD_DISP_WIN_FLIP)) != 0) {
		    iRetVal = -EFAULT;
		    goto EXIT_LOGO_IOCTL;
		}
		pstDispWin = &stDispWinFlip.stDispWin;

		REG_OR(REG_ADDR(OSD_REG_BASE, 0x0004), 0x1);  /* Enable OSD */
		/* Enable Plane, Disable Freeze */
		u32Value = REG_READ(REG_ADDR(OSD_REG_BASE, 0x0004)) & ~((0x1 << (8 + enPlaneID)) | (0x1 << (1 + enPlaneID)));
		u32Value |= ((0x0 << (8 + enPlaneID)) | (0x1 << (1 + enPlaneID)));
		REG_WRITE(REG_ADDR(OSD_REG_BASE, 0x0004), u32Value);
		DEG_PRINTK("OSD-REG: 0x%x(0x%x)\n", REG_ADDR(OSD_REG_BASE, 0x0004), u32Value);
		DEG_PRINTK("OSD-REG: 0xfe000f60(0x%x)\n", REG_READ(0xfe000f60));

		/* set bit25 according to 0xfe000f60[31] */
		if (0x1 == (REG_READ(0xfe000f60) >> 31)) {
		    u32Value |= (0x3 << 24);
		}
		REG_WRITE(REG_ADDR(OSD_REG_BASE, 0x0004), u32Value);
		DEG_PRINTK("OSD-REG: 0xfe000f60(0x%x)\n", REG_READ(0xfe000f60));

		/* Enable dual output */
		REG_OR(REG_ADDR(OSD_REG_BASE, 0x0008), (0x1 << 8));
		DEG_PRINTK("OSD-REG: 0x%x(0x%x)\n", REG_ADDR(OSD_REG_BASE, 0x0008), u32Value);

		/* Set OSD plane order */
		u32Value = REG_READ(REG_ADDR(OSD_REG_BASE, 0x002c)) & ~(0x7 << 16);
		u32Value |= (0x4 << 16);
		REG_WRITE(REG_ADDR(OSD_REG_BASE, 0x002c), u32Value);
		DEG_PRINTK("OSD-REG: 0x%x(0x%x)\n", REG_ADDR(OSD_REG_BASE, 0x002c), u32Value);

		/* Enable Region-1 */
		REG_OR(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x10)), 0x1);

		/* Uploaded by osd vsync */
		REG_OR(REG_ADDR(OSD_REG_BASE, 0x0000), 0x100);

		/* Set Format */
		_OSD_Convert_Format_To_Hwval(enFormat, &u32FmtHWValue, &u32BytePerPixel);
		u32Value = REG_READ(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x10))) & ~0xFF00;
		u32Value |= ((u32FmtHWValue & 0xFF) << 8);
		REG_WRITE(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x10)), u32Value);
		DEG_PRINTK("OSD-REG: 0x%x(0x%x)\n", REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x10)), u32Value);
		/* Set Alpha */
		u32Value = REG_READ(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x10))) & ~0xFF0000;
		u32Value |= ((u32Alpha & 0xFF) << 16);
		REG_WRITE(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x10)), u32Value);
		DEG_PRINTK("OSD-REG: 0x%x(0x%x)\n", REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x10)), u32Value);

		/* Set Dst Window */
		u32Value = REG_READ(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x14))) & ~0x1FFF0FFF;
		u32Value = (((pstDispWin->s32DstX & 0x1FFF) << 16) | (pstDispWin->s32DstY & 0xFFF));
		REG_WRITE(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x14)), u32Value);
		DEG_PRINTK("OSD-REG: 0x%x(0x%x)\n", REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x14)), u32Value);

		u32Value = REG_READ(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x18))) & ~0x1FFF0FFF;
		u32Value = (((pstDispWin->u32DstW & 0x1FFF) << 16) | (pstDispWin->u32DstH & 0xFFF));
		REG_WRITE(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x18)), u32Value);
		DEG_PRINTK("OSD-REG: 0x%x(0x%x)\n", REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x18)), u32Value);

		/* Set Src Window */
		u32Value = REG_READ(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x1C))) & ~0x1FFF0FFF;
		u32Value = (((pstDispWin->u32SrcW & 0x1FFF) << 16) | (pstDispWin->u32SrcH & 0xFFF));
		REG_WRITE(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x1C)), u32Value);
		DEG_PRINTK("OSD-REG: 0x%x(0x%x)\n", REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x1C)), u32Value);

		/* Set Stride */
		u32Stride = pstDispWin->u32Stride * u32BytePerPixel;
		u32Value  = REG_READ(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x20))) & ~0x1FFF;
		u32Value |= (((ALIGN(u32Stride, 32)) / u32BytePerPixel) & 0x1FFF);
		REG_WRITE(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x20)), u32Value);
		DEG_PRINTK("OSD-REG: 0x%x(0x%x)\n", REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x20)), u32Value);

		/* Set ReadOffset */
		if (u32BytePerPixel == 1) {
			u32ReadOffset = pstDispWin->s32SrcX & 0x1F;
		} else if (u32BytePerPixel == 2) {
			u32ReadOffset = pstDispWin->s32SrcX & 0x0F;
		} else if (u32BytePerPixel == 4) {
			u32ReadOffset = pstDispWin->s32SrcX & 0x07;
		}

		u32Value = REG_READ(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x20))) & ~0x1F0000;
		u32Value |= ((u32ReadOffset & 0x1F) << 16);
		REG_WRITE(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x20)), u32Value);
		DEG_PRINTK("OSD-REG: 0x%x(0x%x)\n", REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x20)), u32Value);

		/* set Video/OSD hflip */
		/* if (stDispWinFlip.isHFlip) REG_OR(0xfe000f90, 0x1); */
		if (stDispWinFlip.isHFlip) {
			REG_OR(0xFD6A0024, 0x7C000000);  /* 0xFD6A0024[30:26] = 11111b */
			REG_OR(0xFD6A0030, 0x7C000000);  /* 0xFD6A0030[30:26] = 11111b */
		}
		/* set vFlip */
		u32Value = REG_READ(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x24))) & ~0x10000000;
		u32Value |= ((stDispWinFlip.isVFlip & 0x1) << 28);
		REG_OR(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x24)), u32Value);

		/* Set Buffer Address */
		if (stDispWinFlip.isVFlip == TRUE) {
			u32BufPhyAddr = u32BufPhyAddr + ((pstDispWin->s32SrcY + pstDispWin->u32SrcH - 1) * u32Stride) +
				    (pstDispWin->s32SrcX * u32BytePerPixel);
		} else {
			u32BufPhyAddr = u32BufPhyAddr + (pstDispWin->s32SrcY * u32Stride) + (pstDispWin->s32SrcX * u32BytePerPixel);
			DEG_PRINTK("buffer start: 0x%x u32Stride: %d u32BytePerPixel %d\n", u32BufPhyAddr, u32Stride, u32BytePerPixel);
		}

		u32Value = REG_READ(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x24))) & ~0xC1FFFFFF;
		u32Value |= ((u32BufPhyAddr & 0xC0000000) | ((u32BufPhyAddr >> 5) & 0x1FFFFFF));
		REG_WRITE(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x24)), u32Value);
		DEG_PRINTK("OSD-REG: 0x%x(0x%x)\n", REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x24)), u32Value);

		/* Set Total RQuant */
		u32Value = REG_READ(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x28))) & ~0x3FFFFF;
		u32Value |= ((u32Stride * pstDispWin->u32SrcH) >> 4);
		REG_WRITE(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x28)), u32Value);
		DEG_PRINTK("OSD-REG: 0x%x(0x%x)\n", REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x28)), u32Value);

		/* Set Scaling */
		_OSD_Set_Scale_Func(enPlaneID, pstDispWin);

		/* Region-1 ready to upload */
		REG_OR(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x2C)), 0x1);

		/* Update-Trigger Plane-Register */
		REG_OR(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x00)), 0x1);

		/* Update-Trigger Top-Register */
		REG_OR(REG_ADDR(OSD_REG_BASE, 0x0000), 0x1);

		/* unsigned int clearCursorSize = 0x40000 * 2;//256*256*4 = 0x40000 */
		/* memset(logo_dev->memMapInfo.uiOsdVirMemAddr + OSD_FB0_SIZE*2 + OSD_FB1_SIZE*2 + OSD_FB2_SIZE*2, 0, */
		/* clearCursorSize); */
		/*memset(logo_dev->memMapInfo.uiOsdVirMemAddr + OSD_FB0_SIZE * 2 + OSD_FB1_SIZE, 0, OSD_FB1_SIZE);
		memset(logo_dev->memMapInfo.uiOsdVirMemAddr, 0, OSD_FB0_SIZE);
		memset(logo_dev->memMapInfo.uiOsdVirMemAddr + OSD_FB0_SIZE * 2 + OSD_FB1_SIZE * 2, 0, OSD_FB0_SIZE * 2);*/
		DEG_PRINTK("=========  OSD REG SET - END  ========");
		/*bypass FRC for skyworth board*/
		REG_WRITE(0xFE000F60, 0x80003F04);
		REG_WRITE(0xFE000F20, 0x00040001);
		break;
	case LOGO_STBC_BACKLIGHT_CHECK:
		DEG_PRINTK(KERN_NOTICE "LOGO_STBC_BACKLIGHT_CHECK\n");

		/* key pass code-1 */
		REG_WRITE(STBC_KEY_REG, STBC_KEPASS_CODE1);
		/* key pass code-2 */
		REG_WRITE(STBC_KEY_REG, STBC_KEPASS_CODE2);

		/* key pass enable */
		REG_WRITE(STBC_KEY_CHECK_REG, STBC_KEYPASS_ENABLE);

		/* send CMD to get STBC state */
		REG_WRITE(STBC_CMD_REG, STBC_IPC_CMD_SYS_GET_POWER_ON_EVENT);
		ipc_ack = (STBC_IPC_CMD_SYS_REPLY_POWER_ON_EVENT << 24) | (STBC_IPC_CMD_SYS_BL_OFF << 16);

		for (i = 0; i < retry_cnt; i++) {
			if (!_checkbit(STBC_ACK_REG, 0xffff0000, ipc_ack)) {
				DEG_PRINTK("[FEI_DEBUG]Light OFF -- BK_FLAG(%x),ipc_ack(%x)\n", (STBC_ACK_REG & 0xffff0000), ipc_ack);
				break;
			}

			udelay(100);
		}
		DEG_PRINTK("[FEI_DEBUG]BK_FLAG(%x),ipc_ack(%x)\n", (STBC_ACK_REG & 0xffff0000), ipc_ack);

		return (i == retry_cnt) ? 1 : 0;
	case LOGO_STBC_BACKLIGHT_ONOFF:
		DEG_PRINTK(KERN_NOTICE "LOGO_STBC_BACKLIGHT_ONOFF\n");
		{
			const unsigned int retry_cnt = 500;
			unsigned           i, ipc_cmd, ipc_ack;
			unsigned char      cmd = arg;
			/* key pass code-1 */
			REG_WRITE(STBC_KEY_REG, STBC_KEPASS_CODE1);
			/* key pass code-2 */
			REG_WRITE(STBC_KEY_REG, STBC_KEPASS_CODE2);
			/* key pass enable */
			REG_WRITE(STBC_KEY_CHECK_REG, STBC_KEYPASS_ENABLE);

			if (cmd == 0x1) {
				ipc_cmd = STBC_IPC_CMD_GPIO_SET | (PIN_GPG_14 << 16) | (EN_GPIO_CTRL_GPIO_OUTPUT_LOW << 8);
				ipc_ack = STBC_IPC_CMD_GPIO_SET_STATE_ACK;
				DEG_PRINTK("Light ON\n");
			} else {
				ipc_cmd = STBC_IPC_CMD_GPIO_SET | (PIN_GPG_14 << 16) | (EN_GPIO_CTRL_GPIO_OUTPUT_HIGH << 8);
				ipc_ack = STBC_IPC_CMD_GPIO_SET_STATE_ACK;
				DEG_PRINTK("Light OFF\n");
			}

			/* send CMD to get STBC state */
			REG_WRITE(STBC_CMD_REG, ipc_cmd);

			for (i = 0; i < retry_cnt; i++) {
			if (!_checkbit(STBC_ACK_REG, 0xffff0000, ipc_ack)) {
				break;
			}

			udelay(100);
			}

			return (i == retry_cnt) ? -1 : 0;
		}
	case LOGO_ARM_BACKLIGHT_ONOFF:
		DEG_PRINTK(KERN_NOTICE "LOGO_ARM_BACKLIGHT_ONOFF\n");
		{
			unsigned char cmd = arg;
			/* set function mode */
			REG_OR(0XFD0F0064, 0x1);
			/* set GPIO out */
			REG_OR(0XFD0F0048, (0x1 << 8));
			if (cmd == 0x1) {
			/* on mode */
			REG_WRITE(0XFD0F0040, (0x1 << 8));
			/* REG_OR(0XFD0F0040, 256); */
			/* REG_OR(0XFD0F0044, (1 << 8)); */
			DEG_PRINTK("Light ON\n");
			} else {
			/* off mode */
			REG_OR(0XFD0F0044, (0x1 << 8));
			DEG_PRINTK("Light OFF\n");
			}
		}
		return 0;
	case LOGO_OSD_IO_CLEAR_FRAMBUFFER:
		DEG_PRINTK(KERN_NOTICE "NOT impelement of KER_OSD_IO_CLEAR_FRAMBUFFER\n");
		//unsigned int clearOsdSize = arg;
		//memset((void *)logo_dev->memMapInfo.uiOsdVirMemAddr, 0, clearOsdSize);

		break;
	case LOGO_OSD_IO_JPG_CMD_BUF:
		DEG_PRINTK(KERN_NOTICE "KER_OSD_IO_JPG_CMD_BUF\n");

		if (copy_from_user(&CMDbuf, pArg, sizeof(ST_JPG_CMD_BUF)) != 0) {
			iRetVal = -EFAULT;
			goto EXIT_LOGO_IOCTL;
		}
		u32CMDBufAddr = Logo_GetOsdFbPhyAddr(logo_dev->planeId) + 0x1000000 + 0xa00000 + 0x400020;

		DEG_PRINTK(KERN_NOTICE "u32CMDBufAddr:0x%x\n", u32CMDBufAddr);
		pCMDbuf = (ST_JPG_CMD_BUF *)LOGO_BASE_OSD_Phys2Virt(u32CMDBufAddr);

		pCMDbuf->u32Num         = CMDbuf.u32Num;
		for (u32Temp = 0; u32Temp < pCMDbuf->u32Num; u32Temp++) {
			pCMDbuf->stBufUnit[u32Temp].u32Addr = CMDbuf.stBufUnit[u32Temp].u32Addr;
			pCMDbuf->stBufUnit[u32Temp].u32Size = CMDbuf.stBufUnit[u32Temp].u32Size;
		}
		break;
	case LOGO_AGE_IO_YUV_TO_ARGB:
		DEG_PRINTK(KERN_NOTICE "LOGO_AGE_IO_YUV_TO_ARGB\n");
		count       = 50000000;
		if (copy_from_user(&Src, pArg, sizeof(AGE_TRANSFORM)) != 0) {
			iRetVal = -EFAULT;
			goto EXIT_LOGO_IOCTL;
		}
		REG_WRITE(REG_AGE_BASE_ADDR, 0x00000010);
		REG_WRITE(REG_AGE_BASE_ADDR + 0x34, 0x00000000);
		REG_WRITE(REG_AGE_BASE_ADDR + 0x4, (((REGVALUE)(Src.u8_SrcYUVType)) << 24) | 0x03ffff);
		REG_WRITE(REG_AGE_BASE_ADDR + 0x24,
			  (((REGVALUE)(Src.u16Width)) << 16) | ((REGVALUE)(Src.u16Height)));  /* KGPU_OP_REG_NO(10) */
		REG_WRITE(REG_AGE_BASE_ADDR + 0x28,
			  (((REGVALUE)(Src.u16Width)) << 16) | ((REGVALUE)(Src.u16Height)));  /* KGPU_OP_REG_NO(11) */
		REG_WRITE(REG_AGE_BASE_ADDR + 0x2c, 0x00002000);                              /* KGPU_OP_REG_NO(12) */
		REG_WRITE(REG_AGE_BASE_ADDR + 0x30, 0x00002000);                              /* KGPU_OP_REG_NO(13) */
		if ((Src.u8_SrcYUVType == 0xf)) {
			Strip_Width = (Src.u16_StripUV_Width >> 1);
		} else {
			Strip_Width = Src.u16_StripUV_Width;
		}
		Strip_Width = ((REGVALUE)Strip_Width) * 16;     /* why 16?? */
		Strip_Width = (Strip_Width + 255) / 256 * 256;  /* 256 bytes align */
		Strip_Width = ((Strip_Width >> 6));             /* unit 64bits */

		REG_WRITE(REG_AGE_BASE_ADDR + 0x3c,
			  (((REGVALUE)(Src.u16_StripY_Width >> 3)) << 16) | ((REGVALUE)(Strip_Width)));  /* KGPU_OP_REG_NO(16) */
		REG_WRITE(REG_AGE_BASE_ADDR + 0x40, (((REGVALUE)Src.u16_StripY_Width * 4) >> 3) << 16);  /* KGPU_OP_REG_NO(17) */
		REG_WRITE(REG_AGE_BASE_ADDR + 0x44, 0x80000000);                                         /* KGPU_OP_REG_NO(18) */
		REG_WRITE(REG_AGE_BASE_ADDR + 0x84, 0x80000000);                                         /* KGPU_OP_REG_NO(34) */

		REG_WRITE(REG_AGE_BASE_ADDR + 0x48, Src.u32_AddrY & AGE_ADDR_MASK);   /* KGPU_OP_REG_NO(19) */
		REG_WRITE(REG_AGE_BASE_ADDR + 0x4c, Src.u32_AddrUV & AGE_ADDR_MASK);  /* KGPU_OP_REG_NO(20) */
		REG_WRITE(REG_AGE_BASE_ADDR + 0x50,
			  Logo_GetOsdFbPhyAddr(logo_dev->planeId) & AGE_ADDR_MASK);  /* KGPU_OP_REG_NO(21) */
		REG_WRITE(REG_AGE_BASE_ADDR + 0x54, 0);                              /* KGPU_OP_REG_NO(22) */
		REG_WRITE(REG_AGE_BASE_ADDR + 0x94, 0);                              /* KGPU_OP_REG_NO(38) */
		REG_WRITE(REG_AGE_BASE_ADDR + 0xc4, 0);                              /* KGPU_OP_REG_NO(50) */
		REG_WRITE(REG_AGE_BASE_ADDR + 0xc8, 0);                              /* KGPU_OP_REG_NO(51) */
		REG_WRITE(REG_AGE_BASE_ADDR + 0xe4, 0x20100000);                     /* KGPU_OP_REG_NO(58) */
#ifdef CONFIG_NT72658
		iRetVal = _GPU_ColorTransform_YUV2RGB(1, 601, 1);

		if (iRetVal < 0) {
			printk("Set ColorTransform Matrix Fail in _GPU_ColorTransform_Setting()!!!!!!!!!\n");
		} else {
			_GPU_ColorTransform_Enable(1, 1);
		}
#endif
		REG_WRITE(REG_AGE_BASE_ADDR, 0x40000001);  /* KGPU_OP_REG_NO(1) */
		while ((__REG(0xFC050000L + 0xb0) & AGE_FINISH) != AGE_FINISH) {
			count--;
			if (count == 0) {
				break;
			}
		}
		if (count == 0) {
			printk("AGE not finish\n");
			return -EFAULT;
		}
		break;
	case LOGO_JPEG_DECODE:
		DEG_PRINTK(KERN_NOTICE "LOGO_JPEG_DECODE\n");
		unsigned long  u32ImageWidth = 0, u32ImageHeight = 0, u32XB = 0, u32YB = 0;
		unsigned long  u32BSBufStartAddr = 0, u32BSBufSize = 0;
		unsigned long  u32Count = 0, *pu32Table = NULL, u32TableCount = 0, u32ReadDataCount = 0, u32Sum = 0;
		unsigned long  u32QTable_Y[16] = {0}, u32QTable_UV[16] = {0};
		unsigned short u8HufTabLAC[0xA2] = {0}, u8HufTabCAC[0xA2] = {0}, u8HufTabLDC[0xC] = {0}, u8HufTabCDC[0xC] = {0};
		unsigned short *pu8HufTable = NULL, u8TableIndex = 0;
		unsigned short u8HufMinCodeTable[4][16] = {0};
		unsigned long  nY_x = 0, nY_y = 0;
		ST_JPG_HEADER_TABLE stJPEGHeaderInfo;
		struct timeval tStart, tEnd;
		int checkDecoderFlag = 0;
		if (copy_from_user(&stJPEGHeaderInfo, pArg, sizeof(ST_JPG_HEADER_TABLE)) != 0) {
		    iRetVal = -EFAULT;
		    goto EXIT_LOGO_IOCTL;
		}
		g_uiIVMV_OriValue = __REG(REG_IMVQ_BASE_ADDR);
		u32ImageWidth     = stJPEGHeaderInfo.u16Width;
		u32ImageHeight    = stJPEGHeaderInfo.u16Height;
		u32BSBufStartAddr = Logo_GetOsdFbPhyAddr(logo_dev->planeId) + stJPEGHeaderInfo.u32StartOffset;
		u32BSBufSize      = (stJPEGHeaderInfo.u32ImageLength + 0x1FF) & ~(0x1FF);

		/* === Start Parsing Q table & Huff table === */
		for (u32TableCount = 0; u32TableCount < 2; u32TableCount++) {
			/* decide table */
			if (stJPEGHeaderInfo.au8QTable[u32Count++] == 0) {
				pu32Table = u32QTable_Y;
			} else {
				pu32Table = u32QTable_UV;
			}

			for (u32ReadDataCount = 0; u32ReadDataCount < 16; u32ReadDataCount++) {
				*pu32Table = stJPEGHeaderInfo.au8QTable[u32Count++];
				*pu32Table |= stJPEGHeaderInfo.au8QTable[u32Count++] << 8;
				*pu32Table |= stJPEGHeaderInfo.au8QTable[u32Count++] << 16;
				*pu32Table |= stJPEGHeaderInfo.au8QTable[u32Count++] << 24;
				pu32Table++;
			}
		}
		u32Count = 0;

		for (u32TableCount = 0; u32TableCount < 4; u32TableCount++) {
			/* decide table */
			switch (stJPEGHeaderInfo.au8HuffmanTable[u32Count]) {
			case 0x0:
				pu8HufTable  = u8HufTabLDC;
				u8TableIndex = 1;
				break;
			case 0x1:
				pu8HufTable  = u8HufTabCDC;
				u8TableIndex = 3;
				break;
			case 0x10:
				pu8HufTable  = u8HufTabLAC;
				u8TableIndex = 0;
				break;
			case 0x11:
				pu8HufTable  = u8HufTabCAC;
				u8TableIndex = 2;
				break;
			default:
				return -1;
			}

			u32Count++;

			u32Sum = 0;
			for (u32ReadDataCount = 0; u32ReadDataCount < 16; u32ReadDataCount++) {
				u8HufMinCodeTable[u8TableIndex][u32ReadDataCount] = stJPEGHeaderInfo.au8HuffmanTable[u32Count++];
				u32Sum += u8HufMinCodeTable[u8TableIndex][u32ReadDataCount];
			}

			/* printk("u32Sum (%ld)\n", u32Sum); */

			for (u32ReadDataCount = 0; u32ReadDataCount < u32Sum; u32ReadDataCount++) {
				*pu8HufTable = stJPEGHeaderInfo.au8HuffmanTable[u32Count++];
				/* printk("0x%x\t", *pu8HufTable); */
				pu8HufTable++;
			}

			_JPG_MakeHuffmanMinTable(u8HufMinCodeTable[u8TableIndex]);
		}
		REG_AND(REG_IMVQ_BASE_ADDR + 0x1C, ~0x1);
		REG_OR(REG_IMVQ_BASE_ADDR, 0x1);  /* clock setting */
		REG_WRITE(REG_IMVQ_BASE_ADDR + 0x6C, (REGVALUE)0x1);
#ifdef CONFIG_NT72658
		REG_WRITE(REG_IMVQ_BASE_ADDR + 0x08, (REGVALUE)0x03);
#else
		REG_OR(0xFD0B0080, 0x1);
		REG_WRITE(REG_IMVQ_BASE_ADDR + 0x10, (REGVALUE)0x03);
		REG_WRITE(REG_IMVQ_BASE_ADDR + 0x18, (REGVALUE)0x03);
#endif
		REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_INTERRUPT_SHIFT, 0x0);
		REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_CONFIG_SHIFT, 0x1);  /* set decode mode */
		_jpeg_SetQTable(u32QTable_Y, u32QTable_UV);
		/* set restart interval */
		if (stJPEGHeaderInfo.u8RestartInterval) {
			REG_OR(REG_JPG_BASE_ADDR + REG_JPG_CONFIG_SHIFT, 0x1 << 1);

			REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_RESTART_INTERVAL_SHIFT, stJPEGHeaderInfo.u16RestartIntervalValue - 1);
		} else {
			REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_RESTART_INTERVAL_SHIFT, 0);
		}

		if (stJPEGHeaderInfo.u16ColorSpace == EN_JPEG_COLOR_TYPE_YUV420) {
			REG_OR(REG_JPG_BASE_ADDR + REG_JPG_CONFIG_SHIFT, 0x3 << 16);
		}

		/* 4. set huffman table */
		DEG_PRINTK("4. set huffman table\n");
		_jpeg_SetHuffmanTable(u8HufTabLAC, u8HufTabCAC, u8HufTabLDC, u8HufTabCDC);

		/* 5. set mincode table */
		DEG_PRINTK("5. set mincode table\n");

		_jpeg_SetMinCodeTable((unsigned short *)u8HufMinCodeTable);

		/* 6. format / resolution configuration */
		DEG_PRINTK("6. format / resolution configuration\n");
		REG_OR(REG_JPG_BASE_ADDR + REG_JPG_CONFIG_SHIFT, 0x1 << 14);

		if (stJPEGHeaderInfo.u16ColorSpace == EN_JPEG_COLOR_TYPE_YUV420) {
			nY_x = 2;
			nY_y = 2;
		} else {
			nY_x = 1;
			nY_y = 1;
		}

		u32XB = (u32ImageWidth >> 3) / nY_x;
		u32YB = (u32ImageHeight >> 3) / nY_y;

		if ((u32ImageWidth % (8 * nY_x)) != 0) {
			u32XB++;
		}
		if ((u32ImageHeight % (8 * nY_y)) != 0) {
			u32YB++;
		}

		REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_IMAGE_DATA_SIZE_SHIFT, (u32XB - 1) | ((u32YB - 1) << 16));
		REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_MCU_COUNT_SHIFT, (u32XB) * (u32YB)-1);

		/* 7. disable scale */
		DEG_PRINTK("7. disable scale\n");
		REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_SCALE_CTRL_SHIFT, 0);

		/* 8. disable crop */
		DEG_PRINTK("8. disable crop\n");
		REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_CROP_CTRL_SHIFT, 0);

		/* 9. disable slice mode */
		DEG_PRINTK("9. disable slice mode\n");
		REG_AND(REG_JPG_BASE_ADDR + REG_JPG_CONFIG_SHIFT, ~(0x1 << 8));

		/* 10. BS buffer setting */
		DEG_PRINTK("10. BS buffer setting\n");
#ifdef CONFIG_NT72658
		REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_BS_ADR_SHIFT,
			  ((u32)Logo_GetOsdFbPhyAddr(logo_dev->planeId) + 0x1000000 + 0xa00000 + 0x400020) & 0xFFFFFFFF);
#else
		REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_BS_ADR_SHIFT, (u32BSBufStartAddr & 0xFFFFFFFF));
#endif
		REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_BS_SIZE_SHIFT, u32BSBufSize);

		/* 11. YUV start address */
		DEG_PRINTK("11. YUV start address\n");
		REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_FB_YADDR_SHIFT,
			  ((Logo_GetOsdFbPhyAddr(logo_dev->planeId) + 0x1000000) & 0xFFFFFFFF));
		REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_FB_UVADDR_SHIFT,
			  ((Logo_GetOsdFbPhyAddr(logo_dev->planeId) + 0x1000000 + 0xa00000) & 0xFFFFFFFF));
		REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_FB_YOFFSET_SHIFT, stJPEGHeaderInfo.u16WindowStripe - 1);
		if (stJPEGHeaderInfo.u16ColorSpace == EN_JPEG_COLOR_TYPE_YUV420) {
			REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_FB_UVOFFSET_SHIFT, stJPEGHeaderInfo.u16WindowStripe - 1);
		} else {
			REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_FB_UVOFFSET_SHIFT, stJPEGHeaderInfo.u16WindowStripe * 2 - 1);
		}
		/* 12. trigger JPEG decode */
		DEG_PRINTK("12. trigger JPEG decode\n");
		_jpeg_ForceSreset();
		DEG_PRINTK("13. _jpeg_ForceSreset() end\n");
		REG_OR(REG_JPG_BASE_ADDR + REG_JPG_CTRL_SHIFT, 0x1);
		/* add error handle --- start */
		do_gettimeofday(&tStart);
		do {
			checkDecoderFlag = JPEG_Check_Decode_Done();
			if (checkDecoderFlag) {
				DEG_PRINTK("14. jpeg check decode done successfully\n");
				break;
			}
		msleep(1);
		do_gettimeofday(&tEnd);
		} while (TIME_DECODER_CHECK > (tEnd.tv_sec-tStart.tv_sec)*1000000 + (tEnd.tv_usec-tStart.tv_usec));
		JPEG_Restore_Clock_Setting();
		if (checkDecoderFlag == 0) {
			DEG_PRINTK("14. Timeout and jpeg check decode done fail!\n");
			return -1;
		}
		/*--- end*/
		DEG_PRINTK("14. LOGO_JPEG_DECODE end\n");
		break;
	case LOGO_PWM_SET:
		DEG_PRINTK(KERN_NOTICE "LOGO_PWM_SET\n");
		if (copy_from_user(&stPWM, pArg, sizeof(ST_PWM_BACKLIGHT_LEVEL)) != 0) {
			iRetVal = -EFAULT;
			goto EXIT_LOGO_IOCTL;
		}

		/* bypass FRC for NT72673 */
		REG_WRITE(0xFE000F60, 0x80003F04);

		REG_WRITE(0xFC0E6004, stPWM.u32PWMFreq);
		REG_WRITE(0xFC0E6008, 0x000000FF);
		REG_WRITE(0xfc0e6020, stPWM.u16BackLightLevel);
		DEG_PRINTK("stPWM.u16BackLightLevel = %d\n", stPWM.u16BackLightLevel);
		/* REG_WRITE(0xfc0e6034, stPWM.u16BackLightLevel); */
		/* REG_WRITE(0xfc0e6020, ((stPWM.u32PWMFreq) * (stPWM.u16BackLightLevel) / 100)); */

		/* PWM ENABLE */
		/* PWM Double buffer         bit[9:8], 00: disable, 01: db by vsync, 10: db by vitual_pwm_raise */
		/* PWM output freq select,   bit[6:4] 011: vsync frequency x 1 */
		/* DUTY TYPE :               bit[2], 1: duty permillage 12bits */
		/* __REG(0xfc0e6000) = 0x00000138;   //bit0: pwm0 enable, bit8: pwm0 polarity */
		REG_WRITE(0xfc0e6000, 0x00000138);

		/* Set PWM GPIO */
		REG_WRITE(0xfd100020, (REG_READ(0xfd100020) & ~0x00000181) | (0x01));
		/* for skyworth */
		/* REG_WRITE(0xfd100020, (REG_READ(0xfd100020) & ~0x00700000) | (0x1 << 20)); */
		break;
	case LOGO_LOCAL_DIMMING_SET:
		DEG_PRINTK(KERN_NOTICE "LOGO_LOCAL_DIMMING_SET\n");
		{
			/*SPI HW initial*/
			/* SETTING the SPI0 GPIO to SPI function */
			/* GPIO function mode Set ,LED_SPI_1 GPE[0:6] */
			/* LED_SPI_1 GPE[0:6], GPE[7] : LED_VS_OUT */
			u32Value = REG_READ(0xFD100020);
			u32Value = (u32Value & ~0x70077700) | 0x20022200;
			REG_WRITE(0xFD100020, u32Value);
			/* SPI frequency clock, 0xFD0200F0 */
			/* SPI0 div bit[17:6]  = tconspi_div_sel0 */
			/* SPI1 div bit[29:18] = tconspi_div_sel1 */
			/* Set the SPI 0 clock to be 400KHz */
			REG_WRITE(0xfd0200f0, 0xC0007D00);
			/* spi0 controller */
			/* 8bit mode No cmd/address */
			REG_WRITE(0xFC0E2000, 0x00000002);
			/* SPI data enable */
			REG_WRITE(0xFC0E200c, 0x00000008);
			/* Setting CS pins CSB/D */
			REG_WRITE(0xFC0E2020, 0x10000000);
			/* Initial DMA control buffer */
			REG_WRITE(0xFC0E7000, 0x00010000);
			/* DMA Control Setting */
			/* Eanble SPI0 control by DMA */
			REG_WRITE(0xFC0E7000, 0x00000013);
			/* Enable DMA Interrupt */
			REG_WRITE(0xFC0E7008, 0x00000001);
			/* DMA start access address */
			REG_WRITE(0xFC0E7080, 0xfc0e9000);
			/* Clear SRAM buffer */
			/* __REG(0xfc0e9000) 0 128 ; */
			DEG_PRINTK("LOGO_LOCAL_DIMMING memory set\n");
			/* memset(__REG(0xfc0e9000), 0, sizeof(u32) * (128 / BytesperWord)); */
			REG_WRITE(0xfc0e9000, 0x0);
			REG_WRITE(0xfc0e9004, 0x0);
			REG_WRITE(0xfc0e9008, 0x0);
			REG_WRITE(0xfc0e900C, 0x0);
			REG_WRITE(0xfc0e9010, 0x0);
			REG_WRITE(0xfc0e9014, 0x0);
			REG_WRITE(0xfc0e9018, 0x0);
			REG_WRITE(0xfc0e901C, 0x0);
			/*CSB  : 5 device*/
			/*CSD  : 4 device*/
			/* 2 header+12 duty + 1 checksum = 15bytes */
			/* 4 words, and register = 4words + 1 */
			REG_WRITE(0xFC0E7040, 0x00000008);
			/* B[31]:I2C_SPI[0:0]:0:I2C, 1:SPI --> 1 */
			/* B[25:24]:slave_id[1:0]0:SPI0, 1:SPI1 -->0 */
			/* B[29]:SPI_CS3 control -->0 */
			/* B[28]:SPI_CS2 control -->0 */
			/* B[27]:SPI_CS1 control -->0 */
			/* B[26]:SPI_CS0 control -->1 */
			/* B[7:0] data bytes --> 15 bytes -->F */

			REG_WRITE(0xfc0e9000, 0x8400001B);

			/*2 header -> SPI_HD_INDEX0 / SPI_HD_INDEX1 */
			/*12 duty -> between SPI_DUTY_START and SPI_DUTY_END */
			/*1 checksum -> SPI_CHECK_NUM */
			/*SPI_LEN for 2 header + 12 duty + 1 checksum */

			data[SPI_HD_INDEX0]      = 0xAA;
			data[SPI_HD_INDEX1]      = 0x00;        /* change for duty is 12 bits now */

			for (i = SPI_DUTY_START; i <= SPI_DUTY_END; i++) {
				if (i % 2 == 0) {
					data[i] = 0x0f; /* high */
				} else if (i % 2 == 1) {
					data[i] = 0xff; /* low */
				} else {
					DEG_PRINTK("LOGO_LOCAL_DIMMING duty set error\n");
				}
			}
			/* cal for check number */
			for (i = SPI_HD_INDEX0; i < SPI_CHECK_NUM; i++) {
				u8Xor ^= data[i];
			}
			data[SPI_CHECK_NUM] = u8Xor;

			data1[0]     = data[0] | (data[1] << 8) | (data[2] << 16) | (data[3] << 24);
			data1[1]     = data[4] | (data[5] << 8) | (data[6] << 16) | (data[7] << 24);
			data1[2]     = data[8] | (data[9] << 8) | (data[10] << 16) | (data[11] << 24);
			data1[3]     = data[12] | (data[13] << 8) | (data[14] << 16) | (data[15] << 24);
			data1[4]     = data[16] | (data[17] << 8) | (data[18] << 16) | (data[19] << 24);
			data1[5]     = data[20] | (data[21] << 8) | (data[22] << 16) | (data[23] << 24);
			data1[6]     = data[24] | (data[25] << 8) | (data[26] << 16);
			/* set data 1 */
			REG_WRITE(0xfc0e9004, data1[0]);
			/* set data 2 */
			REG_WRITE(0xfc0e9008, data1[1]);
			/* set data 3 */
			REG_WRITE(0xfc0e900C, data1[2]);
			/* set data 4 */
			REG_WRITE(0xfc0e9010, data1[3]);
			/* set data 5 */
			REG_WRITE(0xfc0e9014, data1[4]);
			/* set data 6 */
			REG_WRITE(0xfc0e9018, data1[5]);
			/* set data 7 */
			REG_WRITE(0xfc0e901C, data1[6]);
			/* DMA operation Triggerm */
			REG_WRITE(0xFC0E700C, 0x00000001);
		}
		break;
	case LOGO_FRC_IIC_COMMAND:
		DEG_PRINTK(KERN_NOTICE "LOGO_FRC_IIC_COMMAND\n");
		{
			if (copy_from_user(&stI2cInfo, pArg, sizeof(ST_I2C_INFO)) != 0) {
				iRetVal = -EFAULT;
				goto EXIT_LOGO_IOCTL;
			}
			_FRC_I2C_Command(&stI2cInfo);
		}
		break;
	default:
		DEG_PRINTK(KERN_NOTICE "======== ntklogo_ioctl default\n");
		iRetVal = -EINVAL;
		break;
	}
EXIT_LOGO_IOCTL:
	DEG_PRINTK(KERN_NOTICE "iRetVal:0x%x\n", iRetVal);
	return iRetVal;
}

long ntklogo_compat_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	long RetVal = -EINVAL;
	DEG_PRINTK("ntklogo_compat_ioctl\n");
	RetVal = ntklogo_unlocked_ioctl(filp, cmd, arg);
	DEG_PRINTK("ntklogo_unlocked_ioctl return: %ld\n", RetVal);
	return RetVal;
}


static int ntklogo_mmap(struct file *filp, struct vm_area_struct *vma)
{
	uint ret          = 0;
	uint phyMemSize   = 0;
	uint phyPageIndex = 0;

	phyMemSize = vma->vm_end - vma->vm_start;

	if (phyMemSize == gu32OSDSize) {
		phyPageIndex = gu32OSDPhyBaseAddr >> PAGE_SHIFT;
	} else if (phyMemSize == gu32SysTotalRegSize) {
		phyPageIndex = gu32SysRegBaseAddr >> PAGE_SHIFT;
	} else {
		DEG_PRINTK("Error phyMemSize!\n");
		return -EINVAL;
	}

	vma->vm_flags |= (VM_IO | VM_DONTDUMP);
	vma->vm_page_prot = pgprot_noncached(vma->vm_page_prot);

	/*create pages*/
	ret = remap_pfn_range(vma, vma->vm_start, phyPageIndex,
						phyMemSize, vma->vm_page_prot);
	if (ret < 0) {
		DEG_PRINTK("fail to create pages!\n");
		return -EAGAIN;
	} else {
		DEG_PRINTK("success to create pages!\n");
	}

	return 0;
}

static const struct file_operations ntklogo_fops = {
	.owner          = THIS_MODULE,
	.unlocked_ioctl = ntklogo_unlocked_ioctl,
	.compat_ioctl	= ntklogo_compat_ioctl,
	.open           = ntklogo_open,
	.release        = ntklogo_release,
	.read           = ntklogo_read,
	.mmap           = ntklogo_mmap,
};

static int ntklogo_init(void)
{
	int   ret   = 0;
	dev_t devno;

	DEG_PRINTK(KERN_ERR "======== ntklogo_init\n");
	devno = MKDEV(ntklogo_major, 0);

	DEG_PRINTK("======== ntklogo_init 0x%x\n", gu32SysRegBaseAddr);
	DEG_PRINTK("======== ntklogo_init 0x%x\n", gu32SysTotalRegSize);
	DEG_PRINTK("======== ntklogo_init 0x%x\n", gu32OSDPhyBaseAddr);
	DEG_PRINTK("======== ntklogo_init 0x%x\n", gu32OSDSize);
	DEG_PRINTK("======== ntklogo_init 0x%x\n", gu32FastLogoPlaneID);

	if (ntklogo_major) {
		DEG_PRINTK(KERN_ERR "======== ntklogo_init register");
		ret = register_chrdev_region(devno, 1, NTK_LOGODEV_NAME);
	} else {
		DEG_PRINTK(KERN_ERR "======== ntklogo_init alloc");
		ret           = alloc_chrdev_region(&devno, 0, 1, NTK_LOGODEV_NAME);
		ntklogo_major = MAJOR(devno);
	}
	if (ret < 0) {
		DEG_PRINTK(KERN_ERR "======== ntklogo_init error");
		return ret;
	}

	logo_dev = kmalloc(sizeof(struct ntklogo_dev), GFP_KERNEL);
	if (!logo_dev) {
	DEG_PRINTK(KERN_ERR "Error kmalloc ntklogo");
	return -ENOMEM;
	}

	memset(logo_dev, 0, sizeof(struct ntklogo_dev));
	DEG_PRINTK(KERN_NOTICE "======== ntklogo_init 3");
	cdev_init(&logo_dev->cdev, &ntklogo_fops);
	ret = cdev_add(&logo_dev->cdev, devno, 1);
	if (ret < 0) {
		DEG_PRINTK(KERN_ERR "Error cdev_add ntklogo");
		goto cdev_add_failure;
	}

	logo_dev->class = class_create(THIS_MODULE, NTK_LOGODEV_NAME);
	if (IS_ERR(logo_dev->class)) {
		DEG_PRINTK(KERN_ERR "device class create failure\n");
		ret = PTR_ERR(logo_dev->class);
		goto class_create_failure;
	}
	g_device = device_create(logo_dev->class, NULL, MKDEV(ntklogo_major, 0), NULL, NTK_LOGODEV_NAME);

	if(g_device)
	{
		sysfs_create_file(&(g_device->kobj), &(dev_attr_ntklogo_version.attr));
		sysfs_create_file(&(g_device->kobj), &(dev_attr_ntklogo_parameter.attr));
	}

	DEG_PRINTK(KERN_ERR "======== ntklogo_init success ========\n");
	return 0;

class_create_failure:
	cdev_del(&logo_dev->cdev);
cdev_add_failure:
	unregister_chrdev_region(devno, 1);
	kfree(logo_dev);
	return ret;
}

void ntklogo_exit(void)
{
	DEG_PRINTK(KERN_NOTICE "End ntklogo_exit");
	if (!logo_dev) {
		return;
	}
	if(g_device)
	{
		sysfs_remove_file(&(g_device->kobj), &(dev_attr_ntklogo_version.attr));	
		sysfs_remove_file(&(g_device->kobj), &(dev_attr_ntklogo_parameter.attr));	
	}

	device_destroy(logo_dev->class, MKDEV(ntklogo_major, 0));
	class_destroy(logo_dev->class);
	cdev_del(&logo_dev->cdev);
	unregister_chrdev_region(MKDEV(ntklogo_major, 0), 1);
	kfree(logo_dev);
	logo_dev = NULL;
}
module_init(ntklogo_init);
module_exit(ntklogo_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("NOVATEK MICROELECTRONICS CORP - KERNEL MODE DRIVERS");
MODULE_AUTHOR("NOVATEK");
