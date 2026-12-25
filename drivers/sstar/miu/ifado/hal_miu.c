/*
 * hal_miu.c - Sigmastar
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

#include "hal_miu.h"
#include <cam_os_wrapper.h>

//=================================================================================================
//                                     REG MIU CLIENT Function
//=================================================================================================
void reg_miu_client_set_burst_normal(u16 id, bool write, u32 burst)
{
    u32 offset = REG_CLIENT_BURST_NORMAL + (GROUP(id) * 0x10);
    reg_miu_write_mask(BASE_REG_MIU_DIG, offset, BIT(CLIENT(id)), burst << CLIENT(id));
}

u32 reg_miu_client_get_burst_normal(u16 id, bool write)
{
    u32 offset = REG_CLIENT_BURST_NORMAL + GROUP(id) * 0x10;
    return reg_miu_read_mask(BASE_REG_MIU_DIG, offset, BIT(CLIENT(id))) >> CLIENT(id);
}

void reg_miu_client_set_priority_normal(u16 id, bool write, u32 priority)
{
    u32 offset = REG_CLIENT_PRIORITY_NORMAL + GROUP(id) * 0x10;
    reg_miu_write_mask(BASE_REG_MIU_DIG, offset, BIT(CLIENT(id)), priority << CLIENT(id));
}

u32 reg_miu_client_get_priority_normal(u16 id, bool write)
{
    u32 offset = REG_CLIENT_PRIORITY_NORMAL + GROUP(id) * 0x10;
    return reg_miu_read_mask(BASE_REG_MIU_DIG, offset, BIT(CLIENT(id))) >> CLIENT(id);
}

void reg_miu_client_set_mask_normal(u16 id, bool write, bool mask)
{
    u32 offset = REG_CLIENT_MASK_NORMAL + GROUP(id) * 0x10;
    reg_miu_write_mask(BASE_REG_MIU_DIG, offset, BIT(CLIENT(id)), mask << CLIENT(id));
}

bool reg_miu_client_get_mask_normal(u16 id, bool write)
{
    u32 offset = REG_CLIENT_MASK_NORMAL + GROUP(id) * 0x10;
    return reg_miu_read_mask(BASE_REG_MIU_DIG, offset, BIT(CLIENT(id)));
}

void reg_miu_client_set_urgent_normal(u16 id, bool write, bool urgent)
{
    u32 offset = REG_CLIENT_URGENT_NORMAL + GROUP(id) * 0x10;
    reg_miu_write_mask(BASE_REG_MIU_DIG, offset, BIT(CLIENT(id)), urgent << CLIENT(id));
}

bool reg_miu_client_get_urgent_normal(u16 id, bool write)
{
    u32 offset = REG_CLIENT_URGENT_NORMAL + GROUP(id) * 0x10;
    return reg_miu_read_mask(BASE_REG_MIU_DIG, offset, BIT(CLIENT(id)));
}

void reg_miu_client_flowctrl_set_force(void)
{
    reg_miu_clr(BASE_REG_MIU_DIG, REG_CLIENT_FLOWCTRL_FORCE, REG_CLIENT_FLOWCTRL_FORCE_MASK);
}

struct reg_miu_flowctrl_normal* reg_miu_flowctrl_normal(u16 group, u16 index)
{
    u32 offset = REG_CLIENT_FLOWCTRL_NORMAL + (group * 0x10) + index;
    return (struct reg_miu_flowctrl_normal*)IO_ADDRESS(GET_REG_ADDR(BASE_REG_MIU_DIG, offset));
}

bool reg_miu_client_flowctrl_get_enable_normal(u16 group, u16 index)
{
    u32 offset = REG_CLIENT_FLOWCTRL_ENABLE_NORMAL + (group * 0x10);
    return reg_miu_read_mask(BASE_REG_MIU_DIG, offset, BIT(index + 8));
}

void reg_miu_client_flowctrl_set_enable_normal(u16 group, u16 index, bool enable)
{
    u32 offset = REG_CLIENT_FLOWCTRL_ENABLE_NORMAL + (group * 0x10);
    reg_miu_write_mask(BASE_REG_MIU_DIG, offset, BIT(index + 8), enable << (index + 8));
}

int reg_miu_client_disable_flowctrl_normal(u16 id)
{
    int                             i;
    struct reg_miu_flowctrl_normal* flow;

    for (i = 0; i < 2; i++)
    {
        if (reg_miu_client_flowctrl_get_enable_normal(GROUP(id), i))
        {
            flow = reg_miu_flowctrl_normal(GROUP(id), i);
            if (flow->id0 == CLIENT(id))
            {
                reg_miu_client_flowctrl_set_enable_normal(GROUP(id), i, false);
                flow->id0         = 0;
                flow->id1         = 0;
                flow->mask_period = 0;
                return 0;
            }
        }
    }

    return -1;
}

int reg_miu_client_enable_flowctrl_normal(u16 id, u32 mask_period, u32 pass_period)
{
    int                             i;
    struct reg_miu_flowctrl_normal* flow;

    for (i = 0; i < 2; i++)
    {
        if (!reg_miu_client_flowctrl_get_enable_normal(GROUP(id), i))
        {
            flow              = reg_miu_flowctrl_normal(GROUP(id), i);
            flow->id0         = CLIENT(id);
            flow->id1         = CLIENT(id);
            flow->mask_period = mask_period;
            reg_miu_client_flowctrl_set_enable_normal(GROUP(id), i, true);
            reg_miu_client_flowctrl_set_force();
            return 0;
        }
    }

    return -1;
}

int reg_miu_client_set_flowctrl_normal(u16 id, bool enable, u32 mask_period, u32 pass_period)
{
    if (!enable)
    {
        return reg_miu_client_disable_flowctrl_normal(id);
    }

    reg_miu_client_disable_flowctrl_normal(id);
    return reg_miu_client_enable_flowctrl_normal(id, mask_period, pass_period);
}

u32 reg_miu_client_get_mask_period_normal(u16 id)
{
    int                             i;
    struct reg_miu_flowctrl_normal* flow;

    for (i = 0; i < 2; i++)
    {
        if (reg_miu_client_flowctrl_get_enable_normal(GROUP(id), i))
        {
            flow = reg_miu_flowctrl_normal(GROUP(id), i);
            if (flow->id0 == CLIENT(id))
            {
                return flow->mask_period;
            }
        }
    }

    return 0;
}

u32 reg_miu_client_get_pass_period_normal(u16 id)
{
    int                             i;
    struct reg_miu_flowctrl_normal* flow;

    for (i = 0; i < 2; i++)
    {
        if (reg_miu_client_flowctrl_get_enable_normal(GROUP(id), i))
        {
            flow = reg_miu_flowctrl_normal(GROUP(id), i);
            if (flow->id0 == CLIENT(id))
            {
                return 1;
            }
        }
    }

    return 0;
}

void reg_miu_client_set_burst_high(u16 id, bool write, u32 burst)
{
    u16 mask  = (id & 0x1) ? 0xFF00 : 0x00FF;
    u16 shift = (id & 0x1) ? 8 : 0;
    reg_miu_write_mask(BASE_REG_MIU_ARB, REG_CLIENT_BURST_HIGH + (CLIENT(id) >> 1), mask, burst << shift);
}

u32 reg_miu_client_get_burst_high(u16 id, bool write)
{
    u16 mask  = (id & 0x1) ? 0xFF00 : 0x00FF;
    u16 shift = (id & 0x1) ? 8 : 0;
    return reg_miu_read_mask(BASE_REG_MIU_ARB, REG_CLIENT_BURST_HIGH + (CLIENT(id) >> 1), mask) >> shift;
}

void reg_miu_client_set_priority_high(u16 id, bool write, u32 priority)
{
    u16 offset = (CLIENT(id) + 3) << 1;
    u16 mask   = BITS_RANGE((offset + 1) : (offset));

    reg_miu_write_mask(BASE_REG_MIU_ARB, REG_CLIENT_PRIORITY_HIGH, mask, priority << offset);
}

u32 reg_miu_client_get_priority_high(u16 id, bool write)
{
    u16 offset = (CLIENT(id) + 3) << 1;
    u16 mask   = BITS_RANGE((offset + 1) : (offset));

    return reg_miu_read_mask(BASE_REG_MIU_ARB, REG_CLIENT_PRIORITY_HIGH, mask) >> offset;
}

void reg_miu_client_set_mask_high(u16 id, bool write, bool mask)
{
    id = CLIENT(id) + 3;
    reg_miu_write_mask(BASE_REG_MIU_ARB, REG_CLIENT_MASK_HIGH, BIT(id), mask << id);
}

bool reg_miu_client_get_mask_high(u16 id, bool write)
{
    id = CLIENT(id) + 3;
    return reg_miu_read_mask(BASE_REG_MIU_ARB, REG_CLIENT_MASK_HIGH, BIT(id));
}

void reg_miu_client_set_urgent_high(u16 id, bool write, bool urgent)
{
    id = CLIENT(id) + 3;
    reg_miu_write_mask(BASE_REG_MIU_ARB, REG_CLIENT_URGENT_HIGH, BIT(id), urgent << id);
}

bool reg_miu_client_get_urgent_high(u16 id, bool write)
{
    id = CLIENT(id) + 3;
    return reg_miu_read_mask(BASE_REG_MIU_ARB, REG_CLIENT_URGENT_HIGH, BIT(id));
}

struct reg_miu_flowctrl_high* reg_miu_flowctrl_high(u16 id)
{
    return (struct reg_miu_flowctrl_high*)IO_ADDRESS(
        GET_REG_ADDR(BASE_REG_MIU_ARB, REG_CLIENT_FLOWCTRL_HIGH + CLIENT(id)));
}

int reg_miu_client_set_flowctrl_high(u16 id, bool enable, u32 mask_period, u32 pass_period)
{
    u16                           shift = CLIENT(id) + 8;
    struct reg_miu_flowctrl_high* flow  = reg_miu_flowctrl_high(id);

    flow->id0         = CLIENT(id) + 3;
    flow->id1         = CLIENT(id) + 3;
    flow->mask_period = mask_period;
    reg_miu_write_mask(BASE_REG_MIU_ARB, REG_CLIENT_FLOWCTRL_ENABLE_HIGH, BIT(shift), enable << shift);
    reg_miu_client_flowctrl_set_force();

    return 0;
}

u32 reg_miu_client_get_mask_period_high(u16 id)
{
    return reg_miu_flowctrl_high(id)->mask_period;
}

u32 reg_miu_client_get_pass_period_high(u16 id)
{
    return reg_miu_client_get_mask_period_high(id) ? 1 : 0;
}

/*
 * 1. ip reset
 * 2. riu_w 0x1012 0xd gval
 * 3. polling (riu_r 0x1012 0xe) & mask == 0
 * 4. wait 1ms
 */
