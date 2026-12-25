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

#include <drv_fsp_qspi_os_impl.h>
#include <hal_fsp_qspi.h>

#define HAL_FSP_USE_SINGLE_CMD 1
#define HAL_FSP_USE_TWO_CMDS   2
#define HAL_FSP_USE_THREE_CMDS 3

#define HAL_FSP_MAX_READ_BUF_CNT      10
#define HAL_FSP_MAX_WRITE_BUF_CNT     15
#define HAL_FSP_WRITE_BUF_JUMP_OFFSET 0x0A

#define HAL_FSP_CHK_NUM_WAITDONE 10000

#define HAL_REG_FSP_WRITE_BUFF         (0x60)
#define HAL_REG_FSP_READ_BUFF          (0x65)
#define HAL_REG_FSP_WRITE_BUFF2        (0x70)
#define HAL_FSP_REG_RW_BUF(hal, index) ((hal->fsp_base) + (((index) << 1) - ((index)&1)))

/* FSP_REG_SWITCH */
#define HAL_FSP_SWITCH_MODE_EN            (0x1)
#define HAL_FSP_SWITCH_2ND_MODE_EN        (0x1 << 4)
#define HAL_FSP_SWITCH_2ND_MODE_START_CNT (0xF)
#define HAL_FSP_SWITCH_2ND_MODE_SEL       (0x3)

/* FSP_REG_CTRL01 */
#define HAL_FSP_ENABLE            (0x1 << 0)
#define HAL_FSP_RESET             (0x1 << 1)
#define HAL_FSP_INT               (0x1 << 2)
#define HAL_FSP_ENABLE_SECOND_CMD (0x1 << 15)
#define HAL_FSP_ENABLE_THIRD_CMD  (0x1 << 14)
#define HAL_FSP_AUTOCHECK_EN      (0x1 << 13)
#define HAL_FSP_AUTOCHECK_CMD     (0x3 << 11)
#define HAL_FSP_AUTOCHECK_BIT     (0x7 << 8)

/* FSP_REG_CTRL23 */
#define HAL_FSP_ACCESS_MODE (0x3)
#define HAL_FSP_SINGLE_MODE (0x0)
#define HAL_FSP_DUAL_MODE   (0x2)
#define HAL_FSP_QUAD_MODE   (0x1)
/* FSP_REG_WBF_SIZE_OUTSIDE */
#define HAL_FSP_WBF_SIZE_OUTSIDE_SIZE (0x1FFF)
#define HAL_FSP_WBF_SIZE_OUTSIDE(x)   ((x)&0x1FFF)
/* FSP_REG_WBF_OUTSIDE */
#define HAL_FSP_WBF_REPLACED(x)      (x & 0xFF)
#define HAL_FSP_WBF_MODE(x)          ((x & 0xF) << 8)
#define HAL_FSP_WBF_OUTSIDE_EN       (1 << 12)
#define HAL_FSP_WBF_OUTSIDE_SRC_BDMA (0x00)
#define HAL_FSP_WBF_OUTSIDE_SRC(x)   ((x & 0x3) << 14)

/* QSPI_REG_SW_MODE */
#define HAL_QSPI_REG_SPI_SW_CS_EN        0x01
#define HAL_QSPI_REG_SPI_SW_CS_PULL_HIGH 0x02
/* QSPI_REG_TIMEOUT_CNT_CTRL */
#define HAL_QSPI_REG_SPI_TIMEOUT_EN  0x8000
#define HAL_QSPI_REG_SPI_TIMEOUT_RST 0x4000
/* QSPI_REG_CFG_CKG_SPI */
#define HAL_QSPI_USER_DUMMY_EN    0x10
#define HAL_QSPI_4_BYTE_ADDR_MODE 0x800
/* QSPI_REG_MODE_SEL */
#define HAL_QSPI_NORMAL_MODE 0x00
#define HAL_QSPI_FAST_READ   0x01
#define HAL_QSPI_CMD_3B      0x02
#define HAL_QSPI_CMD_BB      0x03
#define HAL_QSPI_CMD_ED      0x07
#define HAL_QSPI_CMD_6B      0x0A
#define HAL_QSPI_CMD_EB      0x0B
/* QSPI_REG_DEBUG_BUS_1 */
#define HAL_QSPI_REG_WAIT_SELECT_MODE (0x1F << 10)
/* QSPI_REG_CHIP_SELECT */
#define HAL_QSPI_CHIP_SELECT_MASK (0x3)
/* QSPI_REG_FUNC_SETTING_DEF0 */
#define HAL_QSPI_ADDR4_EN 0x4
#define HAL_QSPI_ADDR2_EN 0x800
#define HAL_QSPI_DUMMY_EN 0x1000

#define HAL_FSP_REG_SWITCH_MODE(hal)        ((hal->fsp_base) + ((0x00) << 2))
#define HAL_FSP_REG_SWITCH_MODE_CNT(hal)    ((hal->fsp_base) + ((0x01) << 2))
#define HAL_FSP_REG_SWITCH_MODE_SELECT(hal) ((hal->fsp_base) + ((0x02) << 2))
#define HAL_FSP_REG_HIGH_SPEED_DIV2_EN(hal) ((hal->fsp_base) + ((0x03) << 2))
#define HAL_FSP_REG_WRITE_SIZE(hal)         ((hal->fsp_base) + ((0x6A) << 2))
#define HAL_FSP_REG_READ_SIZE(hal)          ((hal->fsp_base) + ((0x6B) << 2))
#define HAL_FSP_REG_TRIGGER(hal)            ((hal->fsp_base) + ((0x6D) << 2))
#define HAL_FSP_REG_CTRL01(hal)             ((hal->fsp_base) + ((0x6C) << 2))
#define HAL_FSP_REG_DONE(hal)               ((hal->fsp_base) + ((0x6E) << 2))
#define HAL_FSP_REG_CLEAR_DONE(hal)         ((hal->fsp_base) + ((0x6F) << 2))
#define HAL_FSP_REG_CTRL23(hal)             ((hal->fsp_base) + ((0x75) << 2))
#define HAL_FSP_REG_CTRL4(hal)              ((hal->fsp_base) + ((0x76) << 2))
#define HAL_FSP_REG_WBF_SIZE_OUTSIDE(hal)   ((hal->fsp_base) + ((0x78) << 2))
#define HAL_FSP_REG_WBF_OUTSIDE(hal)        ((hal->fsp_base) + ((0x79) << 2))

#define HAL_QSPI_REG_SW_MODE(hal)                 ((hal->qspi_base) + ((0x0A) << 2))
#define HAL_QSPI_REG_FORCE_INPUT_IN_INTERVAL(hal) ((hal->qspi_base) + ((0x40) << 2))
#define HAL_QSPI_REG_DEF_DTR_1_4_4_L(hal)         ((hal->qspi_base) + ((0x42) << 2))
#define HAL_QSPI_REG_SPI_DTR_HIGHSPEED_MODE(hal)  ((hal->qspi_base) + ((0x47) << 2))
#define HAL_QSPI_REG_SPI_CMD_1_1_1_H(hal)         ((hal->qspi_base) + ((0x50) << 2))
#define HAL_QSPI_REG_TIMEOUT_CNT_VALUE(hal)       ((hal->qspi_base) + ((0x66) << 2))
#define HAL_QSPI_REG_TIMEOUT_CNT_CTRL(hal)        ((hal->qspi_base) + ((0x67) << 2))
#define HAL_QSPI_REG_CFG_CKG_SPI(hal)             ((hal->qspi_base) + ((0x70) << 2))
#define HAL_QSPI_REG_MODE_SEL(hal)                ((hal->qspi_base) + ((0x72) << 2))
#define HAL_QSPI_REG_DEBUG_BUS_1(hal)             ((hal->qspi_base) + ((0x77) << 2))
#define HAL_QSPI_REG_CHIP_SELECT(hal)             ((hal->qspi_base) + ((0x7A) << 2))
#define HAL_QSPI_REG_FUNC_SETTING_DEF0(hal)       ((hal->qspi_base) + ((0x7D) << 2))

#define HAL_QSPI_REG_FORCE_IO_INTERVAL(hal)     ((hal->qspi_base) + ((0x40) << 2))
#define HAL_QSPI_REG_FORCE_IO_INTERVAL_SDI_MASK BIT(11)
#define HAL_QSPI_REG_FORCE_IO_INTERVAL_SDO_MASK BIT(10)
#define HAL_QSPI_REG_FORCE_IO_INTERVAL_WPN_MASK BIT(8)
#define HAL_QSPI_REG_FORCE_IO_INTERVAL_HLD_MASK BIT(9)

