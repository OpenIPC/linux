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

#include <drv_bdma_os_impl.h>
#include <drv_types.h>
#include <drv_bdma.h>
#include <hal_bdma.h>

typedef struct
{
    // 0x0[rw]
    u32 reg_ch0_trig : 1;
    u32 : 3;
    u32 reg_ch0_stop : 1;
    u32 : 3;
    u32 reg_src_tlb : 1;
    u32 reg_dst_tlb : 1;
    u32 : 22;
    // 0x1
    u32 reg_ch0_queued : 1;
    u32 reg_ch0_busy : 1;
    u32 reg_ch0_int_bdma : 1;
    u32 reg_ch0_done : 1;
    u32 reg_ch0_result0 : 1;
    u32 reg_xiu_bdma_ns : 1;
    u32 : 26;
    // 0x2
    u32 reg_ch0_src_sel : 4;
#define REG_BDMA_SRC_MIU_IMI_CH0 0 // 16 bytes
#define REG_BDMA_SRC_MIU_IMI_CH1 1 // 16 bytes
#define REG_BDMA_SRC_MEM_FILL    4 // 4 bytes
#define REG_BDMA_SRC_SPI         5 // 8 bytes
#define REG_BDMA_SRC_MSPI0       7 // 1 byte
#define REG_BDMA_SRC_MSPI1       8
    u32 reg_ch0_src_dw : 3;
#define REG_BDMA_DATA_DEPTH_1BYTE  0
#define REG_BDMA_DATA_DEPTH_2BYTE  1
#define REG_BDMA_DATA_DEPTH_4BYTE  2
#define REG_BDMA_DATA_DEPTH_8BYTE  3
#define REG_BDMA_DATA_DEPTH_16BYTE 4
    u32 : 1;
    u32 reg_ch0_dst_sel : 4;
#define REG_BDMA_DST_MIU_IMI_CH0 0
#define REG_BDMA_DST_MIU_IMI_CH1 1
#define REG_BDMA_DST_SEARCH      2
#define REG_BDMA_DST_CRC         3
#define REG_BDMA_DST_MSPI0       7  // 1 byte
#define REG_BDMA_DST_MSPI1       8  // 1 byte
#define REG_BDMA_SDT_FSP         11 // 4 byte
    u32 reg_ch0_dst_dw : 3;
    u32 : 17;
    // 0x3
    u32 reg_ch0_dec : 1;
    u32 reg_ch0_int_en : 1;
    u32 : 2;
    u32 reg_ch0_cfg : 4;
    u32 reg_ch0_flush_wd : 4;
    u32 reg_ch0_replace_miu : 4;
#define REG_BDMA_CH0_MIU0 0
#define REG_BDMA_CH0_MIU1 1
#define REG_BDMA_CH0_IMI  2
#define REG_BDMA_CH1_MIU0 0
#define REG_BDMA_CH1_MIU1 4
#define REG_BDMA_CH1_IMI  8
    u32 : 16;
    // 0x4
    u32 reg_ch0_src_a0 : 16;
    u32 : 16;
    // 0x5
    u32 reg_ch0_src_a1 : 16;
    u32 : 16;
    // 0x6
    u32 reg_ch0_dst_a0 : 16;
    u32 : 16;
    // 0x7
    u32 reg_ch0_dst_a1 : 16;
    u32 : 16;
    // 0x8
    u32 reg_ch0_size0 : 16;
    u32 : 16;
    // 0x9
    u32 reg_ch0_size1 : 16;
    u32 : 16;
    // 0xA
    u32 reg_ch0_cmd0_low : 16;
    u32 : 16;
    // 0xB
    u32 reg_ch0_cmd0_high : 16;
    u32 : 16;
    // 0xC
    u32 reg_ch0_cmd1_low : 16;
    u32 : 16;
    // 0xD
    u32 reg_ch0_cmd1_high : 16;
    u32 : 16;
    // 0xE
    u32 reg_ch0_cmd2_low : 16;
    u32 : 16;
    // 0xF
    u32 reg_ch0_cmd2_high : 16;
    u32 : 16;
    // 0x10
    u32 reg_ch0_offset_en : 1;
    u32 : 31;
    // 0x11
    u32 : 32;
    // 0x12
    u32 reg_ch0_src_width_low : 16;
    u32 : 16;
    // 0x13
    u32 reg_ch0_src_width_high : 16;
    u32 : 16;
    // 0x14
    u32 reg_ch0_src_offset_low : 16;
    u32 : 16;
    // 0x15
    u32 reg_ch0_src_offset_high : 16;
    u32 : 16;
    // 0x16
    u32 reg_ch0_dst_width_low : 16;
    u32 : 16;
    // 0x17
    u32 reg_ch0_dst_width_high : 16;
    u32 : 16;
    // 0x18
    u32 reg_ch0_dst_offset_low : 16;
    u32 : 16;
    // 0x19
    u32 reg_ch0_dst_offset_high : 16;
    u32 : 16;
    // 0x1A
    u32 reg_ch0_src_a_msb : 4;
    u32 : 12;
    u32 : 16;
    // 0x1B
    u32 reg_ch0_dst_a_msb : 4;
    u32 : 12;
    u32 : 16;
    // 0x1C
    u32 reg_burst_length : 2;
    u32 : 30;
    // 0x1d
    u32 reg_dma_state : 8;
    u32 : 24;
} hal_bdma_register;

