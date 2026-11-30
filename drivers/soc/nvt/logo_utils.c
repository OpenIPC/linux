/*!
********************************************************************************
*  Copyright (c) Novatek Microelectronics Corp., Ltd. All Rights Reserved.
*    file       :   logo_utils.c
*    brief     :   ntklogo_dev.c use common function
*    note     :   define the fuction for OSD/JPEG Decoder/STBC/AGE/BackLight
*    author  :   HK Xin
*    date     :   06/13/2017
********************************************************************************
*/

#include "include/logo_utils.h"

MEM_MAP_INFO *g_pstMemMapInfo;
s32           gs32ScaleFactorStep[] = {25, 0, -25, -50, -75, -100};

uintptr_t LOGO_BASE_REG_Phys2Virt(u32 u32RegPhysAddr)
{
    uintptr_t u32RetVal = 0;

    if (u32RegPhysAddr >= g_pstMemMapInfo->uiSysPhyMemAddr &&
	u32RegPhysAddr < g_pstMemMapInfo->uiSysPhyMemAddr +
	g_pstMemMapInfo->uiSysMemSize) {
	u32RetVal = g_pstMemMapInfo->uiSysVirMemAddr + u32RegPhysAddr - g_pstMemMapInfo->uiSysPhyMemAddr;
    } else {
	DEG_PRINTK(KERN_NOTICE "Error! BASE_REG_Phys2Virt(0x%08x) out of range", u32RegPhysAddr);
    }

    return u32RetVal;
}

#ifdef CONFIG_NT72658
#define KGPU_OP_REG_NO_READ(ID) REG_READ(0xFC050000L + (((ID)-1) << 2))
#define KGPU_OP_REG_NO_WRITE(ID, VAL) REG_WRITE(0xFC050000L + (((ID)-1) << 2), VAL)

#define KGPU_OP_REG_MASK(LowBit, HighBit) (((1 << ((HighBit) - (LowBit) + 1)) - 1) << (LowBit))
//#define abs(X) ((X) >= 0 ? (X) : (-(X)))  //marked to fix "warning: "abs" redefined'' which defined in linux/kernel.h

void _GPU_ColorTransform_Enable(u8 MatrixID, u8 Enable)
{
    if (MatrixID == 0) {  /* source 1 */
	KGPU_OP_REG_NO_WRITE(30, (KGPU_OP_REG_NO_READ(30) & ~(1 << 28)) | ((Enable & 1) << 28));
    } else {
	KGPU_OP_REG_NO_WRITE(30, (KGPU_OP_REG_NO_READ(30) & ~(1 << 12)) | ((Enable & 1) << 12));
    }
}

int _GPU_ColorTransform_Coefficient(u8 MatrixID, u8 Out_SubColor, s16 Coef0, s16 Coef1, s16 Coef2, s32 Coef3)
{
    u32 Coef_SignBit[4] = {0};
    u32 Coef_Value[4] = {0};

	DEG_PRINTK("IN\n");

    Coef_SignBit[0] = Coef0 < 0 ? 1 : 0;
    Coef_Value[0]   = abs(Coef0) & KGPU_OP_REG_MASK(0, 9);

    Coef_SignBit[1] = Coef1 < 0 ? 1 : 0;
    Coef_Value[1]   = abs(Coef1) & KGPU_OP_REG_MASK(0, 9);

    Coef_SignBit[2] = Coef2 < 0 ? 1 : 0;
    Coef_Value[2]   = abs(Coef2) & KGPU_OP_REG_MASK(0, 9);

    Coef_SignBit[3] = Coef3 < 0 ? 1 : 0;
    Coef_Value[3]   = abs(Coef3) & KGPU_OP_REG_MASK(0, 16);

    if (MatrixID == 0) { /* Only work when blending mode : source 1 transform to same color format to source 2 */
	switch (Out_SubColor) {
	case 0:  /* Y/R */
	    KGPU_OP_REG_NO_WRITE(30,
				 (KGPU_OP_REG_NO_READ(30) & ~(KGPU_OP_REG_MASK(16, 26))) | (Coef_SignBit[0] << 26) |
				     (Coef_Value[0] << 16));  /* Matrix0   M0 */
	    KGPU_OP_REG_NO_WRITE(31,
				 (KGPU_OP_REG_NO_READ(31) & ~(KGPU_OP_REG_MASK(16, 26))) | (Coef_SignBit[1] << 26) |
				     (Coef_Value[1] << 16));  /* Matrix0   M1 */
	    KGPU_OP_REG_NO_WRITE(32,
				 (KGPU_OP_REG_NO_READ(32) & ~(KGPU_OP_REG_MASK(16, 26))) | (Coef_SignBit[2] << 26) |
				     (Coef_Value[2] << 16));  /* Matrix0   M2 */
	    KGPU_OP_REG_NO_WRITE(33,
				 (KGPU_OP_REG_NO_READ(33) & ~(KGPU_OP_REG_MASK(0, 17))) | (Coef_SignBit[3] << 17) |
				     Coef_Value[3]);  /* Matrix0   M3 */
	    break;
	case 1:  /* U/G */
	    KGPU_OP_REG_NO_WRITE(36,
				 (KGPU_OP_REG_NO_READ(36) & ~(KGPU_OP_REG_MASK(16, 26))) | (Coef_SignBit[0] << 26) |
				     (Coef_Value[0] << 16));  /* Matrix0   M4 */
	    KGPU_OP_REG_NO_WRITE(37,
				 (KGPU_OP_REG_NO_READ(37) & ~(KGPU_OP_REG_MASK(16, 26))) | (Coef_SignBit[1] << 26) |
				     (Coef_Value[1] << 16));  /* Matrix0   M5 */
	    KGPU_OP_REG_NO_WRITE(39,
				 (KGPU_OP_REG_NO_READ(39) & ~(KGPU_OP_REG_MASK(16, 26))) | (Coef_SignBit[2] << 26) |
				     (Coef_Value[2] << 16));  /* Matrix0   M6 */
	    KGPU_OP_REG_NO_WRITE(40,
				 (KGPU_OP_REG_NO_READ(40) & ~(KGPU_OP_REG_MASK(0, 17))) | (Coef_SignBit[3] << 17) |
				     Coef_Value[3]);  /* Matrix0   M7 */
	    break;
	case 2:  /* V/B */
	    KGPU_OP_REG_NO_WRITE(42,
				 (KGPU_OP_REG_NO_READ(42) & ~(KGPU_OP_REG_MASK(16, 26))) | (Coef_SignBit[0] << 26) |
				     (Coef_Value[0] << 16));  /* Matrix0   M8 */
	    KGPU_OP_REG_NO_WRITE(123,
				 (KGPU_OP_REG_NO_READ(123) & ~(KGPU_OP_REG_MASK(16, 26))) | (Coef_SignBit[1] << 26) |
				     (Coef_Value[1] << 16));  /* Matrix0   M9 */
	    KGPU_OP_REG_NO_WRITE(124,
				 (KGPU_OP_REG_NO_READ(124) & ~(KGPU_OP_REG_MASK(16, 26))) | (Coef_SignBit[2] << 26) |
				     (Coef_Value[2] << 16));  /* Matrix0   M10 */
	    KGPU_OP_REG_NO_WRITE(125,
				 (KGPU_OP_REG_NO_READ(125) & ~(KGPU_OP_REG_MASK(0, 17))) | (Coef_SignBit[3] << 17) |
				     Coef_Value[3]);  /* Matrix0   M11 */
	    break;
	default:
	    return -1;
	}
    } else if (MatrixID == 1) {
	switch (Out_SubColor) {
	case 0:  /* Y/R */
	    KGPU_OP_REG_NO_WRITE(30,
				 (KGPU_OP_REG_NO_READ(30) & ~(KGPU_OP_REG_MASK(0, 10))) | (Coef_SignBit[0] << 10) |
				     Coef_Value[0]);  /* Matrix1   M0 */
	    KGPU_OP_REG_NO_WRITE(31,
				 (KGPU_OP_REG_NO_READ(31) & ~(KGPU_OP_REG_MASK(0, 10))) | (Coef_SignBit[1] << 10) |
				     Coef_Value[1]);  /* Matrix1   M1 */
	    KGPU_OP_REG_NO_WRITE(32,
				 (KGPU_OP_REG_NO_READ(32) & ~(KGPU_OP_REG_MASK(0, 10))) | (Coef_SignBit[2] << 10) |
				     Coef_Value[2]);  /* Matrix1   M2 */
	    KGPU_OP_REG_NO_WRITE(35,
				 (KGPU_OP_REG_NO_READ(35) & ~(KGPU_OP_REG_MASK(0, 17))) | (Coef_SignBit[3] << 17) |
				     Coef_Value[3]);  /* Matrix1   M3 */
	    break;
	case 1:  /* U/G */
	    KGPU_OP_REG_NO_WRITE(36,
				 (KGPU_OP_REG_NO_READ(36) & ~(KGPU_OP_REG_MASK(0, 10))) | (Coef_SignBit[0] << 10) |
				     Coef_Value[0]);  /* Matrix1   M4 */
	    KGPU_OP_REG_NO_WRITE(37,
				 (KGPU_OP_REG_NO_READ(37) & ~(KGPU_OP_REG_MASK(0, 10))) | (Coef_SignBit[1] << 10) |
				     Coef_Value[1]);  /* Matrix1   M5 */
	    KGPU_OP_REG_NO_WRITE(39,
				 (KGPU_OP_REG_NO_READ(39) & ~(KGPU_OP_REG_MASK(0, 10))) | (Coef_SignBit[2] << 10) |
				     Coef_Value[2]);  /* Matrix1   M6 */
	    KGPU_OP_REG_NO_WRITE(41,
				 (KGPU_OP_REG_NO_READ(41) & ~(KGPU_OP_REG_MASK(0, 17))) | (Coef_SignBit[3] << 17) |
				     Coef_Value[3]);  /* Matrix1   M7 */
	    break;
	case 2:  /* V/B */
	    KGPU_OP_REG_NO_WRITE(42,
				 (KGPU_OP_REG_NO_READ(42) & ~(KGPU_OP_REG_MASK(0, 10))) | (Coef_SignBit[0] << 10) |
				     Coef_Value[0]);  /* Matrix1   M8 */
	    KGPU_OP_REG_NO_WRITE(123,
				 (KGPU_OP_REG_NO_READ(123) & ~(KGPU_OP_REG_MASK(0, 10))) | (Coef_SignBit[1] << 10) |
				     Coef_Value[1]);  /* Matrix1   M9 */
	    KGPU_OP_REG_NO_WRITE(124,
				 (KGPU_OP_REG_NO_READ(124) & ~(KGPU_OP_REG_MASK(0, 10))) | (Coef_SignBit[2] << 10) |
				     Coef_Value[2]);  /* Matrix1   M10 */
	    KGPU_OP_REG_NO_WRITE(126,
				 (KGPU_OP_REG_NO_READ(126) & ~(KGPU_OP_REG_MASK(0, 17))) | (Coef_SignBit[3] << 17) |
				     Coef_Value[3]);  /* Matrix1   M11 */
	    break;
	default:
	    return -2;
	}
    } else {
	return -3;
    }
    DEG_PRINTK("OUT\n");
    return 0;
}

