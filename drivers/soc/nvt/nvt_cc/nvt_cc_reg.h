/**

    Register offset and bit definition for CC module

    Register offset and bit definition for CC module.

    @file       cc_reg.h
    Copyright   Novatek Microelectronics Corp. 2014.  All rights reserved.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 2 as
    published by the Free Software Foundation.
*/

#ifndef _CC_REG_H
#define _CC_REG_H

// #include <io_address.h>

#include <linux/soc/nvt/nvt-io.h>

/* CC CPUX Action Base Register Definition */
REGDEF_OFFSET(CC_CPUXACT_REG, 0x00)
REGDEF_BEGIN(CC_CPUXACT_REG) // --> Register "CC_CPUXACT_REG" begin ---
#if defined(CONFIG_NVT_IVOT_PLAT_NS02301) || defined(CONFIG_NVT_IVOT_PLAT_NS02302) || defined(CONFIG_NVT_IVOT_PLAT_NS02501)
REGDEF_BIT(trigger_cpux, 3)
REGDEF_BIT(, 13)
REGDEF_BIT(ack_cpux, 3)
REGDEF_BIT(, 13)
#elif defined(CONFIG_NVT_IVOT_PLAT_NS02502)
REGDEF_BIT(trigger_cpux, 16)
REGDEF_BIT(ack_cpux, 16)
#else
REGDEF_BIT(trigger_cpux, 8)
REGDEF_BIT(, 8)
REGDEF_BIT(ack_cpux, 8)
REGDEF_BIT(, 8)
#endif
REGDEF_END(CC_CPUXACT_REG) // --- Register "CC_CPUXACT_REG" end   <--

/* CC CPUX Status Base Register Definition */
REGDEF_OFFSET(CC_CPUXSTS_REG, 0x04)
REGDEF_BEGIN(CC_CPUXSTS_REG) // --> Register "CC_CPUXSTS_REG" begin ---
#if defined(CONFIG_NVT_IVOT_PLAT_NS02301) || defined(CONFIG_NVT_IVOT_PLAT_NS02302) || defined(CONFIG_NVT_IVOT_PLAT_NS02501)
REGDEF_BIT(event_from_cpux, 3)
REGDEF_BIT(, 13)
REGDEF_BIT(ack_from_cpux, 3)
REGDEF_BIT(, 13)
#elif defined(CONFIG_NVT_IVOT_PLAT_NS02502)
REGDEF_BIT(event_from_cpux, 16)
REGDEF_BIT(ack_from_cpux, 16)
#else
REGDEF_BIT(event_from_cpux, 8)
REGDEF_BIT(, 8)
REGDEF_BIT(ack_from_cpux, 8)
REGDEF_BIT(, 8)
#endif
REGDEF_END(CC_CPUXSTS_REG) // --- Register "CC_CPUXSTS_REG" end   <--

/* CC CPUX Interrupt Enable Base Register Definition */
REGDEF_OFFSET(CC_CPUXINTEN_REG, 0x08)
REGDEF_BEGIN(CC_CPUXINTEN_REG) // --> Register "CC_CPUXINTEN_REG" begin ---
#if defined(CONFIG_NVT_IVOT_PLAT_NS02301) || defined(CONFIG_NVT_IVOT_PLAT_NS02302) || defined(CONFIG_NVT_IVOT_PLAT_NS02501)
REGDEF_BIT(event_from_cpux_int_en, 3)
REGDEF_BIT(, 13)
REGDEF_BIT(ack_from_cpux_int_en, 3)
REGDEF_BIT(, 13)
#elif defined(CONFIG_NVT_IVOT_PLAT_NS02502)
REGDEF_BIT(event_from_cpux_int_en, 16)
REGDEF_BIT(ack_from_cpux_int_en, 16)
#else
REGDEF_BIT(event_from_cpux_int_en, 8)
REGDEF_BIT(, 8)
REGDEF_BIT(ack_from_cpux_int_en, 8)
REGDEF_BIT(, 8)
#endif
REGDEF_END(CC_CPUXINTEN_REG) // --- Register "CC_CPUXINTEN_REG" end   <--

/* CC CPUX Reserved Base Register Definition */

/* CC HW Resource Base Register Definition */
// CPU1 request HW Resource Register
REGDEF_OFFSET(CC_CPUXREQ_REG, 0x40)
REGDEF_BEGIN(CC_CPUXREQ_REG) // --> Register "CC_CPU1REQ_REG" begin ---
REGDEF_BIT(request, 32)
REGDEF_END(CC_CPUXREQ_REG) // --- Register "CC_CPU1REQ_REG" end   <--

