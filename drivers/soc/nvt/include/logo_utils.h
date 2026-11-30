/*!
********************************************************************************
*  Copyright (c) Novatek Microelectronics Corp., Ltd. All Rights Reserved.
*    file       :   logo_utils.h
*    brief     :   ntklogo_dev.c use common function
*    note     :   define the function for OSD/JPEG Decoder/STBC/AGE/BackLight
*    author  :   HK Xin
*    date     :   06/13/2017
********************************************************************************
*/
#ifndef __LOGO_UTILS_H__
#define __LOGO_UTILS_H__

#include "platform_pub.h"

/*struct for I2C command*/
typedef struct _ST_I2C_INFO{
    u8 u8PanelI2cPortNum;
    u8 u8PanelI2cSlaveAddr;
    u8 u8PanelI2cWorkLog0;
    u8 u8PanelI2cWorkLog1;
    u8 u8PanelI2cWorkLog2;
    u8 u8PanelI2cWorkLog3;
    u8 u8PanelI2cWorkLog4;
    u8 u8PanelI2cWorkLog5;
    u8 u8PanelI2cWorkLog6;
    u8 u8PanelI2cWorkLog7;
    u8 u8PanelI2cWorkLog8;
    u8 u8PanelI2cWorkLog9;
    u8 u8PanelI2cWorkLog10;
    u8 u8PanelI2cWorkLog11;
    u8 u8PanelI2cWorkLog12;
    u8 u8PanelI2cWorkLog13;
    u8 u8PanelI2cWorkLog14;
    u8 u8PanelI2cWorkLog15;
    u8 u8PanelI2cWorkLog16;
    u8 u8PanelI2cWorkLog17;
    u8 u8PanelI2cWorkLog18;
    u8 u8PanelI2cWorkLog19;
    u8 u8PanelI2cWorkLog20;
    u8 u8PanelI2cWorkLog21;
    u8 u8PanelI2cWorkLog22;
    u8 u8PanelI2cWorkLog23;
    u8 u8PanelI2cWorkLog24;
    u8 u8PanelI2cWorkLog25;
    u8 u8PanelI2cWorkLog26;
    u8 u8PanelI2cWorkLog27;
    u8 u8PanelI2cWorkLog28;
    u8 u8PanelI2cWorkLog29;
    u8 u8PanelI2cWorkLog30;
    u8 u8PanelI2cWorkLog31;
    u8 u8PanelI2cWorkLog32;
    u8 u8PanelI2cWorkLog33;
    u8 u8PanelI2cWorkLog34;
    u8 u8PanelI2cWorkLog35;
    u8 u8PanelI2cWorkLog36;
    u8 u8PanelI2cWorkLog37;
    u8 u8PanelI2cWorkLog38;
    u8 u8PanelI2cWorkLog39;
    u8 u8PanelI2cWorkLog40;
    u8 u8PanelI2cWorkLog41;
    u8 u8PanelI2cWorkLog42;
    u8 u8PanelI2cWorkLog43;
    u8 u8PanelI2cWorkLog44;
    u8 u8PanelI2cWorkLog45;
    u8 u8PanelI2cWorkLog46;
    u8 u8PanelI2cWorkLog47;
    u8 u8PanelI2cWorkLog48;
    u8 u8PanelI2cWorkLog49;
    u8 u8PanelI2cWorkLog50;
    u8 u8PanelI2cWorkLog51;
    u8 u8PanelI2cWorkLog52;
    u8 u8PanelI2cWorkLog53;
    u8 u8PanelI2cWorkLog54;
    u8 u8PanelI2cWorkLog55;
    u8 u8PanelI2cWorkLog56;
    u8 u8PanelI2cWorkLog57;
    u8 u8PanelI2cWorkLog58;
    u8 u8PanelI2cWorkLog59;
    u8 u8PanelI2cWorkLog60;
    u8 u8PanelI2cWorkLog61;
    u8 u8PanelI2cWorkLog62;
    u8 u8PanelI2cWorkLog63;
    u8 u8PanelI2cWorkLog64;
    u8 u8PanelI2cWorkLog65;
    u8 u8PanelI2cWorkLog66;
    u8 u8PanelI2cWorkLog67;
    u8 u8PanelI2cWorkLog68;
    u8 u8PanelI2cWorkLog69;
    u8 u8PanelI2cWorkLog70;
    u8 u8PanelI2cWorkLog71;
    u8 u8PanelI2cWorkLog72;
    u8 u8PanelI2cWorkLog73;
    u8 u8PanelI2cWorkLog74;
    u8 u8PanelI2cWorkLog75;
    u8 u8PanelI2cWorkLog76;
    u8 u8PanelI2cWorkLog77;
    u8 u8PanelI2cWorkLog78;
    u8 u8PanelI2cWorkLog79;
    u8 u8PanelI2cWorkLog80;
    u8 u8PanelI2cWorkLog81;
    u8 u8PanelI2cWorkLog82;
    u8 u8PanelI2cWorkLog83;
    u8 u8PanelI2cWorkLog84;
    u8 u8PanelI2cWorkLog85;
    u8 u8PanelI2cWorkLog86;
    u8 u8PanelI2cWorkLog87;
    u8 u8PanelI2cWorkLog88;
    u8 u8PanelI2cWorkLog89;
    u8 u8PanelI2cWorkLog90;
    u8 u8PanelI2cWorkLog91;
    u8 u8PanelI2cWorkLog92;
    u8 u8PanelI2cWorkLog93;
    u8 u8PanelI2cWorkLog94;
    u8 u8PanelI2cWorkLog95;
    u8 u8PanelI2cWorkLog96;
    u8 u8PanelI2cWorkLog97;
    u8 u8PanelI2cWorkLog98;
    u8 u8PanelI2cWorkLog99;
} ST_I2C_INFO, *PST_I2C_INFO;
typedef struct _ST_OSD_SCALE_ENABLE {
    u8 u8UpHEnable;
    u8 u8UpVEnable;
    u8 u8DownHEnable;
    u8 u8DownVEnable;
} ST_OSD_SCALE_ENABLE;