#define HAL_PIU_NONPM_BASE       FSP_QSPI_IMPL_IO_ADDRESS(0x1F200E00)
#define HAL_SW_SPI_MASK_ACK_EN   (HAL_PIU_NONPM_BASE + (0x1a << 2))
#define HAL_SPI_BURST_CTRL_DEBUG (HAL_PIU_NONPM_BASE + (0x34 << 2))

#define HAL_OTP_BASE                       FSP_QSPI_IMPL_IO_ADDRESS(0x1F203E00)
#define HAL_OTP_CA53_BOOT_FROM_PM_SPI      (HAL_OTP_BASE + (0x30 << 2))
#define HAL_OTP_CA53_BOOT_FROM_PM_SPI_MASK (0x0003)

#define HAL_CLKGEN_BASE        FSP_QSPI_IMPL_IO_ADDRESS(0x1F207000)
#define HAL_CLKGEN_REG_CKG_SPI (HAL_CLKGEN_BASE + (0x32 << 2))

#define HAL_SPI_MCG_BASE  FSP_QSPI_IMPL_IO_ADDRESS(0x1F202C00)
#define HAL_QSPI_MCG_CTRL (HAL_SPI_MCG_BASE + (0x2c << 2))

#define HAL_ISP_MCG_BASE FSP_QSPI_IMPL_IO_ADDRESS(0x1F201400)
#define HAL_ISP_MCG_CTRL (HAL_ISP_MCG_BASE + (0x48 << 2))

#define HAL_SPI_CTRL_BASE        FSP_QSPI_IMPL_IO_ADDRESS(0x1F202C00)
#define HAL_SPI_CTRL_REG_CKG_SPI (HAL_SPI_CTRL_BASE + (0x2A << 2))

#define HAL_PAD_TOP                  FSP_QSPI_IMPL_IO_ADDRESS(0x1F207800)
#define HAL_PAD_TOP_REG_QSPICZ2_MODE (HAL_PAD_TOP + (0x7D << 2))

#define HAL_EMMCPLL_BASE      FSP_QSPI_IMPL_IO_ADDRESS(0x1F207200)
#define HAL_EMMCPLL_REG_CLKPH (HAL_EMMCPLL_BASE + (0x31 << 2))
#define HAL_EMMCPLL_REG_TEST  (HAL_EMMCPLL_BASE + (0x39 << 2))

#define HAL_READ_BYTE(_reg_)         (*(volatile unsigned char *)_reg_)
#define HAL_WRITE_BYTE(_reg_, _val_) ((*(volatile unsigned char *)_reg_) = (unsigned char)(_val_))
#define HAL_WRITE_BYTE_MASK(_reg_, _val_, mask) \
    ((*(volatile unsigned char *)_reg_) =       \
         ((*(volatile unsigned char *)_reg_) & ~(mask)) | ((unsigned char)(_val_) & (mask)))
#define HAL_READ_WORD(_reg_)         (*(volatile unsigned short *)_reg_)
#define HAL_WRITE_WORD(_reg_, _val_) ((*(volatile unsigned short *)_reg_) = (unsigned short)(_val_))
#define HAL_WRITE_WORD_MASK(_reg_, _val_, mask) \
    ((*(volatile unsigned short *)_reg_) =      \
         ((*(volatile unsigned short *)_reg_) & ~(mask)) | ((unsigned short)(_val_) & (mask)))

void __attribute__((weak)) spipll_133m_init(void) {}
void __attribute__((weak)) spipll_160m_init(void) {}
void __attribute__((weak)) spipll_172m_init(void) {}
void __attribute__((weak)) spipll_208m_init(void) {}
void __attribute__((weak)) spipll_216m_init(void) {}

static void hal_fsp_qspi_reset(struct fsp_qspi_hal *hal, u8 cmd_cnt)
{
    u16 u16_fsp_ctrl0;

    u16_fsp_ctrl0 = HAL_FSP_ENABLE | HAL_FSP_RESET | HAL_FSP_INT;

    if (2 == cmd_cnt)
    {
        u16_fsp_ctrl0 |= HAL_FSP_ENABLE_SECOND_CMD;
    }
    else if (3 == cmd_cnt)
    {
        u16_fsp_ctrl0 |= HAL_FSP_ENABLE_THIRD_CMD;
    }

    HAL_WRITE_WORD(HAL_FSP_REG_CTRL01(hal), u16_fsp_ctrl0);
    HAL_WRITE_WORD(HAL_FSP_REG_CTRL23(hal), 0);
    HAL_WRITE_WORD(HAL_FSP_REG_CTRL4(hal), 0);

    hal->wd_reg         = (HAL_REG_FSP_WRITE_BUFF << 1);
    hal->wd_index       = 0;
    hal->wbf_cmd_size   = 0;
    hal->rbf_reply_size = 0;
}

static u8 hal_fsp_qspi_set_wbf_size(struct fsp_qspi_hal *hal, u8 which, u32 count)
{
    u8 u8_count;

    u8_count = count & 0xFF;
    if (HAL_FSP_MAX_WRITE_BUF_CNT < count)
    {
        u8_count = HAL_FSP_MAX_WRITE_BUF_CNT;
    }

    hal->wbf_cmd_size |= u8_count << (4 * (which - 1));

    return u8_count;
}

static u8 hal_fsp_qspi_set_rbf_size(struct fsp_qspi_hal *hal, u8 which, u32 receive)
{
    u8 u8_rbf_size;

    u8_rbf_size = receive;

    if (HAL_FSP_MAX_READ_BUF_CNT < receive)
    {
        u8_rbf_size = HAL_FSP_MAX_READ_BUF_CNT;
    }

    hal->rbf_reply_size |= ((u8_rbf_size & 0xff) << (4 * (which - 1)));

    return u8_rbf_size;
}

static u8 hal_fsp_qspi_write_wbf(struct fsp_qspi_hal *hal, u8 *buf, u8 size)
{
    u8 bytes_written = 0;

    for (bytes_written = 0; HAL_FSP_MAX_WRITE_BUF_CNT > hal->wd_index && size > bytes_written; bytes_written++)
    {
        if (HAL_FSP_WRITE_BUF_JUMP_OFFSET == hal->wd_index)
        {
            hal->wd_reg = (HAL_REG_FSP_WRITE_BUFF2 << 1);
        }

        HAL_WRITE_BYTE(HAL_FSP_REG_RW_BUF(hal, hal->wd_reg), *buf);
        hal->wd_reg++;
        hal->wd_index++;
        buf++;
    }

    return bytes_written;
}

static u8 hal_fsp_qspi_read_rbf(struct fsp_qspi_hal *hal, u8 *buf, u8 size)
{
    u8 bytes_read;

    for (bytes_read = 0; size > bytes_read && HAL_FSP_MAX_READ_BUF_CNT > bytes_read; bytes_read++)
    {
        *buf = HAL_READ_BYTE(HAL_FSP_REG_RW_BUF(hal, (HAL_REG_FSP_READ_BUFF << 1) + bytes_read));
        buf++;
    }

    return bytes_read;
}

static void hal_fsp_qspi_trigger(struct fsp_qspi_hal *hal)
{
    HAL_WRITE_WORD(HAL_FSP_REG_WRITE_SIZE(hal), hal->wbf_cmd_size);
    HAL_WRITE_WORD(HAL_FSP_REG_READ_SIZE(hal), hal->rbf_reply_size);
    HAL_WRITE_WORD(HAL_FSP_REG_TRIGGER(hal), 0x1);
}

static u8 hal_fsp_qspi_wait_done(struct fsp_qspi_hal *hal, u32 timeout)
{
    // consider as it spend very long time to check if FSP done, so it may implment timeout method to improve
#if defined(CAM_OS_LINUX_KERNEL)
#if LINUX_VERSION_CODE < KERNEL_VERSION(4, 14, 0)
    ktime_t start_time = FSP_QSPI_IMPL_GET_TIME;
#else
    s64 start_time = FSP_QSPI_IMPL_GET_TIME;
#endif
#else
    s64 start_time = FSP_QSPI_IMPL_GET_TIME;
#endif

    if (timeout == 0)
    {
        timeout = HAL_FSP_WAIT_TIMEOUT_DEF;
    }

    if (hal->fsp_interrupt_en && !hal->polling_en)
    {
        if (hal->wait_done && !hal->wait_done(hal, timeout))
        {
            return 1;
        }
    }
    else
    {
        while (FSP_QSPI_IMPL_TIME_DIFF(FSP_QSPI_IMPL_GET_TIME, start_time) < timeout)
        {
            // Check done
            if (HAL_READ_WORD(HAL_FSP_REG_DONE(hal)) & 0x1)
            {
                return 1;
            }
        }
    }
    FSP_QSPI_IMPL_LOG_ERR("[FSP] wait fsp done timeout!!!\n");

    return 0;
}