u32 reg_miu_client_module_reset(u16 id, bool write)
{
    int       grp_id        = id & 0xF;
    int       grp           = (id >> 4) & 0xF;
    const u16 MaxRetryCount = 100;
    u16       RetryCount    = 0;
    u32       gval;
    u32       mask;

    gval = (grp << 14) | 0x70;
    mask = 1 << (15 - grp_id);

    // set reset for IVE miu port.
    reg_miu_write(BASE_REG_MIU_DIG, MIU_RESET_PORT_OFFSET, gval);

    // miu polling IP last done z = 0.
    while (RetryCount++ < MaxRetryCount && (0 != (reg_miu_read(BASE_REG_MIU_DIG, MIU_LAST_DONE_Z_OFFSET) & mask)))
    {
        CamOsUsDelay(1);
    }
    if ((reg_miu_read(BASE_REG_MIU_DIG, MIU_LAST_DONE_Z_OFFSET) & mask) != 0)
    {
        return -1;
    }

    // wait tRFC(max. 260ns)for rd read from dram.
    CamOsUsDelay(1);

    return 0;
}

//=================================================================================================
//                                     REG MIU DRAM Function
//=================================================================================================

u32 reg_miu_dram_get_size(void) // --> MB
{
    int size = reg_miu_read_mask(BASE_REG_MIU_DIG, REG_DRAM_SIZE, REG_DRAM_SIZE_MASK);
    size >>= REG_DRAM_SIZE_SHIFT;

    if (size == 0)
    {
        size = 11;
    }

    return 1 << size;
}

