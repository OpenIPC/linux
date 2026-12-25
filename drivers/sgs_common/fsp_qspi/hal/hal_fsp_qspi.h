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

#ifndef _HAL_FSP_QSPI_H_
#define _HAL_FSP_QSPI_H_

struct fsp_qspi_ctrl_hal
{
    u8 rate_str;
    u8 rate_dtr;
    u8 need_autok;
    u8 need_phase;
    u8 have_phase;
    u8 phase;

    u8 setup_rate;
    u8 setup_cmd;
};

struct fsp_qspi_hal
{
    /* register bank */
    unsigned long fsp_base;
    unsigned long qspi_base;

    /* software flag */
    u8 fsp_interrupt_en;
    u8 bdma_interrupt_en;
    u8 polling_en;
    u8 cs_select;
    u8 rate;
    u8 cs_num;

    /* state machine */
    u8  wd_index;
    u8  rd_index;
    u16 wd_reg;
    u16 rd_reg;
    u16 wbf_cmd_size;
    u16 rbf_reply_size;
    u16 cs_timeout_en;
    u32 cs_timeout_value;

    struct fsp_qspi_ctrl_hal *ctrl;
    s32 (*wait_done)(struct fsp_qspi_hal *, u32);
    s32 (*wait_bdma_done)(struct fsp_qspi_hal *);
    void (*bdma_callback)(void *);
    void (*set_rate)(struct fsp_qspi_hal *, u32, u8);
};

struct fsp_qspi_command
{
    u8  cmd;
    u32 address;
    u8  addr_bytes;
    u8  dummy;
    u16 data_bytes;
    u16 value;
};

void hal_fsp_qspi_hw_wait_done(struct fsp_qspi_hal *hal);
void hal_fsp_qspi_clear_interrupt(struct fsp_qspi_hal *hal);
u8   hal_fsp_qspi_is_boot_storage(struct fsp_qspi_hal *hal);
void hal_fsp_qspi_init(struct fsp_qspi_hal *hal);
void hal_fsp_qspi_set_rate(struct fsp_qspi_hal *hal, u8 cs_select, u8 rate, u8 cmd);
void hal_fsp_qspi_set_phase(struct fsp_qspi_hal *hal, u8 phase);
u8   hal_fsp_qspi_try_phase(struct fsp_qspi_hal *hal, u8 (*parrtern_check)(void));
void hal_fsp_qspi_set_timeout(struct fsp_qspi_hal *hal, u8 enable, u32 val);
void hal_fsp_qspi_use_sw_cs(struct fsp_qspi_hal *hal, u8 enabled);
void hal_fsp_qspi_pull_cs(struct fsp_qspi_hal *hal, u8 pull_high);
void hal_fsp_qspi_chip_select(struct fsp_qspi_hal *hal, u8 cs_select, u8 cmd);
u8   hal_fsp_qspi_is_done(struct fsp_qspi_hal *hal);
u8   hal_fsp_qspi_check_status(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 *buf, u32 size, u32 timeout);
u32  hal_fsp_qspi_write(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 *buf, u32 size);
u32  hal_fsp_qspi_read(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 *buf, u32 size);
u32  hal_fsp_qspi_bdma_write(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 *buf, u32 size);
u32  hal_fsp_qspi_bdma_read(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 *buf, u32 size);
u32  hal_fsp_qspi_bdma_read_to_xzdec(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 *buf, u32 size);

u8 hal_fsp_qspi_get_cz_drv(struct fsp_qspi_hal *hal);
u8 hal_fsp_qspi_get_ck_drv(struct fsp_qspi_hal *hal);
u8 hal_fsp_qspi_get_di_drv(struct fsp_qspi_hal *hal);
u8 hal_fsp_qspi_get_do_drv(struct fsp_qspi_hal *hal);
u8 hal_fsp_qspi_get_hld_drv(struct fsp_qspi_hal *hal);
u8 hal_fsp_qspi_get_wpz_drv(struct fsp_qspi_hal *hal);

u8 hal_fsp_qspi_get_di_mode(struct fsp_qspi_hal *hal);
u8 hal_fsp_qspi_get_do_mode(struct fsp_qspi_hal *hal);
u8 hal_fsp_qspi_get_hld_mode(struct fsp_qspi_hal *hal);
u8 hal_fsp_qspi_get_wpn_mode(struct fsp_qspi_hal *hal);

#endif /* _HAL_FSP_QSPI_H_ */
