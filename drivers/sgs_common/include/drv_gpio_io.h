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
#ifndef _DRV_GPIO_IO_H_
#define _DRV_GPIO_IO_H_

#include "drv_types.h"

#define IOCTL_GPIO_INIT_NR      (0)
#define IOCTL_GPIO_SET_NR       (1)
#define IOCTL_GPIO_OEN_NR       (2)
#define IOCTL_GPIO_ODN_NR       (3)
#define IOCTL_GPIO_READ_NR      (4)
#define IOCTL_GPIO_PULL_HIGH_NR (5)
#define IOCTL_GPIO_PULL_LOW_NR  (6)
#define IOCTL_GPIO_INOUT_NR     (7)
#define IOCTL_GPIO_WREGB_NR     (8)

#define GPIO_IOC_MAGIC       'g'
#define IOCTL_GPIO_INIT      _IO(GPIO_IOC_MAGIC, IOCTL_GPIO_INIT_NR)
#define IOCTL_GPIO_SET       _IO(GPIO_IOC_MAGIC, IOCTL_GPIO_SET_NR)
#define IOCTL_GPIO_OEN       _IO(GPIO_IOC_MAGIC, IOCTL_GPIO_OEN_NR)
#define IOCTL_GPIO_ODN       _IO(GPIO_IOC_MAGIC, IOCTL_GPIO_ODN_NR)
#define IOCTL_GPIO_READ      _IO(GPIO_IOC_MAGIC, IOCTL_GPIO_READ_NR)
#define IOCTL_GPIO_PULL_HIGH _IO(GPIO_IOC_MAGIC, IOCTL_GPIO_PULL_HIGH_NR)
#define IOCTL_GPIO_PULL_LOW  _IO(GPIO_IOC_MAGIC, IOCTL_GPIO_PULL_LOW_NR)
#define IOCTL_GPIO_INOUT     _IO(GPIO_IOC_MAGIC, IOCTL_GPIO_INOUT_NR)
#define IOCTL_GPIO_WREGB     _IO(GPIO_IOC_MAGIC, IOCTL_GPIO_WREGB_NR)

#define GPIO_IOC_MAXNR 9

void camdriver_gpio_set(void *chip, u8 offset, u8 value);
u8   camdriver_gpio_get(void *chip, u8 offset);
u8   camdriver_gpio_direction_input(void *chip, u8 offset);
u8   camdriver_gpio_request(void *chip, u8 offset);
void camdriver_gpio_free(void *chip, u8 offset);
u8   camdriver_gpio_direction_output(void *chip, u8 offset, u8 value);
u8   camdriver_gpio_to_irq(void *chip, u8 offset);
u8   camdriver_gpio_drv_set(void *chip, u8 offset, u8 value);
u8   camdriver_gpio_pull_up(void *chip, u8 offset);
u8   camdriver_gpio_pull_down(void *chip, u8 offset);
u8   camdriver_gpio_get_direction(void *chip, u8 offset);
int  camdriver_gpio_get_reg_cfg(void *chip, unsigned offset, void *cfg);

void mod_gpio_init(void);

#endif