void reg_miu_dram_set_size(u32 size) // in MB
{
    if (size == 11)
    {
        size = 0;
    }

    reg_miu_write_mask(BASE_REG_MIU_DIG, REG_DRAM_SIZE, REG_DRAM_SIZE_MASK, size << REG_DRAM_SIZE_SHIFT);
}

u32 reg_miu_dram_get_freq(void)
{
    u32 feq = 0;

    feq = reg_miu_read(BASE_REG_ATOP_PA, REG_DRAM_FEQ_OFFSET);
    switch (feq)
    {
        case REG_DRAM_FEQ_2133:
            return 2133;
        case REG_DRAM_FEQ_1866:
            return 1866;
        case REG_DRAM_FEQ_1600:
            return 1600;
        case REG_DRAM_FEQ_1333:
            return 1333;
        default:
            return 0;
    }
}

u32 reg_miu_dram_get_pll(void)
{
    return 24 * reg_miu_read_mask(BASE_REG_MIUPLL_PA, 0x3, 0x00FF)
           / ((reg_miu_read_mask(BASE_REG_MIUPLL_PA, 0x3, 0x0700) >> 8) + 2);
}

static struct reg_miu_dram_status* reg_miu_dram_status(void)
{
    return (struct reg_miu_dram_status*)IO_ADDRESS(GET_REG_ADDR(BASE_REG_MIU_DIG, REG_DRAM_STATUS));
}