int _GPU_ColorTransform_YUV2RGB(u8 MatrixID, u32 CCIR_Version, u8 FullRange)
{
    int RetValue = 0;

	DEG_PRINTK("IN\n");

    if (CCIR_Version == 601 && FullRange == 0) {
	RetValue += _GPU_ColorTransform_Coefficient(MatrixID, 0, 298, 0, 409, -56992);
	RetValue += _GPU_ColorTransform_Coefficient(MatrixID, 1, 298, -100, -208, 34784);
	RetValue += _GPU_ColorTransform_Coefficient(MatrixID, 2, 298, 517, 0, -70816);
    } else if (CCIR_Version == 601 && FullRange == 1) {
	RetValue += _GPU_ColorTransform_Coefficient(MatrixID, 0, 256, 0, 359, -45941);
	RetValue += _GPU_ColorTransform_Coefficient(MatrixID, 1, 256, -88, -183, 34678);
	RetValue += _GPU_ColorTransform_Coefficient(MatrixID, 2, 256, 454, 0, -58065);
    } else if (CCIR_Version == 709 && FullRange == 0) {
	RetValue += _GPU_ColorTransform_Coefficient(MatrixID, 0, 298, 0, 459, -63392);
	RetValue += _GPU_ColorTransform_Coefficient(MatrixID, 1, 298, -55, -137, 19936);
	RetValue += _GPU_ColorTransform_Coefficient(MatrixID, 2, 298, 541, 0, -73888);
    } else {
	return -20;
    }
    DEG_PRINTK("OUT\n");
    return RetValue;
}
#endif

typedef enum {
    JPG_TABSEL_NONE,         /* table de-select */
    JPG_TABSEL_QUANT,        /* Q-table select */
    JPG_TABSEL_MINICODE,     /* minicode table select (decode only) */
    JPG_TABSEL_BASEIDX = 4,  /* baseindex table select (decode only) */
    JPG_TABSEL_HUFFMAN = 8,  /* huffman table select */
} JPG_TABSEL_MODE;

void _jpeg_SelectTable(JPG_TABSEL_MODE enTableMode)
{
    REG_OR(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_CFG_SHIFT,
	   ((0x1 << 16) | (enTableMode << 12)));  /* select q table & auto incremental */

    REG_AND(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_CFG_SHIFT, ~(0x3FF));  /* reset table address */
}
void _JPG_MakeHuffmanMinTable(unsigned short *pHuffmanMinTable)
{
    unsigned short iHc, Li;

    unsigned int HwLi = 0;

    for (iHc = 0; iHc < 16; iHc++) {
	Li = pHuffmanMinTable[iHc];

	pHuffmanMinTable[iHc] = HwLi & 0xFF;

	HwLi = (HwLi + Li) << 1;
    }
}

void _jpeg_SetQTable(unsigned long *pQTable_Y, unsigned long *pQTable_UV)
{
    unsigned long u32Count;

    REG_OR(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_CFG_SHIFT, 0x1 << 20);  /* enable table access */
    REG_OR(REG_JPG_BASE_ADDR + REG_JPG_CONFIG_SHIFT, 0x1);              /* enable decode mode */

    _jpeg_SelectTable(JPG_TABSEL_QUANT);

    /* Y */
    for (u32Count = 0; u32Count < 16; u32Count++) {
	REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_SET_SHIFT, *pQTable_Y);
	pQTable_Y++;
    }

    /* UV */
    for (u32Count = 0; u32Count < 16; u32Count++) {
	REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_SET_SHIFT, *pQTable_UV);
	pQTable_UV++;
    }

    REG_AND(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_CFG_SHIFT, ~(0xF << 12));  /* deselect table */
    REG_AND(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_CFG_SHIFT, ~(0x1 << 20));  /* disable table access */
}