void hal_fsp_qspi_clear_interrupt(struct fsp_qspi_hal *hal)
{
    HAL_WRITE_WORD(HAL_FSP_REG_CLEAR_DONE(hal), 0x1);
}

u8 hal_fsp_qspi_is_done(struct fsp_qspi_hal *hal)
{
    return HAL_READ_WORD(HAL_FSP_REG_DONE(hal)) & 0x1;
}

static void hal_fsp_qspi_clear_trigger(struct fsp_qspi_hal *hal)
{
    HAL_WRITE_WORD(HAL_FSP_REG_CLEAR_DONE(hal), 0x1);
    HAL_WRITE_WORD(HAL_FSP_REG_WRITE_SIZE(hal), 0);
    HAL_WRITE_WORD(HAL_FSP_REG_READ_SIZE(hal), 0);

    hal->wd_reg         = (HAL_REG_FSP_WRITE_BUFF << 1);
    hal->wd_index       = 0;
    hal->wbf_cmd_size   = 0;
    hal->rbf_reply_size = 0;
}

static u8 hal_fsp_qspi_cmd_to_read_mode(u8 cmd)
{
    u8 mode_cmd;

    switch (cmd)
    {
        case 0x03:
            mode_cmd = HAL_QSPI_NORMAL_MODE;
            break;
        case 0x0B:
            mode_cmd = HAL_QSPI_FAST_READ;
            break;
        case 0x3B:
            mode_cmd = HAL_QSPI_CMD_3B;
            break;
        case 0xBB:
            mode_cmd = HAL_QSPI_CMD_BB;
            break;
        case 0x6B:
            mode_cmd = HAL_QSPI_CMD_6B;
            break;
        case 0xEB:
            mode_cmd = HAL_QSPI_CMD_EB;
            break;
        case 0xEE:
        case 0xED:
            mode_cmd = HAL_QSPI_CMD_ED;
            break;
        default:
            mode_cmd = HAL_QSPI_NORMAL_MODE;
    }

    return mode_cmd;
}

static void hal_fsp_qspi_select_read_mode(struct fsp_qspi_hal *hal, u8 cmd, u8 addr_bytes, u8 dummy_cyc)
{
    u16 set              = 0;
    u16 cs_timeout_en    = hal->cs_timeout_en;
    u32 cs_timeout_value = hal->cs_timeout_value;

    set |= (addr_bytes == 2) ? HAL_QSPI_ADDR2_EN : ((addr_bytes == 4) ? HAL_QSPI_ADDR4_EN : 0);
    set |= (dummy_cyc > 0) ? HAL_QSPI_DUMMY_EN : 0;

    HAL_WRITE_WORD(HAL_QSPI_REG_FUNC_SETTING_DEF0(hal), set);

    if (addr_bytes == 4)
    {
        HAL_WRITE_WORD_MASK(HAL_QSPI_REG_CFG_CKG_SPI(hal), HAL_QSPI_4_BYTE_ADDR_MODE, HAL_QSPI_4_BYTE_ADDR_MODE);
    }
    else
    {
        HAL_WRITE_WORD_MASK(HAL_QSPI_REG_CFG_CKG_SPI(hal), 0, HAL_QSPI_4_BYTE_ADDR_MODE);
    }

    if (dummy_cyc > 0)
    {
        HAL_WRITE_WORD_MASK(HAL_QSPI_REG_CFG_CKG_SPI(hal), HAL_QSPI_USER_DUMMY_EN, HAL_QSPI_USER_DUMMY_EN);
        HAL_WRITE_WORD_MASK(HAL_QSPI_REG_CFG_CKG_SPI(hal), (dummy_cyc - 1), 0xF);
        HAL_WRITE_WORD_MASK(HAL_QSPI_REG_CFG_CKG_SPI(hal), (dummy_cyc > 16) ? 0x40 : 0x00, 0x40);
    }
    else
    {
        HAL_WRITE_WORD_MASK(HAL_QSPI_REG_CFG_CKG_SPI(hal), 0, HAL_QSPI_USER_DUMMY_EN);
    }

    HAL_WRITE_WORD(HAL_QSPI_REG_MODE_SEL(hal), hal_fsp_qspi_cmd_to_read_mode(cmd));

    if (cmd == 0xEE)
    {
        HAL_WRITE_WORD_MASK(HAL_QSPI_REG_FUNC_SETTING_DEF0(hal), 0x8, 0x8);
        HAL_WRITE_WORD_MASK(HAL_QSPI_REG_DEF_DTR_1_4_4_L(hal), 0xEE, 0xFF);
    }
    else if (cmd == 0x5A)
    {
        HAL_WRITE_WORD_MASK(HAL_QSPI_REG_FUNC_SETTING_DEF0(hal), 0x8, 0x8);
        HAL_WRITE_WORD_MASK(HAL_QSPI_REG_SPI_CMD_1_1_1_H(hal), cmd, 0x00FF);
    }

    if (!cs_timeout_en)
    {
        hal_fsp_qspi_set_timeout(hal, 1, cs_timeout_value);
    }

    while (HAL_QSPI_REG_WAIT_SELECT_MODE & HAL_READ_WORD(HAL_QSPI_REG_DEBUG_BUS_1(hal)))
    {
        ;
    }

    if (!cs_timeout_en)
    {
        hal_fsp_qspi_set_timeout(hal, cs_timeout_en, cs_timeout_value);
    }
}

static u8 hal_fsp_qspi_cmd_to_access_mode(u8 cmd)
{
    switch (cmd)
    {
        case 0x32:
        case 0x6B:
        case 0x34:
        case 0x38:
        case 0xEB:
            return HAL_FSP_QUAD_MODE;
        case 0x3B:
        case 0xBB:
            return HAL_FSP_DUAL_MODE;
        default:
            return HAL_FSP_SINGLE_MODE;
    }
}

static u8 hal_fsp_qspi_is_dtr_cmd(u8 cmd)
{
    switch (cmd)
    {
        case 0xED:
        case 0xEE:
            return 1;
        default:
            return 0;
    }
}

#ifdef CONFIG_SGS_FSP_QSPI_HWCS
static u8 hal_fsp_qspi_cmd_is_switch_mode(u8 cmd)
{
    switch (cmd)
    {
        case 0x32:
        case 0x34:
            return 2;
        default:
            return 0;
    }
}
#else
static u8 hal_fsp_qspi_is_read_data_cmd(u8 cmd)
{
    switch (cmd)
    {
        case 0x6B:
        case 0xEB:
        case 0x3B:
        case 0xBB:
        case 0x0B:
        case 0x03:
            return 1;
        default:
            return 0;
    }
}

static u8 hal_fsp_qspi_is_program_cmd(u8 cmd)
{
    switch (cmd)
    {
        case 0x32:
        case 0x02:
        case 0x38:
        case 0x34:
            return 1;
        default:
            return 0;
    }
}
#endif /* ifdef CONFIG_SGS_FSP_QSPI_HWCS */

static void hal_fsp_qspi_set_access_mode(struct fsp_qspi_hal *hal, u8 cmd)
{
    HAL_WRITE_WORD_MASK(HAL_FSP_REG_CTRL23(hal), hal_fsp_qspi_cmd_to_access_mode(cmd), HAL_FSP_ACCESS_MODE);
}

static u32 hal_fsp_qspi_enable_outside_wbf(struct fsp_qspi_hal *hal, u8 src, u8 which_wbf, u8 byte_replaced, u32 size)
{
    size = (size > HAL_FSP_WBF_SIZE_OUTSIDE_SIZE) ? HAL_FSP_WBF_SIZE_OUTSIDE_SIZE : size;

    HAL_WRITE_WORD(HAL_FSP_REG_WBF_OUTSIDE(hal), HAL_FSP_WBF_OUTSIDE_SRC(src) | HAL_FSP_WBF_OUTSIDE_EN
                                                     | HAL_FSP_WBF_MODE(which_wbf)
                                                     | HAL_FSP_WBF_REPLACED(byte_replaced));
    HAL_WRITE_WORD(HAL_FSP_REG_WBF_SIZE_OUTSIDE(hal), HAL_FSP_WBF_SIZE_OUTSIDE(size + 1));

    return size;
}