u8 reg_miu_dram_get_type(void)
{
    if (reg_miu_dram_status()->dram_type == 2)
    {
        return REG_MIU_DRAM_DDR2;
    }

    if (reg_miu_dram_status()->dram_type == 3)
    {
        return REG_MIU_DRAM_DDR3;
    }

    return REG_MIU_DRAM_UNKNOW;
}

u8 reg_miu_dram_get_data_rate(void)
{
    return 1 << reg_miu_dram_status()->data_ratio;
}

u8 reg_miu_dram_get_bus_width(void)
{
    return 16 * (reg_miu_dram_status()->dram_bus + 1);
}

u8 reg_miu_dram_get_ssc(void)
{
    return (reg_miu_read_mask(BASE_REG_ATOP_PA, 0x14, 0xC000) == 0x8000);
}

//=================================================================================================
//                                     REG MIU Protect Function
//=================================================================================================

int reg_miu_protect_set_id_list(u16* ids, int num)
{
    int                        i;
    struct reg_miu_protect_id* id =
        (struct reg_miu_protect_id*)IO_ADDRESS(GET_REG_ADDR(BASE_REG_MIU_DIG, REG_PROTECT0_ID0));

    for (i = 0; i < num; i += 2)
    {
        id->id0 = ids[i];
        id->id1 = ids[i + 1];
        id++;
    }

    return 0;
}

int reg_miu_protect_get_id_list(u16* ids, int num)
{
    int                        i;
    struct reg_miu_protect_id* id =
        (struct reg_miu_protect_id*)IO_ADDRESS(GET_REG_ADDR(BASE_REG_MIU_DIG, REG_PROTECT0_ID0));

    for (i = 0; i < num; i += 2)
    {
        ids[i]     = id->id0;
        ids[i + 1] = id->id1;
        id++;
    }

    return 0;
}