void _jpeg_SetHuffmanTable(unsigned short *pu8HufTabLAC, unsigned short *pu8HufTabCAC, unsigned short *pu8HufTabLDC,
			   unsigned short *pu8HufTabCDC)
{
    unsigned long u32Count, u32RegValue;

    REG_OR(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_CFG_SHIFT, 0x1 << 20);  /* enable table access */
    REG_OR(REG_JPG_BASE_ADDR + REG_JPG_CONFIG_SHIFT, 0x1);              /* enable decode mode */

    _jpeg_SelectTable(JPG_TABSEL_HUFFMAN);

    /* LAC */
    for (u32Count = 0; u32Count < 0xA2; u32Count += 2) {
	u32RegValue = *pu8HufTabLAC++;
	u32RegValue |= *pu8HufTabLAC++ << 16;
	REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_SET_SHIFT, u32RegValue);
	/* printk("0x%lx\n", u32RegValue); */
    }

    /* CAC */
    /* printk("CAC\n"); */
    for (u32Count = 0; u32Count < 0xA2; u32Count += 2) {
	u32RegValue = *pu8HufTabCAC++;
	u32RegValue |= *pu8HufTabCAC++ << 16;
	REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_SET_SHIFT, u32RegValue);
	/* printk("0x%lx\n", u32RegValue); */
    }

    /* LDC */
    /* printk("LDC\n"); */
    for (u32Count = 0; u32Count < 0xC; u32Count += 2) {
	u32RegValue = *pu8HufTabLDC++;
	u32RegValue |= *pu8HufTabLDC++ << 16;
	REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_SET_SHIFT, u32RegValue);
	/* printk("0x%lx\n", u32RegValue); */
    }

    /* CDC */
    for (u32Count = 0; u32Count < 0xC; u32Count += 2) {
	u32RegValue = *pu8HufTabCDC++;
	u32RegValue |= *pu8HufTabCDC++ << 16;
	REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_SET_SHIFT, u32RegValue);
	/* printk("0x%lx\n", u32RegValue); */
    }

    REG_AND(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_CFG_SHIFT, ~(0xF << 12));  /* deselect table */

    REG_AND(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_CFG_SHIFT, ~(0x1 << 20));  /* disable table access */
}

void _jpeg_SetMinCodeTable(unsigned short *pu8MinCodeTable)
{
    unsigned long u32Count, u32TableCount, u32RegValue, u32ReadCount = 0;

    REG_OR(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_CFG_SHIFT, 0x1 << 20);  /* enable table access */

    REG_OR(REG_JPG_BASE_ADDR + REG_JPG_CONFIG_SHIFT, 0x1);  /* enable decode mode */

    _jpeg_SelectTable(JPG_TABSEL_MINICODE);

    for (u32TableCount = 0; u32TableCount < 4; u32TableCount++) {
	/* printk("Table %ld\n", u32TableCount); */
	for (u32Count = 0; u32Count < 4; u32Count++) {
	    u32RegValue = pu8MinCodeTable[u32ReadCount++];
	    u32RegValue |= pu8MinCodeTable[u32ReadCount++] << 8;
	    u32RegValue |= pu8MinCodeTable[u32ReadCount++] << 16;
	    u32RegValue |= pu8MinCodeTable[u32ReadCount++] << 24;

	    REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_SET_SHIFT, u32RegValue);
	}
    }

    REG_AND(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_CFG_SHIFT, ~(0xF << 12));  /* deselect table */

    REG_AND(REG_JPG_BASE_ADDR + REG_JPG_LUT_DATA_CFG_SHIFT, ~(0x1 << 20));  /* disable table access */
}

void _jpeg_ForceSreset(void)
{
#ifdef CONFIG_NT72658
    /* BS valid */
    REG_OR(REG_JPG_BASE_ADDR + REG_JPG_CTRL_SHIFT, (0x1 << 31));
#else
    /* BS valid */
    REG_OR(REG_JPG_BASE_ADDR + REG_JPG_CTRL_SHIFT, (0x1 << 31));
#endif
    REG_AND(REG_JPG_BASE_ADDR + REG_JPG_CTRL_SHIFT, ~0x1);
    REG_OR(REG_JPG_BASE_ADDR + REG_JPG_CTRL_SHIFT, 0x1 << 3);

    while (REG_READ(REG_JPG_BASE_ADDR + REG_JPG_CTRL_SHIFT) & (0x1 << 3)) {
	DEG_PRINTK(" _jpeg_ForceSreset()\n");
    }
}

/*record register original value*/
unsigned int g_uiIVMV_OriValue;
unsigned int g_uiIVMV_CLK_OriValue;

int JPEG_Restore_Clock_Setting(void)
{
	/*restore clock setting*/
	REG_WRITE(REG_IMVQ_BASE_ADDR, g_uiIVMV_OriValue);
#ifndef CONFIG_NT72658
	__REG(0xFD0B0080) = g_uiIVMV_CLK_OriValue;
#endif
	REG_WRITE(REG_JPG_BASE_ADDR + REG_JPG_INTERRUPT_STATUS_SHIFT, 0xF);
	__REG(REG_IMVQ_BASE_ADDR)		 = __REG(REG_IMVQ_BASE_ADDR) & ~0x1;
	__REG(REG_IMVQ_BASE_ADDR + 0x6C) = (REGVALUE)0x0;
	return 0;
}


int JPEG_Check_Decode_Done(void)
{
    int s32Ret	= 0;
    /* 1. check decode done flag */
    s32Ret = (REG_READ(REG_JPG_BASE_ADDR + REG_JPG_CTRL_SHIFT) & 0x1) ? 0 : 1;

    if (s32Ret) {
		DEG_PRINTK("JPEG_Check_Decode_Done read length (0x%x)\n",
					REG_READ(REG_JPG_BASE_ADDR + REG_JPG_BS_TOTAL_LENGTH_SHIFT));
    }
	return s32Ret;
}

void _OSD_Convert_Format_To_Hwval(EN_OSD_FORMAT enFormat, u32 *pu32FmtHWValue, u32 *pu32BytePerPixel)
{
    switch (enFormat) {
    case EN_OSD_FORAMT_P8:
	*pu32FmtHWValue   = 0x00;
	*pu32BytePerPixel = 1;
	break;

    case EN_OSD_FORAMT_ARGB1555:
	*pu32FmtHWValue   = 0x01;
	*pu32BytePerPixel = 2;
	break;

    case EN_OSD_FORAMT_RGBA5551:
	*pu32FmtHWValue   = 0x21;
	*pu32BytePerPixel = 2;
	break;

    case EN_OSD_FORAMT_ARGB4444:
	*pu32FmtHWValue   = 0x41;
	*pu32BytePerPixel = 2;
	break;

    case EN_OSD_FORAMT_RGBA4444:
	*pu32FmtHWValue   = 0x61;
	*pu32BytePerPixel = 2;
	break;

    case EN_OSD_FORAMT_RGB565:
	*pu32FmtHWValue   = 0x81;
	*pu32BytePerPixel = 2;
	break;

    case EN_OSD_FORAMT_ARGB8888:
	*pu32FmtHWValue   = 0x02;
	*pu32BytePerPixel = 4;
	break;

    case EN_OSD_FORAMT_RGBA8888:
	*pu32FmtHWValue   = 0x12;
	*pu32BytePerPixel = 4;
	break;

    default:
	*pu32FmtHWValue   = 0x02;
	*pu32BytePerPixel = 4;
	break;
    }
}