static void hal_fsp_qspi_disable_outside_wbf(struct fsp_qspi_hal *hal)
{
    HAL_WRITE_WORD(HAL_FSP_REG_WBF_OUTSIDE(hal), 0);
    HAL_WRITE_WORD(HAL_FSP_REG_WBF_SIZE_OUTSIDE(hal), 0);
}

static void hal_fsp_qspi_select_clk_src(struct fsp_qspi_hal *hal, u8 cmd)
{
    u8                        clk_src = 0;
    u8                        rate    = 0;
    struct fsp_qspi_ctrl_hal *ctrl    = &hal->ctrl[hal->cs_select];

    rate = hal_fsp_qspi_is_dtr_cmd(cmd) ? ctrl->rate_dtr : ctrl->rate_str;

    if (rate != 0)
    {
        if (hal->rate == rate)
        {
            return;
        }

        hal->rate = rate;
    }

    if (rate >= 133 || rate == 104)
    {
        clk_src = 1;
        if (rate > 133)
        {
            HAL_WRITE_BYTE_MASK(HAL_QSPI_REG_SPI_DTR_HIGHSPEED_MODE(hal), 0x1, 0x1);
            HAL_WRITE_BYTE_MASK(HAL_FSP_REG_HIGH_SPEED_DIV2_EN(hal), 0x1, 0x1);
        }
    }
    else
    {
        clk_src = 0;
        HAL_WRITE_BYTE_MASK(HAL_QSPI_REG_SPI_DTR_HIGHSPEED_MODE(hal), 0x0, 0x1);
        HAL_WRITE_BYTE_MASK(HAL_FSP_REG_HIGH_SPEED_DIV2_EN(hal), 0x0, 0x1);
    }

    if (hal->set_rate)
    {
        hal->set_rate(hal, rate, clk_src);
        return;
    }

    if ((hal->fsp_base & 0xFFFF00) == 0x201A00)
    {
        if (rate >= 208)
        {
            HAL_WRITE_BYTE(HAL_SPI_CTRL_REG_CKG_SPI, 0x04);
            HAL_WRITE_BYTE_MASK(HAL_SPI_CTRL_REG_CKG_SPI, (0x1 << 4), (0x1 << 4));
        }
        else if (rate >= 172)
        {
            HAL_WRITE_BYTE(HAL_SPI_CTRL_REG_CKG_SPI, 0x04);
            HAL_WRITE_BYTE_MASK(HAL_SPI_CTRL_REG_CKG_SPI, (0x1 << 4), (0x1 << 4));
        }
        else if (rate >= 160)
        {
            HAL_WRITE_BYTE(HAL_SPI_CTRL_REG_CKG_SPI, 0x04);
            HAL_WRITE_BYTE_MASK(HAL_SPI_CTRL_REG_CKG_SPI, (0x1 << 4), (0x1 << 4));
        }
        else if (rate >= 133)
        {
            HAL_WRITE_BYTE(HAL_SPI_CTRL_REG_CKG_SPI, 0x04);
            HAL_WRITE_BYTE_MASK(HAL_SPI_CTRL_REG_CKG_SPI, (0x1 << 4), (0x1 << 4));
        }
        else if (rate >= 108)
        {
            HAL_WRITE_WORD_MASK(HAL_CLKGEN_REG_CKG_SPI, 0x800, 0xC00);
            HAL_WRITE_BYTE(HAL_SPI_CTRL_REG_CKG_SPI, 0x00);
            HAL_WRITE_BYTE_MASK(HAL_SPI_CTRL_REG_CKG_SPI, (0x1 << 4), (0x1 << 4));
        }
        else if (rate >= 104)
        {
            HAL_WRITE_BYTE(HAL_SPI_CTRL_REG_CKG_SPI, 0x04);
            HAL_WRITE_BYTE_MASK(HAL_SPI_CTRL_REG_CKG_SPI, (0x1 << 4), (0x1 << 4));
        }
        else if (rate >= 86)
        {
            HAL_WRITE_WORD_MASK(HAL_CLKGEN_REG_CKG_SPI, 0x400, 0xC00);
            HAL_WRITE_BYTE(HAL_SPI_CTRL_REG_CKG_SPI, 0x00);
            HAL_WRITE_BYTE_MASK(HAL_SPI_CTRL_REG_CKG_SPI, (0x1 << 4), (0x1 << 4));
        }
        else if (rate >= 54)
        {
            HAL_WRITE_WORD_MASK(HAL_CLKGEN_REG_CKG_SPI, 0xC00, 0xC00);
            HAL_WRITE_BYTE(HAL_SPI_CTRL_REG_CKG_SPI, 0x00);
            HAL_WRITE_BYTE_MASK(HAL_SPI_CTRL_REG_CKG_SPI, (0x1 << 4), (0x1 << 4));
        }
        else
        {
            HAL_WRITE_WORD_MASK(HAL_CLKGEN_REG_CKG_SPI, 0xC00, 0xC00);
            HAL_WRITE_BYTE(HAL_SPI_CTRL_REG_CKG_SPI, 0x00);
            HAL_WRITE_BYTE_MASK(HAL_SPI_CTRL_REG_CKG_SPI, (0x1 << 4), (0x1 << 4));
        }
    }
}

u8 hal_fsp_qspi_is_boot_storage(struct fsp_qspi_hal *hal)
{
    return ((hal->fsp_base & 0xFFFF00) == 0x201A00) ? 1 : 0;
}

void hal_fsp_qspi_init(struct fsp_qspi_hal *hal)
{
    HAL_WRITE_BYTE_MASK(HAL_QSPI_REG_SPI_DTR_HIGHSPEED_MODE(hal), 0, 0x1);
    HAL_WRITE_BYTE_MASK(HAL_FSP_REG_HIGH_SPEED_DIV2_EN(hal), 0, 0x1);

    // Fix flash address must 16 align
    HAL_WRITE_WORD_MASK(HAL_SW_SPI_MASK_ACK_EN, 0x1, 0x1);
    HAL_WRITE_WORD_MASK(HAL_SPI_BURST_CTRL_DEBUG, 0x1, 0x1);

    HAL_WRITE_WORD_MASK(HAL_QSPI_MCG_CTRL, 0x101, 0x111);
    HAL_WRITE_WORD_MASK(HAL_ISP_MCG_CTRL, 0x0, 0x01);
}

void hal_fsp_qspi_set_rate(struct fsp_qspi_hal *hal, u8 cs_select, u8 rate, u8 cmd)
{
    struct fsp_qspi_ctrl_hal *ctrl = &hal->ctrl[cs_select];

    hal->cs_select   = cs_select;
    ctrl->setup_rate = rate;
    ctrl->setup_cmd  = cmd;

    if (!ctrl->rate_dtr && hal_fsp_qspi_is_dtr_cmd(cmd))
    {
        if (rate >= 108)
        {
            spipll_216m_init();
            ctrl->need_autok = 1;
            ctrl->rate_dtr   = 216;
            ctrl->rate_str   = 216;
        }
        else if (rate >= 104)
        {
            spipll_208m_init();
            ctrl->need_autok = 1;
            ctrl->rate_dtr   = 208;
            ctrl->rate_str   = 208;
        }
        else if (rate >= 86)
        {
            spipll_172m_init();
            ctrl->need_autok = 1;
            ctrl->rate_dtr   = 172;
            ctrl->rate_str   = 172;
        }
        else if (rate >= 80)
        {
            spipll_160m_init();
            ctrl->need_autok = 1;
            ctrl->rate_dtr   = 160;
            ctrl->rate_str   = 160;
        }
        else if (rate >= 54)
        {
            ctrl->rate_dtr = 108;
            ctrl->rate_str = 54;
        }
        else
        {
            ctrl->rate_dtr = 108;
            ctrl->rate_str = 54;
        }

        FSP_QSPI_IMPL_LOG_INFO("SPI %dM\n", ctrl->rate_dtr >> 1);
    }
    else if (!ctrl->rate_str)
    {
        if (rate >= 133)
        {
            ctrl->rate_str = 133;
        }
        else if (rate >= 108)
        {
            ctrl->rate_str = 108;
        }
        else if (rate >= 104)
        {
            ctrl->rate_str = 104;
        }
        else if (rate >= 86)
        {
            ctrl->rate_str = 86;
        }
        else if (rate >= 54)
        {
            ctrl->rate_str = 54;
        }
        else
        {
            ctrl->rate_str = 54;
        }

        FSP_QSPI_IMPL_LOG_INFO("SPI %dM\n", ctrl->rate_str);
    }
    else
    {
        FSP_QSPI_IMPL_LOG_DEBUG("spi clk already initialized\n");
    }

    hal_fsp_qspi_select_clk_src(hal, cmd);
}

