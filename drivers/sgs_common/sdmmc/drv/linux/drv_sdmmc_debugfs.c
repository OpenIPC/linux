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

#include "linux/device.h"
#include "linux/fs.h"
#include "ms_msys.h"
#include "drv_gpio.h"
#include <linux/mmc/host.h>
#include <linux/mmc/card.h>
#include "drv_sdmmc_lnx.h"
#include "hal_sdmmc_timer.h"
#include "hal_sdmmc_regs.h"
#include "hal_sdmmc_intr.h"
#include "hal_sdmmc_platform.h"
#include "hal_sdmmc_platform_regs.h"
#include "hal_sdmmc_platform_pri_config.h"

static int            sdmmc_debug_options[SDMMC_NUM_TOTAL] = {0};
static dev_t          sdmmc_debug_devt[SDMMC_NUM_TOTAL]    = {0};
static struct device *sdmmc_debug_dev[SDMMC_NUM_TOTAL];
static const char *   help_msg =
    "-------------------------------------\n"
    "| mmc sysfs debug interface usage |\n"
    "-------------------------------------\n"
    "[show mmc debug info]:\n"
    "  cat <path>/debug\n"
    "[set mmc debug info options]:\n"
    "  echo 'help'      > <path>/debug # show this help\n"
    "  echo '[-]state'  > <path>/debug # disable|enable show host and device state\n"
    "  echo '[-]status' > <path>/debug # disable|enable show communication status between host and device\n"
    "  echo '[-]reg'    > <path>/debug # disable|enable show all mmc register value\n";

enum debug_option
{
    SHOW_HELP    = 0b00000001,
    BASIC_STATE  = 0b00000010,
    DUMP_REG     = 0b00000100,
    TRANS_STATUS = 0b00001000,
};

extern U32_T          gu32_SdmmcClk[SDMMC_NUM_TOTAL];
extern U32_T          gu32_SdmmcStatus[SDMMC_NUM_TOTAL];
extern S32_T          gu32_SdmmcCurCMD[SDMMC_NUM_TOTAL];
extern U32_T          gu32_SdmmcCMDArg[SDMMC_NUM_TOTAL];
extern volatile U16_T Trig_MIE_INTR[SDMMC_NUM_TOTAL];

#ifndef PAGE_SIZE
#define PAGE_SIZE 4096
#endif