int reg_miu_protect_set_addr(int index, ss_phys_addr_t start, ss_phys_addr_t end)
{
    int shift = index << 2;
    start >>= REG_PROTECT_ADDR_ALIGN;
    end = (end >> REG_PROTECT_ADDR_ALIGN) - 1;

    if (index < 4)
    {
        reg_miu_write(BASE_REG_MIU_DIG, REG_PROTECT0_START + index * 2, start);
        reg_miu_write(BASE_REG_MIU_DIG, REG_PROTECT0_END + index * 2, end);

        reg_miu_write_mask(BASE_REG_MIU_DIG, REG_PROTECT0_START_17_16, 0x3 << shift, (start >> 16) << (shift));
        reg_miu_write_mask(BASE_REG_MIU_DIG, REG_PROTECT0_START_17_16, 0x3 << (shift + 2), (end >> 16) << (shift + 2));
    }
    else
    {
        reg_miu_write(BASE_REG_MIU_DIG, REG_PROTECT4_START, start);
        reg_miu_write(BASE_REG_MIU_DIG, REG_PROTECT4_END, end);

        reg_miu_write_mask(BASE_REG_MIU_DIG, REG_PROTECT4_START_17_16, 0x3, start >> 16);
        reg_miu_write_mask(BASE_REG_MIU_DIG, REG_PROTECT4_START_17_16, 0xC, end >> 16);
    }

    return 0;
}

int reg_miu_protect_get_addr(int index, ss_phys_addr_t* start, ss_phys_addr_t* end)
{
    int shift = 0;
    int hi_start, hi_end;
    if (index < 4)
    {
        shift  = index << 2;
        *start = reg_miu_read(BASE_REG_MIU_DIG, REG_PROTECT0_START + index * 2);
        *end   = reg_miu_read(BASE_REG_MIU_DIG, REG_PROTECT0_END + index * 2);

        hi_start = reg_miu_read_mask(BASE_REG_MIU_DIG, REG_PROTECT0_START_17_16, 0x3 << shift);
        hi_end   = reg_miu_read_mask(BASE_REG_MIU_DIG, REG_PROTECT0_START_17_16, 0x3 << (shift + 2));
    }
    else
    {
        *start = reg_miu_read(BASE_REG_MIU_DIG, REG_PROTECT4_START);
        *end   = reg_miu_read(BASE_REG_MIU_DIG, REG_PROTECT4_END);

        hi_start = reg_miu_read_mask(BASE_REG_MIU_DIG, REG_PROTECT4_START_17_16, 0x3 << shift);
        hi_end   = reg_miu_read_mask(BASE_REG_MIU_DIG, REG_PROTECT4_START_17_16, 0x3 << (shift + 2));
    }

    *start = (((hi_start >> shift) << 16) | *start) << REG_PROTECT_ADDR_ALIGN;
    *end   = (((hi_end >> (shift + 2)) << 16) | *end) << REG_PROTECT_ADDR_ALIGN;

    return 0;
}

int reg_miu_protect_set_id_enable(int index, u16 id_enable)
{
    if (index < 4)
    {
        reg_miu_write(BASE_REG_MIU_DIG, REG_PROTECT0_ID_ENABLE + index, id_enable);
    }
    else
    {
        reg_miu_write(BASE_REG_MIU_ARB, REG_PROTECT4_ID_ENABLE, id_enable);
    }

    return 0;
}

u32 reg_miu_protect_get_id_enable(int index)
{
    if (index < 4)
    {
        return reg_miu_read(BASE_REG_MIU_DIG, REG_PROTECT0_ID_ENABLE + index);
    }
    else
    {
        return reg_miu_read(BASE_REG_MIU_ARB, REG_PROTECT4_ID_ENABLE);
    }
}

