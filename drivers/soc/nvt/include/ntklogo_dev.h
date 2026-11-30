/*! **************************************************************************
*   Copyright (c) Novatek Microelectronics Corp., Ltd. All Rights Reserved.
*   \file ntklogo_dev.h
*   \brief source code of logo driver
*
*   Product:   NT72566 Android
*   Purpose:   access to OSD/SYS Register
*****************************************************************************
*/

#ifndef __NTKLOGO_H__
#define __NTKLOGO_H__
#include <linux/ioport.h>
#include "platform_pub.h"

#define NTKLOGO_MAJOR 255 /*preset major device number*/
#define LOGO_IOCTL_BASE 180
#define LOGO_SET_SYS_REG_VAL              _IOW(LOGO_IOCTL_BASE, 0x00, SET_REG_PHYADDR_SIZE)
#define LOGO_GET_SYS_REG_VAL              _IOR(LOGO_IOCTL_BASE, 0x01, unsigned int)
#define LOGO_OSD_IO_IMG_INFO              _IOW(LOGO_IOCTL_BASE, 0x02, LOGO_VIRMEM_SIZE)
#define LOGO_OSD_IO_REG_SET               _IOW(LOGO_IOCTL_BASE, 0x03, ST_OSD_DISP_WIN_FLIP)
#define LOGO_OSD_IO_CLEAR_FRAMBUFFER      _IOW(LOGO_IOCTL_BASE, 0x04, unsigned int)
#define LOGO_OSD_IO_JPG_CMD_BUF           _IOW(LOGO_IOCTL_BASE, 0x05, ST_JPG_CMD_BUF)
#define LOGO_AGE_IO_YUV_TO_ARGB           _IOW(LOGO_IOCTL_BASE, 0x06, AGE_TRANSFORM)
#define LOGO_JPEG_DECODE                  _IOW(LOGO_IOCTL_BASE, 0x07, ST_JPG_HEADER_TABLE)
#define LOGO_STBC_BACKLIGHT_CHECK         _IOR(LOGO_IOCTL_BASE, 0x08, u8)
#define LOGO_STBC_BACKLIGHT_ONOFF         _IOW(LOGO_IOCTL_BASE, 0x09, u8)
#define LOGO_PWM_SET                      _IOW(LOGO_IOCTL_BASE, 0x0A, ST_PWM_BACKLIGHT_LEVEL)
/* add For Skyworth logo */
#define LOGO_ARM_BACKLIGHT_ONOFF          _IOW(LOGO_IOCTL_BASE, 0x0B, u8)
#define LOGO_LOCAL_DIMMING_SET            _IOW(LOGO_IOCTL_BASE, 0x0C, ST_PWM_BACKLIGHT_LEVEL)
#define LOGO_FRC_IIC_COMMAND              _IOW(LOGO_IOCTL_BASE, 0x0D, ST_I2C_INFO)
#define LOGO_SET_OSD_REG_ADDR                 _IOW(LOGO_IOCTL_BASE, 0x0E, ST_OSDREG_ADDR)
#define LOGO_GET_OSD_REG_ADDR                 _IOW(LOGO_IOCTL_BASE, 0x0F, ST_ADDR_VIR)





#define LOGO_IOCTL_MAX 0x0F

#define OSD_FB0_SIZE (0x384000)  /* (0x7e900 = 1920*1080*4,   0x384800 = 1280*720*4+2048) */
#define OSD_FB1_SIZE (0x7e9000)  /* LG Debug */
#define OSD_FB2_SIZE (0x384000)

#define VPU_JPEG_MAX_CMD_BUF_SIZE (0x80000)
#define VPU_JPEG_MAX_CMD_BUF_NUM (16)

typedef struct tagImvqJpegBsCmdBufUnit {
    u32 u32Addr;
    u32 u32Size;
} ST_BS_CMD_BUF_UNIT, *PST_BS_CMD_BUF_UNIT;

typedef struct tagImvqJpegBsCmdBuf {
    u32                u32Num;
    ST_BS_CMD_BUF_UNIT stBufUnit[VPU_JPEG_MAX_CMD_BUF_NUM];
} ST_JPG_CMD_BUF, *PST_JPG_CMD_BUF; /*copy from ST_BS_CMD_BUF, *PST_BS_CMD_BUF; */

typedef struct tagAGE_TRANSFORM {
    unsigned long u32_AddrY;   /* picture's address at frame buffer for Y component */
    unsigned long u32_AddrUV;  /* picture's address at frame buffer for UV component or palette address */

    unsigned int u16Width;   /* The width of the picture we want to apply from the specified buffer */
    unsigned int u16Height;  /* The height of the picture we want to apply from the specified buffer */

    unsigned int u16_StripY_Width;   /* The Y window width that we want to extract from the specified buffer */
    unsigned int u16_StripUV_Width;  /* The UV window width that we want to extract from the specified buffer */

    unsigned short u8_SrcYUVType;  /* The sample type 0xf:YUV420 0x12:YUV444 other no support */
} AGE_TRANSFORM;

enum SPI_DATA {
	SPI_HD_INDEX0 = 0,
	SPI_HD_INDEX1 = 1,
	SPI_DUTY_START = 2,
	SPI_DUTY_END = 25,
	SPI_CHECK_NUM = 26,
	SPI_LEN = 27,
	SPI_DATA_WORDS = 8
};

#endif