static u32 show_sdmmc_state(struct sgs_sdmmc_slot *p_sdmmc_slot, char *str, char *end)
{
    struct sgs_mmc_priv *p_sdmmc_priv = p_sdmmc_slot->p_mmc_priv;
    IpOrder              eIP          = p_sdmmc_slot->ipOrder;
    char *               cursor       = str;
    char                 level        = 0;
#if (D_OS == D_OS__LINUX)
    struct mmc_host *  host      = p_sdmmc_slot->mmc;
    static const char *vdd_str[] = {
        [8] = "2.0",  [9] = "2.1",  [10] = "2.2", [11] = "2.3", [12] = "2.4", [13] = "2.5",
        [14] = "2.6", [15] = "2.7", [16] = "2.8", [17] = "2.9", [18] = "3.0", [19] = "3.1",
        [20] = "3.2", [21] = "3.3", [22] = "3.4", [23] = "3.5", [24] = "3.6",
    };
    struct mmc_ios *ios = &host->ios;
    const char *    string;
    const char *    type;
#endif

    cursor += snprintf(cursor, end - cursor, "------------------------------------------------------------\n");
    cursor += snprintf(cursor, end - cursor, "| Driver State                                             |\n");
    cursor += snprintf(cursor, end - cursor, "------------------------------------------------------------\n");

    cursor += snprintf(cursor, end - cursor, "Host Info:\n");
    cursor +=
        snprintf(cursor, end - cursor, "MCG: \t\t\t%s\n", (CARD_REG(A_CLK_EN_REG(eIP)) & R_MCG_DISABLE) ? "ON" : "OFF");
#if defined(CONFIG_SGS_SDMMC_INTERRUPT_MODE)
    cursor += snprintf(cursor, end - cursor, "MIE interrupt: \t\t%s\n", "Enable");
#else
    cursor += snprintf(cursor, end - cursor, "MIE interrupt: \t\t%s\n", "Disable");
#endif
#if (D_OS == D_OS__LINUX)
    cursor +=
        snprintf(cursor, end - cursor, "HotPlug: \t\t%s\n", host->caps & MMC_CAP_NONREMOVABLE ? "Disable" : "Enable");
    if (!(host->caps & MMC_CAP_NONREMOVABLE))
        cursor += snprintf(cursor, end - cursor, "Cdz: \t\t\t%s\n",
                           host->caps & MMC_CAP_NEEDS_POLL ? "Polling" : "Interrupt");
    cursor += snprintf(cursor, end - cursor, "Tansfermode: \t\t%s\n", p_sdmmc_priv->u8_transMode ? "ADMA" : "DMA");
    cursor += snprintf(cursor, end - cursor, "Supported Device: \t%s%s%s\n", host->caps2 & MMC_CAP2_NO_SD ? "" : "SD ",
                       host->caps2 & MMC_CAP2_NO_SDIO ? "" : "SDIO ", host->caps2 & MMC_CAP2_NO_MMC ? "" : "eMMC ");
    cursor += snprintf(cursor, end - cursor, "Host Capabilities: \t0x%x\n", host->caps);
    cursor += snprintf(cursor, end - cursor, "More Host Capabilities: 0x%x\n", host->caps2);
    cursor += snprintf(cursor, end - cursor, "Supported Bus Width: \t%s\n",
                       host->caps & MMC_CAP_8_BIT_DATA   ? "8/4/1 bits"
                       : host->caps & MMC_CAP_4_BIT_DATA ? "4/1 bits"
                                                         : "1 bit");
    cursor += snprintf(cursor, end - cursor, "Supported Bus Timing: \t%s", "Default speed");
    if (host->caps & (MMC_CAP_MMC_HIGHSPEED | MMC_CAP_SD_HIGHSPEED))
        cursor += snprintf(cursor, end - cursor, "%s", " and High speed");
    if (host->caps & MMC_CAP_UHS_SDR104)
        cursor += snprintf(cursor, end - cursor, "%s", " and SDR104");
    if (host->caps & MMC_CAP_UHS_SDR50)
        cursor += snprintf(cursor, end - cursor, "%s", " and SDR50");
    if (host->caps & MMC_CAP_UHS_DDR50)
        cursor += snprintf(cursor, end - cursor, "%s", " and DDR50");
    if (host->caps & MMC_CAP2_HS200_1_8V_SDR)
        cursor += snprintf(cursor, end - cursor, "%s", " and HS200");
    if (host->caps & (MMC_CAP2_HS400_1_8V | MMC_CAP2_HS200_1_8V_SDR))
        cursor += snprintf(cursor, end - cursor, "%s", " and HS400");
    if (host->caps & MMC_CAP_1_8V_DDR)
        cursor += snprintf(cursor, end - cursor, "%s", " and DDR52");
    cursor += snprintf(cursor, end - cursor, "\n");
#endif
    cursor += snprintf(cursor, end - cursor, "Supported Max Frequency: %d\n", p_sdmmc_priv->u32_maxClk);
    cursor += snprintf(cursor, end - cursor, "\n");

    cursor += snprintf(cursor, end - cursor, "CDZ Pin:  \t\t%d", p_sdmmc_priv->mmc_PMuxInfo.u32_PinCdzRst);
    if (!drv_gpio_pad_read(p_sdmmc_priv->mmc_PMuxInfo.u32_PinCdzRst, &level))
        cursor += snprintf(cursor, end - cursor, "  staus: %s\n", level ? "High" : "Low");

    cursor += snprintf(cursor, end - cursor, "Control Power Pin: \t%d", p_sdmmc_priv->mmc_PMuxInfo.u32_PinPWR);
    if (!drv_gpio_pad_read(p_sdmmc_priv->mmc_PMuxInfo.u32_PinPWR, &level))
        cursor += snprintf(cursor, end - cursor, "  staus: %s\n", level ? "High" : "Low");

    level = 0;
    cursor += snprintf(cursor, end - cursor, "\nCurrent Driving:\n");
    if (!drv_gpio_drv_get(p_sdmmc_priv->mmc_PMuxInfo.u32_PinCLK, &level))
        cursor += snprintf(cursor, end - cursor, "Clk Driving: \t%d\n", level);
    level = 0;
    if (!drv_gpio_drv_get(p_sdmmc_priv->mmc_PMuxInfo.u32_PinCMD, &level))
        cursor += snprintf(cursor, end - cursor, "Cmd Driving: \t%d\n", level);
    level = 0;
    if (!drv_gpio_drv_get(p_sdmmc_priv->mmc_PMuxInfo.u32_PinDAT[0], &level))
        cursor += snprintf(cursor, end - cursor, "Data Driving: \t%d\n", level);

#if (D_OS == D_OS__LINUX)
    cursor += snprintf(cursor, end - cursor, "\nCard Info:\n");

    if (!host->card)
    {
        cursor += snprintf(cursor, end - cursor, "Device not recognized\n\n");
        return cursor - str;
    }

    switch (host->card->type)
    {
        case MMC_TYPE_MMC:
            type = "MMC";
            break;
        case MMC_TYPE_SD:
            type = "SD";
            if (mmc_card_blockaddr(host->card))
            {
                if (mmc_card_ext_capacity(host->card))
                    type = "SDXC";
                else
                    type = "SDHC";
            }
            break;
        case MMC_TYPE_SDIO:
            type = "SDIO";
            break;
        case MMC_TYPE_SD_COMBO:
            type = "SD-combo";
            if (mmc_card_blockaddr(host->card))
                type = "SDHC-combo";
            break;
        default:
            type = "?";
            break;
    }
    cursor += snprintf(cursor, end - cursor, "Current Card: \t%s\n", type);

    cursor += snprintf(cursor, end - cursor, "Clock:\t\t%u Hz\n", ios->clock);
    if (host->actual_clock)
        cursor += snprintf(cursor, end - cursor, "actual clock:\t%u Hz\n", host->actual_clock);
    cursor += snprintf(cursor, end - cursor, "Vdd:\t\t%u ", ios->vdd);
    if ((1 << ios->vdd) & MMC_VDD_165_195)
        cursor += snprintf(cursor, end - cursor, "(1.65 - 1.95 V)\n");
    else if (ios->vdd < (ARRAY_SIZE(vdd_str) - 1) && vdd_str[ios->vdd] && vdd_str[ios->vdd + 1])
        cursor += snprintf(cursor, end - cursor, "(%s ~ %s V)\n", vdd_str[ios->vdd], vdd_str[ios->vdd + 1]);
    else
        cursor += snprintf(cursor, end - cursor, "(invalid)\n");

    switch (ios->bus_mode)
    {
        case MMC_BUSMODE_OPENDRAIN:
            string = "open drain";
            break;
        case MMC_BUSMODE_PUSHPULL:
            string = "push-pull";
            break;
        default:
            string = "invalid";
            break;
    }
    cursor += snprintf(cursor, end - cursor, "Bus mode:\t%u (%s)\n", ios->bus_mode, string);

    switch (ios->chip_select)
    {
        case MMC_CS_DONTCARE:
            string = "don't care";
            break;
        case MMC_CS_HIGH:
            string = "active high";
            break;
        case MMC_CS_LOW:
            string = "active low";
            break;
        default:
            string = "invalid";
            break;
    }
    cursor += snprintf(cursor, end - cursor, "Chip select:\t%u (%s)\n", ios->chip_select, string);

    switch (ios->power_mode)
    {
        case MMC_POWER_OFF:
            string = "off";
            break;
        case MMC_POWER_UP:
            string = "up";
            break;
        case MMC_POWER_ON:
            string = "on";
            break;
        default:
            string = "invalid";
            break;
    }
    cursor += snprintf(cursor, end - cursor, "Power mode:\t%u (%s)\n", ios->power_mode, string);
    cursor += snprintf(cursor, end - cursor, "Bus width:\t%u (%u bits)\n", ios->bus_width, 1 << ios->bus_width);

    switch (ios->timing)
    {
        case MMC_TIMING_LEGACY:
            string = "legacy";
            break;
        case MMC_TIMING_MMC_HS:
            string = "mmc high-speed";
            break;
        case MMC_TIMING_SD_HS:
            string = "sd high-speed";
            break;
        case MMC_TIMING_UHS_SDR12:
            string = "sd uhs SDR12";
            break;
        case MMC_TIMING_UHS_SDR25:
            string = "sd uhs SDR25";
            break;
        case MMC_TIMING_UHS_SDR50:
            string = "sd uhs SDR50";
            break;
        case MMC_TIMING_UHS_SDR104:
            string = "sd uhs SDR104";
            break;
        case MMC_TIMING_UHS_DDR50:
            string = "sd uhs DDR50";
            break;
        case MMC_TIMING_MMC_DDR52:
            string = "mmc DDR52";
            break;
        case MMC_TIMING_MMC_HS200:
            string = "mmc HS200";
            break;
        case MMC_TIMING_MMC_HS400:
            string = mmc_card_hs400es(host->card) ? "mmc HS400 enhanced strobe" : "mmc HS400";
            break;
        default:
            string = "invalid";
            break;
    }
    cursor += snprintf(cursor, end - cursor, "Timing spec:\t%u (%s)\n", ios->timing, string);

    switch (ios->signal_voltage)
    {
        case MMC_SIGNAL_VOLTAGE_330:
            string = "3.30 V";
            break;
        case MMC_SIGNAL_VOLTAGE_180:
            string = "1.80 V";
            break;
        case MMC_SIGNAL_VOLTAGE_120:
            string = "1.20 V";
            break;
        default:
            string = "invalid";
            break;
    }
    cursor += snprintf(cursor, end - cursor, "Signal voltage:\t%u (%s)\n", ios->signal_voltage, string);

    switch (ios->drv_type)
    {
        case MMC_SET_DRIVER_TYPE_A:
            string = "driver type A";
            break;
        case MMC_SET_DRIVER_TYPE_B:
            string = "driver type B";
            break;
        case MMC_SET_DRIVER_TYPE_C:
            string = "driver type C";
            break;
        case MMC_SET_DRIVER_TYPE_D:
            string = "driver type D";
            break;
        default:
            string = "invalid";
            break;
    }
    cursor += snprintf(cursor, end - cursor, "Driver type:\t%u (%s)\n", ios->drv_type, string);
#endif

    cursor += snprintf(cursor, end - cursor, "\nClock Phase:\t%s\n",
                       p_sdmmc_priv->mmc_clkPha.u8_clkPhaEn ? "Enable" : "Disable");
    if (p_sdmmc_priv->mmc_clkPha.u8_clkPhaEn)
    {
        if (p_sdmmc_priv->mmc_clkPha.u8_eightPhaEn)
        {
            cursor += snprintf(cursor, end - cursor, "TX phase:\t%u\n",
                               p_sdmmc_priv->mmc_clkPha.u8_eightPha_TX ? p_sdmmc_priv->mmc_clkPha.eClkPha_TX + 4
                                                                       : p_sdmmc_priv->mmc_clkPha.eClkPha_TX);
            cursor += snprintf(cursor, end - cursor, "RX phase:\t%u\n",
                               p_sdmmc_priv->mmc_clkPha.u8_eightPha_RX ? p_sdmmc_priv->mmc_clkPha.eClkPha_RX + 4
                                                                       : p_sdmmc_priv->mmc_clkPha.eClkPha_RX);
        }
        else
        {
            cursor += snprintf(cursor, end - cursor, "TX phase:\t%u\n", p_sdmmc_priv->mmc_clkPha.eClkPha_TX);
            cursor += snprintf(cursor, end - cursor, "RX phase:\t%u\n", p_sdmmc_priv->mmc_clkPha.eClkPha_RX);
        }
    }

    return cursor - str;
}

