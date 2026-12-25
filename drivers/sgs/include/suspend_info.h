/*
 * suspend_info.h- Sgs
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

#ifndef __SUSPEND_INFO_H__
#define __SUSPEND_INFO_H__

#define SUSPEND_INFO_MAGIC_STR "SIG_STR"
#define SUSPEND_INFO_MAGIC     (0x005254535F474953)
#define SUSPEND_INFO_MAGIC_LO  (0x5F474953)
#define SUSPEND_INFO_MAGIC_HI  (0x00525453)
#define SUSPEND_INFO_PASSWORD  (0x5A5A55AA)
#define SUSPEND_STATE_AWAKE    (0)
#define SUSPEND_STATE_SLEEP    (1)

typedef struct
{
    char     magic[8];
    uint64_t resume_entry;
    uint32_t count;
    uint32_t status;
    uint32_t password;
    uint32_t dram_crc;
    uint64_t dram_crc_start;
    uint64_t dram_crc_size;
    uint32_t miu_dram_size;
    uint64_t optee_addr;
} suspend_keep_info;

extern suspend_keep_info *get_suspend_info(void);
extern bool               sgs_suspend_to_ram;

#endif // __SUSPEND_INFO_H__
