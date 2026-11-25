/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * HiSilicon Hi3536D V100 video output unit: the registers the driver uses.
 *
 * The register names, offsets and fields are those of the VDP chapter of the
 * Hi3536D V100 data sheet (Table 9-1, "Summary of VDP registers", base address
 * 0x13020000) unless a comment says "vendor code": those registers are not in
 * the data sheet and come from the vendor boot loader code of the SDK. The
 * layer registers of the graphics layer G4 sit at 0x8000, the display channel
 * DHD1 at 0xc400, the HDMI copy of the interface registers at 0xd000 and the
 * VGA copy of them 0x100 above it (vendor code: the data sheet lists only the
 * first copy, the VGA copy has the same layout).
 */

#ifndef HI3536D_VOU_REGS_H
#define HI3536D_VOU_REGS_H

#include <linux/bits.h>

/* VOCTRL (9.1.6) */
#define VOU_VOCTRL			0x0000
#define VOU_VOCTRL_CK_GT_EN		BIT(31)
#define VOU_VOCTRL_M0_ARB_MODE		GENMASK(3, 0)

/* VOINTSTA (read only) and VOMSKINTSTA (masked status, write 1 to clear) */
#define VOU_VOINTSTA			0x0004
#define VOU_VOMSKINTSTA			0x0008
#define VOU_VOINTMSK			0x000c
#define VOU_INT_DHD1_VTTHD1		BIT(4)
#define VOU_INT_DHD1_UF			BIT(7)
#define VOU_INT_M0_BE			BIT(30)
/* every bit of VOMSKINTSTA: the status registers are cleared with a write of ones (vendor code) */
#define VOU_INT_ALL			GENMASK(31, 0)

/*
 * Vendor code (VOAXISEL, offset 0x30, not in the data sheet): the AXI master
 * each layer reads over, 0 is master 0. The chip has one master (VOAXICTRL
 * documents master 0 only).
 */
#define VOU_VOAXISEL			0x0030

/* VOAXICTRL (9.1.6): outstanding requests of AXI master 0 */
#define VOU_VOAXICTRL			0x0034
#define VOU_VOAXICTRL_M0_MASK		GENMASK(15, 0)
#define VOU_VOAXICTRL_M0_ID_SEL		BIT(15)
#define VOU_VOAXICTRL_M0_WR_OSTD	GENMASK(11, 8)
#define VOU_VOAXICTRL_M0_RID1_OSTD	GENMASK(7, 4)
#define VOU_VOAXICTRL_M0_RID0_OSTD	GENMASK(3, 0)
/* outstanding requests per ID, 1 to 15 (data sheet); the vendor code uses 8 */
#define VOU_AXI_OSTD			8

/*
 * GDC_CORRESP (9.1.6): the channel the cursor layer G2 belongs to (the field
 * is 1 after reset, which is a channel this chip does not have; the vendor
 * code writes 2 for the HD channel DHD1). G4 is fixed to DHD1.
 */
#define VOU_GDC_CORRESP			0x030c
#define VOU_GDC_CORRESP_G2		GENMASK(11, 8)
#define VOU_GDC_CORRESP_DHD1		2

/* VO_MUX (9.1.6): data source of the interfaces, 1 is DHD1 */
#define VOU_VO_MUX			0x0100
#define VOU_VO_MUX_HDMI_SEL		GENMASK(15, 12)
#define VOU_VO_MUX_VGA_SEL		GENMASK(11, 8)

/* VO_MUX_DAC: signal on each DAC output, 7 R, 8 G, 9 B of the VGA video */
#define VOU_VO_MUX_DAC			0x0104
#define VOU_VO_MUX_DAC2_SEL		GENMASK(11, 8)
#define VOU_VO_MUX_DAC1_SEL		GENMASK(7, 4)
#define VOU_VO_MUX_DAC0_SEL		GENMASK(3, 0)
#define VOU_DAC_SEL_VGA_R		7
#define VOU_DAC_SEL_VGA_G		8
#define VOU_DAC_SEL_VGA_B		9

/* VO_DAC_CTRL: the band gap reference of the DACs */
#define VOU_VO_DAC_CTRL			0x0120
#define VOU_VO_DAC_CTRL_ENVBG		BIT(22)
#define VOU_VO_DAC_CTRL_PDCHOPPER	BIT(21)
#define VOU_VO_DAC_CTRL_ENEXTREF	BIT(20)

/* VO_DAC_R_CTRL, VO_DAC_G_CTRL, VO_DAC_B_CTRL: one DAC each */
#define VOU_VO_DAC_R_CTRL		0x0134
#define VOU_VO_DAC_G_CTRL		0x0138
#define VOU_VO_DAC_B_CTRL		0x013c
#define VOU_VO_DAC_EN			BIT(31)
#define VOU_VO_DAC_GC			GENMASK(9, 4)
#define VOU_VO_DAC_CABLECTR		GENMASK(1, 0)
#define VOU_VO_DAC_GC_MAX		63

