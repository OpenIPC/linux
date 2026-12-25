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

/*--------------------------------------------------------------------------*/
/* INCLUDE FILE                                                             */
/*--------------------------------------------------------------------------*/
#include "cam_os_wrapper.h"
#include "cow_common.h"

/*--------------------------------------------------------------------------*/
/* PREPROCESSOR CONSTANT DEFINITION                                         */
/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/* GLOBAL VARIABLE DEFINITION                                               */
/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/* GLOBAL FUNCTION DEFINITION                                               */
/*--------------------------------------------------------------------------*/
// 3 test case
int cow_test_hw_info(void)
{
    int             pass_num      = 0;
    s32             chip_id       = 0;
    u32             chip_revision = 0;
    CamOsDramInfo_t dram_info;

    if (CamOsDramInfo(&dram_info) == CAM_OS_OK)
    {
        CamOsPrintf("%s: CamOsDramInfo(%lld bytes) Test Passed!\n", __FUNCTION__, dram_info.nBytes);
        pass_num++;
    }
    else
    {
        CamOsPrintf("%s: CamOsDramInfo Test Failed!\n", __FUNCTION__);
    }

    chip_id = CamOsChipId();
    if (chip_id != 0)
    {
        CamOsPrintf("%s: CamOsChipId 0x%x Test Passed!\n", __FUNCTION__, chip_id);
        pass_num++;
    }
    else
    {
        CamOsPrintf("%s: CamOsChipId Test Failed!\n", __FUNCTION__);
    }

    chip_revision = CamOsChipRevision();
    if (chip_revision < 0xFF)
    {
        CamOsPrintf("%s: CamOsChipRevision 0x%x Test Passed!\n", __FUNCTION__, chip_revision);
        pass_num++;
    }
    else
    {
        CamOsPrintf("%s: CamOsChipRevision Test Failed!\n", __FUNCTION__);
    }

    return pass_num;
}