#if defined(__KERNEL__)
#ifdef CONFIG_BDMA_DEBUG
void hal_bdma_get_msg(struct hal_bdma *hal, struct bdma_debug *debug_msg)
{
    u16                         func      = 0;
    volatile hal_bdma_register *bdma_base = (hal_bdma_register *)hal->base;

    debug_msg->init = bdma_base->reg_ch0_int_en;

    if (bdma_base->reg_ch0_busy)
    {
        debug_msg->status = 1;
    }
    else
    {
        debug_msg->status = 0;
    }

    func = bdma_base->reg_ch0_src_sel & 0xF;
    func |= ((bdma_base->reg_ch0_dst_sel << 4) & 0xF0);
    func |= ((bdma_base->reg_ch0_replace_miu << 8) & 0xF00);

    switch (func)
    {
        case ((REG_BDMA_CH0_MIU0 | REG_BDMA_CH1_MIU0) << 8) | (REG_BDMA_DST_MIU_IMI_CH1 << 4)
            | REG_BDMA_SRC_MIU_IMI_CH0:
        case ((REG_BDMA_CH0_MIU0 | REG_BDMA_CH1_MIU1) << 8) | (REG_BDMA_DST_MIU_IMI_CH1 << 4)
            | REG_BDMA_SRC_MIU_IMI_CH0:
        case ((REG_BDMA_CH0_MIU1 | REG_BDMA_CH1_MIU0) << 8) | (REG_BDMA_DST_MIU_IMI_CH1 << 4)
            | REG_BDMA_SRC_MIU_IMI_CH0:
        case ((REG_BDMA_CH0_MIU1 | REG_BDMA_CH1_MIU1) << 8) | (REG_BDMA_DST_MIU_IMI_CH1 << 4)
            | REG_BDMA_SRC_MIU_IMI_CH0:
            debug_msg->src_sel = BDMA_SRC_MIU0;
            debug_msg->dst_sel = BDMA_DST_MIU0;
            break;
        case ((REG_BDMA_CH0_MIU0 | REG_BDMA_CH1_IMI) << 8) | (REG_BDMA_DST_MIU_IMI_CH1 << 4) | REG_BDMA_SRC_MIU_IMI_CH0:
        case ((REG_BDMA_CH0_MIU1 | REG_BDMA_CH1_IMI) << 8) | (REG_BDMA_DST_MIU_IMI_CH1 << 4) | REG_BDMA_SRC_MIU_IMI_CH0:
            debug_msg->src_sel = BDMA_SRC_MIU0;
            debug_msg->dst_sel = BDMA_DST_IMI;
            break;
        case ((REG_BDMA_CH0_IMI | REG_BDMA_CH1_MIU0) << 8) | (REG_BDMA_DST_MIU_IMI_CH1 << 4) | REG_BDMA_SRC_MIU_IMI_CH0:
        case ((REG_BDMA_CH0_IMI | REG_BDMA_CH1_MIU1) << 8) | (REG_BDMA_DST_MIU_IMI_CH1 << 4) | REG_BDMA_SRC_MIU_IMI_CH0:
            debug_msg->src_sel = BDMA_SRC_IMI;
            debug_msg->dst_sel = BDMA_DST_MIU0;
            break;
        case ((REG_BDMA_CH0_IMI | REG_BDMA_CH1_IMI) << 8) | (REG_BDMA_DST_MIU_IMI_CH1 << 4) | REG_BDMA_SRC_MIU_IMI_CH0:
            debug_msg->src_sel = BDMA_SRC_IMI;
            debug_msg->dst_sel = BDMA_DST_IMI;
            break;
        case ((REG_BDMA_CH1_MIU0) << 8) | (REG_BDMA_DST_MIU_IMI_CH1 << 4) | REG_BDMA_SRC_MEM_FILL:
        case ((REG_BDMA_CH1_MIU1) << 8) | (REG_BDMA_DST_MIU_IMI_CH1 << 4) | REG_BDMA_SRC_MEM_FILL:
            debug_msg->src_sel = BDMA_SRC_MEM;
            debug_msg->dst_sel = BDMA_DST_MIU0;
            break;
        case ((REG_BDMA_CH1_IMI) << 8) | (REG_BDMA_DST_MIU_IMI_CH1 << 4) | REG_BDMA_SRC_MEM_FILL:
            debug_msg->src_sel = BDMA_SRC_MEM;
            debug_msg->dst_sel = BDMA_DST_IMI;
            break;
        case ((REG_BDMA_CH1_MIU0) << 8) | (REG_BDMA_DST_MIU_IMI_CH1 << 4) | REG_BDMA_SRC_SPI:
            debug_msg->src_sel = BDMA_SRC_SPI;
            debug_msg->dst_sel = BDMA_DST_MIU0;
            break;
        case ((REG_BDMA_CH1_MIU0) << 8) | (REG_BDMA_SDT_FSP << 4) | REG_BDMA_SRC_MIU_IMI_CH1:
            debug_msg->src_sel = BDMA_SRC_MIU0;
            debug_msg->dst_sel = BDMA_DST_SPI;
            break;
        case ((REG_BDMA_CH1_IMI) << 8) | (REG_BDMA_DST_MIU_IMI_CH1 << 4) | REG_BDMA_SRC_SPI:
            debug_msg->src_sel = BDMA_SRC_SPI;
            debug_msg->dst_sel = BDMA_DST_IMI;
            break;
        case ((REG_BDMA_CH0_MIU0) << 8) | (REG_BDMA_DST_MIU_IMI_CH0 << 4) | REG_BDMA_SRC_MSPI0:
            debug_msg->src_sel = BDMA_SRC_MSPI0;
            debug_msg->dst_sel = BDMA_DST_MIU0;
            break;
        case ((REG_BDMA_CH0_MIU0) << 8) | (REG_BDMA_DST_MIU_IMI_CH0 << 4) | REG_BDMA_SRC_MSPI1:
            debug_msg->src_sel = BDMA_SRC_MSPI1;
            debug_msg->dst_sel = BDMA_DST_MIU0;
            break;
        case ((REG_BDMA_CH0_MIU0) << 8) | (REG_BDMA_DST_MSPI0 << 4) | REG_BDMA_SRC_MIU_IMI_CH0:
            debug_msg->src_sel = BDMA_SRC_MIU0;
            debug_msg->dst_sel = BDMA_DST_MSPI0;
            break;
        case ((REG_BDMA_CH0_MIU0) << 8) | (REG_BDMA_DST_MSPI1 << 4) | REG_BDMA_SRC_MIU_IMI_CH0:
            debug_msg->src_sel = BDMA_SRC_MIU0;
            debug_msg->dst_sel = BDMA_DST_MSPI1;
            break;
        case ((REG_BDMA_CH0_MIU0) << 8) | (REG_BDMA_DST_SEARCH << 4) | REG_BDMA_SRC_MIU_IMI_CH0:
            debug_msg->src_sel = BDMA_SRC_MIU0;
            debug_msg->dst_sel = BDMA_DST_SEARCH;
            break;
        case ((REG_BDMA_CH0_MIU0) << 8) | (REG_BDMA_DST_CRC << 4) | REG_BDMA_SRC_MIU_IMI_CH0:
            debug_msg->src_sel = BDMA_SRC_MIU0;
            debug_msg->dst_sel = BDMA_DST_CRC;
            break;
        default:
            debug_msg->src_sel = 0xFF;
            debug_msg->dst_sel = 0xFF;
    }
}
#endif
#endif