typedef struct _ST_OSD_SCALE_FACTOR {
    u32 u32UpHFactor;
    u32 u32UpVFactor;
    u32 u32DownHFactor;
    u32 u32DownVFactor;
} ST_OSD_SCALE_FACTOR;

typedef struct _ST_OSD_SCALE_PATH_SEL {
    u32 u32HScaleDownSel;
    u32 u32VScaleUpDownSel;
    u32 u32HScaleUpSel;
} ST_OSD_SCALE_PATH_SEL;

typedef enum _EN_OSD_PLANE_ID {
    EN_OSD_NORMAL_PLANE_ID_1,
    EN_OSD_NORMAL_PLANE_ID_2,
    EN_OSD_NORMAL_PLANE_ID_3,
    EN_OSD_PLANE_ID_MAX,
    EN_OSD_PLANE_ID_INVALID,
} EN_OSD_PLANE_ID;

/*!
 * The JPEG PIC pixel color format
 */
typedef enum {
    EN_JPEG_COLOR_TYPE_NULL = -1,
    EN_JPEG_COLOR_TYPE_YUV420,
    EN_JPEG_COLOR_TYPE_YUV422H,
    EN_JPEG_COLOR_TYPE_YUV422V,
    EN_JPEG_COLOR_TYPE_YUV444,
    EN_JPEG_COLOR_TYPE_YUV400,
    EN_JPEG_COLOR_TYPE_CMYK8888,
    EN_JPEG_COLOR_TYPE_YCCK8888,
    EN_JPEG_COLOR_TYPE_RGB888,
    EN_JPEG_COLOR_TYPE_ARGB8888,
    EN_JPEG_COLOR_TYPE_RGBA8888,
    EN_JPEG_COLOR_TYPE_YUV420_P = 0x100,
    EN_JPEG_COLOR_TYPE_YUV422H_P,
    EN_JPEG_COLOR_TYPE_YUV422V_P,
    EN_JPEG_COLOR_TYPE_YUV444_P,
} EN_JPEG_IMAGE_PIXFORMAT;

typedef struct _MEM_MAP_INFO {
    unsigned int uiSysPhyMemAddr;
    unsigned long uiSysVirMemAddr;
    unsigned int uiSysMemSize;

    unsigned int uiOsdPhyMemAddr;
    unsigned long uiOsdVirMemAddr;
    unsigned int uiOsdMemSize;

} MEM_MAP_INFO;

typedef struct {
    unsigned int    u16Width;                 /* The image width */
    unsigned int    u16Height;                /* The image height */
    unsigned long   u32StartOffset;           /* raw data offset of the image */
    unsigned long   u32ImageLength;           /* raw data size of the image */
    unsigned int    u16ColorSpace;            /* color space of the image */
    unsigned short  u8RestartInterval;        /* Is restart interval flag on of the image */
    unsigned int    u16RestartIntervalValue;  /* The restart interval value */
    unsigned int    u16WindowStripe;          /* The output window stripe */
    unsigned int    u16FilenameLength;        /* The file name length */
    unsigned short *pu8FileName;              /* The pointer of file name */
    unsigned char   au8QTable[0x82];
    unsigned char   au8HuffmanTable[0x1A0];
} ST_JPG_HEADER_TABLE, *PST_JPG_HEADER_TABLE;

