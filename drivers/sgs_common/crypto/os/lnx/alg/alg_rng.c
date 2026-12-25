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

#include <linux/delay.h>
#include <linux/hw_random.h>
#include <linux/platform_device.h>
#include "drv_aesdma_internal.h"
#include "hal_aesdma.h"
#include "drv_aesdma.h"

static int                     registered = 0;
extern struct platform_device *g_drv_aesdma_pdev;

static bool drv_hwrng_ready(bool wait)
{
#ifndef CONFIG_SGS_AESDMA_OPTEE
    int tries = wait ? 100 : 1;

    while (!hal_rng_ready())
    {
        if (!--tries)
        {
            return false;
        }
        udelay(10);
    }
#endif
    return true;
}

static int drv_hwrng_read(struct hwrng *rng, void *buf, size_t max, bool wait)
{
    u32  i    = 0;
    u16 *data = buf;
    drv_aesdma_set_clk_state_index(HAL_AESDMA_CLK_INDEX_RNG, DRV_AESDMA_ENABLE);
    for (i = 0; i < max / 2; i += 1)
    {
        if (!drv_hwrng_ready(wait))
        {
            break;
        }
        *(data + i) = drv_rng_read();
    }
    drv_aesdma_set_clk_state_index(HAL_AESDMA_CLK_INDEX_RNG, DRV_AESDMA_DISABLE);
    return i * 2;
}

static struct hwrng drv_rng = {
    .name    = "sgs-rng",
    .init    = NULL,
    .cleanup = NULL,
    .read    = drv_hwrng_read,
    .quality = 500,
};

int drv_rng_alg_register(void)
{
    if (devm_hwrng_register(&g_drv_aesdma_pdev->dev, &drv_rng))
    {
        return DRV_AESDMA_FAIL;
    }
    registered = 1;
    return DRV_AESDMA_SUCCESS;
}

void drv_rng_alg_unregister(void)
{
    devm_hwrng_unregister(&g_drv_aesdma_pdev->dev, &drv_rng);
    registered = 0;
}

int drv_rng_alg_state(void)
{
    return registered;
}
