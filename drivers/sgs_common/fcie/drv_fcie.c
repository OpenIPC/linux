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

#include <drv_fcie_os_impl.h>
#include <hal_fcie.h>
#include <drv_fcie.h>

struct sgs_fcie_interface
{
    u8              init;
    struct hal_fcie hal;
};

static struct sgs_fcie_interface fcie_if_list[FCIE_IF_NUM] = {0};

void drv_fcie_get(fcie_interface fcie_id) {}

void drv_fcie_release(fcie_interface fcie_id) {}

u8 drv_fcie_ecc_set_config(fcie_interface fcie_id, struct sgs_fcie_ecc *ecc)
{
    const struct hal_fcie_ecc_config *config = NULL;

    if (fcie_id >= FCIE_IF_NUM || !fcie_if_list[fcie_id].init)
        return FCIE_INVALID;

    if (HAL_FCIE_SUCCESS != hal_fcie_ecc_get_config(ecc->mode, &config))
    {
        return FCIE_INVALID;
    }

    ecc->page_size   = config->page_size;
    ecc->oob_size    = config->oob_size;
    ecc->sector_size = config->sector_size;

    return FCIE_SUCCESS;
}

u8 drv_fcie_ecc_encode(fcie_interface fcie_id, struct sgs_fcie_ecc *ecc)
{
    u8                           ret     = FCIE_SUCCESS;
    struct sgs_fcie_interface *fcie_if = NULL;

    if (fcie_id >= FCIE_IF_NUM || !fcie_if_list[fcie_id].init)
        return FCIE_INVALID;

    fcie_if = &fcie_if_list[fcie_id];

    drv_fcie_get(fcie_id);

    do
    {
        hal_fcie_ecc_reset(&fcie_if->hal);

        if (HAL_FCIE_SUCCESS != hal_fcie_ecc_setup(&fcie_if->hal, ecc->mode))
        {
            ret = FCIE_DEVICE_FAILURE;
            break;
        }

        if (HAL_FCIE_SUCCESS != hal_fcie_ecc_encode(&fcie_if->hal, ecc->path, ecc->sector_cnt, ecc->fcie_buffer))
        {
            ret = FCIE_DEVICE_FAILURE;
            break;
        }
    } while (0);

    drv_fcie_release(fcie_id);

    return ret;
}

u8 drv_fcie_ecc_decode(fcie_interface fcie_id, struct sgs_fcie_ecc *ecc)
{
    u8                           ret     = FCIE_SUCCESS;
    struct sgs_fcie_interface *fcie_if = NULL;

    if (fcie_id >= FCIE_IF_NUM || !fcie_if_list[fcie_id].init)
        return FCIE_INVALID;

    fcie_if = &fcie_if_list[fcie_id];

    drv_fcie_get(fcie_id);

    do
    {
        hal_fcie_ecc_reset(&fcie_if->hal);

        if (HAL_FCIE_SUCCESS != hal_fcie_ecc_setup(&fcie_if->hal, ecc->mode))
        {
            ret = FCIE_DEVICE_FAILURE;
            break;
        }

        if (HAL_FCIE_SUCCESS != hal_fcie_ecc_decode(&fcie_if->hal, ecc->path, ecc->sector_cnt, ecc->fcie_buffer))
        {
            ret = FCIE_DEVICE_FAILURE;
            break;
        }

        if (HAL_FCIE_SUCCESS != hal_fcie_ecc_get_status(&fcie_if->hal, &ecc->ecc_status, &ecc->ecc_bitflip_cnt))
        {
            ret = FCIE_DEVICE_FAILURE;
            break;
        }
    } while (0);

    drv_fcie_release(fcie_id);

    return ret;
}

s8 drv_fcie_init(fcie_interface fcie_id)
{
    ss_phys_addr_t fcie0_base = 0;
    ss_phys_addr_t fcie3_base = 0;

    if (fcie_id >= FCIE_IF_NUM)
    {
        return FCIE_INVALID;
    }

    if (!fcie_if_list[fcie_id].init)
    {
        if (fcie_impl_get_channel_info(fcie_id, &fcie0_base, &fcie3_base))
        {
            return FCIE_DEVICE_FAILURE;
        }

        fcie_if_list[fcie_id].hal.fcie0_base = (unsigned long)fcie0_base;
        fcie_if_list[fcie_id].hal.fcie3_base = (unsigned long)fcie3_base;

        fcie_if_list[fcie_id].init = TRUE;
    }

    return FCIE_SUCCESS;
}

s8 drv_fcie_deinit(fcie_interface fcie_id)
{
    if (fcie_id >= FCIE_IF_NUM)
    {
        return FCIE_INVALID;
    }

    if (!fcie_if_list[fcie_id].init)
    {
        return FCIE_INVALID;
    }

    fcie_if_list[fcie_id].init = FALSE;

    return FCIE_SUCCESS;
}

u8 drv_fcie_is_soc_ecc(void)
{
    return hal_fcie_is_soc_ecc();
}

EXPORT_SYMBOL_GPL(drv_fcie_ecc_set_config);
EXPORT_SYMBOL_GPL(drv_fcie_ecc_encode);
EXPORT_SYMBOL_GPL(drv_fcie_ecc_decode);
EXPORT_SYMBOL_GPL(drv_fcie_init);
EXPORT_SYMBOL_GPL(drv_fcie_deinit);
EXPORT_SYMBOL_GPL(drv_fcie_is_soc_ecc);
