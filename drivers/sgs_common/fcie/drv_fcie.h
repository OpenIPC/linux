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

#ifndef _DRV_FCIE_H_
#define _DRV_FCIE_H_

#define FCIE_ECC_BUFFER_SIZE (0x1400)
#define FCIE_ECC_DATA_SIZE   (0x1000)

typedef enum
{
    FCIE_SUCCESS        = 0,
    FCIE_TIMEOUT        = -1,
    FCIE_INVALID        = -2,
    FCIE_DEVICE_FAILURE = -3,
} fcie_error_number;

typedef enum
{
    FCIE_IF_0 = 0,
    FCIE_IF_NUM
} fcie_interface;

typedef enum
{
    FCIE_ECC_PATH_IMI = 0x0,
    FCIE_ECC_PATH_MIU
} fcie_ecc_path;

struct sgs_fcie_ecc
{
    /* input */
    fcie_ecc_path path;
    u8            mode;
    u8            sector_cnt;
    u8 *          fcie_buffer;

    /* config */
    u16 page_size;
    u16 oob_size;
    u16 sector_size;

    /* output */
    u8 ecc_status;
    u8 ecc_bitflip_cnt;
};

u8 drv_fcie_ecc_set_config(fcie_interface fcie_id, struct sgs_fcie_ecc *ecc);
u8 drv_fcie_ecc_encode(fcie_interface fcie_id, struct sgs_fcie_ecc *ecc);
u8 drv_fcie_ecc_decode(fcie_interface fcie_id, struct sgs_fcie_ecc *ecc);

s8 drv_fcie_init(fcie_interface fcie_id);
s8 drv_fcie_deinit(fcie_interface fcie_id);
u8 drv_fcie_is_soc_ecc(void);

#endif /* _DRV_FCIE_H_ */