void hal_fsp_qspi_set_phase(struct fsp_qspi_hal *hal, u8 phase)
{
    u8                        polority = 0;
    u8                        cycle    = 0;
    struct fsp_qspi_ctrl_hal *ctrl     = &hal->ctrl[hal->cs_select];

    ctrl->have_phase = 1;
    ctrl->phase      = phase;

    while (phase >= 17)
    {
        cycle++;
        phase -= 17;
    }

    while (phase >= 9)
    {
        polority++;
        phase -= 9;
    }

    HAL_WRITE_WORD_MASK(HAL_EMMCPLL_REG_CLKPH, phase, 0xF);
    HAL_WRITE_WORD_MASK(HAL_EMMCPLL_REG_TEST, (polority << 8), (0x1 << 8));
    HAL_WRITE_BYTE_MASK(HAL_QSPI_REG_SPI_DTR_HIGHSPEED_MODE(hal), (polority << 7), (0x1 << 7));
    HAL_WRITE_BYTE_MASK(HAL_QSPI_REG_SPI_DTR_HIGHSPEED_MODE(hal), (cycle << 4), (0x3 << 4));
}

u8 hal_fsp_qspi_try_phase(struct fsp_qspi_hal *hal, u8 (*parrtern_check)(void))
{
    u8 phase     = 0;
    u8 phase_min = 0x80;
    u8 phase_max = 0;

    do
    {
        hal_fsp_qspi_set_phase(hal, phase);

        if (parrtern_check())
        {
            if (phase_min & 0x80)
            {
                phase_min = phase;
                phase_max = phase_min;
            }
        }
        else
        {
            if (!(phase_min & 0x80))
            {
                phase_max = phase - 1;
                break;
            }
        }

        phase++;

        if (phase > 0x44)
        {
            break;
        }
    } while (1);

    if (!(phase_min & 0x80))
    {
        FSP_QSPI_IMPL_LOG_INFO("phase_min = 0x%x\n", phase_min);
        FSP_QSPI_IMPL_LOG_INFO("phase_max = 0x%x\n", phase_max);

        phase = phase_min + phase_max;
        phase = phase >> 1;

        hal_fsp_qspi_set_phase(hal, phase);
    }

    return phase;
}

void hal_fsp_qspi_set_timeout(struct fsp_qspi_hal *hal, u8 enable, u32 val)
{
    if (enable)
    {
        HAL_WRITE_WORD(HAL_QSPI_REG_TIMEOUT_CNT_VALUE(hal), (val & 0xFFFF));
        HAL_WRITE_WORD(HAL_QSPI_REG_TIMEOUT_CNT_CTRL(hal), ((val >> 16) & 0xFF) | HAL_QSPI_REG_SPI_TIMEOUT_EN);
    }
    else
    {
        HAL_WRITE_WORD(HAL_QSPI_REG_TIMEOUT_CNT_CTRL(hal), HAL_QSPI_REG_SPI_TIMEOUT_RST);
    }

    hal->cs_timeout_en    = enable;
    hal->cs_timeout_value = val;
}

void hal_fsp_qspi_use_sw_cs(struct fsp_qspi_hal *hal, u8 enabled)
{
    u8 cs_ctrl;

    cs_ctrl = HAL_READ_BYTE(HAL_QSPI_REG_SW_MODE(hal));

    if (1 == enabled)
    {
        HAL_WRITE_BYTE(HAL_QSPI_REG_SW_MODE(hal), HAL_QSPI_REG_SPI_SW_CS_EN | cs_ctrl);
    }
    else
    {
        HAL_WRITE_BYTE(HAL_QSPI_REG_SW_MODE(hal), ~HAL_QSPI_REG_SPI_SW_CS_EN & cs_ctrl);
    }
}

#ifdef CONFIG_SGS_FSP_QSPI_HWCS
void hal_fsp_qspi_pull_cs(struct fsp_qspi_hal *hal, u8 pull_high)
{
    FSP_QSPI_IMPL_UNUSED_VAR(hal);
    FSP_QSPI_IMPL_UNUSED_VAR(pull_high);
}

static void hal_fsp_qspi_set_switch_mode(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 enable)
{
    if (hal_fsp_qspi_cmd_to_access_mode(cmd->cmd) && enable)
    {
        HAL_WRITE_WORD_MASK(HAL_FSP_REG_SWITCH_MODE(hal), 0x1, HAL_FSP_SWITCH_MODE_EN);
        HAL_WRITE_WORD_MASK(HAL_FSP_REG_SWITCH_MODE(hal), (0x1 << 4), HAL_FSP_SWITCH_2ND_MODE_EN);
        HAL_WRITE_WORD_MASK(HAL_FSP_REG_SWITCH_MODE_CNT(hal), cmd->addr_bytes + 0x1, HAL_FSP_SWITCH_2ND_MODE_START_CNT);
        HAL_WRITE_WORD_MASK(HAL_FSP_REG_SWITCH_MODE_SELECT(hal), hal_fsp_qspi_cmd_is_switch_mode(cmd->cmd),
                            HAL_FSP_SWITCH_2ND_MODE_SEL);
    }
    else if (!enable)
    {
        HAL_WRITE_WORD_MASK(HAL_FSP_REG_SWITCH_MODE(hal), 0x0, HAL_FSP_SWITCH_MODE_EN);
    }
}
#else
void hal_fsp_qspi_pull_cs(struct fsp_qspi_hal *hal, u8 pull_high)
{
    u8 cs_ctrl;

    cs_ctrl = HAL_READ_BYTE(HAL_QSPI_REG_SW_MODE(hal));

    if (1 == pull_high)
    {
        HAL_WRITE_BYTE(HAL_QSPI_REG_SW_MODE(hal), HAL_QSPI_REG_SPI_SW_CS_PULL_HIGH | cs_ctrl);
    }
    else
    {
        HAL_WRITE_BYTE(HAL_QSPI_REG_SW_MODE(hal), ~HAL_QSPI_REG_SPI_SW_CS_PULL_HIGH & cs_ctrl);
    }
}

static void hal_fsp_qspi_set_switch_mode(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 enable)
{
    FSP_QSPI_IMPL_UNUSED_VAR(hal);
    FSP_QSPI_IMPL_UNUSED_VAR(cmd);
    FSP_QSPI_IMPL_UNUSED_VAR(enable);
}
#endif /* ifdef CONFIG_SGS_FSP_QSPI_HWCS */

#if defined(__KERNEL__)
void hal_fsp_qspi_chip_select(struct fsp_qspi_hal *hal, u8 cs_select, u8 cmd)
{
    struct fsp_qspi_ctrl_hal *ctrl = NULL;

    hal->cs_select = cs_select;

    ctrl = &hal->ctrl[cs_select];

    HAL_WRITE_WORD_MASK(HAL_QSPI_REG_CHIP_SELECT(hal), cs_select, HAL_QSPI_CHIP_SELECT_MASK);

    hal_fsp_qspi_select_clk_src(hal, cmd);

    if (ctrl->have_phase)
    {
        hal_fsp_qspi_set_phase(hal, ctrl->phase);
    }
}
#elif defined(CAM_OS_RTK)
void hal_fsp_qspi_chip_select(struct fsp_qspi_hal *hal, u8 cs_select, u8 cmd)
{
    u8 cur_cs = 0;
    struct fsp_qspi_ctrl_hal *ctrl = NULL;

    hal->cs_select = cs_select;
    ctrl = &hal->ctrl[cs_select];
    cur_cs = HAL_READ_BYTE(HAL_QSPI_REG_CHIP_SELECT(hal)) & HAL_QSPI_CHIP_SELECT_MASK;

    if (cur_cs != cs_select)
    {
        HAL_WRITE_WORD_MASK(HAL_QSPI_REG_CHIP_SELECT(hal), cs_select, HAL_QSPI_CHIP_SELECT_MASK);
    }

    hal_fsp_qspi_select_clk_src(hal, cmd);

    if (ctrl->have_phase)
    {
        hal_fsp_qspi_set_phase(hal, ctrl->phase);
    }
}
#endif