void _OSD_Scale_Enable(EN_OSD_PLANE_ID enPlaneID, ST_OSD_SCALE_ENABLE *pstScaleEnable)
{
    if (pstScaleEnable->u8UpHEnable) {
	REG_OR(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x04)), (0x1 << 4));
    } else {
	REG_AND(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x04)), ~(0x1 << 4));
    }

    if (pstScaleEnable->u8UpVEnable) {
	REG_OR(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x04)), (0x1 << 5));
    } else {
	REG_AND(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x04)), ~(0x1 << 5));
    }

    if (pstScaleEnable->u8DownHEnable) {
	REG_OR(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x04)), (0x1 << 8));
    } else {
	REG_AND(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x04)), ~(0x1 << 8));
    }

    if (pstScaleEnable->u8DownVEnable) {
	REG_OR(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x04)), (0x1 << 9));
    } else {
	REG_AND(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x04)), ~(0x1 << 9));
    }
}

void _OSD_Set_Scale_Path_Sel(EN_OSD_PLANE_ID enPlaneID, ST_OSD_SCALE_PATH_SEL *pstScalePathSel)
{
    u32 u32Value = 0;

    /* H scaling path select, V scaling path select */
    u32Value = REG_READ(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x04))) & ~0x7;
    u32Value |= ((pstScalePathSel->u32HScaleUpSel & 0x1) << 2);
    u32Value |= ((pstScalePathSel->u32VScaleUpDownSel & 0x1) << 1);
    u32Value |= (pstScalePathSel->u32HScaleDownSel & 0x1);
    REG_WRITE(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0x04)), u32Value);
}

void _OSD_Cal_Scale_Factor(ST_OSD_DISP_WIN *pstDispWin, ST_OSD_SCALE_FACTOR *pstScaleFactor)
{
    const u32 cu32NumScaleFactorStep = sizeof(gs32ScaleFactorStep) / sizeof(s32);

    u32 u32SrcSize = 0;
    u32 u32DstSize = 0;

    u32 u32TempScaleFactor[cu32NumScaleFactorStep];
    u32 u32TempSrcSize[cu32NumScaleFactorStep];

    u32 u32TargetSrcSize = 0;
    u32 i                = 0;
    u32 u32TempVal       = 0;

    if ((pstDispWin->u32DstW == 0) || (pstDispWin->u32DstH == 0)) {
	DEG_PRINTK("Calculate ScaleFactor failed !\n");
	DEG_PRINTK("Invalid SrcWin: WxH = %dx%d, DstWin: WxH = %dx%d\n", pstDispWin->u32SrcW, pstDispWin->u32SrcH,
		   pstDispWin->u32DstW, pstDispWin->u32DstH);
	return;
    }

    /* Horizontal */
    if (pstDispWin->u32SrcW == pstDispWin->u32DstW) { /* 1:1 */
	pstScaleFactor->u32UpHFactor   = 0x10000;
	pstScaleFactor->u32DownHFactor = 0x800;
    } else if (pstDispWin->u32SrcW < pstDispWin->u32DstW) { /* Scaling-Up */
	u32TempVal = pstDispWin->u32DstW - 1;
	if (u32TempVal == 0) {
	    DEG_PRINTK("Horizontal Scaling-Up: Invalid SrcWidth = %d, DstWidth = %d\n", pstDispWin->u32SrcW,
		       pstDispWin->u32DstW);
	    return;
	}

	pstScaleFactor->u32UpHFactor   = (pstDispWin->u32SrcW - 1) * 65536 / u32TempVal;
	pstScaleFactor->u32DownHFactor = 0x800;
    } else { /* Scaling-Down */
	pstScaleFactor->u32UpHFactor = 0x10000;

	/* Kernel-Module not support "float" operation, so enlarge SrcSize/DstSize to calculate ScaleFactor. */
	u32SrcSize = pstDispWin->u32SrcW * 100;
	u32DstSize = pstDispWin->u32DstW * 100;

	u32TargetSrcSize = 0;

	for (i = 0; i < cu32NumScaleFactorStep; i++) {
	    u32TempVal = u32DstSize + gs32ScaleFactorStep[i];

	    if (u32TempVal == 0) {
		DEG_PRINTK("Horizontal Scaling-Down: Invalid SrcWidth = %d, DstWidth = %d\n", pstDispWin->u32SrcW,
			   pstDispWin->u32DstW);
		return;
	    }

	    u32TempScaleFactor[i] = (u32SrcSize + gs32ScaleFactorStep[i]) * 2048 / u32TempVal;
	    u32TempSrcSize[i]     = (u32TempScaleFactor[i] * u32TempVal / 2048) - gs32ScaleFactorStep[i];

	    if (u32TempSrcSize[i] >= u32TargetSrcSize && u32TempSrcSize[i] <= u32SrcSize) {
		pstScaleFactor->u32DownHFactor = u32TempScaleFactor[i];
		u32TargetSrcSize               = u32TempSrcSize[i];
	    }
	}

	if (pstScaleFactor->u32DownHFactor > 0x2000)  /* Maximum Scaling-Down: 4X */
	    pstScaleFactor->u32DownHFactor = 0x2000;
    }

    /* Vertical */
    if (pstDispWin->u32SrcH == pstDispWin->u32DstH) { /* 1:1 */
	pstScaleFactor->u32UpVFactor   = 0x10000;
	pstScaleFactor->u32DownVFactor = 0x800;
    } else if (pstDispWin->u32SrcH < pstDispWin->u32DstH) { /* Scaling-Up */
	u32TempVal = pstDispWin->u32DstH - 1;
	if (u32TempVal == 0) {
	    DEG_PRINTK("Vertical Scaling-Up: Invalid SrcHeight = %d, DstHeight = %d\n", pstDispWin->u32SrcH,
		       pstDispWin->u32DstH);
	    return;
	}

	pstScaleFactor->u32UpVFactor   = (pstDispWin->u32SrcH - 1) * 65536 / u32TempVal;
	pstScaleFactor->u32DownVFactor = 0x800;
    } else { /* Scaling-Down */
	pstScaleFactor->u32UpVFactor = 0x10000;

	/* Kernel-Module not support "float" operation, so enlarge SrcSize/DstSize to calculate ScaleFactor. */
	u32SrcSize = pstDispWin->u32SrcH * 100;
	u32DstSize = pstDispWin->u32DstH * 100;

	u32TargetSrcSize = 0;

	for (i = 0; i < cu32NumScaleFactorStep; i++) {
	    u32TempVal = u32DstSize + gs32ScaleFactorStep[i];

	    if (u32TempVal == 0) {
		DEG_PRINTK("Vertical Scaling-Down: Invalid SrcHeight = %d, DstHeight = %d\n", pstDispWin->u32SrcH,
			   pstDispWin->u32DstH);
		return;
	    }

	    u32TempScaleFactor[i] = (u32SrcSize + gs32ScaleFactorStep[i]) * 2048 / u32TempVal;
	    u32TempSrcSize[i]     = (u32TempScaleFactor[i] * u32TempVal / 2048) - gs32ScaleFactorStep[i];

	    if (u32TempSrcSize[i] >= u32TargetSrcSize && u32TempSrcSize[i] <= u32SrcSize) {
		pstScaleFactor->u32DownVFactor = u32TempScaleFactor[i];
		u32TargetSrcSize               = u32TempSrcSize[i];
	    }
	}

	if (pstScaleFactor->u32DownVFactor > 0x2000)  /* Maximum Scaling-Down: 4X */
	    pstScaleFactor->u32DownVFactor = 0x2000;
    }
}