static u32 show_sdmmc_trans_status(struct sgs_sdmmc_slot *p_sdmmc_slot, char *str, char *end)
{
    char *  cursor = str;
    IpOrder eIP    = p_sdmmc_slot->ipOrder;

    cursor += snprintf(cursor, end - cursor, "\n------------------------------------------------------------\n");
    cursor += snprintf(cursor, end - cursor, "| Host and Device Transfer Status                            |\n");
    cursor += snprintf(cursor, end - cursor, "------------------------------------------------------------\n");
    if (gu32_SdmmcCurCMD[eIP] != -1)
    {
        cursor += snprintf(cursor, end - cursor, "Current transfer freqency: %dKHz\n", gu32_SdmmcClk[eIP] / 1000);
        cursor += snprintf(cursor, end - cursor, "Current transfer command:  CMD_%u(0x%08X)\n", gu32_SdmmcCurCMD[eIP],
                           gu32_SdmmcCMDArg[eIP]);
        cursor += snprintf(cursor, end - cursor, "Current transfer result:   %s\n",
                           gu32_SdmmcStatus[eIP] == 0 ? "OK" : "Fail");

#if defined(CONFIG_SGS_SDMMC_INTERRUPT_MODE)
        cursor += snprintf(cursor, end - cursor, "\nMIEEvent_ForInt: 0x%04X\n", Hal_CARD_INT_GetMIEEvent(eIP));
        cursor += snprintf(cursor, end - cursor, "Trig_MIE_INTR:   0x%04X\n", Trig_MIE_INTR[eIP]);
#endif
    }
    else
        cursor += snprintf(cursor, end - cursor, "Card Not Recognized\n\n");

    return cursor - str;
}

