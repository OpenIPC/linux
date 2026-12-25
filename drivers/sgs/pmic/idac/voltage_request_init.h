/*
 * voltage_request_init.h - Sgs
 *
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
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

#ifndef _VOLTAGE_REQUEST_INIT_H_
#define _VOLTAGE_REQUEST_INIT_H_

int idac_set_voltage(const char *name, int base_voltage, int set_voltage);
int idac_get_voltage(const char *name, u32 base_voltage, u32 *cur_voltage);
int idac_set_gpio_analog_mode(int gpio);
int voltage_request_chip(const char *name);
int idac_get_max_vol_offset(const char *name);
int idac_init_one(const char *name);

#endif /* _VOLTAGE_REQUEST_INIT_H_ */
