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

#ifndef _DRV_PADMUX_H_
#define _DRV_PADMUX_H_

int drv_padmux_active(void);
int drv_padmux_getpad(int puse);
int drv_padmux_getmode(int puse);
int drv_padmux_getpuse(int ip_index, int channel_index, int pad_index);
#endif
