/*
 * mdrv_sata_common.h- Sgs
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

#ifndef _MDRV_SATA_COMMON_H_
#define _MDRV_SATA_COMMON_H_

int  ahci_port_apply_hd_link(struct ata_link *link);
int  ahci_port_apply_hd_link_end(struct ata_link *link);
void ss_sata_ssc_enable(struct ata_link *link, bool enable, unsigned int spd);

#endif