/*
 * Graphics layers: G4 at 0x8000 (data sheet 9.1.6) and the cursor layer G2 at
 * 0x7000. G2 has no register table in the data sheet; its block has the size
 * and the register layout of G4 (vendor code: the same HAL functions, the same
 * 0x800 layer stride, checked on silicon). The register names below are
 * offsets in the layer block.
 */
#define VOU_G4_BASE			0x8000
#define VOU_G2_BASE			0x7000

#define VOU_GFX_CTRL			0x0000
#define VOU_GFX_CTRL_SURFACE_EN		BIT(31)
#define VOU_GFX_CTRL_UPD_MODE		BIT(27)
#define VOU_GFX_CTRL_READ_MODE		BIT(26)
#define VOU_GFX_CTRL_DCMP_EN		BIT(25)
#define VOU_GFX_CTRL_BITEXT		GENMASK(9, 8)
#define VOU_GFX_CTRL_IFMT		GENMASK(7, 0)
#define VOU_GFX_IFMT_ARGB1555		0x49
#define VOU_GFX_IFMT_ARGB8888		0x68
/* data extension of the components below 8 bits: replicate the upper bits */
#define VOU_GFX_BITEXT_REPLICATE	3

#define VOU_GFX_UPD			0x0004
#define VOU_GFX_UPD_REGUP		BIT(0)
#define VOU_GFX_ADDR			0x0010
#define VOU_GFX_STRIDE			0x001c
#define VOU_GFX_IRESO			0x0020
#define VOU_GFX_SFPOS			0x0024

#define VOU_GFX_CBMPARA			0x0030
#define VOU_GFX_CBMPARA_KEY_MODE	BIT(15)
#define VOU_GFX_CBMPARA_KEY_EN		BIT(14)
#define VOU_GFX_CBMPARA_PREMULT_EN	BIT(13)
#define VOU_GFX_CBMPARA_PALPHA_EN	BIT(12)
#define VOU_GFX_CBMPARA_PALPHA_RANGE	BIT(8)
#define VOU_GFX_CBMPARA_GALPHA		GENMASK(7, 0)

/*
 * The alpha values of the ARGB1555 alpha bit: bit 0 selects VA0 (in CKEYMAX),
 * bit 1 selects VA1 (in CKEYMIN); both reset to 0 (fully transparent).
 */
#define VOU_GFX_CKEYMAX			0x0034
#define VOU_GFX_CKEYMIN			0x0038
#define VOU_GFX_CKEY_VA			GENMASK(31, 24)
#define VOU_GFX_ALPHA_TRANSPARENT	0x00
#define VOU_GFX_ALPHA_OPAQUE		0xff

#define VOU_GFX_DFPOS			0x0080
#define VOU_GFX_DLPOS			0x0084
#define VOU_GFX_RES_Y			GENMASK(23, 12)
#define VOU_GFX_RES_X			GENMASK(11, 0)

/*
 * The color space conversion of the layer: only the first register (IDC)
 * takes values. The matrix and the DC registers read 0 and ignore writes
 * (checked on silicon): csc_mode selects the built-in RGB to YCbCr matrix.
 */
#define VOU_GFX_CSC			0x00c0
#define VOU_GFX_CSC_IDC_MODE		GENMASK(26, 23)
#define VOU_GFX_CSC_MODE_RGB_2_YUV_709_FULL	0xc

/*
 * The color space conversion of an interface or a layer: input DC, output DC,
 * input and output DC of component 2 and five coefficient registers. The DC
 * values are 11 bit two's complement (the 8 bit value times 4), the
 * coefficients s5.10 in 15 bits. The numbers of the DC fields count the
 * components the other way round from the coefficients (vendor code): the
 * field of component 0 holds the third (Cr, B) component, the field of
 * component 2 the first (Y, R).
 */
#define VOU_CSC_IDC			0x00
#define VOU_CSC_IDC_EN			BIT(22)
#define VOU_CSC_IDC_DC1			GENMASK(21, 11)
#define VOU_CSC_IDC_DC0			GENMASK(10, 0)
#define VOU_CSC_ODC			0x04
#define VOU_CSC_ODC_SIGN_MODE		BIT(22)
#define VOU_CSC_ODC_DC1			GENMASK(21, 11)
#define VOU_CSC_ODC_DC0			GENMASK(10, 0)
#define VOU_CSC_IODC			0x08
#define VOU_CSC_IODC_ODC2		GENMASK(21, 11)
#define VOU_CSC_IODC_IDC2		GENMASK(10, 0)
#define VOU_CSC_P0			0x0c
#define VOU_CSC_P1			0x10
#define VOU_CSC_P2			0x14
#define VOU_CSC_P3			0x18
#define VOU_CSC_P4			0x1c
#define VOU_CSC_HI			GENMASK(30, 16)
#define VOU_CSC_LO			GENMASK(14, 0)

