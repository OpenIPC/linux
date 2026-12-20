/*
* hal_camclk_complex.c- Sigmastar
*
* Copyright (c) [2019~2020] SigmaStar Technology.
*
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
*/

#define  HAL_CAMCLKTBL_LPLL_C
#include "camclk_dbg.h"
#include "hal_camclk_if_st.h"
#include "hal_camclk_lpll_tbl.h"
#include "hal_camclk_util.h"

HalCamClkAdjOps_t gLpllOps={0,0,0,0,0,0,0};
HalCamClkAdjOps_t gCpupllOps={0,0,0,0,0,0,0};
HalCamClkAdjOps_t gVenOps={0,0,0,0,0,0,0};
#undef  HAL_CAMCLKTBL_LPLL_C