int reg_miu_protect_set_enable(int index, int enable)
{
    if (index < 4)
    {
        reg_miu_write_mask(BASE_REG_MIU_DIG, REG_PROTECT0_WRITE_ENABLE, 0x1 << index, enable << index);
    }
    else
    {
        reg_miu_write_mask(BASE_REG_MIU_ARB, REG_PROTECT4_WRITE_ENABLE, 0x1, enable);
    }

    return 0;
}

bool reg_miu_protect_get_enable(int index)
{
    if (index < 4)
    {
        return reg_miu_read_mask(BASE_REG_MIU_DIG, REG_PROTECT0_WRITE_ENABLE, 0x1 << index);
    }
    else
    {
        return reg_miu_read_mask(BASE_REG_MIU_ARB, REG_PROTECT4_WRITE_ENABLE, 0x1);
    }
}

int reg_miu_protect_set_invert(int index, int invert)
{
    if (index < 4)
    {
        index += REG_PROTECT0_INVERT_SHIFT;
        reg_miu_write_mask(BASE_REG_MIU_DIG, REG_PROTECT0_INVERT, 0x1 << index, invert << index);
    }
    else
    {
        index = REG_PROTECT4_INVERT_SHIFT;
        reg_miu_write_mask(BASE_REG_MIU_ARB, REG_PROTECT4_INVERT, 0x1 << index, invert << index);
    }

    return 0;
}

bool reg_miu_protect_get_invert(int index)
{
    if (index < 4)
    {
        index += REG_PROTECT0_INVERT_SHIFT;
        return reg_miu_read_mask(BASE_REG_MIU_DIG, REG_PROTECT0_INVERT, 0x1 << index);
    }
    else
    {
        index = REG_PROTECT4_INVERT_SHIFT;
        return reg_miu_read_mask(BASE_REG_MIU_ARB, REG_PROTECT4_INVERT, 0x1 << index);
    }
}

int reg_miu_protect_block(int index, bool enable, bool invert, ss_phys_addr_t start, ss_phys_addr_t end, u16 id_enable)
{
    if (!enable)
    {
        reg_miu_protect_set_enable(index, enable);
        return 0;
    }

    reg_miu_protect_set_addr(index, start, end);
    reg_miu_protect_set_id_enable(index, id_enable);
    reg_miu_protect_set_invert(index, invert);
    reg_miu_protect_set_enable(index, enable);

    return 0;
}

static struct reg_miu_protect_log* reg_miu_protect_log(void)
{
    return (struct reg_miu_protect_log*)IO_ADDRESS(GET_REG_ADDR(BASE_REG_MIU_DIG, REG_PROTECT_LOG));
}

int reg_miu_protect_flag(bool mmu)
{
    return reg_miu_protect_log()->flag;
}

int reg_miu_protect_hit_block(bool mmu)
{
    return reg_miu_protect_log()->block;
}

int reg_miu_protect_hit_id(bool mmu)
{
    return reg_miu_protect_log()->id;
}

int reg_miu_protect_log_clr(bool mmu, int clr)
{
    reg_miu_protect_log()->log_clr = clr;
    return 0;
}

int reg_miu_protect_irq_mask(bool mmu, int mask)
{
    reg_miu_protect_log()->irq_mask = mask;
    return 0;
}

ss_phys_addr_t reg_miu_protect_hit_addr(bool mmu)
{
    ss_phys_addr_t lo_addr = reg_miu_read(BASE_REG_MIU_DIG, REG_PROTECT_HIT_ADDR_LO);
    ss_phys_addr_t hi_addr = reg_miu_read(BASE_REG_MIU_DIG, REG_PROTECT_HIT_ADDR_HI);

    return (hi_addr << 16) | lo_addr;
}

//=================================================================================================
//                                     REG MIU MMU Function
//=================================================================================================

#if defined(CONFIG_MIU_HW_MMU)
void reg_miu_mmu_set_page_size(u8 page_size) {}

void reg_miu_mmu_set_region(u16 vpa_region, u16 pa_region) {}
void reg_miu_mmu_set_entry(u16 vpa_entry, u16 pa_entry) {}