void _OSD_Set_Scale_Factor(EN_OSD_PLANE_ID enPlaneID, ST_OSD_SCALE_FACTOR *pstScaleFactor)
{
    u32 u32Value = 0;

    /* V scaling up factor */
    u32Value = REG_READ(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0xD0))) & ~0x1FFFF;
    u32Value |= (pstScaleFactor->u32UpVFactor & 0x1FFFF);
    REG_WRITE(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0xD0)), u32Value);

    /* H scaling up factor */
    u32Value = REG_READ(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0xD4))) & ~0x1FFFF;
    u32Value |= (pstScaleFactor->u32UpHFactor & 0x1FFFF);
    REG_WRITE(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0xD4)), u32Value);

    /* H scaling down factor */
    u32Value = REG_READ(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0xD8))) & ~0xFFFF;
    u32Value |= (pstScaleFactor->u32DownHFactor & 0xFFFF);
    REG_WRITE(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0xD8)), u32Value);

    /* V scaling down factor */
    u32Value = REG_READ(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0xDC))) & ~0x7FFF;
    u32Value |= (pstScaleFactor->u32DownVFactor & 0x7FFF);
    REG_WRITE(REG_ADDR(OSD_REG_BASE, PLANE_BANK(enPlaneID, 0xDC)), u32Value);
}

void _OSD_Set_Scale_Func(EN_OSD_PLANE_ID enPlaneID, ST_OSD_DISP_WIN *pstDispWin)
{
    ST_OSD_SCALE_ENABLE   stScaleEnable;
    ST_OSD_SCALE_PATH_SEL stScalePathSel;
    ST_OSD_SCALE_FACTOR   stScaleFactor;

    if ((pstDispWin->u32DstW > pstDispWin->u32SrcW) &&
    (pstDispWin->u32DstH > pstDispWin->u32SrcH)) { /* Case 1: H-Up, V-Up */
    stScaleEnable.u8UpHEnable   = TRUE;
    stScaleEnable.u8UpVEnable   = TRUE;
    stScaleEnable.u8DownHEnable = FALSE;
    stScaleEnable.u8DownVEnable = FALSE;

    _OSD_Scale_Enable(enPlaneID, &stScaleEnable);

    stScalePathSel.u32HScaleDownSel   = 0x0;
    stScalePathSel.u32VScaleUpDownSel = 0x0;
    stScalePathSel.u32HScaleUpSel     = 0x1;

    _OSD_Set_Scale_Path_Sel(enPlaneID, &stScalePathSel);
    } else if ((pstDispWin->u32DstW > pstDispWin->u32SrcW) && (pstDispWin->u32DstH == pstDispWin->u32SrcH)) {
    /* Case 2: H-Up, V-1:1 */
    stScaleEnable.u8UpHEnable   = TRUE;
    stScaleEnable.u8UpVEnable   = FALSE;
    stScaleEnable.u8DownHEnable = FALSE;
    stScaleEnable.u8DownVEnable = FALSE;

    _OSD_Scale_Enable(enPlaneID, &stScaleEnable);

    stScalePathSel.u32HScaleDownSel   = 0x0;
    stScalePathSel.u32VScaleUpDownSel = 0x0;
    stScalePathSel.u32HScaleUpSel     = 0x1;

    _OSD_Set_Scale_Path_Sel(enPlaneID, &stScalePathSel);
    } else if ((pstDispWin->u32DstW > pstDispWin->u32SrcW) && (pstDispWin->u32DstH < pstDispWin->u32SrcH)) {
    /* Case 3: H-Up, V-Down */
    stScaleEnable.u8UpHEnable   = TRUE;
    stScaleEnable.u8UpVEnable   = FALSE;
    stScaleEnable.u8DownHEnable = FALSE;
    stScaleEnable.u8DownVEnable = TRUE;

    _OSD_Scale_Enable(enPlaneID, &stScaleEnable);

    stScalePathSel.u32HScaleDownSel   = 0x0;
    stScalePathSel.u32VScaleUpDownSel = 0x1;
    stScalePathSel.u32HScaleUpSel     = 0x1;

    _OSD_Set_Scale_Path_Sel(enPlaneID, &stScalePathSel);
    } else if ((pstDispWin->u32DstW == pstDispWin->u32SrcW) && (pstDispWin->u32DstH > pstDispWin->u32SrcH)) {
    /* Case 4: H-1:1, V-Up */
    stScaleEnable.u8UpHEnable   = FALSE;
    stScaleEnable.u8UpVEnable   = TRUE;
    stScaleEnable.u8DownHEnable = FALSE;
    stScaleEnable.u8DownVEnable = FALSE;

    _OSD_Scale_Enable(enPlaneID, &stScaleEnable);

    stScalePathSel.u32HScaleDownSel   = 0x0;
    stScalePathSel.u32VScaleUpDownSel = 0x0;
    stScalePathSel.u32HScaleUpSel     = 0x0;

    _OSD_Set_Scale_Path_Sel(enPlaneID, &stScalePathSel);
    } else if ((pstDispWin->u32DstW == pstDispWin->u32SrcW) && (pstDispWin->u32DstH == pstDispWin->u32SrcH)) {/* Case 5: H-1:1, V-1:1 */
    stScaleEnable.u8UpHEnable   = FALSE;
    stScaleEnable.u8UpVEnable   = FALSE;
    stScaleEnable.u8DownHEnable = FALSE;
    stScaleEnable.u8DownVEnable = FALSE;

    _OSD_Scale_Enable(enPlaneID, &stScaleEnable);

    stScalePathSel.u32HScaleDownSel   = 0x0;
    stScalePathSel.u32VScaleUpDownSel = 0x0;
    stScalePathSel.u32HScaleUpSel     = 0x0;

    _OSD_Set_Scale_Path_Sel(enPlaneID, &stScalePathSel);
    } else if ((pstDispWin->u32DstW == pstDispWin->u32SrcW) && (pstDispWin->u32DstH < pstDispWin->u32SrcH)) {/* Case 6: H-1:1, V-Down */
    stScaleEnable.u8UpHEnable   = FALSE;
    stScaleEnable.u8UpVEnable   = FALSE;
    stScaleEnable.u8DownHEnable = FALSE;
    stScaleEnable.u8DownVEnable = TRUE;

    _OSD_Scale_Enable(enPlaneID, &stScaleEnable);

    stScalePathSel.u32HScaleDownSel   = 0x0;
    stScalePathSel.u32VScaleUpDownSel = 0x1;
    stScalePathSel.u32HScaleUpSel     = 0x0;

    _OSD_Set_Scale_Path_Sel(enPlaneID, &stScalePathSel);
    } else if ((pstDispWin->u32DstW < pstDispWin->u32SrcW) && (pstDispWin->u32DstH > pstDispWin->u32SrcH)) {/* Case 7: H-Down, V-Up */
    stScaleEnable.u8UpHEnable   = FALSE;
    stScaleEnable.u8UpVEnable   = TRUE;
    stScaleEnable.u8DownHEnable = TRUE;
    stScaleEnable.u8DownVEnable = FALSE;

    _OSD_Scale_Enable(enPlaneID, &stScaleEnable);

    stScalePathSel.u32HScaleDownSel   = 0x1;
    stScalePathSel.u32VScaleUpDownSel = 0x0;
    stScalePathSel.u32HScaleUpSel     = 0x0;

    _OSD_Set_Scale_Path_Sel(enPlaneID, &stScalePathSel);
    } else if ((pstDispWin->u32DstW < pstDispWin->u32SrcW) && (pstDispWin->u32DstH == pstDispWin->u32SrcH)) {/* Case 8: H-Down, V-1:1 */
    stScaleEnable.u8UpHEnable   = FALSE;
    stScaleEnable.u8UpVEnable   = FALSE;
    stScaleEnable.u8DownHEnable = TRUE;
    stScaleEnable.u8DownVEnable = FALSE;

    _OSD_Scale_Enable(enPlaneID, &stScaleEnable);

    stScalePathSel.u32HScaleDownSel   = 0x1;
    stScalePathSel.u32VScaleUpDownSel = 0x0;
    stScalePathSel.u32HScaleUpSel     = 0x0;

    _OSD_Set_Scale_Path_Sel(enPlaneID, &stScalePathSel);
    } else if ((pstDispWin->u32DstW < pstDispWin->u32SrcW) && (pstDispWin->u32DstH < pstDispWin->u32SrcH)) {/* Case 9: H-Down, V-Down */
    stScaleEnable.u8UpHEnable   = FALSE;
    stScaleEnable.u8UpVEnable   = FALSE;
    stScaleEnable.u8DownHEnable = TRUE;
    stScaleEnable.u8DownVEnable = TRUE;

    _OSD_Scale_Enable(enPlaneID, &stScaleEnable);

    stScalePathSel.u32HScaleDownSel   = 0x1;
    stScalePathSel.u32VScaleUpDownSel = 0x1;
    stScalePathSel.u32HScaleUpSel     = 0x0;

    _OSD_Set_Scale_Path_Sel(enPlaneID, &stScalePathSel);
    }

    _OSD_Cal_Scale_Factor(pstDispWin, &stScaleFactor);
    _OSD_Set_Scale_Factor(enPlaneID, &stScaleFactor);
}

