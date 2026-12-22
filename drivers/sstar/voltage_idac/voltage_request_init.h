/*
* voltage_request_init.h- Sigmastar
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
#ifndef __VOLTAGE_REQUEST_INIT_H
#define __VOLTAGE_REQUEST_INIT_H

U16 idac_get_control_setting(int voloff);
int idac_set_voltage(const char *name, int base_vol, int setvol);
int idac_set_gpio_analog_mode(int gpio);
void idac_init_core(void);
void idac_init_dla(void);
int idac_get_core_current_max_code(void);
int idac_get_dla_current_max_code(void);
int idac_get_core_max_vol_offset(void);
int idac_get_dla_max_vol_offset(void);
int voltage_request_chip(const char *name);

#endif  //__VOLTAGE_REQUEST_INIT_H