u16 reg_miu_mmu_get_entry(u16 vpa_entry)
{
    return 1;
}

void reg_miu_mmu_enable(bool enable) {}

void reg_miu_mmu_reset(void) {}
#endif
//=================================================================================================
//                                     REG MIU BIST Function
//=================================================================================================

static bool reg_miu_bist_is_chip_top(u32 effi_bank)
{
    return effi_bank == BASE_REG_MIU_DIG;
}

static struct reg_miu_bist_chiptop_status* reg_miu_bist_chiptop(u32 effi_bank)
{
    return (struct reg_miu_bist_chiptop_status*)IO_ADDRESS(GET_REG_ADDR(effi_bank, REG_BIST_CHIPTOP_STATUS));
}

static struct reg_miu_bist_group_status* reg_miu_bist_group_status(u32 effi_bank)
{
    return (struct reg_miu_bist_group_status*)IO_ADDRESS(GET_REG_ADDR(effi_bank, REG_BIST_GROUP_STATUS));
}

static struct reg_miu_bist_group_result* reg_miu_bist_group_result(u32 effi_bank)
{
    return (struct reg_miu_bist_group_result*)IO_ADDRESS(GET_REG_ADDR(effi_bank, REG_BIST_GROUP_RESULT));
}

void reg_miu_bist_init(u32 group_bank, u32 effi_bank)
{
    if (reg_miu_bist_is_chip_top(effi_bank))
    {
        reg_miu_write(effi_bank, REG_BIST_CHIPTOP_STATUS, 0x0000);
        reg_miu_write(effi_bank, REG_BIST_CHIPTOP_BUS_SEL, 0x80e1);
        reg_miu_write(effi_bank, REG_BIST_CHIPTOP_DATA, 0x5a5b);
    }
    else
    {
        reg_miu_write(effi_bank, REG_BIST_GROUP_STATUS, 0x0000);                 // clear bist
        reg_miu_write_mask(group_bank, REG_ID_59, BIT15 | BIT14, BIT15 | BIT14); // Bist mux
        reg_miu_write(effi_bank, REG_BIST_GROUP_DATA_BYTE, 0xFFFF);
    }
}

void reg_miu_bist_set_base(u32 effi_bank, ss_miu_addr_t addr)
{
    if (reg_miu_bist_is_chip_top(effi_bank))
    {
        addr >>= REG_BIST_CHIPTOP_BASE_ALIGN;
        reg_miu_write(effi_bank, REG_BIST_CHIPTOP_BASE, addr & 0xFFFF);
        addr = (addr >> 16) << REG_BIST_CHIPTOP_BASE_EXT_SHIFT;
        reg_miu_write_mask(effi_bank, REG_BIST_CHIPTOP_BASE_EXT, REG_BIST_CHIPTOP_BASE_EXT_MASK, addr);
    }
    else
    {
        addr >>= REG_BIST_GROUP_BASE_ALIGN;
        reg_miu_write_32(effi_bank, REG_BIST_GROUP_BASE_LO, addr);
    }
}

void reg_miu_bist_set_length(u32 effi_bank, u32 length)
{
    if (reg_miu_bist_is_chip_top(effi_bank))
    {
        length >>= REG_BIST_CHIPTOP_LENGTH_ALIGN;
        reg_miu_write_32(effi_bank, REG_BIST_CHIPTOP_LENGTH_LO, length);
    }
    else
    {
        length >>= REG_BIST_GROUP_LENGTH_ALIGN;
        reg_miu_write_32(effi_bank, REG_BIST_GROUP_LENGTH_LO, length);
    }
}

void reg_miu_bist_set_loop(u32 effi_bank, bool loop)
{
    if (reg_miu_bist_is_chip_top(effi_bank))
    {
        reg_miu_bist_chiptop(effi_bank)->loop = loop;
    }
    else
    {
        reg_miu_bist_group_status(effi_bank)->loop = loop;
    }
}

