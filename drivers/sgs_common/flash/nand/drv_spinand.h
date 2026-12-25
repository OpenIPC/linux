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

#ifndef _DRV_SPINAND_H_
#define _DRV_SPINAND_H_

struct spinand_init
{
    u8          bus;
    u8          cs_select;
    const char *dev_name;
    u8 *        cis_map;
    u8          cis_cnt;
    u8 *        fcie_buf;
    u8          fcie_path;
    u8          bypass_io;
    u8 (*autok_parrtern_check)(void);
};

u8 sgs_spinand_init(struct spinand_init *init);

#endif /* _DRV_SPINAND_H_ */
