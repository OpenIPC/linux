/*
 * hal_miu.h - Sigmastar
 *
 * Copyright (c) [2019~2020] SigmaStar Technology.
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
#ifndef __HAL_MIU_H__
#define __HAL_MIU_H__

#include "ms_platform.h"
#include "registers.h"

//=================================================================================================
//                                     Reg MIU Base Operation
//=================================================================================================
#define reg_miu_write(bank, offset, value) OUTREG16(GET_REG_ADDR(bank, offset), value)
#define reg_miu_write_32(bank, offset, value)    \
    reg_miu_write(bank, offset, value & 0xFFFF); \
    reg_miu_write(bank, offset + 1, value >> 16)

#define reg_miu_read(bank, offset)    INREG16(GET_REG_ADDR(bank, offset))
#define reg_miu_read_32(bank, offset) ((u32)reg_miu_read(bank, offset) | ((u32)reg_miu_read(bank, offset + 1) << 16))

#define reg_miu_write_mask(bank, offset, mask, value) \
    reg_miu_write(bank, offset, ((reg_miu_read(bank, offset) & (~(mask))) | (value)))
#define reg_miu_read_mask(bank, offset, mask) INREGMSK16(GET_REG_ADDR(bank, offset), mask)

#define reg_miu_set(bank, offset, value) SETREG16(GET_REG_ADDR(bank, offset), value)
#define reg_miu_clr(bank, offset, value) CLRREG16(GET_REG_ADDR(bank, offset), value)
#ifndef BIT
#define BIT(bit) (1 << (bit))
#endif
#define BITS_RANGE(range)           (BIT(((1)?range)+1) - BIT((0)?range))

//=================================================================================================
//                                     Reg MIU CLIENT
//=================================================================================================

#define GROUP(id)  (((id) >> 4) & 0xF)
#define CLIENT(id) ((id)&0xF)

#define REG_CLIENT_MASK_NORMAL            (0x23)
#define REG_CLIENT_URGENT_NORMAL          (0x24)
#define REG_CLIENT_PRIORITY_NORMAL        (0x2c)
#define REG_CLIENT_BURST_NORMAL           (0x2e)
#define REG_CLIENT_FLOWCTRL_ENABLE_NORMAL (0x20)
#define REG_CLIENT_FLOWCTRL_NORMAL        (0x2a)
#define REG_CLIENT_FLOWCTRL_FORCE         (0x0f)
#define REG_CLIENT_FLOWCTRL_FORCE_MASK    BIT(15)
#define MIU_RESET_PORT_OFFSET             (0xd)
#define MIU_LAST_DONE_Z_OFFSET            (0xe)

struct reg_miu_flowctrl_normal
{
    u32 id0 : 4;
    u32 id1 : 4;
    u32 mask_period : 8;
    u32 : 16;
};

#define REG_CLIENT_MASK_HIGH            (0x73)
#define REG_CLIENT_URGENT_HIGH          (0x74)
#define REG_CLIENT_PRIORITY_HIGH        (0x7c)
#define REG_CLIENT_BURST_HIGH           (0x76)
#define REG_CLIENT_FLOWCTRL_ENABLE_HIGH (0x70)
#define REG_CLIENT_FLOWCTRL_HIGH        (0x7a)

struct reg_miu_flowctrl_high
{
    u32 id0 : 3;
    u32 : 1;
    u32 id1 : 3;
    u32 : 1;
    u32 mask_period : 8;
    u32 : 16;
};

//=================================================================================================
//                                     Reg MIU DRAM
//=================================================================================================

#define REG_DRAM_SIZE       (0x69)
#define REG_DRAM_SIZE_MASK  BITS_RANGE(15 : 12)
#define REG_DRAM_SIZE_SHIFT (12)

#define REG_DRAM_FEQ_2133 (0x1a)
#define REG_DRAM_FEQ_1866 (0x1e)
#define REG_DRAM_FEQ_1600 (0x22)
#define REG_DRAM_FEQ_1333 (0x29)

#define REG_DRAM_STATUS (0x1)

#define REG_DRAM_FEQ_OFFSET (0x19)

enum reg_miu_dram_type
{
    REG_MIU_DRAM_DDR4   = 0,
    REG_MIU_DRAM_DDR3   = 1,
    REG_MIU_DRAM_DDR2   = 2,
    REG_MIU_DRAM_LPDDR4 = 4,
    REG_MIU_DRAM_LPDDR3 = 5,
    REG_MIU_DRAM_LPDDR2 = 6,
    REG_MIU_DRAM_UNKNOW = 15,
};

struct reg_miu_dram_status
{
    u32 dram_type : 2;
    u32 dram_bus : 2;
    u32 : 4;
    u32 data_ratio : 2;
    u32 : 6;
    u32 : 16;
};

//=================================================================================================
//                                     Reg MIU Protect
//=================================================================================================
// for protect
#define REG_PROTECT0_WRITE_ENABLE (0x69)
#define REG_PROTECT4_WRITE_ENABLE (0x6f)

#define REG_PROTECT0_INVERT       REG_PROTECT0_WRITE_ENABLE
#define REG_PROTECT4_INVERT       REG_PROTECT4_WRITE_ENABLE
#define REG_PROTECT0_INVERT_SHIFT (8)
#define REG_PROTECT4_INVERT_SHIFT (2)

#define REG_PROTECT0_ID0      (0x17)
#define REG_PROTECT0_ID0_MASK BITS_RANGE(6 : 0)
#define REG_PROTECT0_ID1_MASK BITS_RANGE(14 : 8)

struct reg_miu_protect_id
{
    u32 id0 : 7;
    u32 : 1;
    u32 id1 : 7;
    u32 : 1;
    u32 : 16;
};

#define REG_PROTECT0_ID_ENABLE (0x10)
#define REG_PROTECT4_ID_ENABLE (0x6E)

#define REG_PROTECT_ADDR_ALIGN (13)

#define REG_PROTECT0_START       (0x60)
#define REG_PROTECT0_END         (0x61)
#define REG_PROTECT0_START_17_16 (0x68)

#define REG_PROTECT4_START       (0x39)
#define REG_PROTECT4_END         (0x49)
#define REG_PROTECT4_START_17_16 (0x59)

#define REG_PROTECT_HIT_ADDR_LO (0x6d)
#define REG_PROTECT_HIT_ADDR_HI (0x6e)
#define REG_PROTECT_LOG         (0x6f)

struct reg_miu_protect_log
{
    u32 log_clr : 1;
    u32 irq_mask : 1;
    u32 : 2;
    u32 flag : 1;
    u32 block : 3;
    u32 id : 7;
    u32 out_off : 1;
    u32 : 16;
};

//=================================================================================================
//                                     Reg MIU CHIPTOP BIST
//=================================================================================================

#define REG_BIST_CHIPTOP_STATUS (0x70)
struct reg_miu_bist_chiptop_status
{
    u32 enable : 1;
    u32 : 3;
    u32 loop : 1;
    u32 : 3;
    u32 read_only : 1;
    u32 write_only : 1;
    u32 : 3;
    u32 fail : 2;
    u32 finish : 1;
    u32 : 16;
};

#define REG_BIST_CHIPTOP_BASE           (0x71)
#define REG_BIST_CHIPTOP_BASE_EXT       (0x6f)
#define REG_BIST_CHIPTOP_BASE_EXT_MASK  (BIT2 | BIT3)
#define REG_BIST_CHIPTOP_BASE_EXT_SHIFT (2)
#define REG_BIST_CHIPTOP_BASE_ALIGN     (13) // 8KB

#define REG_BIST_CHIPTOP_LENGTH_LO    (0x72)
#define REG_BIST_CHIPTOP_LENGTH_HI    (0x73)
#define REG_BIST_CHIPTOP_LENGTH_ALIGN (4) // 16B

#define REG_BIST_CHIPTOP_DATA    (0x74)
#define REG_BIST_CHIPTOP_BUS_SEL (0x7f)

//=================================================================================================
//                                     Reg MIU GROUP BIST
//=================================================================================================

#define REG_BIST_GROUP_STATUS (0x50)
struct reg_miu_bist_group_status
{
    u32 enable : 1;
    u32 mode : 2;
    u32 inv : 1;
    u32 loop : 1;
    u32 read_only : 1;
    u32 write_only : 1;
    u32 : 1;
    u32 burst_len : 2;
    u32 cmd_len : 2;
    u32 addr_sel : 3;
    u32 : 17;
};

#define REG_BIST_GROUP_DATA_BYTE    (0x51)
#define REG_BIST_GROUP_LENGTH_LO    (0x54)
#define REG_BIST_GROUP_LENGTH_HI    (0x55)
#define REG_BIST_GROUP_LENGTH_ALIGN (4) // 16B
#define REG_BIST_GROUP_DATA         (0x56)
#define REG_BIST_GROUP_BASE_LO      (0x57)
#define REG_BIST_GROUP_BASE_HI      (0x58)
#define REG_BIST_GROUP_BASE_ALIGN   (10) // 1KB

#define REG_BIST_GROUP_RESULT (0x59)
struct reg_miu_bist_group_result
{
    u32 fail : 2;
    u32 finish : 1;
    u32 clear : 1;
    u32 reset : 1;
    u32 : 27;
};

//=================================================================================================
//                                     Reg MIU BW
//=================================================================================================

#define REG_MIU_BW_DEBUG_SEL_LO (0xd)
#define REG_MIU_BW_DEBUG_SEL_HI (0x15)
#define REG_MIU_BW_DEBUG_BUS    (0xe)
#define REG_MIU_BW_SUM_STEP     (0x29)

#define REG_MIU_BW_CMD_MASK (0x00ff)

#define BW_CMD_RW_MODE (0x0000)
#define BW_CMD_WO_MODE BIT(14)
#define BW_CMD_RO_MODE BIT(15)

#define BW_CMD_RESET        (0x00)
#define BW_CMD_EXIT         (0x40)
#define BW_CMD_GET_EFFI_AVG (0x35)
#define BW_CMD_GET_BW_AVG   (0x41)
#define BW_CMD_GET_BW_MAX   (0x51)
#define BW_CMD_GET_UTIL_AVG (0x21)
#define BW_CMD_GET_UTIL_MAX (0x61)

struct reg_miu_bw
{
};

//=================================================================================================
//                                     Reg MIU API
//=================================================================================================
// reg_miu_client
void reg_miu_client_set_burst_normal(u16 id, bool write, u32 burst);
u32  reg_miu_client_get_burst_normal(u16 id, bool write);

void reg_miu_client_set_priority_normal(u16 id, bool write, u32 priority);
u32  reg_miu_client_get_priority_normal(u16 id, bool write);

void reg_miu_client_set_mask_normal(u16 id, bool write, bool mask);
bool reg_miu_client_get_mask_normal(u16 id, bool write);

void reg_miu_client_set_urgent_normal(u16 id, bool write, bool urgent);
bool reg_miu_client_get_urgent_normal(u16 id, bool write);

int reg_miu_client_set_flowctrl_normal(u16 id, bool enable, u32 mask_period, u32 pass_period);
u32 reg_miu_client_get_mask_period_normal(u16 id);
u32 reg_miu_client_get_pass_period_normal(u16 id);

// reg_miu_client
void reg_miu_client_set_burst_high(u16 id, bool write, u32 burst);
u32  reg_miu_client_get_burst_high(u16 id, bool write);

void reg_miu_client_set_priority_high(u16 id, bool write, u32 priority);
u32  reg_miu_client_get_priority_high(u16 id, bool write);

void reg_miu_client_set_mask_high(u16 id, bool write, bool mask);
bool reg_miu_client_get_mask_high(u16 id, bool write);

void reg_miu_client_set_urgent_high(u16 id, bool write, bool urgent);
bool reg_miu_client_get_urgent_high(u16 id, bool write);

int reg_miu_client_set_flowctrl_high(u16 id, bool enable, u32 mask_period, u32 pass_period);
u32 reg_miu_client_get_mask_period_high(u16 id);
u32 reg_miu_client_get_pass_period_high(u16 id);

// reg_miu_dram
u32  reg_miu_dram_get_size(void);
void reg_miu_dram_set_size(u32 size);
u32  reg_miu_dram_get_freq(void);
u32  reg_miu_dram_get_pll(void);
u8   reg_miu_dram_get_type(void);
u8   reg_miu_dram_get_data_rate(void);
u8   reg_miu_dram_get_bus_width(void);
u8   reg_miu_dram_get_ssc(void);

// reg_miu_protect
int  reg_miu_protect_set_id_list(u16* ids, int num);
int  reg_miu_protect_get_id_list(u16* ids, int num);
int  reg_miu_protect_set_id_enable(int index, u16 id_enable);
u32  reg_miu_protect_get_id_enable(int index);
int  reg_miu_protect_set_addr(int index, ss_phys_addr_t start, ss_phys_addr_t end);
int  reg_miu_protect_get_addr(int index, ss_phys_addr_t* start, ss_phys_addr_t* end);
int  reg_miu_protect_set_invert(int index, int invert);
bool reg_miu_protect_get_invert(int index);
int  reg_miu_protect_set_enable(int index, int enable);
bool reg_miu_protect_get_enable(int index);
int reg_miu_protect_block(int index, bool enable, bool invert, ss_phys_addr_t start, ss_phys_addr_t end, u16 id_enable);
int reg_miu_protect_flag(bool mmu);
int reg_miu_protect_hit_block(bool mmu);
int reg_miu_protect_hit_id(bool mmu);
int reg_miu_protect_irq_mask(bool mmu, int mask);
int reg_miu_protect_log_clr(bool mmu, int clr);
ss_phys_addr_t reg_miu_protect_hit_addr(bool mmu);
u32            reg_miu_client_module_reset(u16 id, bool write);

#if defined(CONFIG_MIU_HW_MMU)
void reg_miu_mmu_set_page_size(u8 page_size);
void reg_miu_mmu_set_region(u16 vpa_region, u16 pa_region);
void reg_miu_mmu_set_entry(u16 vpa_entry, u16 pa_entry);
u16  reg_miu_mmu_get_entry(u16 vpa_entry);
void reg_miu_mmu_enable(bool enable);
void reg_miu_mmu_reset(void);
#endif

// reg_miu_bist
void reg_miu_bist_init(u32 group_bank, u32 effi_bank);
void reg_miu_bist_set_base(u32 effi_bank, ss_miu_addr_t addr);
void reg_miu_bist_set_length(u32 effi_bank, u32 length);
void reg_miu_bist_set_loop(u32 effi_bank, bool loop);
void reg_miu_bist_set_rw_only(u32 effi_bank, bool read_only);
void reg_miu_bist_start(u32 effi_bank);
void reg_miu_bist_stop(u32 effi_bank);
u16  reg_miu_bist_get_result(u32 effi_bank);
bool reg_miu_bist_is_finish(u32 effi_bank);
bool reg_miu_bist_is_success(u32 effi_bank);

// reg_miu_bw
void reg_miu_bw_init(u8 id, u16 mode);
void reg_miu_bw_exit(void);
void reg_miu_bw_config(int cmd);
u16  reg_miu_bw_read(void);

#endif // #ifndef __HAL_MIU_H__