#ifdef CONFIG_SGS_FSP_QSPI_HWCS
static u8 hal_fsp_qspi_check_status_hw(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 *buf, u32 size,
                                       u32 timeout)
{
    u8 ret;
    u8 wbuf[HAL_FSP_MAX_WRITE_BUF_CNT] = {0};
    u8 wbuf_index                      = 0;

    wbuf[wbuf_index++] = cmd->cmd;

    if (cmd->addr_bytes == 1)
    {
        wbuf[wbuf_index++] = (cmd->address) & 0xFF;
    }
    else if (cmd->addr_bytes == 2)
    {
        wbuf[wbuf_index++] = (cmd->address >> 8) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address) & 0xFF;
    }
    else if (cmd->addr_bytes == 3)
    {
        wbuf[wbuf_index++] = (cmd->address >> 16) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address >> 8) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address) & 0xFF;
    }
    else if (cmd->addr_bytes == 4)
    {
        wbuf[wbuf_index++] = (cmd->address >> 24) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address >> 16) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address >> 8) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address) & 0xFF;
    }

    if (cmd->dummy)
    {
        wbuf_index += cmd->dummy >> 3;
    }

    if (wbuf_index > HAL_FSP_MAX_WRITE_BUF_CNT)
    {
        return -1;
    }

    hal_fsp_qspi_reset(hal, HAL_FSP_USE_SINGLE_CMD);
    hal_fsp_qspi_set_access_mode(hal, 0);

    hal_fsp_qspi_set_wbf_size(hal, 1, wbuf_index);
    hal_fsp_qspi_write_wbf(hal, wbuf, wbuf_index);
    hal_fsp_qspi_set_rbf_size(hal, 1, 0);

    hal_fsp_qspi_set_wbf_size(hal, 2, wbuf_index);
    hal_fsp_qspi_write_wbf(hal, wbuf, wbuf_index);
    hal_fsp_qspi_set_rbf_size(hal, 2, 0);

    hal_fsp_qspi_set_wbf_size(hal, 3, wbuf_index);
    hal_fsp_qspi_write_wbf(hal, wbuf, wbuf_index);
    hal_fsp_qspi_set_rbf_size(hal, 3, size);

    HAL_WRITE_WORD_MASK(HAL_FSP_REG_CTRL01(hal), HAL_FSP_ENABLE_THIRD_CMD, HAL_FSP_ENABLE_THIRD_CMD);
    HAL_WRITE_WORD_MASK(HAL_FSP_REG_CTRL01(hal), HAL_FSP_ENABLE_SECOND_CMD, HAL_FSP_ENABLE_SECOND_CMD);
    HAL_WRITE_WORD_MASK(HAL_FSP_REG_CTRL01(hal), HAL_FSP_AUTOCHECK_EN, HAL_FSP_AUTOCHECK_EN);
    HAL_WRITE_WORD_MASK(HAL_FSP_REG_CTRL01(hal), 0x1000, HAL_FSP_AUTOCHECK_CMD);
    HAL_WRITE_WORD_MASK(HAL_FSP_REG_CTRL01(hal), fsp_qspi_impl_count_bits(cmd->value) << 8, HAL_FSP_AUTOCHECK_BIT);
    hal_fsp_qspi_trigger(hal);

    ret = hal_fsp_qspi_wait_done(hal, timeout);
    if (!ret)
    {
        return -1;
    }

    ret = hal_fsp_qspi_read_rbf(hal, buf, size);

    if (!ret)
    {
        return -1;
    }

    hal_fsp_qspi_clear_trigger(hal);
    HAL_WRITE_WORD_MASK(HAL_FSP_REG_CTRL01(hal), 0x0, HAL_FSP_ENABLE_THIRD_CMD);
    HAL_WRITE_WORD_MASK(HAL_FSP_REG_CTRL01(hal), 0x0, HAL_FSP_ENABLE_SECOND_CMD);
    HAL_WRITE_WORD_MASK(HAL_FSP_REG_CTRL01(hal), 0x0, HAL_FSP_AUTOCHECK_EN);
    HAL_WRITE_WORD_MASK(HAL_FSP_REG_CTRL01(hal), 0x0, HAL_FSP_AUTOCHECK_CMD);
    HAL_WRITE_WORD_MASK(HAL_FSP_REG_CTRL01(hal), 0x0, HAL_FSP_AUTOCHECK_BIT);
    return 0;
}
#endif

static u8 hal_fsp_qspi_check_status_sw(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 *buf, u32 size,
                                       u32 timeout)
{
    u8  ret;
    u16 status = 0xffff;
#if defined(CAM_OS_LINUX_KERNEL)
#if LINUX_VERSION_CODE < KERNEL_VERSION(4, 14, 0)
    ktime_t start_time = FSP_QSPI_IMPL_GET_TIME;
#else
    s64 start_time = FSP_QSPI_IMPL_GET_TIME;
#endif
#else
    s64 start_time = FSP_QSPI_IMPL_GET_TIME;
#endif

    do
    {
        if (FSP_QSPI_IMPL_TIME_DIFF(FSP_QSPI_IMPL_GET_TIME, start_time) >= timeout)
        {
            FSP_QSPI_IMPL_LOG_ERR("[FSP] wait fsp done timeout!!!\n");
            return 1;
        }

        hal_fsp_qspi_pull_cs(hal, 0);

        ret = hal_fsp_qspi_read(hal, cmd, (u8 *)&status, cmd->data_bytes);
        if (!ret)
        {
            FSP_QSPI_IMPL_LOG_ERR("[FSP] read status err\n");
            hal_fsp_qspi_pull_cs(hal, 1);
            return 1;
        }

        hal_fsp_qspi_pull_cs(hal, 1);

    } while (status & cmd->value);

    memcpy(buf, &status, size);

    return 0;
}

u8 hal_fsp_qspi_check_status(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 *buf, u32 size, u32 timeout)
{
    if (cmd->addr_bytes == 0)
    {
#ifdef CONFIG_SGS_FSP_QSPI_HWCS
        return hal_fsp_qspi_check_status_hw(hal, cmd, buf, size, timeout);
#endif
    }
    return hal_fsp_qspi_check_status_sw(hal, cmd, buf, size, timeout);
}

u32 hal_fsp_qspi_read(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 *buf, u32 size)
{
    u32 read_size;

    u8 wbuf[HAL_FSP_MAX_WRITE_BUF_CNT] = {0};
    u8 wbuf_index                      = 0;

    wbuf[wbuf_index++] = cmd->cmd;

    if (cmd->addr_bytes == 1)
    {
        wbuf[wbuf_index++] = (cmd->address) & 0xFF;
    }
    else if (cmd->addr_bytes == 2)
    {
        wbuf[wbuf_index++] = (cmd->address >> 8) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address) & 0xFF;
    }
    else if (cmd->addr_bytes == 3)
    {
        wbuf[wbuf_index++] = (cmd->address >> 16) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address >> 8) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address) & 0xFF;
    }
    else if (cmd->addr_bytes == 4)
    {
        wbuf[wbuf_index++] = (cmd->address >> 24) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address >> 16) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address >> 8) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address) & 0xFF;
    }

    if (cmd->dummy)
    {
        wbuf_index += cmd->dummy >> 3;
    }

    if (wbuf_index > HAL_FSP_MAX_WRITE_BUF_CNT)
    {
        return 0;
    }

    hal_fsp_qspi_reset(hal, HAL_FSP_USE_SINGLE_CMD);

#ifdef CONFIG_SGS_FSP_QSPI_HWCS
    hal_fsp_qspi_set_access_mode(hal, 0);
#else
    if (size && hal_fsp_qspi_is_read_data_cmd(cmd->cmd))
    {
        wbuf_index = 0;
        hal_fsp_qspi_set_access_mode(hal, cmd->cmd);
    }
#endif /* ifdef CONFIG_SGS_FSP_QSPI_HWCS */

    hal_fsp_qspi_set_wbf_size(hal, 1, wbuf_index);
    read_size = hal_fsp_qspi_set_rbf_size(hal, 1, size);

    hal_fsp_qspi_write_wbf(hal, wbuf, wbuf_index);

    hal_fsp_qspi_trigger(hal);

    if (!hal_fsp_qspi_wait_done(hal, HAL_FSP_WAIT_TIMEOUT_DEF))
    {
        return 0;
    }

    hal_fsp_qspi_read_rbf(hal, buf, read_size);

    hal_fsp_qspi_clear_trigger(hal);

    return read_size;
}

void hal_fsp_qspi_hw_wait_done(struct fsp_qspi_hal *hal)
{
    u16 try = 0;

    while (try < HAL_FSP_CHK_NUM_WAITDONE)
    {
        if (HAL_READ_WORD(HAL_FSP_REG_DONE(hal)) & 0x1)
        {
            break;
        }

        try++;
    }

    hal_fsp_qspi_clear_trigger(hal);
    hal_fsp_qspi_disable_outside_wbf(hal);
    hal_fsp_qspi_set_switch_mode(hal, NULL, 0);
}