static u32 show_sdmmc_reg(struct sgs_sdmmc_slot *p_sdmmc_slot, char *str, char *end)
{
    char *  cursor = str;
    int     i      = 0;
    IpOrder eIP    = p_sdmmc_slot->ipOrder;

    cursor += snprintf(cursor, end - cursor, "\n------------------------------------------------------------\n");
    cursor += snprintf(cursor, end - cursor, "| Register State                                           |\n");
    cursor += snprintf(cursor, end - cursor, "------------------------------------------------------------\n");
    cursor += snprintf(cursor, end - cursor, "MMC%d:%#04X\n", p_sdmmc_slot->slotNo,
                       ((U32_T)(uintptr_t)A_SD_REG_POS(eIP) & 0x00FFFF00) >> 9);
    for (i = 0; i < 0x80; i++)
    {
        if ((i == 0) || ((i % 8) == 0))
        {
            cursor += snprintf(cursor, end - cursor, "%02X:", i);
        }

        cursor += snprintf(cursor, end - cursor, " 0x%04X", CARD_REG(GET_CARD_REG_ADDR(A_SD_REG_POS(eIP), i)));

        if (((i + 1) % 8) == 0)
        {
            cursor += snprintf(cursor, end - cursor, "\n");
        }
    }
    cursor += snprintf(cursor, end - cursor, "CLK GEN:%#04X\n", ((U32_T)(uintptr_t)A_CLKGEN_BANK & 0x00FFFF00) >> 9);

    for (i = 0; i < 0x80; i++)
    {
        if ((i == 0) || ((i % 8) == 0))
        {
            cursor += snprintf(cursor, end - cursor, "%02X:", i);
        }

        cursor += snprintf(cursor, end - cursor, " 0x%04X", CARD_REG(GET_CARD_REG_ADDR(A_CLKGEN_BANK, i)));

        if (((i + 1) % 8) == 0)
        {
            cursor += snprintf(cursor, end - cursor, "\n");
        }
    }

#if defined(CONFIG_SUPPORT_SD30) || defined(CONFIG_SUPPORT_EMMC50)
    cursor +=
        snprintf(cursor, end - cursor, "MMC PLL:%#04X\n", ((U32_T)(uintptr_t)A_SD_PLL_POS(eIP) & 0x00FFFF00) >> 9 >> 8);
    for (i = 0; i < 0x80; i++)
    {
        if ((i == 0) || ((i % 8) == 0))
        {
            cursor += snprintf(cursor, end - cursor, "%02X:", i);
        }

        cursor += snprintf(cursor, end - cursor, " 0x%04X", CARD_REG(GET_CARD_REG_ADDR(A_SD_PLL_POS(eIP), i)));

        if (((i + 1) % 8) == 0)
        {
            cursor += snprintf(cursor, end - cursor, "\n");
        }
    }
#endif
    return cursor - str;
}

