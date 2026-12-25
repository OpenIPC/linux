/*
 * sgs_usb3_phy_port.h- Sgs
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

#ifndef __SGS_USB3_PHY_PORT_H__
#define __SGS_USB3_PHY_PORT_H__

int sgs_port_init(struct device *dev, struct device_node *np, const struct phy_ops *port_ops,
                  struct sgs_phy_port *port);
int sgs_port_deinit(struct sgs_phy_port *port);

#endif