u32 hal_fsp_qspi_write(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 *buf, u32 size)
{
    u8 write_size                      = 0;
    u8 wbuf[HAL_FSP_MAX_WRITE_BUF_CNT] = {0};
    u8 wbuf_index                      = 0;

    wbuf[wbuf_index++] = cmd->cmd;

    if (cmd->addr_bytes == 1)
    {
        wbuf[wbuf_index++] = (cmd->address) & 0xFF;
    }
    else if (cmd->addr_bytes == 2)
    {
        wbuf[wbuf_index++] = (cmd->address >> 8) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address) & 0xFF;
    }
    else if (cmd->addr_bytes == 3)
    {
        wbuf[wbuf_index++] = (cmd->address >> 16) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address >> 8) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address) & 0xFF;
    }
    else if (cmd->addr_bytes == 4)
    {
        wbuf[wbuf_index++] = (cmd->address >> 24) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address >> 16) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address >> 8) & 0xFF;
        wbuf[wbuf_index++] = (cmd->address) & 0xFF;
    }

    if (cmd->dummy)
    {
        wbuf_index += cmd->dummy >> 3;
    }

    if (wbuf_index > HAL_FSP_MAX_WRITE_BUF_CNT)
    {
        return 0;
    }

    hal_fsp_qspi_reset(hal, HAL_FSP_USE_SINGLE_CMD);

#ifdef CONFIG_SGS_FSP_QSPI_HWCS
    hal_fsp_qspi_set_access_mode(hal, 0);
#else
    if (size && hal_fsp_qspi_is_program_cmd(cmd->cmd))
    {
        wbuf_index = 0;
        hal_fsp_qspi_set_access_mode(hal, cmd->cmd);
    }
#endif /* ifdef CONFIG_SGS_FSP_QSPI_HWCS */

    write_size = hal_fsp_qspi_set_wbf_size(hal, 1, size + wbuf_index);

    write_size -= wbuf_index;

    hal_fsp_qspi_write_wbf(hal, wbuf, wbuf_index);
    hal_fsp_qspi_write_wbf(hal, buf, write_size);

    hal_fsp_qspi_trigger(hal);

    if (!hal_fsp_qspi_wait_done(hal, HAL_FSP_WAIT_TIMEOUT_DEF))
    {
        return 0;
    }

    hal_fsp_qspi_clear_trigger(hal);

    return write_size;
}

#ifdef CONFIG_SGS_FSP_QSPI_HWCS
u32 hal_fsp_qspi_bdma_write(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 *buf, u32 size)
{
    u8         replaced_size   = 0;
    u8         replaced_buf[8] = {0};
    u32        write_size      = 0;
    u32        cache_size      = 0;
    bdma_param param;

    memset(&param, 0, sizeof(bdma_param));

    param.bIntMode   = 0;
    param.eSrcSel    = BDMA_SRC_MIU0;
    param.eDstSel    = ((hal->fsp_base & 0xFFFF00) == 0x002C00) ? BDMA_DST_PMSPI : BDMA_DST_SPI;
    param.u32TxCount = size;
    param.pSrcAddr   = (ss_miu_addr_t)FSP_QSPI_IMPL_PHYS_TO_MIU(FSP_QSPI_IMPL_VIRT_TO_PHYS(buf));
    param.pDstAddr   = 0;

    cache_size = size + ((u32)buf - ((u32)buf & ~0x3f));
    FSP_QSPI_IMPL_MEM_FLUSH((void *)((u32)buf & ~0x3f), cache_size);

    FSP_QSPI_IMPL_MIUPIPE_FLUSH;

    hal_fsp_qspi_reset(hal, HAL_FSP_USE_SINGLE_CMD);

    replaced_buf[0] = cmd->cmd;

    if (cmd->addr_bytes == 2)
    {
        replaced_buf[1] = (cmd->address >> 8) & 0xff;
        replaced_buf[2] = cmd->address & 0xff;
        replaced_size   = 3;
    }
    else if (cmd->addr_bytes == 3)
    {
        replaced_buf[1] = (cmd->address >> 16) & 0xff;
        replaced_buf[2] = (cmd->address >> 8) & 0xff;
        replaced_buf[3] = cmd->address & 0xff;
        replaced_size   = 4;
    }
    else if (cmd->addr_bytes == 4)
    {
        replaced_buf[1] = (cmd->address >> 24) & 0xff;
        replaced_buf[2] = (cmd->address >> 16) & 0xff;
        replaced_buf[3] = (cmd->address >> 8) & 0xff;
        replaced_buf[4] = cmd->address & 0xff;
        replaced_size   = 5;
    }

    hal_fsp_qspi_set_access_mode(hal, 0);
    hal_fsp_qspi_set_switch_mode(hal, cmd, 1);

    if (replaced_size != hal_fsp_qspi_set_wbf_size(hal, 1, replaced_size))
    {
        return 0;
    }

    hal_fsp_qspi_write_wbf(hal, replaced_buf, replaced_size);

    if (!hal->polling_en)
    {
        if (hal->bdma_interrupt_en)
        {
            param.bIntMode   = 1;
            param.pTxCbParm  = hal;
            param.pfTxCbFunc = (void *)hal->bdma_callback;

            if (BDMA_PROC_DONE != drv_bdma_transfer(BDMA_CH0, &param))
            {
                return 0;
            }

            write_size = hal_fsp_qspi_enable_outside_wbf(hal, HAL_FSP_WBF_OUTSIDE_SRC_BDMA, 0, replaced_size, size);

            hal_fsp_qspi_trigger(hal);

            if (!hal->wait_bdma_done || (0 != hal->wait_bdma_done(hal)))
            {
                FSP_QSPI_IMPL_LOG_ERR("[FSP] wait bdma done timeout !!!\n");
                return 0;
            }
        }
        else
        {
            write_size = hal_fsp_qspi_enable_outside_wbf(hal, HAL_FSP_WBF_OUTSIDE_SRC_BDMA, 0, replaced_size, size);

            param.pTxCbParm  = NULL;
            param.pfTxCbFunc = NULL;

            hal_fsp_qspi_trigger(hal);

            if (BDMA_PROC_DONE != drv_bdma_transfer(BDMA_CH0, &param))
            {
                return 0;
            }
        }
    }
    else
    {
        write_size = hal_fsp_qspi_enable_outside_wbf(hal, HAL_FSP_WBF_OUTSIDE_SRC_BDMA, 0, replaced_size, size);

        param.pTxCbParm  = NULL;
        param.pfTxCbFunc = NULL;

        hal_fsp_qspi_trigger(hal);

        hal->fsp_interrupt_en = 0;

        if (BDMA_PROC_DONE != drv_bdma_hw_direct_run(BDMA_CH0, &param))
        {
            return 0;
        }
    }

    if (!hal_fsp_qspi_wait_done(hal, HAL_FSP_WAIT_TIMEOUT_DEF))
    {
        return 0;
    }

    hal_fsp_qspi_clear_trigger(hal);
    hal_fsp_qspi_disable_outside_wbf(hal);
    hal_fsp_qspi_set_switch_mode(hal, cmd, 0);

    return write_size;
}