void hal_bdma_clear_int(struct hal_bdma *hal)
{
    volatile hal_bdma_register *bdma_base = (hal_bdma_register *)hal->base;

    bdma_base->reg_ch0_int_bdma = 1;
    bdma_base->reg_ch0_int_en   = 0;
    bdma_base->reg_ch0_done     = 1;
}

u8 hal_bdma_check_int(struct hal_bdma *hal)
{
    volatile hal_bdma_register *bdma_base = (hal_bdma_register *)hal->base;

    return bdma_base->reg_ch0_int_bdma;
}

void hal_bdma_clear_done(struct hal_bdma *hal)
{
    volatile hal_bdma_register *bdma_base = (hal_bdma_register *)hal->base;

    bdma_base->reg_ch0_done = 1;
}

void hal_bdma_stop(struct hal_bdma *hal)
{
    volatile hal_bdma_register *bdma_base = (hal_bdma_register *)hal->base;

    bdma_base->reg_ch0_int_en   = 0;
    bdma_base->reg_ch0_stop     = 1;
    bdma_base->reg_ch0_int_bdma = 1;
    bdma_base->reg_ch0_done     = 1;
}

u8 hal_bdma_check_done(struct hal_bdma *hal)
{
    volatile hal_bdma_register *bdma_base = (hal_bdma_register *)hal->base;

    return bdma_base->reg_ch0_done;
}

