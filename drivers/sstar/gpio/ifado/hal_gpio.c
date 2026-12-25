/*
 * hal_gpio.c- Sigmastar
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

#include <gpio_os.h>
#include <hal_gpio.h>
#include <hal_gpio_common.h>
#include <gpio.h>
#include <padmux.h>
#include <hal_pinmux.h>
#include <drv_gpio.h>

#define GPIO_DBG 0
#if GPIO_DBG
#define gpio_err(args...) gpio_print(args)
#else
#define gpio_err(args...)
#endif

u32 gChipBaseAddr    = GPIO_IO_ADDRESS(0x1F203C00);
u32 gPmSleepBaseAddr = GPIO_IO_ADDRESS(0x1F001C00);
u32 gSarBaseAddr     = GPIO_IO_ADDRESS(0x1F002800);
u32 gRIUBaseAddr     = GPIO_IO_ADDRESS(0x1F000000);

#define HAL_GPIO_CHIPTOP_REG(addr)  (*(volatile u16 *)(gChipBaseAddr + (addr << 1)))
#define HAL_GPIO_PM_SLEEP_REG(addr) (*(volatile u16 *)(gPmSleepBaseAddr + (addr << 1)))
#define HAL_GPIO_SAR_REG(addr)      (*(volatile u16 *)(gSarBaseAddr + (addr << 1)))
#define HAL_GPIO_RIU_REG(addr)      (*(volatile u16 *)(gRIUBaseAddr + (addr << 1)))

#define REG_ALL_PAD_IN 0xA1

static int _gpi_to_irq_table[] = {
#ifndef NO_SUPPORT_INTERRUPT
    INT_GPI_FIQ_PAD_SD1_IO1,    INT_GPI_FIQ_PAD_SD1_IO0,    INT_GPI_FIQ_PAD_SD1_IO5,   INT_GPI_FIQ_PAD_SD1_IO4,
    INT_GPI_FIQ_PAD_SD1_IO3,    INT_GPI_FIQ_PAD_SD1_IO2,    INT_GPI_FIQ_PAD_SD1_IO6,   INT_GPI_FIQ_PAD_UART1_RX,
    INT_GPI_FIQ_PAD_UART1_TX,   INT_GPI_FIQ_PAD_SPI0_CZ,    INT_GPI_FIQ_PAD_SPI0_CK,   INT_GPI_FIQ_PAD_SPI0_DI,
    INT_GPI_FIQ_PAD_SPI0_DO,    INT_GPI_FIQ_PAD_PWM0,       INT_GPI_FIQ_PAD_PWM1,      INT_GPI_FIQ_PAD_SD_CLK,
    INT_GPI_FIQ_PAD_SD_CMD,     INT_GPI_FIQ_PAD_SD_D0,      INT_GPI_FIQ_PAD_SD_D1,     INT_GPI_FIQ_PAD_SD_D2,
    INT_GPI_FIQ_PAD_SD_D3,      INT_GPI_FIQ_PAD_USB_CID,    INT_GPI_FIQ_PAD_PM_SD_CDZ, INT_GPI_FIQ_PAD_PM_IRIN,
    INT_GPI_FIQ_PAD_PM_UART_RX, INT_GPI_FIQ_PAD_PM_UART_TX, INT_GPI_FIQ_PAD_PM_GPIO0,  INT_GPI_FIQ_PAD_PM_GPIO1,
    INT_GPI_FIQ_PAD_PM_GPIO2,   INT_GPI_FIQ_PAD_PM_GPIO3,   INT_GPI_FIQ_PAD_PM_GPIO4,  INT_GPI_FIQ_PAD_PM_GPIO7,
    INT_GPI_FIQ_PAD_PM_GPIO8,   INT_GPI_FIQ_PAD_PM_GPIO9,   INT_GPI_FIQ_PAD_PM_SPI_CZ, INT_GPI_FIQ_PAD_PM_SPI_DI,
    INT_GPI_FIQ_PAD_PM_SPI_WPZ, INT_GPI_FIQ_PAD_PM_SPI_DO,  INT_GPI_FIQ_PAD_PM_SPI_CK, INT_GPI_FIQ_PAD_PM_SPI_HLD,
    INT_GPI_FIQ_PAD_PM_LED0,    INT_GPI_FIQ_PAD_PM_LED1,    INT_GPI_FIQ_PAD_FUART_RX,  INT_GPI_FIQ_PAD_FUART_TX,
    INT_GPI_FIQ_PAD_FUART_CTS,  INT_GPI_FIQ_PAD_FUART_RTS,  INT_GPI_FIQ_PAD_GPIO0,     INT_GPI_FIQ_PAD_GPIO1,
    INT_GPI_FIQ_PAD_GPIO2,      INT_GPI_FIQ_PAD_GPIO3,      INT_GPI_FIQ_PAD_GPIO4,     INT_GPI_FIQ_PAD_GPIO5,
    INT_GPI_FIQ_PAD_GPIO6,      INT_GPI_FIQ_PAD_GPIO7,      INT_GPI_FIQ_PAD_GPIO14,    INT_GPI_FIQ_PAD_GPIO15,
    INT_GPI_FIQ_PAD_I2C0_SCL,   INT_GPI_FIQ_PAD_I2C0_SDA,   INT_GPI_FIQ_PAD_I2C1_SCL,  INT_GPI_FIQ_PAD_I2C1_SDA,
    INT_GPI_FIQ_PAD_SR_IO00,    INT_GPI_FIQ_PAD_SR_IO01,    INT_GPI_FIQ_PAD_SR_IO02,   INT_GPI_FIQ_PAD_SR_IO03,
    INT_GPI_FIQ_PAD_SR_IO04,    INT_GPI_FIQ_PAD_SR_IO05,    INT_GPI_FIQ_PAD_SR_IO06,   INT_GPI_FIQ_PAD_SR_IO07,
    INT_GPI_FIQ_PAD_SR_IO08,    INT_GPI_FIQ_PAD_SR_IO09,    INT_GPI_FIQ_PAD_SR_IO10,   INT_GPI_FIQ_PAD_SR_IO11,
    INT_GPI_FIQ_PAD_SR_IO12,    INT_GPI_FIQ_PAD_SR_IO13,    INT_GPI_FIQ_PAD_SR_IO14,   INT_GPI_FIQ_PAD_SR_IO15,
    INT_GPI_FIQ_PAD_SR_IO16,    INT_GPI_FIQ_PAD_SR_IO17,    INT_GPI_FIQ_PAD_SAR_GPIO3, INT_GPI_FIQ_PAD_SAR_GPIO2,
    INT_GPI_FIQ_PAD_SAR_GPIO1,  INT_GPI_FIQ_PAD_SAR_GPIO0,
#endif
};

void hal_gpio_init(void)
{
    HAL_GPIO_CHIPTOP_REG(REG_ALL_PAD_IN) &= ~(BIT0 | BIT1);
}

void hal_gpio_pad_set(u8 gpio_index)
{
    hal_gpio_pad_set_val(gpio_index, PINMUX_FOR_GPIO_MODE);
}

void hal_gpio_pad_clr(u8 gpio_index)
{
    hal_gpio_pad_clr_val(gpio_index, PINMUX_FOR_GPIO_MODE);
}

u8 hal_gpio_padgroupmode_set(u32 pad_mode)
{
    return hal_gpio_pad_set_mode(pad_mode);
}

u8 hal_gpio_pad_val_set(u8 gpio_index, u32 pad_mode)
{
    return hal_gpio_pad_set_val((u32)gpio_index, pad_mode);
}

u8 hal_gpio_pad_val_get(u8 gpio_index, u32 *pad_mode)
{
    return hal_gpio_pad_get_val((u32)gpio_index, pad_mode);
}

void hal_gpio_vol_val_set(u8 group, u32 mode)
{
    hal_gpio_set_vol((u32)group, mode);
}

u8 hal_gpio_pad_val_check(u8 gpio_index, u32 pad_mode)
{
    return hal_gpio_pad_check_val((u32)gpio_index, pad_mode);
}

u8 hal_gpio_pad_oen(u8 gpio_index)
{
    u32 pad_mode;
    if (gpio_index >= GPIO_NR)
    {
        return 1;
    }
    hal_gpio_pad_get_val(gpio_index, &pad_mode);
    if (pad_mode == PINMUX_FOR_GPIO_MODE)
    {
        HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_oen) &= (~gpio_table[gpio_index].m_oen);
        return 0;
    }
    else
    {
        gpio_err("GPIO[%d] not in GPIO MODE\n", gpio_index);
        return 1;
    }
}

u8 hal_gpio_pad_odn(u8 gpio_index)
{
    u32 pad_mode;
    if (gpio_index >= GPIO_NR)
    {
        return 1;
    }
    hal_gpio_pad_get_val(gpio_index, &pad_mode);
    if (pad_mode == PINMUX_FOR_GPIO_MODE)
    {
        HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_oen) |= gpio_table[gpio_index].m_oen;
        return 0;
    }
    else
    {
        gpio_err("GPIO[%d] not in GPIO MODE\n", gpio_index);
        return 1;
    }
}

u8 hal_gpio_pad_level(u8 gpio_index, u8 *pad_level)
{
    if (gpio_index >= GPIO_NR)
    {
        return 1;
    }
    *pad_level = ((HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_in) & gpio_table[gpio_index].m_in) ? 1 : 0);
    return 0;
}

u8 hal_gpio_pad_in_out(u8 gpio_index, u8 *pad_in_out)
{
    u32 pad_mode;
    if (gpio_index >= GPIO_NR)
    {
        return 1;
    }
    hal_gpio_pad_get_val(gpio_index, &pad_mode);
    if (pad_mode == PINMUX_FOR_GPIO_MODE)
    {
        *pad_in_out = ((HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_oen) & gpio_table[gpio_index].m_oen) ? 1 : 0);
        return 0;
    }
    else
    {
        gpio_err("GPIO[%d] not in GPIO MODE\n", gpio_index);
        return 1;
    }
}

u8 hal_gpio_pull_high(u8 gpio_index)
{
    u32 pad_mode;
    if (gpio_index >= GPIO_NR)
    {
        return 1;
    }
    hal_gpio_pad_get_val(gpio_index, &pad_mode);
    if (pad_mode == PINMUX_FOR_GPIO_MODE)
    {
        HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_out) |= gpio_table[gpio_index].m_out;
        return 0;
    }
    else
    {
        gpio_err("GPIO[%d] not in GPIO MODE\n", gpio_index);
        return 1;
    }
}

u8 hal_gpio_pull_low(u8 gpio_index)
{
    u32 pad_mode;
    if (gpio_index >= GPIO_NR)
    {
        return 1;
    }
    hal_gpio_pad_get_val(gpio_index, &pad_mode);
    if (pad_mode == PINMUX_FOR_GPIO_MODE)
    {
        HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_out) &= (~gpio_table[gpio_index].m_out);
        return 0;
    }
    else
    {
        gpio_err("GPIO[%d] not in GPIO MODE\n", gpio_index);
        return 1;
    }
}

u8 hal_gpio_pull_up(u8 gpio_index)
{
    if (gpio_index >= GPIO_NR)
    {
        return 1;
    }
    else if (gpio_table[gpio_index].r_pe)
    {
        HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_pe) |= gpio_table[gpio_index].m_pe;
        if (gpio_table[gpio_index].r_ps)
        {
            HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_ps) |= gpio_table[gpio_index].m_ps;
        }
    }
    else
    {
        return 1; // no support pull up
    }
    return 0;
}

u8 hal_gpio_pull_down(u8 gpio_index)
{
    if (gpio_index >= GPIO_NR)
    {
        return 1;
    }
    else if (gpio_table[gpio_index].r_pe)
    {
        HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_pe) |= gpio_table[gpio_index].m_pe;
        if (gpio_table[gpio_index].r_ps)
        {
            HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_ps) &= ~gpio_table[gpio_index].m_ps;
        }
    }
    else
    {
        return 1; // no support pull down
    }
    return 0;
}

u8 hal_gpio_pull_off(u8 gpio_index)
{
    if (gpio_index >= GPIO_NR)
    {
        return 1;
    }
    else if (gpio_table[gpio_index].r_pe)
    {
        HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_pe) &= ~gpio_table[gpio_index].m_pe;
    }
    else
    {
        return 1; // no support pull enable
    }
    return 0;
}

u8 hal_gpio_pull_status(u8 gpio_index, u8 *pull_status)
{
    if (gpio_index >= GPIO_NR)
    {
        return 1;
    }
    else if (gpio_table[gpio_index].r_pe)
    {
        if (HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_pe) & gpio_table[gpio_index].m_pe)
        {
            if (HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_ps) & gpio_table[gpio_index].m_ps)
                *pull_status = MHAL_PULL_UP;
            else
                *pull_status = MHAL_PULL_DOWN;
        }
        else
            *pull_status = MHAL_PULL_OFF;
    }
    else
    {
        return 1;
    }
    return 0;
}

u8 hal_gpio_set_high(u8 gpio_index)
{
    u32 pad_mode;
    if (gpio_index >= GPIO_NR)
    {
        return 1;
    }
    hal_gpio_pad_get_val(gpio_index, &pad_mode);
    if (pad_mode == PINMUX_FOR_GPIO_MODE)
    {
        HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_oen) &= (~gpio_table[gpio_index].m_oen);
        HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_out) |= gpio_table[gpio_index].m_out;
        return 0;
    }
    else
    {
        gpio_err("GPIO[%d] not in GPIO MODE\n", gpio_index);
        return 1;
    }
}

u8 hal_gpio_set_low(u8 gpio_index)
{
    u32 pad_mode;
    if (gpio_index >= GPIO_NR)
    {
        return 1;
    }
    hal_gpio_pad_get_val(gpio_index, &pad_mode);
    if (pad_mode == PINMUX_FOR_GPIO_MODE)
    {
        HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_oen) &= (~gpio_table[gpio_index].m_oen);
        HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_out) &= (~gpio_table[gpio_index].m_out);
        return 0;
    }
    else
    {
        gpio_err("GPIO[%d] not in GPIO MODE\n", gpio_index);
        return 1;
    }
}

u8 hal_gpio_drv_set(u8 gpio_index, u8 level)
{
    u8  lsb  = 0;
    u16 mask = 0;

    if (gpio_index >= GPIO_NR)
    {
        return 1;
    }
    else if (gpio_table[gpio_index].r_drv)
    {
        mask = gpio_table[gpio_index].m_drv;

        if (!mask)
        {
            return 1;
        }

        // Calculate LSB by dichotomy
        if ((mask & 0xFF) == 0)
        {
            mask >>= 8;
            lsb += 8;
        }
        if ((mask & 0xF) == 0)
        {
            mask >>= 4;
            lsb += 4;
        }
        if ((mask & 0x3) == 0)
        {
            mask >>= 2;
            lsb += 2;
        }
        if ((mask & 0x1) == 0)
        {
            lsb += 1;
        }

        if (level > (gpio_table[gpio_index].m_drv >> lsb))
        {
            return 1;
        }
        HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_drv) &= ~gpio_table[gpio_index].m_drv;
        HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_drv) |= ((level << lsb) & gpio_table[gpio_index].m_drv);
    }
    else
    {
        return 1; // no support set driving
    }
    return 0;
}

u8 hal_gpio_drv_get(u8 gpio_index, u8 *level)
{
    u8  lsb  = 0;
    u16 mask = 0;

    if (gpio_index >= GPIO_NR)
    {
        return 1;
    }
    else if (gpio_table[gpio_index].r_drv)
    {
        mask = gpio_table[gpio_index].m_drv;

        // Calculate LSB by dichotomy
        if ((mask & 0xFF) == 0)
        {
            mask >>= 8;
            lsb += 8;
        }
        if ((mask & 0xF) == 0)
        {
            mask >>= 4;
            lsb += 4;
        }
        if ((mask & 0x3) == 0)
        {
            mask >>= 2;
            lsb += 2;
        }
        if ((mask & 0x1) == 0)
        {
            lsb += 1;
        }
        *level = ((HAL_GPIO_RIU_REG(gpio_table[gpio_index].r_drv) & gpio_table[gpio_index].m_drv) >> lsb);
        return 0;
    }
    else
    {
        return 1;
    }
}

int hal_gpio_pm_to_irq(u8 gpio_index)
{
    return -1;
}

int hal_gpio_gpi_to_irq(u8 gpio_index)
{
    if ((gpio_index >= 0) && gpio_index <= PAD_SAR_GPIO0)
    {
        return _gpi_to_irq_table[gpio_index];
    }
    else
    {
        return -1;
    }
}

u8 hal_gpio_get_check_count(void)
{
    return hal_gpio_pad_check_info_count();
}

void *hal_gpio_get_check_info(u8 index)
{
    return hal_gpio_pad_check_info_get(index);
}

u8 hal_gpio_name_to_num(u8 *p_name, u8 *gpio_index)
{
    u8 index;
    for (index = 0; index < gpio_table_size; index++)
    {
        if (!strcmp((const char *)gpio_table[index].p_name, (const char *)p_name))
        {
            *gpio_index = index;
            return 0;
        }
    }
    return 1;
}

u8 hal_gpio_num_to_name(u8 gpio_index, const u8 **p_name)
{
    if (gpio_index >= GPIO_NR)
    {
        p_name = NULL;
        return 1;
    }
    *p_name = gpio_table[gpio_index].p_name;
    return 0;
}

u8 hal_gpio_padmode_to_val(u8 *p_mode, u32 *mode_to_val)
{
    return hal_gpio_padmux_to_val(p_mode, mode_to_val);
}

u32 *hal_gpio_padmode_to_padindex(u32 mode)
{
    return hal_gpio_padmdoe_to_padindex(mode);
}

u8 hal_gpio_get_reg_cfg(u8 gpio_index, struct sstar_gpio_reg_cfg *cfg)
{
    if (gpio_index >= GPIO_NR)
    {
        return 1;
    }
    cfg->r_out = gpio_table[gpio_index].r_out;
    cfg->m_out = gpio_table[gpio_index].m_out;
    return 0;
}