/* mixer CBM_BKG2 and CBM_MIX2 (the mixer of DHD1), 10 bit YCbCr background */
#define VOU_CBM_BKG2			0xb420
#define VOU_CBM_BKG2_Y			GENMASK(29, 20)
#define VOU_CBM_BKG2_CB			GENMASK(19, 10)
#define VOU_CBM_BKG2_CR			GENMASK(9, 0)
/* black: Y 0, Cb and Cr at the middle of the 10 bit range */
#define VOU_CBM_BKG_CHROMA_MID		512
/*
 * CBM_MIX2: five priority slots (4 bits each), the layer in each slot is
 * blended over the lower slots, so the highest slot is on top; 0 is no layer.
 */
#define VOU_CBM_MIX2			0xb428
#define VOU_CBM_MIX2_SLOT_BITS		4
#define VOU_CBM_MIX2_SLOTS		5
#define VOU_CBM_LAYER_G4		0x4
#define VOU_CBM_LAYER_G2		0xa

/* display channel DHD1 (9.1.6) */
#define VOU_DHD1_CTRL			0xc400
#define VOU_DHD1_CTRL_INTF_EN		BIT(31)
#define VOU_DHD1_CTRL_CBAR_EN		BIT(30)
#define VOU_DHD1_CTRL_CBAR_SEL		BIT(29)
#define VOU_DHD1_CTRL_IOP		BIT(4)
#define VOU_DHD1_CTRL_REGUP		BIT(0)
#define VOU_DHD1_VSYNC			0xc404
#define VOU_DHD1_VSYNC_VFB		GENMASK(27, 20)
#define VOU_DHD1_VSYNC_VBB		GENMASK(19, 12)
#define VOU_DHD1_VSYNC_VACT		GENMASK(11, 0)
#define VOU_DHD1_HSYNC1			0xc408
#define VOU_DHD1_HSYNC1_HBB		GENMASK(31, 16)
#define VOU_DHD1_HSYNC1_HACT		GENMASK(15, 0)
#define VOU_DHD1_HSYNC2			0xc40c
#define VOU_DHD1_HSYNC2_HMID		GENMASK(31, 16)
#define VOU_DHD1_HSYNC2_HFB		GENMASK(15, 0)
#define VOU_DHD1_VPLUS			0xc410
#define VOU_DHD1_PWR			0xc414
#define VOU_DHD1_PWR_VPW		GENMASK(23, 16)
#define VOU_DHD1_PWR_HPW		GENMASK(15, 0)
#define VOU_DHD1_VTTHD			0xc41c
#define VOU_DHD1_VTTHD_THD1_MODE	BIT(15)
#define VOU_DHD1_VTTHD_VTMGTHD1		GENMASK(12, 0)
/*
 * The vertical timing interrupt 1 (the vblank) is raised when the timing line
 * counter reaches the threshold minus VOU_VTTHD_PIPE_LINES (measured on
 * silicon: a threshold of 38 raises it at line 35). The counter starts at the
 * vertical sync (line 0) and the active picture starts at line vsync + back
 * porch, so a threshold of that plus VOU_VTTHD_PIPE_LINES raises the interrupt
 * at the first active line: after the surface registers have been imported
 * (see VOU_G4_UPD), which happens a few lines before the active picture.
 */
#define VOU_VTTHD_PIPE_LINES		3

/*
 * DHD1_STATE (read only): the timing line counter, which counts from the
 * vertical sync (line 0) through the vsync and the back porch (vblank flag
 * set), the active lines and the front porch; the vcnt field is the line
 * number.
 */
#define VOU_DHD1_STATE			0xc4f0
#define VOU_DHD1_STATE_VCNT		GENMASK(15, 3)
#define VOU_DHD1_STATE_VBLANK		BIT(1)

/* the interface copies: the HDMI one at 0xd000, the VGA one 0x100 above */
#define VOU_INTF_VGA			0xd100
#define VOU_INTF_SYNC_INV		0x08
#define VOU_INTF_SYNC_INV_VS		BIT(2)
#define VOU_INTF_SYNC_INV_HS		BIT(1)
#define VOU_INTF_SYNC_INV_DV		BIT(0)
#define VOU_INTF_SYNC_INV_F		BIT(3)
#define VOU_INTF_CSC			0x20

#endif /* HI3536D_VOU_REGS_H */