void hal_bdma_set_irq(struct hal_bdma *hal, u8 enable)
{
    volatile hal_bdma_register *bdma_base = (hal_bdma_register *)hal->base;

    bdma_base->reg_ch0_int_en = !!enable;
}

u8 hal_bdma_check_state(struct hal_bdma *hal)
{
    volatile hal_bdma_register *bdma_base = (hal_bdma_register *)hal->base;

    return bdma_base->reg_dma_state;
}

hal_bdma_err hal_bdma_transfer(struct hal_bdma *hal, bdma_param *param)
{
    u8                          wlast_loss = FALSE;
    volatile hal_bdma_register *bdma_base  = (hal_bdma_register *)hal->base;

    bdma_base->reg_ch0_busy     = 0x1;
    bdma_base->reg_ch0_int_bdma = 0x1;
    bdma_base->reg_ch0_done     = 0x1;

    switch ((param->eSrcSel << 16) | param->eDstSel)
    {
        case (BDMA_SRC_MIU0 << 16) | BDMA_DST_MIU0:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MIU_IMI_CH0;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_SRC_MIU_IMI_CH1;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH0_MIU0 | REG_BDMA_CH1_MIU0;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            wlast_loss                     = TRUE;
            break;
        case (BDMA_SRC_MIU0 << 16) | BDMA_DST_MIU1:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MIU_IMI_CH0;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_SRC_MIU_IMI_CH1;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH0_MIU0 | REG_BDMA_CH1_MIU1;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            wlast_loss                     = TRUE;
            break;
        case (BDMA_SRC_MIU1 << 16) | BDMA_DST_MIU0:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MIU_IMI_CH0;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_SRC_MIU_IMI_CH1;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH0_MIU1 | REG_BDMA_CH1_MIU0;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            wlast_loss                     = TRUE;
            break;
        case (BDMA_SRC_MIU1 << 16) | BDMA_DST_MIU1:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MIU_IMI_CH0;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_SRC_MIU_IMI_CH1;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH0_MIU1 | REG_BDMA_CH1_MIU1;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            wlast_loss                     = TRUE;
            break;
        case (BDMA_SRC_MIU0 << 16) | BDMA_DST_IMI:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MIU_IMI_CH0;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_SRC_MIU_IMI_CH1;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH0_MIU0 | REG_BDMA_CH1_IMI;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            break;
        case (BDMA_SRC_MIU1 << 16) | BDMA_DST_IMI:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MIU_IMI_CH0;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_SRC_MIU_IMI_CH1;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH0_MIU1 | REG_BDMA_CH1_IMI;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            break;
        case (BDMA_SRC_IMI << 16) | BDMA_DST_MIU0:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MIU_IMI_CH0;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_SRC_MIU_IMI_CH1;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH0_IMI | REG_BDMA_CH1_MIU0;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            wlast_loss                     = TRUE;
            break;
        case (BDMA_SRC_IMI << 16) | BDMA_DST_MIU1:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MIU_IMI_CH0;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_SRC_MIU_IMI_CH1;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH0_IMI | REG_BDMA_CH1_MIU1;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            wlast_loss                     = TRUE;
            break;
        case (BDMA_SRC_IMI << 16) | BDMA_DST_IMI:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MIU_IMI_CH0;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_SRC_MIU_IMI_CH1;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH0_IMI | REG_BDMA_CH1_IMI;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            break;
        case (BDMA_SRC_MEM << 16) | BDMA_DST_MIU0:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MEM_FILL;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_SRC_MIU_IMI_CH1;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH1_MIU0;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_4BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            wlast_loss                     = TRUE;
            break;
        case (BDMA_SRC_MEM << 16) | BDMA_DST_MIU1:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MEM_FILL;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_SRC_MIU_IMI_CH1;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH1_MIU1;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_4BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            wlast_loss                     = TRUE;
            break;
        case (BDMA_SRC_MEM << 16) | BDMA_DST_IMI:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MEM_FILL;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_SRC_MIU_IMI_CH1;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH1_IMI;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_4BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            break;
        case (BDMA_SRC_SPI << 16) | BDMA_DST_MIU0:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_SPI;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_SRC_MIU_IMI_CH1;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH1_MIU0;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_8BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            break;
        case (BDMA_SRC_MIU0 << 16) | BDMA_DST_SPI:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MIU_IMI_CH1;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_SDT_FSP;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH1_MIU0;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_4BYTE;
            break;
        case (BDMA_SRC_SPI << 16) | BDMA_DST_IMI:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_SPI;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_SRC_MIU_IMI_CH1;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH1_IMI;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_8BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            break;
        case (BDMA_SRC_MSPI0 << 16) | BDMA_DST_MIU0:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MSPI0;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_DST_MIU_IMI_CH0;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH0_MIU0;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            wlast_loss                     = TRUE;
            break;
        case (BDMA_SRC_MSPI1 << 16) | BDMA_DST_MIU0:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MSPI1;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_DST_MIU_IMI_CH0;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH0_MIU0;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            wlast_loss                     = TRUE;
            break;
        case (BDMA_SRC_MIU0 << 16) | BDMA_DST_MSPI0:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MIU_IMI_CH0;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_DST_MSPI0;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH0_MIU0;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            break;
        case (BDMA_SRC_MIU0 << 16) | BDMA_DST_MSPI1:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MIU_IMI_CH0;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_DST_MSPI1;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH0_MIU0;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            break;
        case (BDMA_SRC_MIU0 << 16) | BDMA_DST_SEARCH:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MIU_IMI_CH0;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_DST_SEARCH;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH0_MIU0;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_1BYTE;
            break;
        case (BDMA_SRC_MIU0 << 16) | BDMA_DST_CRC:
            bdma_base->reg_ch0_src_sel     = REG_BDMA_SRC_MIU_IMI_CH0;
            bdma_base->reg_ch0_dst_sel     = REG_BDMA_DST_CRC;
            bdma_base->reg_ch0_replace_miu = REG_BDMA_CH0_MIU0;
            bdma_base->reg_ch0_src_dw      = REG_BDMA_DATA_DEPTH_16BYTE;
            bdma_base->reg_ch0_dst_dw      = REG_BDMA_DATA_DEPTH_1BYTE;
            break;
        default:
            return HAL_BDMA_NO_SUPPORT;
    }

    // Set Source / Destination Address
    if (BDMA_SRC_MEM == param->eSrcSel)
    {
        bdma_base->reg_ch0_cmd0_low  = (U16)(param->u32Pattern & 0xFFFF);
        bdma_base->reg_ch0_cmd0_high = (U16)(param->u32Pattern >> 16);
        bdma_base->reg_ch0_src_a0    = (U16)((0x0000) & 0xFFFF);
        bdma_base->reg_ch0_src_a1    = (U16)((0x0000) & 0xFFFF);
#ifdef CONFIG_PHYS_ADDR_T_64BIT
        bdma_base->reg_ch0_src_a_msb = (U16)((0x0000) & 0xF);
#else
        bdma_base->reg_ch0_src_a_msb = 0x0;
#endif
    }
    else
    {
        bdma_base->reg_ch0_src_a0 = (U16)((param->pSrcAddr) & 0xFFFF);
        bdma_base->reg_ch0_src_a1 = (U16)(((param->pSrcAddr) >> 16) & 0xFFFF);
#ifdef CONFIG_PHYS_ADDR_T_64BIT
        bdma_base->reg_ch0_src_a_msb = (U16)(((param->pSrcAddr) >> 32) & 0xF);
#else
        bdma_base->reg_ch0_src_a_msb = 0x0;
#endif
    }

    if (BDMA_DST_CRC == param->eDstSel)
    {
        if (param->pstCrcst)
        {
            bdma_base->reg_ch0_cfg       = (param->pstCrcst->reflection ? 0x1 : 0x0);
            bdma_base->reg_ch0_cmd0_low  = (U16)(param->pstCrcst->polynomial & 0xFFFF);
            bdma_base->reg_ch0_cmd0_high = (U16)(param->pstCrcst->polynomial >> 16);
            bdma_base->reg_ch0_cmd1_low  = (U16)(0xFFFF);
            bdma_base->reg_ch0_cmd1_high = (U16)(0xFFFF);
            bdma_base->reg_ch0_dst_a0    = (U16)(0x0000);
            bdma_base->reg_ch0_dst_a1    = (U16)(0x0000);
#ifdef CONFIG_PHYS_ADDR_T_64BIT
            bdma_base->reg_ch0_dst_a_msb = (U16)(0x0000 & 0xF);
#else
            bdma_base->reg_ch0_dst_a_msb = 0x0;
#endif
        }
        else
        {
            return HAL_BDMA_ERROR;
        }
    }
    else if (BDMA_DST_SEARCH == param->eDstSel)
    {
        if (param->pstSearchst)
        {
            bdma_base->reg_ch0_cfg =
                ((param->pstSearchst->antimatch ? BIT0 : 0) | (param->pstSearchst->mobf ? BIT1 : 0));
            bdma_base->reg_ch0_cmd0_low  = (param->u32Pattern & 0xFFFF);
            bdma_base->reg_ch0_cmd0_high = (param->u32Pattern >> 16);
            bdma_base->reg_ch0_cmd1_low  = (param->pstSearchst->patternmask & 0xFFFF);
            bdma_base->reg_ch0_cmd1_high = (param->pstSearchst->patternmask >> 16);
            bdma_base->reg_ch0_cmd2_low  = (param->pstSearchst->mobfkey & 0xFFFF);
            bdma_base->reg_ch0_cmd2_high = (param->pstSearchst->mobfkey >> 16);
            bdma_base->reg_ch0_dst_a0    = (U16)(0x0000);
            bdma_base->reg_ch0_dst_a1    = (U16)(0x0000);
#ifdef CONFIG_PHYS_ADDR_T_64BIT
            bdma_base->reg_ch0_dst_a_msb = (U16)(0x0000 & 0xF);
#else
            bdma_base->reg_ch0_dst_a_msb = 0x0;
#endif
        }
        else
        {
            return HAL_BDMA_ERROR;
        }
    }
    else
    {
        bdma_base->reg_ch0_dst_a0 = (U16)((param->pDstAddr) & 0xFFFF);
        bdma_base->reg_ch0_dst_a1 = (U16)(((param->pDstAddr) >> 16) & 0xFFFF);
#ifdef CONFIG_PHYS_ADDR_T_64BIT
        bdma_base->reg_ch0_dst_a_msb = (U16)(((param->pDstAddr) >> 32) & 0xF);
#else
        bdma_base->reg_ch0_dst_a_msb = 0x0;
#endif
    }

    // Set Transfer Size
    bdma_base->reg_ch0_size0 = (U16)(param->u32TxCount & 0xFFFF);
    bdma_base->reg_ch0_size1 = (U16)(param->u32TxCount >> 16);

    /* Set LineOffset Attribute */
    if (param->bEnLineOfst == TRUE)
    {
        bdma_base->reg_ch0_src_width_low   = (U16)(param->pstLineOfst->u32SrcWidth & 0xFFFF);
        bdma_base->reg_ch0_src_width_high  = (U16)(param->pstLineOfst->u32SrcWidth >> 16);
        bdma_base->reg_ch0_src_offset_low  = (U16)(param->pstLineOfst->u32SrcOffset & 0xFFFF);
        bdma_base->reg_ch0_src_offset_high = (U16)(param->pstLineOfst->u32SrcOffset >> 16);
        bdma_base->reg_ch0_dst_width_low   = (U16)(param->pstLineOfst->u32DstWidth & 0xFFFF);
        bdma_base->reg_ch0_dst_width_high  = (U16)(param->pstLineOfst->u32DstWidth >> 16);
        bdma_base->reg_ch0_dst_offset_low  = (U16)(param->pstLineOfst->u32DstOffset & 0xFFFF);
        bdma_base->reg_ch0_dst_offset_high = (U16)(param->pstLineOfst->u32DstOffset >> 16);
        bdma_base->reg_ch0_offset_en       = 1;
    }
    else if (wlast_loss == TRUE)
    {
        bdma_base->reg_ch0_src_width_low   = 0x400;
        bdma_base->reg_ch0_src_width_high  = 0x0;
        bdma_base->reg_ch0_src_offset_low  = 0x400;
        bdma_base->reg_ch0_src_offset_high = 0x0;
        bdma_base->reg_ch0_dst_width_low   = 0x400;
        bdma_base->reg_ch0_dst_width_high  = 0x0;
        bdma_base->reg_ch0_dst_offset_low  = 0x400;
        bdma_base->reg_ch0_dst_offset_high = 0x0;
        bdma_base->reg_ch0_offset_en       = 1;
    }
    else
    {
        bdma_base->reg_ch0_offset_en = 0;
    }

    // Trigger
    bdma_base->reg_ch0_trig = 0x1;

    return HAL_BDMA_PROC_DONE;
}

u32 hal_bdma_get_search_result(struct hal_bdma *hal)
{
    u32                         value     = 0;
    volatile hal_bdma_register *bdma_base = (hal_bdma_register *)hal->base;

    if (bdma_base->reg_ch0_result0 == 0x0)
    {
        value = (bdma_base->reg_ch0_src_a0 | (bdma_base->reg_ch0_src_a1 << 16));
    }

    return value;
}

u32 hal_bdma_get_crc_result(struct hal_bdma *hal)
{
    u32                         value     = 0;
    volatile hal_bdma_register *bdma_base = (hal_bdma_register *)hal->base;

    if (bdma_base->reg_ch0_result0 == 0x0)
    {
        value = (bdma_base->reg_ch0_cmd1_low | (bdma_base->reg_ch0_cmd1_high << 16));
    }

    return value;
}

void hal_bdma_reset(void) {}