#else
u32 hal_fsp_qspi_bdma_write(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 *buf, u32 size)
{
    u8 replaced_size = 0;
    u32 write_size = 0;
    u32 cache_size = 0;
    bdma_param param;

    memset(&param, 0, sizeof(bdma_param));

    param.bIntMode = 0;
    param.eSrcSel = BDMA_SRC_MIU0;
    param.eDstSel = ((hal->fsp_base & 0xFFFF00) == 0x002C00) ? BDMA_DST_PMSPI : BDMA_DST_SPI;
    param.u32TxCount = size;
    param.pSrcAddr = (ss_miu_addr_t)FSP_QSPI_IMPL_PHYS_TO_MIU(FSP_QSPI_IMPL_VIRT_TO_PHYS(buf));
    param.pDstAddr = 0;
    cache_size = size + ((u32)buf - FSP_QSPI_IMPL_CACHE_LINE_ALIGN_DOWN((u32)buf));

    FSP_QSPI_IMPL_MEM_FLUSH((void *)FSP_QSPI_IMPL_CACHE_LINE_ALIGN_DOWN((u32)buf),
                            FSP_QSPI_IMPL_CACHE_LINE_ALIGN_UP(cache_size));
    FSP_QSPI_IMPL_MIUPIPE_FLUSH;

    hal_fsp_qspi_reset(hal, HAL_FSP_USE_SINGLE_CMD);

    hal_fsp_qspi_set_access_mode(hal, cmd->cmd);
    hal_fsp_qspi_set_wbf_size(hal, 1, 0);

    if (!hal->polling_en)
    {
        if (hal->bdma_interrupt_en)
        {
            param.bIntMode = 1;
            param.pTxCbParm = hal;
            param.pfTxCbFunc = (void *)hal->bdma_callback;

            if (BDMA_PROC_DONE != drv_bdma_transfer(BDMA_CH0, &param))
            {
                return 0;
            }

            write_size = hal_fsp_qspi_enable_outside_wbf(hal, HAL_FSP_WBF_OUTSIDE_SRC_BDMA, 0, replaced_size, size);

            hal_fsp_qspi_trigger(hal);

            if (!hal->wait_bdma_done || (0 != hal->wait_bdma_done(hal)))
            {
                FSP_QSPI_IMPL_LOG_ERR("[FSP] wait bdma done timeout !!!\n");
                return 0;
            }
        }
        else
        {
            write_size = hal_fsp_qspi_enable_outside_wbf(hal, HAL_FSP_WBF_OUTSIDE_SRC_BDMA, 0, replaced_size, size);

            param.pTxCbParm = NULL;
            param.pfTxCbFunc = NULL;

            hal_fsp_qspi_trigger(hal);

            if (BDMA_PROC_DONE != drv_bdma_transfer(BDMA_CH0, &param))
            {
                return 0;
            }
        }
    }
    else
    {
        write_size = hal_fsp_qspi_enable_outside_wbf(hal, HAL_FSP_WBF_OUTSIDE_SRC_BDMA, 0, replaced_size, size);

        hal_fsp_qspi_trigger(hal);

        hal->fsp_interrupt_en = 0;
        if (BDMA_PROC_DONE != drv_bdma_hw_direct_run(BDMA_CH0, &param))
        {
            return 0;
        }
    }

    if (!hal_fsp_qspi_wait_done(hal, HAL_FSP_WAIT_TIMEOUT_DEF))
    {
        return 0;
    }

    hal_fsp_qspi_clear_trigger(hal);
    hal_fsp_qspi_disable_outside_wbf(hal);
    hal_fsp_qspi_set_switch_mode(hal, cmd, 0);

    return write_size;
}
#endif /* ifdef CONFIG_SGS_FSP_QSPI_HWCS */

u32 hal_fsp_qspi_bdma_read(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 *buf, u32 size)
{
    bdma_param param;

    memset(&param, 0, sizeof(bdma_param));

    do
    {
        FSP_QSPI_IMPL_MEM_INVALIDATE((void *)buf, size);

        hal_fsp_qspi_select_read_mode(hal, cmd->cmd, cmd->addr_bytes, cmd->dummy);

        param.bIntMode   = hal->bdma_interrupt_en;
        param.eSrcSel    = ((hal->fsp_base & 0xFFFF00) == 0x002C00) ? BDMA_SRC_PMSPI : BDMA_SRC_SPI;
        param.eDstSel    = BDMA_DST_MIU0;
        param.u32TxCount = size;
        param.pSrcAddr   = (ss_miu_addr_t)cmd->address;
        param.pDstAddr   = (ss_miu_addr_t)FSP_QSPI_IMPL_PHYS_TO_MIU(FSP_QSPI_IMPL_VIRT_TO_PHYS(buf));
        param.pTxCbParm  = hal;
        param.pfTxCbFunc = (void *)((hal->bdma_interrupt_en) ? hal->bdma_callback : NULL);

        if (!hal->polling_en)
        {
            if (BDMA_PROC_DONE != drv_bdma_transfer(BDMA_CH0, &param))
            {
                size = 0;
                break;
            }

            if (hal->bdma_interrupt_en)
            {
                if (!hal->wait_bdma_done || (0 != hal->wait_bdma_done(hal)))
                {
                    FSP_QSPI_IMPL_LOG_ERR("[QSPI] wait bdma done timeout !!!\n");
                    size = 0;
                    break;
                }
            }
        }
        else
        {
            if (BDMA_PROC_DONE != drv_bdma_hw_direct_run(BDMA_CH0, &param))
            {
                size = 0;
                break;
            }
        }

        FSP_QSPI_IMPL_MEM_INVALIDATE((void *)buf, size);

        hal_fsp_qspi_select_read_mode(hal, 0x0B, cmd->addr_bytes, 8);
    } while (0);

    return size;
}

u32 hal_fsp_qspi_bdma_read_to_szdec(struct fsp_qspi_hal *hal, struct fsp_qspi_command *cmd, u8 *buf, u32 size)
{
    bdma_param param;

    memset(&param, 0, sizeof(bdma_param));

    do
    {
        FSP_QSPI_IMPL_MEM_INVALIDATE((void *)buf, size);

        hal_fsp_qspi_select_read_mode(hal, cmd->cmd, cmd->addr_bytes, cmd->dummy);

        param.bIntMode   = hal->bdma_interrupt_en;
        param.eSrcSel    = ((hal->fsp_base & 0xFFFF00) == 0x002C00) ? BDMA_SRC_PMSPI : BDMA_SRC_SPI;
        param.eDstSel    = BDMA_DST_XZDEC;
        param.u32TxCount = size;
        param.pSrcAddr   = (ss_miu_addr_t)cmd->address;
        param.pDstAddr   = (ss_miu_addr_t)(unsigned long)buf;
        param.pTxCbParm  = hal;
        param.pfTxCbFunc = (void *)((hal->bdma_interrupt_en) ? hal->bdma_callback : NULL);

        if (BDMA_PROC_DONE != drv_bdma_transfer(BDMA_CH0, &param))
        {
            size = 0;
            break;
        }

        if (hal->bdma_interrupt_en)
        {
            if (!hal->wait_bdma_done || (0 != hal->wait_bdma_done(hal)))
            {
                FSP_QSPI_IMPL_LOG_ERR("[QSPI] wait bdma done timeout !!!\n");
                size = 0;
                break;
            }
        }

        FSP_QSPI_IMPL_MEM_INVALIDATE((void *)buf, size);

        hal_fsp_qspi_select_read_mode(hal, 0x0B, cmd->addr_bytes, 8);
    } while (0);

    return size;
}

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FSP_QSPI_DEBUG
u8 hal_fsp_qspi_get_cz_drv(struct fsp_qspi_hal *hal)
{
    u8 driving = 0;

    drv_gpio_drv_get(PAD_PM_SPI_CZ, &driving);

    return driving;
}

u8 hal_fsp_qspi_get_ck_drv(struct fsp_qspi_hal *hal)
{
    u8 driving = 0;

    drv_gpio_drv_get(PAD_PM_SPI_CK, &driving);

    return driving;
}

u8 hal_fsp_qspi_get_di_drv(struct fsp_qspi_hal *hal)
{
    u8 driving = 0;

    drv_gpio_drv_get(PAD_PM_SPI_DI, &driving);

    return driving;
}

u8 hal_fsp_qspi_get_do_drv(struct fsp_qspi_hal *hal)
{
    u8 driving = 0;

    drv_gpio_drv_get(PAD_PM_SPI_DO, &driving);

    return driving;
}

u8 hal_fsp_qspi_get_hld_drv(struct fsp_qspi_hal *hal)
{
    u8 driving = 0;

    drv_gpio_drv_get(PAD_PM_SPI_HLD, &driving);

    return driving;
}

u8 hal_fsp_qspi_get_wpz_drv(struct fsp_qspi_hal *hal)
{
    u8 driving = 0;

    drv_gpio_drv_get(PAD_PM_SPI_WPZ, &driving);

    return driving;
}

u8 hal_fsp_qspi_get_di_mode(struct fsp_qspi_hal *hal)
{
    return !!(HAL_READ_WORD(HAL_QSPI_REG_FORCE_IO_INTERVAL(hal)) & HAL_QSPI_REG_FORCE_IO_INTERVAL_SDI_MASK);
}

u8 hal_fsp_qspi_get_do_mode(struct fsp_qspi_hal *hal)
{
    return !!(HAL_READ_WORD(HAL_QSPI_REG_FORCE_IO_INTERVAL(hal)) & HAL_QSPI_REG_FORCE_IO_INTERVAL_SDO_MASK);
}

u8 hal_fsp_qspi_get_hld_mode(struct fsp_qspi_hal *hal)
{
    return !!(HAL_READ_WORD(HAL_QSPI_REG_FORCE_IO_INTERVAL(hal)) & HAL_QSPI_REG_FORCE_IO_INTERVAL_HLD_MASK);
}

u8 hal_fsp_qspi_get_wpn_mode(struct fsp_qspi_hal *hal)
{
    return !!(HAL_READ_WORD(HAL_QSPI_REG_FORCE_IO_INTERVAL(hal)) & HAL_QSPI_REG_FORCE_IO_INTERVAL_WPN_MASK);
}
#endif
#endif