#define WAIT (10000)
int _checkbit(unsigned long addr, unsigned long mask, unsigned long value)
{
    int i = 0;

    for (i = 0; i < WAIT; i++) {
    if ((addr & mask) == value)
    return 0;
    }
    return -1;
}
#define FRC_I2C_Command
#ifdef FRC_I2C_Command
#define BIT0		(0x1<<0)
#define BIT1		(0x1<<1)
#define BIT2		(0x1<<2)
#define BIT3		(0x1<<3)
#define BIT4		(0x1<<4)
#define BIT5		(0x1<<5)
#define BIT6		(0x1<<6)
#define BIT7		(0x1<<7)
#define BIT8		(0x1<<8)
#define BIT9		(0x1<<9)
#define BIT10		(0x1<<10)
#define BIT11		(0x1<<11)
#define BIT12		(0x1<<12)
#define BIT13		(0x1<<13)
#define BIT14		(0x1<<14)
#define BIT15		(0x1<<15)
#define BIT16		(0x1<<16)
#define BIT17		(0x1<<17)
#define BIT18		(0x1<<18)
#define BIT19		(0x1<<19)
#define BIT20		(0x1<<20)
#define BIT21		(0x1<<21)
#define BIT22		(0x1<<22)
#define BIT23		(0x1<<23)
#define BIT24		(0x1<<24)
#define BIT25		(0x1<<25)
#define BIT26		(0x1<<26)
#define BIT27		(0x1<<27)
#define BIT28		(0x1<<28)
#define BIT29		(0x1<<29)
#define BIT30		(0x1<<30)
#define BIT31		(0x1<<31)
#define _I2C_CTRL_OPERATING						0x00000001
#define _I2C_CTRL_TRIGGER						0x00000001
#define _I2C_CTRL_BUSY							0x00000002
#define _I2C_CTRL_I2C_ENABLE					0x00000004
#define _I2C_CTRL_I2C_DISABLE					0x00000000
#define _I2C_CTRL_MODE_SEL_MASK					0x00000030
#define _I2C_CTRL_SUBADDR_ENABLE				0x00000040
#define _I2C_CTRL_SUBADDR_DISABLE				0x00000000
#define _I2C_CTRL_REPEAT_ENABLE					0x00000080
#define _I2C_CTRL_REPEAT_DISABLE				0x00000000
#define _I2C_CTRL_READ_OPERATION				BIT8
#define _I2C_CTRL_SLAVE_ADDRESS_ONLY_MASK		0x0000FE00
#define _I2C_CTRL_SLAVE_ADDRESS_MASK			0x0000FF00
#define _I2C_CTRL_16BITSUBADDR_ENABLE			BIT16
#define _I2C_CTRL_16BITSUBADDR_DISABLE			0
#define _I2C_CTRL_24BITSUBADDR_ENABLE			BIT17
#define _I2C_CTRL_24BITSUBADDR_DISABLE			0
#define _I2C_CTRL_32BITSUBADDR_ENABLE			BIT18
#define _I2C_CTRL_32BTISUBADDR_DISABLE			0
#define _I2C_CTRL_SUBADDR_LITTLE_ENDIAN_EN		BIT19
#define _I2C_CTRL_SUBADDR_BIG_ENDIAN_ENABLE		0
#define _I2C_CTRL_CLOCK_DUTY_ENABLE				BIT21
#define _I2C_CTRL_HIGH_DUTY_MASK				0x0000FFF0
#define _I2C_CTRL_ACK_STATUS_MASK					0x01000000
#define _I2C_CTRL_CLOCK_STRETCH_ENABLE				BIT27
#define _I2C_CTRL_CLOCK_STRETCH_DISABLE				0
#define _I2C_CTRL_MASTER_CLK_STRETCH_ENABLE			BIT28
#define _I2C_CTRL_MASTER_CLK_STRETCH_DISABLE		0
#define _I2C_CTRL_DATA_SIZE_MASK				0xFFFFFF00
#define _I2C_NORMAL_MODE						0x00000000
#define _I2C_BURST_MODE							0x00000010
#define _I2C_MANUAL_MODE						0x00000020
/*Total : 5 Sub-Commands*/
/*For QFHD 2D @ 50/60Hz, Video Mode*/
#if 0
static unsigned char _CMD_IN8908_QFHD[][7] = {{0x20, 0x01, 0x02, 0x00, 0x40, 0xFF, 0x00},
											{0x80, 0x02, 0x00, 0x40, 0x62, 0x51, 0x73},
											{0x61, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00},
											{0xC1, 0x05, 0x0F, 0x00, 0x08, 0x70, 0x00},
											{0x13, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00} };
#endif
#define TIMEOUT_COUNT		(512)
typedef enum _DRV_IIC_GPIO_ADDR{
    EN_DRV_IIC_HW_BUS_A     = 0xFD0000C0,
    EN_DRV_IIC_HW_BUS_B     = 0xFD0001C0,
    EN_DRV_IIC_HW_BUS_C     = 0xFD0002C0,
    EN_DRV_IIC_HW_BUS_D     = 0xFD0003C0,
    EN_DRV_IIC_HW_BUS_E     = 0xFD0004C0,
    EN_DRV_IIC_HW_BUS_F     = 0xFD0005C0,
    EN_DRV_IIC_MASTER_0     = 0xFC040A00,
    EN_DRV_IIC_MASTER_1     = 0xFC040A40,
} DRV_IIC_GPIO_ADDR;
typedef enum _EN_KER_IIC_BUS{
    EN_KER_IIC_BUS_0 = 0,        /*IIC_MA*/
    EN_KER_IIC_BUS_1,           /*IIC_MB*/
    EN_KER_IIC_BUS_2,           /*IIC_MC*/
    EN_KER_IIC_BUS_3,           /*IIC_MD*/
    EN_KER_IIC_BUS_4,           /*IIC_ME*/
    EN_KER_IIC_BUS_5,           /*IIC_MF*/
    EN_KER_IIC_BUS_6,           /*IIC_M0 for LED-I2C*/
    EN_KER_IIC_BUS_7,           /*IIC_M1*/
    EN_KER_IIC_DEV_MAX,
} EN_KER_IIC_BUS;
typedef struct DRV_IIC_MASTER_REG_s{
    u32    u32ControlReg;       /* 0xC0 */
    u32    u32Clock;            /* 0xC4 */
    u32    u32Data;             /* 0xC8 */
    u32    u32Size;             /* 0xCC */
    u32    u32DataFIFO1[4];     /* 0xD0 ~ 0xDF */
    u32    u32SubAddr;          /* 0xE0 */
    u32    u32PingPongCtrl;     /* 0xE4 */
    u32    u32IntCtrl;          /* 0xE8 */
    u32    u32DataFIFO2[4];     /* 0xEC ~ 0xF8 */
    u32    u32ClkDuty;          /* 0xFC */
} DRV_IIC_MASTER_REG_t, *pDRV_IIC_MASTER_REG_t;
static volatile pDRV_IIC_MASTER_REG_t pI2CReg[EN_KER_IIC_DEV_MAX] = {NULL};
#define REG_GPA_FUN 0xFD0F0020
#define GPA_FUN_SET(index, val)         {   u32 u32Value = (u32)REG_READ(REG_GPA_FUN + ((index >> 3) << 2)); \
										u32Value &= (~(0x03 << ((index % 8) << 2)));\
										u32Value |= (val << ((index % 8) << 2)); \
										REG_WRITE((REG_GPA_FUN + ((index >> 3) << 2)), u32Value); }
