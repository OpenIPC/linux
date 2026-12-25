/*
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License version 2 for more details.
 *
 *
 */
#ifndef __SS_SDMMC_COMMON_H
#define __SS_SDMMC_COMMON_H

#include "hal_sdmmc_base.h"
#include "hal_sdmmc_platform.h"
#include "hal_sdmmc_base.h"
#if (D_OS == D_OS__LINUX)
#include "drv_sdmmc_lnx.h"
#elif (D_OS == D_OS__RTK)
#include "drv_sdmmc_rtk.h"
#endif

//***********************************************************************************************************
// Config Setting (Externel)
//***********************************************************************************************************

//***********************************************************************************************************
//***********************************************************************************************************

void Hal_CARD_SetGPIOIntAttr(GPIOOptEmType eGPIOOPT, unsigned int irq);
// extern void SwitchPAD(struct sgs_mmc_priv * p_mmc_priv);
void   sgs_sdmmc_enable(struct sgs_mmc_priv *p_mmc_priv);
void   sgs_sdmmc_setpower(struct sgs_mmc_priv *p_mmc_priv, U8_T u8PowerMode);
U32_T  sgs_sdmmc_setclock(struct sgs_mmc_priv *p_mmc_priv, unsigned int u32ReffClk);
void   sgs_sdmmc_setbuswidth(struct sgs_mmc_priv *p_mmc_priv, U8_T u8BusWidth);
void   sgs_sdmmc_setbustiming(struct sgs_mmc_priv *p_mmc_priv, U8_T u8BusTiming);
BOOL_T IsAdmaMode(struct sgs_mmc_priv *p_mmc_priv);

void sgs_sdmmc_request(struct mmc_host *p_mmc_host, struct mmc_request *p_mmc_req);

#endif // End of __SS_SDMMC_COMMON_H