void reg_miu_bist_set_rw_only(u32 effi_bank, bool read_only)
{
    if (reg_miu_bist_is_chip_top(effi_bank))
    {
        if (read_only)
            reg_miu_bist_chiptop(effi_bank)->read_only = 1;
        else
            reg_miu_bist_chiptop(effi_bank)->write_only = 1;
    }
    else
    {
        if (read_only)
            reg_miu_bist_group_status(effi_bank)->read_only = 1;
        else
            reg_miu_bist_group_status(effi_bank)->write_only = 1;
    }
}

static void reg_miu_bist_set_status(u32 effi_bank, bool start)
{
    if (reg_miu_bist_is_chip_top(effi_bank))
    {
        reg_miu_bist_chiptop(effi_bank)->enable = start;
    }
    else
    {
        reg_miu_bist_group_status(effi_bank)->enable = start;
    }
}

void reg_miu_bist_start(u32 effi_bank)
{
    reg_miu_bist_set_status(effi_bank, true);
}

void reg_miu_bist_stop(u32 effi_bank)
{
    reg_miu_bist_set_status(effi_bank, false);
}

u16 reg_miu_bist_get_result(u32 effi_bank)
{
    if (reg_miu_bist_is_chip_top(effi_bank))
    {
        return reg_miu_read(effi_bank, REG_BIST_CHIPTOP_STATUS) & 0xE000; // bit13 ~ bit15
    }
    else
    {
        return reg_miu_read(effi_bank, REG_BIST_GROUP_RESULT) & 0x0007; // bit0 ~ bit2
    }
}

bool reg_miu_bist_is_finish(u32 effi_bank)
{
    if (reg_miu_bist_is_chip_top(effi_bank))
    {
        if (reg_miu_bist_chiptop(effi_bank)->loop) // chiptop loop have not finish flag
        {
            return !reg_miu_bist_chiptop(effi_bank)->enable;
        }
        return reg_miu_bist_chiptop(effi_bank)->finish;
    }
    else
    {
        return reg_miu_bist_group_result(effi_bank)->finish;
    }

    return true;
}

bool reg_miu_bist_is_success(u32 effi_bank)
{
    if (reg_miu_bist_is_chip_top(effi_bank))
    {
        return reg_miu_bist_chiptop(effi_bank)->fail == 0;
    }
    else
    {
        return reg_miu_bist_group_result(effi_bank)->fail == 0;
    }
    return true;
}

//=================================================================================================
//                                     REG MIU BW Function
//=================================================================================================
void reg_miu_bw_init(u8 id, u16 mode)
{
    reg_miu_write(BASE_REG_MIU_DIG, REG_MIU_BW_SUM_STEP, 0);

    reg_miu_write(BASE_REG_MIU_DIG, REG_MIU_BW_DEBUG_SEL_LO, 0);
    reg_miu_write(BASE_REG_MIU_DIG, REG_MIU_BW_DEBUG_SEL_LO, ((id & 0x3F) << 8) | mode);
    reg_miu_write_mask(BASE_REG_MIU_DIG, REG_MIU_BW_DEBUG_SEL_HI, 0x0080, (id >> 6) << 7);
}

void reg_miu_bw_exit(void)
{
    // reg_miu_write_mask(BASE_REG_MIU_DIG, REG_MIU_BW_DEBUG_SEL_LO, REG_MIU_BW_CMD_MASK, BW_CMD_EXIT);
    reg_miu_write(BASE_REG_MIU_DIG, REG_MIU_BW_DEBUG_SEL_LO, 0);
}

void reg_miu_bw_config(int cmd)
{
    reg_miu_write_mask(BASE_REG_MIU_DIG, REG_MIU_BW_DEBUG_SEL_LO, REG_MIU_BW_CMD_MASK, cmd);
}

u16 reg_miu_bw_read(void)
{
    return reg_miu_read(BASE_REG_MIU_DIG, REG_MIU_BW_DEBUG_BUS);
}