// CPU1 release HW Resource Register
REGDEF_OFFSET(CC_CPUXREL_REG, 0x44)
REGDEF_BEGIN(CC_CPUXREL_REG) // --> Register "CC_CPU1REL_REG" begin ---
REGDEF_BIT(release, 32)
REGDEF_END(CC_CPUXREL_REG) // --- Register "CC_CPU1REL_REG" end   <--

// CPU1 grant HW Resource Register
REGDEF_OFFSET(CC_CPUXGRANT_REG, 0x48)
REGDEF_BEGIN(CC_CPUXGRANT_REG) // --> Register "CC_CPU1GRANT_REG" begin ---
REGDEF_BIT(grant, 32)
REGDEF_END(CC_CPUXGRANT_REG) // --- Register "CC_CPU1GRANT_REG" end   <--

// CPU1 HW Resource flag Register
REGDEF_OFFSET(CC_CPUXFLG_REG, 0x4C)
REGDEF_BEGIN(CC_CPUXFLG_REG) // --> Register "CC_CPU1FLG_REG" begin ---
REGDEF_BIT(flag, 32)
REGDEF_END(CC_CPUXFLG_REG) // --- Register "CC_CPU1FLG_REG" end   <--

/**
 * @brief Remove CC One core definition register, and use new definition CC_CPUX... to increase the flexibility and reusage of CC code
 *        and the new CC register definition also can apply more cores
 *
 * @note remove include DSP2ACT/DSP2STS/DSP2INTEN/CPU1ACT/CPU1STS/CPU1INTEN/CPU2ACT/CPU2STS/CPU2INTEN/DSPACT/DSPSTS/DSPINTEN
 *                      CPU1REQ/CPU1REL/CPU1GRANT/CPU1FLG/CPU2REQ/CPU2REL/CPU2GRANT/CPU2FLG/...
 *
 * REGDEF_OFFSET(CC_DSP2ACT_REG, 0x00)
 * REGDEF_BEGIN(CC_DSP2ACT_REG)             // --> Register "CC_DSPACT_REG" begin ---
 * REGDEF_BIT(trigger_cpu1, 1)
 * REGDEF_BIT(trigger_cpu2, 1)
 * REGDEF_BIT(trigger_dsp1, 1)
 * ...
 * REGDEF_OFFSET(CC_CPU4FLG_REG, 0x7C)
 * REGDEF_BEGIN(CC_CPU4FLG_REG)             // --> Register "CC_DSPFLG_REG" begin ---
 * REGDEF_BIT(flag, 32)
 * REGDEF_END(CC_CPU4FLG_REG)               // --- Register "CC_DSPFLG_REG" end   <--
 */

// Software Reset Register
REGDEF_OFFSET(CC_SWRST_REG, 0x80)
REGDEF_BEGIN(CC_SWRST_REG) // --> Register "CC_SWRST_REG" begin ---
REGDEF_BIT(sw_reset, 1)
REGDEF_BIT(, 31)
REGDEF_END(CC_SWRST_REG) // --- Register "CC_SWRST_REG" end   <--

// Reserved (0x84 ~ 0x9C)

/**
 * @brief Remove CC One core definition register, and use new definition CC_CPUX... to increase the flexibility and reusage of CC code
 *        and the new CC register definition also can apply more cores
 *
 * @note remove include DSP2ACT/DSP2STS/DSP2INTEN/CPU1ACT/CPU1STS/CPU1INTEN/CPU2ACT/CPU2STS/CPU2INTEN/DSPACT/DSPSTS/DSPINTEN
 *                      CPU1REQ/CPU1REL/CPU1GRANT/CPU1FLG/CPU2REQ/CPU2REL/CPU2GRANT/CPU2FLG/...
 *
 * REGDEF_OFFSET(CC_MIPSCTRL_REG, 0x90)
 * REGDEF_BEGIN(CC_MIPSCTRL_REG)           // --> Register "CC_MIPSCTRL_REG" begin ---
 * REGDEF_BIT(reorder, 1)
 * REGDEF_BIT(multi_apb_cmd, 1)
 * ...
 * REGDEF_OFFSET(CC_CPU4FLG_REG, 0x7C)
 * REGDEF_BEGIN(CC_CPU4FLG_REG)             // --> Register "CC_DSPFLG_REG" begin ---
 * REGDEF_BIT(flag, 32)
 * REGDEF_END(CC_CPU4FLG_REG)               // --- Register "CC_DSPFLG_REG" end   <--
 * ...
 * REGDEF_BIT(sel, 2)
 * REGDEF_BIT(, 30)
 * REGDEF_END(CC_DEBUG_PORT)
 */

#endif