void _i2c_init_fb(void)
{
    pI2CReg[EN_KER_IIC_BUS_0] = (pDRV_IIC_MASTER_REG_t)(__REG_ADDR(EN_DRV_IIC_HW_BUS_A));
    pI2CReg[EN_KER_IIC_BUS_1] = (pDRV_IIC_MASTER_REG_t)(__REG_ADDR(EN_DRV_IIC_HW_BUS_B));
    pI2CReg[EN_KER_IIC_BUS_2] = (pDRV_IIC_MASTER_REG_t)(__REG_ADDR(EN_DRV_IIC_HW_BUS_C));
    pI2CReg[EN_KER_IIC_BUS_3] = (pDRV_IIC_MASTER_REG_t)(__REG_ADDR(EN_DRV_IIC_HW_BUS_D));
    pI2CReg[EN_KER_IIC_BUS_4] = (pDRV_IIC_MASTER_REG_t)(__REG_ADDR(EN_DRV_IIC_HW_BUS_E));
    pI2CReg[EN_KER_IIC_BUS_5] = (pDRV_IIC_MASTER_REG_t)(__REG_ADDR(EN_DRV_IIC_HW_BUS_F));
}
static int  _i2c_write_fb(unsigned int bus, unsigned char chip, unsigned int addr, int alen, unsigned char *buffer, int len)
{
    int ret = 0;
    int i = 0;
    int j = 0;
    unsigned int u32CtrlMask = 0;
    unsigned int count = 0;
    unsigned int tempBuffer = 0;
    pI2CReg[bus]->u32ControlReg = BIT2;
    pI2CReg[bus]->u32DataFIFO1[0] = 0;
    pI2CReg[bus]->u32DataFIFO1[1] = 0;
    pI2CReg[bus]->u32DataFIFO1[2] = 0;
    pI2CReg[bus]->u32DataFIFO1[3] = 0;
    pI2CReg[bus]->u32DataFIFO2[0] = 0;
    pI2CReg[bus]->u32DataFIFO2[1] = 0;
    pI2CReg[bus]->u32DataFIFO2[2] = 0;
    pI2CReg[bus]->u32DataFIFO2[3] = 0;
    pI2CReg[bus]->u32Clock = 0x1F4;
    pI2CReg[bus]->u32ClkDuty = 0x710000;
    switch (alen) {
    case 0:
    pI2CReg[bus]->u32SubAddr = 0;
    pI2CReg[bus]->u32ControlReg &= (~_I2C_CTRL_SUBADDR_ENABLE);
    break;
    case 1:
    pI2CReg[bus]->u32SubAddr = addr;
    pI2CReg[bus]->u32ControlReg |= (_I2C_CTRL_SUBADDR_ENABLE);
    break;
    case 2:
    pI2CReg[bus]->u32SubAddr = addr;
    pI2CReg[bus]->u32ControlReg |= (_I2C_CTRL_SUBADDR_ENABLE | _I2C_CTRL_16BITSUBADDR_ENABLE);
    break;
    case 3:
    pI2CReg[bus]->u32SubAddr = addr;
    pI2CReg[bus]->u32ControlReg |= (_I2C_CTRL_SUBADDR_ENABLE | _I2C_CTRL_24BITSUBADDR_ENABLE);
    break;
    case 4:
    pI2CReg[bus]->u32SubAddr = addr;
    pI2CReg[bus]->u32ControlReg |= (_I2C_CTRL_SUBADDR_ENABLE | _I2C_CTRL_32BITSUBADDR_ENABLE);
    break;
    default:
    pI2CReg[bus]->u32SubAddr = 0;
    pI2CReg[bus]->u32ControlReg &= (~_I2C_CTRL_SUBADDR_ENABLE);
    break;
    }
    pI2CReg[bus]->u32Size = (len*8)<<8;    /*bit count*/
    pI2CReg[bus]->u32PingPongCtrl |= (BIT7 | BIT23 | BIT13);      /*set "byte alignment"*/
    u32CtrlMask = ((chip<<8) | _I2C_CTRL_I2C_ENABLE | _I2C_CTRL_CLOCK_STRETCH_ENABLE | _I2C_CTRL_MASTER_CLK_STRETCH_ENABLE | _I2C_CTRL_CLOCK_DUTY_ENABLE);
    pI2CReg[bus]->u32ControlReg |= u32CtrlMask;
    pI2CReg[bus]->u32IntCtrl = (BIT0 | BIT3 | BIT4 | BIT16 | BIT17 | BIT18 | BIT19 | BIT20);
    if (len > 32)
		pI2CReg[bus]->u32IntCtrl |= BIT1;    /*enable tx empty INT.*/
    if (len <= 16) {
		for (i = 0; i < len / 4; i++) {
			tempBuffer = 0;
			for (j = 0; j < 4; j++) {
				tempBuffer |= (*buffer++ << (j*8));
			}
			switch (i) {
			case 0:
				pI2CReg[bus]->u32DataFIFO1[0] = tempBuffer;
				break;
			case 1:
				pI2CReg[bus]->u32DataFIFO1[1] = tempBuffer;
				break;
			case 2:
				pI2CReg[bus]->u32DataFIFO1[2] = tempBuffer;
				break;
			case 3:
				pI2CReg[bus]->u32DataFIFO1[3] = tempBuffer;
				break;
			default:
				break;
			}
		}
		if (len % 4 != 0) {
			tempBuffer = 0;
			for (j = 0; j < len % 4; j++) {
				tempBuffer |= (*buffer++ << (j*8));
			}
			switch (i) {
			case 0:
				pI2CReg[bus]->u32DataFIFO1[0] = tempBuffer;
				break;
			case 1:
				pI2CReg[bus]->u32DataFIFO1[1] = tempBuffer;
				break;
			case 2:
				pI2CReg[bus]->u32DataFIFO1[2] = tempBuffer;
				break;
			case 3:
				pI2CReg[bus]->u32DataFIFO1[3] = tempBuffer;
				break;
			default:
				break;
			}
		}
		pI2CReg[bus]->u32ControlReg |= (_I2C_CTRL_TRIGGER);	/*trigger*/
		while (count < TIMEOUT_COUNT) {
			if (pI2CReg[bus]->u32IntCtrl & BIT8)		/*INTR_FINISH*/
				break;
			count++;
			udelay(2);
		}
		if (count < TIMEOUT_COUNT) {
			if (pI2CReg[bus]->u32ControlReg & BIT24) {
				DEG_PRINTK("Slave device NACK!\n");
				ret = -1;
			} else {
				DEG_PRINTK("Write Success!\n");
			}
		} else {
			ret = -1;
			DEG_PRINTK("timeout failed!\n");
		}
	} else if (len <= 32) {
		len -= 16;
		for (i = 0; i < 4; i++) {
			tempBuffer = 0;
			for (j = 0; j < 4; j++) {
				tempBuffer |= (*buffer++ << (j*8));
			}
			switch (i) {
			case 0:
				pI2CReg[bus]->u32DataFIFO1[0] = tempBuffer;
				break;
			case 1:
				pI2CReg[bus]->u32DataFIFO1[1] = tempBuffer;
				break;
			case 2:
				pI2CReg[bus]->u32DataFIFO1[2] = tempBuffer;
				break;
			case 3:
				pI2CReg[bus]->u32DataFIFO1[3] = tempBuffer;
				break;
			default:
				break;
			}
		}
		for (i = 0; i < len / 4; i++) {
			tempBuffer = 0;
			for (j = 0; j < 4; j++) {
				tempBuffer |= (*buffer++ << (j*8));
			}
			switch (i) {
			case 0:
				pI2CReg[bus]->u32DataFIFO2[0] = tempBuffer;
				break;
			case 1:
				pI2CReg[bus]->u32DataFIFO2[1] = tempBuffer;
				break;
			case 2:
				pI2CReg[bus]->u32DataFIFO2[2] = tempBuffer;
				break;
			case 3:
				pI2CReg[bus]->u32DataFIFO2[3] = tempBuffer;
				break;
			default:
				break;
			}
		}
		if (len % 4 != 0) {
			tempBuffer = 0;
			for (j = 0; j < len % 4; j++) {
				tempBuffer |= (*buffer++ << (j*8));
			}
			switch (i) {
			case 0:
				pI2CReg[bus]->u32DataFIFO2[0] = tempBuffer;
				break;
			case 1:
				pI2CReg[bus]->u32DataFIFO2[1] = tempBuffer;
				break;
			case 2:
				pI2CReg[bus]->u32DataFIFO2[2] = tempBuffer;
				break;
			case 3:
				pI2CReg[bus]->u32DataFIFO2[3] = tempBuffer;
				break;
			default:
				break;
			}
		}
		pI2CReg[bus]->u32ControlReg |= (_I2C_CTRL_TRIGGER);    /*trigger*/

		/*wait for transmit complete*/
		while (count < TIMEOUT_COUNT) {
			if (pI2CReg[bus]->u32IntCtrl & BIT8)    /*INTR_FINISH*/
				break;
			count++;
			udelay(2);
		}
		if (count < TIMEOUT_COUNT) {
			if (pI2CReg[bus]->u32ControlReg & BIT24) {
				DEG_PRINTK("Slave device NACK!\n");
				ret = -1;
			} else {
				DEG_PRINTK("Write Success!\n");
			}
		} else {
			ret = -1;
			DEG_PRINTK("timeout failed!\n");
		}
	} else {
		/*large size data transfer, to do later, need ping pong operation*/
	}
	pI2CReg[bus]->u32ControlReg &= ~BIT2;	/*disable i2c*/
	return ret;
}
void _FRC_I2C_Command(PST_I2C_INFO pstI2C_information)
{
	u8 *pu8data = NULL;
	u8 Tbl_Data[20] = {0};
	u8 u8ProtectCount = 0;
	PST_I2C_INFO pstI2C_info = pstI2C_information;
	u8 chipID = 0;
	u8 count = 1;
	u8 bus = (int)EN_KER_IIC_BUS_5;
	int alen = 0;
	int i;
	u16 u16I2CInterval = 50;
	count = 7; /* 8bytes in every command */
	if (NULL == pstI2C_info) {
		DEG_PRINTK("[ERROR]pstI2C_info is NULL!\n");
		return;
	}
	if (pstI2C_info->u8PanelI2cPortNum != 6) {
		DEG_PRINTK("[ERROR]I2cPortNum is NOT 6 !\n");
		return;
	}
	bus = pstI2C_info->u8PanelI2cPortNum - 1;
	chipID = pstI2C_info->u8PanelI2cSlaveAddr;
	u16I2CInterval = 50;    /* >= 30ms, default:50ms*/
	switch (bus) {
	case EN_KER_IIC_BUS_0:
		GPA_FUN_SET(0, 1); /* Set GPA_0 as function 1.*/
		GPA_FUN_SET(1, 1); /*Set GPA_1 as function 1.*/
		break;
	case EN_KER_IIC_BUS_1:
		GPA_FUN_SET(2, 1); /* Set GPA_2 as function 1.*/
		GPA_FUN_SET(3, 1); /* Set GPA_3 as function 1.*/
		break;
	case EN_KER_IIC_BUS_2:
		GPA_FUN_SET(16, 1); /* Set GPA_16 as function 1.*/
		GPA_FUN_SET(17, 1); /* Set GPA_17 as function 1.*/
		break;
	case EN_KER_IIC_BUS_3:
		GPA_FUN_SET(18, 1); /* Set GPA_18 as function 1.*/
		GPA_FUN_SET(19, 1); /* Set GPA_19 as function 1.*/
		break;
	case EN_KER_IIC_BUS_4:
		GPA_FUN_SET(4, 1); /* Set GPA_4 as function 1.*/
		GPA_FUN_SET(5, 1); /* Set GPA_5 as function 1.*/
		break;
	case EN_KER_IIC_BUS_5:
		GPA_FUN_SET(20, 1); /*Set GPA_20 as function 1.*/
		GPA_FUN_SET(21, 1); /* Set GPA_21 as function 1.*/
		break;
	default:
		GPA_FUN_SET(20, 1); /* Set GPA_20 as function 1.*/
		GPA_FUN_SET(21, 1); /* Set GPA_21 as function 1.*/
		break;
	}
	_i2c_init_fb();
	pu8data = &(pstI2C_info->u8PanelI2cWorkLog0);
/*#if (DEBUG_LOG == _ENABLE_)
    for(i=0;i<100;i++)
    {
	  printf("pu8temp = 0x%x\r\n",*(pu8data++));
    }
#endif*/
	count = *(pu8data++);
	u8ProtectCount++;
	if (count == 0) {
		return;
	}
	while (count != 0 && u8ProtectCount < 100) {
		if (count != 0) {
			DEG_PRINTK("IIC command (%d,%d,%d)\r\n", bus, chipID, count);
			for (i = 0 ; i < count; i++) {
				Tbl_Data[i] = *(pu8data++);
				u8ProtectCount++;
				DEG_PRINTK("IIC data 0x%x\n", Tbl_Data[i]);
			}
			if (0 > _i2c_write_fb(bus, chipID, 0x0, alen, Tbl_Data, (int)count)) {
			DEG_PRINTK("Write TCON I2C Command%d failed \n", i);
			}
			msleep(u16I2CInterval);
		}
		count = *(pu8data++);
		u8ProtectCount++;
		DEG_PRINTK("IIC u8ProtectCount %d\n", u8ProtectCount);
	}
	/*
	for(i = 0; i < 5; i++)
	{
		mdelay(u16I2CInterval);
		if(0 > _i2c_write_fb( bus, chipID, 0x0, alen, _CMD_IN8908_QFHD[i], count)) {
			printf("Write TCON I2C Command%d failed \n", i);
		}
	}	*/
}
#endif
