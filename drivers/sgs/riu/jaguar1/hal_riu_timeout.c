/*
 * hal_riu_timeout.c- Sgs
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

#include "hal_riu_timeout.h"

/*
 * riu operation macro
 */
#ifdef CONFIG_ARM64
#define HAL_RIU_READ_WORD(reg)       (*((volatile u16 *)((u64)reg)))
#define HAL_RIU_WRITE_WORD(reg, val) ((*((volatile u16 *)((u64)reg))) = (u16)(val))
#define HAL_RIU_WRITE_WORD_MASK(reg, val, mask) \
    ((*((volatile u16 *)((u64)reg))) = ((*((volatile u16 *)((u64)reg))) & ~(mask)) | ((u16)(val) & (mask)))
#else
#define HAL_RIU_READ_WORD(reg)       (*((volatile u16 *)((u32)reg)))
#define HAL_RIU_WRITE_WORD(reg, val) ((*((volatile u16 *)((u32)reg))) = (u16)(val))
#define HAL_RIU_WRITE_WORD_MASK(reg, val, mask) \
    ((*((volatile u16 *)((u32)reg))) = ((*((volatile u16 *)((u32)reg))) & ~(mask)) | ((u16)(val) & (mask)))
#endif

#define HAL_RIU_READ(base, reg)                  HAL_RIU_READ_WORD(base + ((reg) << 2))
#define HAL_RIU_WRITE(base, reg, val)            HAL_RIU_WRITE_WORD(base + ((reg) << 2), (val))
#define HAL_RIU_WRITE_MASK(base, reg, val, mask) HAL_RIU_WRITE_WORD_MASK(base + ((reg) << 2), (val), (mask))

/*
 * register macro
 */

#define HAL_RIU_REG_CTRL        0x00
#define HAL_RIU_REG_CTRL_EN_BIT 0x0001

#define HAL_RIU_REG_SNAPSHOT_L 0x09
#define HAL_RIU_REG_SNAPSHOT_H 0x0a

#define HAL_RIU_REG_EN0 0x14
#define HAL_RIU_REG_EN1 0x15
#define HAL_RIU_REG_EN2 0x19
#define HAL_RIU_REG_EN3 0x1b
#define HAL_RIU_REG_EN4 0x1d

/*
 * externel symbols
 */

void hal_riu_timeout_enable(struct hal_riu_timeout_t *hal)
{
    u32 i;
    u64 base;

    for (i = 0; i < hal->num_bank; i++)
    {
        base = hal->banks[i];

        /* enable all bit include unused (no effect) */
        HAL_RIU_WRITE(base, HAL_RIU_REG_EN0, 0xFFFF);
        HAL_RIU_WRITE(base, HAL_RIU_REG_EN1, 0xFFFF);
        HAL_RIU_WRITE(base, HAL_RIU_REG_EN2, 0xFFFF);
        HAL_RIU_WRITE(base, HAL_RIU_REG_EN3, 0xFFFF);
        HAL_RIU_WRITE(base, HAL_RIU_REG_EN4, 0xFFFF);

        /* enable timeout counter */
        HAL_RIU_WRITE_MASK(base, HAL_RIU_REG_CTRL, HAL_RIU_REG_CTRL_EN_BIT, HAL_RIU_REG_CTRL_EN_BIT);
    }
}

void hal_riu_timeout_get_snapshot(u64 base, struct riu_timeout_snapshot_t *snapshort)
{
    snapshort->bank = (HAL_RIU_READ(base, HAL_RIU_REG_SNAPSHOT_H) << 8)
                      + ((HAL_RIU_READ(base, HAL_RIU_REG_SNAPSHOT_L) & 0xff00) >> 8);
    snapshort->offset = ((HAL_RIU_READ(base, HAL_RIU_REG_SNAPSHOT_L) & 0x00ff) >> 1);
}