typedef struct _ST_OSD_DISP_WIN {
    s32 s32SrcX;
    s32 s32SrcY;
    u32 u32SrcW;
    u32 u32SrcH;
    s32 s32DstX;
    s32 s32DstY;
    u32 u32DstW;
    u32 u32DstH;
    u32 u32Stride;
} ST_OSD_DISP_WIN;

typedef struct _ST_OSD_DISP_WIN_FLIP {
    ST_OSD_DISP_WIN stDispWin;
    u8              isVFlip;
    u8              isHFlip;
} ST_OSD_DISP_WIN_FLIP;

typedef enum _EN_OSD_FORMAT {
    EN_OSD_FORAMT_P8,
    EN_OSD_FORAMT_ARGB1555,
    EN_OSD_FORAMT_RGBA5551,
    EN_OSD_FORAMT_ARGB4444,
    EN_OSD_FORAMT_RGBA4444,
    EN_OSD_FORAMT_RGB565,
    EN_OSD_FORAMT_ARGB8888,
    EN_OSD_FORAMT_RGBA8888,
    EN_OSD_FORAMT_MAX,
    EN_OSD_FORAMT_INVALID,
} EN_OSD_FORMAT;

/* copy from stbc code,0710 temp */
typedef enum _EN_GPIO_CTRL {
    EN_GPIO_CTRL_FUNCTION,
    EN_GPIO_CTRL_GPIO_INPUT,
    EN_GPIO_CTRL_GPIO_OUTPUT_HIGH,
    EN_GPIO_CTRL_GPIO_OUTPUT_LOW,
    EN_GPIO_CTRL_TOTAL
} EN_GPIO_CTRL;

typedef struct _ST_PWM_BACKLIGHT_LEVEL {
    u16 u16BackLightLevel;
    u32 u32PWMFreq;
} ST_PWM_BACKLIGHT_LEVEL;

typedef struct _ST_OSDREG_ADDR{
    unsigned int gu32OSDPhyBaseAddr;
    unsigned int gu32OSDSize;
    unsigned int gu32FastLogoPlaneID;
    unsigned int gu32SysRegBaseAddr;
    unsigned int gu32SysTotalRegSize;
} ST_OSDREG_ADDR;

typedef struct _ST_ADDR_VIR{
    unsigned int OsdVir;
    unsigned int RegVir;
} ST_ADDR_VIR, *PST_ADDR_VIR;

#ifdef CONFIG_NT72658
int _GPU_ColorTransform_YUV2RGB(u8 MatrixID, u32 CCIR_Version, u8 FullRange);
void _GPU_ColorTransform_Enable(u8 MatrixID, u8 Enable);
int _GPU_ColorTransform_Coefficient(u8 MatrixID, u8 Out_SubColor, s16 Coef0, s16 Coef1, s16 Coef2, s32 Coef3);
#endif
void _JPG_MakeHuffmanMinTable(unsigned short *pHuffmanMinTable);
void _jpeg_SetQTable(unsigned long *pQTable_Y, unsigned long *pQTable_UV);
void _jpeg_SetHuffmanTable(unsigned short *pu8HufTabLAC, unsigned short *pu8HufTabCAC, unsigned short *pu8HufTabLDC,
			   unsigned short *pu8HufTabCDC);
void _jpeg_SetMinCodeTable(unsigned short *pu8MinCodeTable);
void _jpeg_ForceSreset(void);
int JPEG_Restore_Clock_Setting(void);
int  JPEG_Check_Decode_Done(void);

void _OSD_Convert_Format_To_Hwval(EN_OSD_FORMAT enFormat, u32 *pu32FmtHWValue, u32 *pu32BytePerPixel);

void _OSD_Scale_Enable(EN_OSD_PLANE_ID enPlaneID, ST_OSD_SCALE_ENABLE *pstScaleEnable);

void _OSD_Set_Scale_Path_Sel(EN_OSD_PLANE_ID enPlaneID, ST_OSD_SCALE_PATH_SEL *pstScalePathSel);

void _OSD_Cal_Scale_Factor(ST_OSD_DISP_WIN *pstDispWin, ST_OSD_SCALE_FACTOR *pstScaleFactor);

void _OSD_Set_Scale_Factor(EN_OSD_PLANE_ID enPlaneID, ST_OSD_SCALE_FACTOR *pstScaleFactor);

void _OSD_Set_Scale_Func(EN_OSD_PLANE_ID enPlaneID, ST_OSD_DISP_WIN *pstDispWin);

int _checkbit(unsigned long addr, unsigned long mask, unsigned long value);
void _FRC_I2C_Command(PST_I2C_INFO pstI2C_information);

#endif
