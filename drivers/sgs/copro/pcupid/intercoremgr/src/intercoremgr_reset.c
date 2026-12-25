/*
 * intercoremgr_reset.c - Sgs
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

#include "intercoremgr.h"

#ifdef CAM_OS_RTK
#include "sys_sys_reset.h"
#elif defined(CAM_OS_LINUX_USER)
#include <stdio.h>
#include <stdlib.h>
#endif

s32 SS_InterCoreMgr_Reset_Remote(void)
{
#ifdef CAM_OS_RTK
    reset_arm();
#elif defined(CAM_OS_LINUX_USER)
    FILE *fp;

    fp = fopen("/sys/class/sgs/riscv/reset", "w");
    if (fp == NULL)
    {
        perror("Failed to open attribute file\n");
        return 1;
    }

    const char *data = "1";
    if (fprintf(fp, "%s", data) < 0)
    {
        printf("Failed to write to attribute file\n");
        fclose(fp);
        return 1;
    }

    fclose(fp);
#endif
    return 0;
}

s32 SS_InterCoreMgr_Reset_Global(void)
{
    // todo
    // global_reset();
    return 0;
}