ssize_t sgs_sdmmc_debug_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    int                    enable       = 1;
    struct sgs_sdmmc_slot *p_sdmmc_slot = dev_get_drvdata(dev);
    int                    slot         = p_sdmmc_slot->slotNo;

    if (NULL == buf)
    {
        return -EINVAL;
    }

    if (buf[0] == '-')
    {
        enable = 0;
        buf++;
    }

    if (!strncmp("help", buf, strlen("help")))
    {
        sdmmc_debug_options[slot] |= SHOW_HELP;
    }
    else if (!strncmp("state", buf, strlen("state")))
    {
        if (enable)
        {
            sdmmc_debug_options[slot] |= BASIC_STATE;
        }
        else
        {
            sdmmc_debug_options[slot] &= ~BASIC_STATE;
        }
    }
    else if (!strncmp("status", buf, strlen("status")))
    {
        if (enable)
        {
            sdmmc_debug_options[slot] |= TRANS_STATUS;
        }
        else
        {
            sdmmc_debug_options[slot] &= ~TRANS_STATUS;
        }
    }
    else if (!strncmp("reg", buf, strlen("reg")))
    {
        if (enable)
        {
            sdmmc_debug_options[slot] |= DUMP_REG;
        }
        else
        {
            sdmmc_debug_options[slot] &= ~DUMP_REG;
        }
    }
    else
    {
        return -EINVAL;
    }

    return n;
}

