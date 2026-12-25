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

///////////////////////////////////////////////////////////////////////////////
/// @file      cam_proc_export.c
/// @brief     Cam Proc Export Symbol Source File for Linux Kernel Space
///            Only Include This File in Linux Kernel
///////////////////////////////////////////////////////////////////////////////

#include <linux/module.h>
#include "cam_proc_wrapper.h"

EXPORT_SYMBOL(CamProcMkdir);
EXPORT_SYMBOL(CamProcCreate);
EXPORT_SYMBOL(CamProcRemoveEntry);
EXPORT_SYMBOL(CamProcSeqPrintf);
