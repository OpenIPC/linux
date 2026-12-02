/**
	SRAM Control header file
	This file will handle core communications.
	@file       nvt-sramctl.h
	@ingroup
	@note
	Copyright   Novatek Microelectronics Corp. 2025.  All rights reserved
	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License version 2 as
	published by the Free Software Foundation.
*/

#ifndef _NS02501_NVT_SRAMCTL_H
#define _NS02501_NVT_SRAMCTL_H
#include <linux/soc/nvt/rcw_macro.h>
#include <linux/soc/nvt/nvt_type.h>
#include <plat/hardware.h>
//#define ENUM_DUMMY4WORD(m)
//#define NVT_SRAM_PHY_BASE 0xF0011000

/*
    SRAM ShutDown ID

    This is for nvt_disable_sram_shutdown() and nvt_enable_sram_shutdown().
*/
typedef enum {
	/*0x1000*/
	MCU_SD = 0,         //< Shut Down MCU
	SIE4_SD,            //< Shut Down SIE4 SRAM
	ETH_SD,             //< Shut Down ETH SRAM
	IDE_SD,             //< Shut Down IDE SRAM

	TSE_SD,             //< Shut Down TSMUX SRAM
	GRAPH_SD,           //< Shut Down Graphic SRAM
	GRAPH2_SD,          //< Shut Down Graphic2 SRAM
	CPU_BRG_SD,         //< Shut Down CPU BRIDGE SRAM

	CFE_SD,             //< Shut Down Config Engine SRAM
	GZ_SD,              //< Shut Down GZIP SRAM
	USB_SD,             //< Shut Down USB SRAM
	RSA_SD,             //< Shut Down RSA SRAM

	SDP_SD,             //< Shut Down SDP SRAM
	IPE_SD,             //< Shut Down IPE SRAM
	PRE_SD,             //< Shut Down PRE SRAM
	SIE_SD,             //< Shut Down SIE SRAM

	SIE2_SD,            //< Shut Down SIE2 SRAM
	SIE3_SD,            //< Shut Down SIE3 SRAM
	ISE_SD,             //< Shut Down ISE SRAM
	IFE_SD,             //< Shut Down IFE SRAM

	H264_SD,            //< Shut Down H264 SRAM
	JPG_SD,             //< Shut Down JPG SRAM
	SDIO3_SD,           //< Shut Down SDIO3 SRAM
	NAND_SD,            //< Shut Down NAND SRAM

	CNN_SD,             //< Shut Down CNN SRAM
	IVE_SD,             //< Shut Down IVE SRAM
	NUE2_SD,            //< Shut Down NUE2 SRAM
	MDBC_SD,            //< Shut Down MDBC SRAM

	VPE_SD,             //< Shut Down VPE SRAM
	IME_SD,             //< Shut Down IME SRAM
	DNE_SD,             //< Shut Down CNN SRAM
	CPU_SRAM_SD,        //< Shut Down CPU BRIDGE SRAM

	/*0x1004*/
	DAI_SD,             //< Shut Down DAI SRAM
	ENUM_DUMMY4WORD(SRAM_SD)
} SRAM_SD;

extern void nvt_disable_sram_shutdown(SRAM_SD id);
extern void nvt_enable_sram_shutdown(SRAM_SD id);

#if 0
/*
    Pre-roll part SRAM ShutDown ID

    This is for nvt_disable_pr_sram_shutdown() and nvt_enable_pr_sram_shutdown().
*/
typedef enum {
	TCM1_SD,        //< Shut Down TCM1
	TCM2_SD,        //< Shut Down TCM2
	TCM3_SD,        //< Shut Down TCM3
	TCM4_SD,        //< Shut Dowm TCM4 (share controlled by MCU_SD)
	//MCU_SD,         //< Shut Down MCU
	PRISP_SD = 5,   //< Shut Down PR-ISP

        ENUM_DUMMY4WORD(PR_SRAM_SD)
} PR_SRAM_SD;

extern void nvt_disable_pr_sram_shutdown(PR_SRAM_SD id);
extern void nvt_enable_pr_sram_shutdown(PR_SRAM_SD id);
#endif

#endif /* _NS02501_NVT_SRAMCTL_H */
