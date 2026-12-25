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
#include "os_unit_test.h"
#include "cam_os_wrapper.h"
#include "../cow_common.h"

/*--------------------------------------------------------------------------*/
/* PREPROCESSOR CONSTANT DEFINITION                                         */
/*--------------------------------------------------------------------------*/
#define OS_UT_COW_NAME     "cam_os_wrapper"
#define OS_UT_COW_ITEM_NUM (3)

/*--------------------------------------------------------------------------*/
/* GLOBAL VARIABLE DEFINITION                                               */
/*--------------------------------------------------------------------------*/
int                   os_ut_cow_test_func(void);
struct os_ut_module_t cow_ut_module_desc = {{0}, os_ut_cow_test_func, OS_UT_COW_NAME, OS_UT_COW_ITEM_NUM, 0};

/*--------------------------------------------------------------------------*/
/* GLOBAL FUNCTION DEFINITION                                               */
/*--------------------------------------------------------------------------*/
int os_ut_cow_test_func(void)
{
    int pass_num = 0;

    pass_num += cow_test_hw_info();

    return pass_num;
}

int __init os_ut_cow_register(void)
{
    os_ut_module_register(&cow_ut_module_desc);
    return 0;
}

OS_UNIT_TEST_INITCALL(os_ut_cow_register);
