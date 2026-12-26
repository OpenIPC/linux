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

#ifndef _SGS_DRV_SM2_CURVE_H_
#define _SGS_DRV_SM2_CURVE_H_

#include "drv_aesdma_types.h"

#define SM2_MAX_PRECISION (17) // 544/32, unit: 4byte

drv_sm2_curve *drv_get_curve(drv_sm2_curve_e ecurve);

#endif