ssize_t sgs_sdmmc_debug_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    int                    fill         = 0;
    char *                 end          = buf + PAGE_SIZE;
    struct sgs_sdmmc_slot *p_sdmmc_slot = dev_get_drvdata(dev);
    int                    slot         = p_sdmmc_slot->slotNo;

    if ((!sdmmc_debug_options[slot]) || (sdmmc_debug_options[slot] & SHOW_HELP))
    {
        sdmmc_debug_options[slot] &= ~SHOW_HELP;
        fill += snprintf(buf + fill, end - (buf + fill), help_msg);
        return fill;
    }

    if (sdmmc_debug_options[slot] & BASIC_STATE)
    {
        fill += show_sdmmc_state(p_sdmmc_slot, buf + fill, end);
    }

    if (sdmmc_debug_options[slot] & TRANS_STATUS)
    {
        fill += show_sdmmc_trans_status(p_sdmmc_slot, buf + fill, end);
    }

    if (sdmmc_debug_options[slot] & DUMP_REG)
    {
        fill += show_sdmmc_reg(p_sdmmc_slot, buf + fill, end);
    }

    return fill;
}
static DEVICE_ATTR(debug, 0644, sgs_sdmmc_debug_show, sgs_sdmmc_debug_store);

int drv_sdmmc_debugsys_init(struct sgs_sdmmc_slot *p_sdmmc_slot)
{
    int  ret = 0;
    char name[32];

    sprintf(name, "%s%d", "mmc", p_sdmmc_slot->slotNo);
    ret = alloc_chrdev_region(&sdmmc_debug_devt[p_sdmmc_slot->slotNo], 0, 1, name);
    if (ret)
    {
        printk("failed to alloc mmc char device (%d)\n", ret);
        goto fail0;
    }

    sdmmc_debug_dev[p_sdmmc_slot->slotNo] =
        device_create(msys_get_sysfs_class(), NULL, sdmmc_debug_devt[p_sdmmc_slot->slotNo], p_sdmmc_slot, name);
    if (IS_ERR(sdmmc_debug_dev[p_sdmmc_slot->slotNo]))
    {
        goto fail1;
    }

    device_create_file(sdmmc_debug_dev[p_sdmmc_slot->slotNo], &dev_attr_debug);
    return 0;

fail1:
    unregister_chrdev_region(sdmmc_debug_devt[p_sdmmc_slot->slotNo], 1);
fail0:
    return 1;
}

void drv_sdmmc_debugsys_deinit(struct sgs_sdmmc_slot *p_sdmmc_slot)
{
    device_remove_file(sdmmc_debug_dev[p_sdmmc_slot->slotNo], &dev_attr_debug);
    device_destroy(msys_get_sysfs_class(), sdmmc_debug_devt[p_sdmmc_slot->slotNo]);
    unregister_chrdev_region(sdmmc_debug_devt[p_sdmmc_slot->slotNo], 1);
}
