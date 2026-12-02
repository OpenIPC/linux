/**

    CC module internal header file

    CC module internal header file

    @file       cc_int.h
    Copyright   Novatek Microelectronics Corp. 2014.  All rights reserved.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 2 as
    published by the Free Software Foundation.
*/

#ifndef _CC_INT_H
#define _CC_INT_H

#include <plat/nvt_cc.h>

#ifdef CONFIG_NVT_IVOT_PLAT_NS02201
#define CC_SUPPORT_7_CORES
#endif

/* ========================================= Platform Definition ========================================== */
#define CC_CMD_WORD			(3U)	// word
#define CC_WORD_SIZE 		(4U)	// byte
/* ======================================================================================================== */

#define CC_UNIT_TEST        (1)

enum {
    CC_BASE_REG = 0,
    CC_CMDBUF_REG,
};

typedef struct _CC_DEV {
    void            *reg_base;
    unsigned int    reg_base_size;
    void            *cmdbuf_base;
    unsigned int    cmdbuf_size;
} CC_DEV;

extern void     nvt_cc_config(CC_DEV *cc_device);

extern void     nvt_cc_isr(void);

extern void     nvt_cc_ist(void);

extern CC_ER    nvt_cc_open(void);

extern CC_ER    nvt_cc_close(void);

extern CC_ER    nvt_cc_test(long test_times);

#endif
