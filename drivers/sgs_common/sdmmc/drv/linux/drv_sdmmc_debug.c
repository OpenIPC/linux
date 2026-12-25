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

#include "cam_os_wrapper.h"
#include <linux/slab.h>
#include <linux/version.h>
#include <linux/mmc/host.h>
#include "core.h"
#include "drv_sdmmc_lnx.h"
#include "hal_sdmmc_v5.h"
#include "hal_sdmmc_platform.h"
#include "hal_sdmmc_platform_pri_config.h"
#include "drv_sdmmc_command.h"
#include "drv_sdmmc_debug.h"
#include "drv_sdmmc_verify.h"

//***********************************************************************************************************
// Config Setting (Internel)
//***********************************************************************************************************
#if 1
#define prtstring(fmt, arg...) printk(KERN_CONT fmt, ##arg)
#else
#define prtstring(fmt, arg...)
#endif
extern CamOsMutex_t     sdmmc_mutex[SDMMC_NUM_TOTAL];
extern struct list_head sdmmc_command_list;
extern U32_T            gu32_SdmmcClk[SDMMC_NUM_TOTAL];
extern U32_T            gu32_SdmmcStatus[SDMMC_NUM_TOTAL];
extern S32_T            gu32_SdmmcCurCMD[SDMMC_NUM_TOTAL];
extern U32_T            gu32_SdmmcCMDArg[SDMMC_NUM_TOTAL];
extern U8_T *           gu8EMMC_SectorBuf; // 512 bytes
extern BOOL_T           gb_SynPllSSCSwitch[3];
extern U16_T            gu16_SynPllSSCStep;
extern U16_T            gu16_SynPllSSCSpan;

//###########################################################################################################
//###########################################################################################################
/**
 * sdmmc_parse_args - Split a string into argv
 * @buf:   The string to be splited
 * @argc:  The splited args count
 * @argv:  The args array to be filled
 * @delims: The delims to split buf
 * @max:   The max split args count
 *
 * sdmmc_parse_args() will updates buf point context.
 *
 * It returns '0' means success, negative means fail.
 */
int sdmmc_parse_args(char *buf, int *argc, char **argv, char *delims, int max)
{
    char *token;

    *argc = 0;

    if (!buf)
    {
        return -EINVAL;
    }

    while ((*argc < max) && ((token = strsep(&buf, delims)) != NULL))
    {
        if (*token == '\0')
        {
            continue;
        }
        argv[*argc] = token;
        *argc += 1;
    }

    return 0;
}
EXPORT_SYMBOL(sdmmc_parse_args);

int _Get_Sdmmc_Status(U32_T *u32Status, U8_T *u8Buf)
{
    S32_T ret = 0;

    switch (*u32Status)
    {
        case EV_STS_OK:
            ret = sprintf(u8Buf, "%s", "OK");
            break;
        case EV_STS_RD_CERR:
            ret = sprintf(u8Buf, "%s", "Err_<Read CRC Error>");
            break;
        case EV_STS_WD_CERR:
            ret = sprintf(u8Buf, "%s", "Err_<Write CRC Error>");
            break;
        case EV_STS_WR_TOUT:
            ret = sprintf(u8Buf, "%s", "Err_<Write Timeout>");
            break;
        case EV_STS_NORSP:
            ret = sprintf(u8Buf, "%s", "Err_<CMD No Response>");
            break;
        case EV_STS_RSP_CERR:
            ret = sprintf(u8Buf, "%s", "Err_<Response CRC Error>");
            break;
        case EV_STS_RD_TOUT:
            ret = sprintf(u8Buf, "%s", "Err_<Read Timeout>");
            break;
        case EV_STS_DAT0_BUSY:
            ret = sprintf(u8Buf, "%s", "Err_<Card Busy>");
            break;
        case EV_STS_MIE_TOUT:
            ret = sprintf(u8Buf, "%s", "Err_<Wait Event Timeout>");
            break;

        default:
            ret = sprintf(u8Buf, "%s", "Err_<Card Not Recognized>");
            break;
    }

    if (ret < 0)
    {
        return -EINVAL;
    }

    return ret;
}

static ssize_t sdmmc_get_clk_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char                   clk_buf[255];
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    IpOrder                eIP          = p_sdmmc_host->sdmmc_slot->ipOrder;

    if (sprintf(clk_buf, " >> sdmmc_%d : %dKHz\n", eIP, gu32_SdmmcClk[eIP] / 1000) < 0)
    {
        return -EINVAL;
    }

    return sprintf(buf, "%s\n", clk_buf);
}
DEVICE_ATTR(debug_get_sdmmc_clock, S_IRUSR, sdmmc_get_clk_show, NULL);

static ssize_t sdmmc_get_status_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    U32_T                  ret = 0;
    U8_T                   u8Buf[32];
    char                   clk_buf[255];
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    IpOrder                eIP          = p_sdmmc_host->sdmmc_slot->ipOrder;

    if (_Get_Sdmmc_Status(&gu32_SdmmcStatus[eIP], u8Buf) < 0)
    {
        return -EINVAL;
    }

    if (gu32_SdmmcCurCMD[eIP] == -1)
    {
        ret = sprintf(clk_buf, " >> sdmmc_%d card status : %s\n", eIP, u8Buf);
    }
    else
    {
        ret = sprintf(clk_buf, " >> sdmmc_%d CMD_%d(0x%08X) %s\n", eIP, gu32_SdmmcCurCMD[eIP], gu32_SdmmcCMDArg[eIP],
                      u8Buf);
    }

    if (ret < 0)
    {
        return -EINVAL;
    }

    return sprintf(buf, "%s\n", clk_buf);
}
DEVICE_ATTR(debug_get_sdmmc_status, S_IRUSR, sdmmc_get_status_show, NULL);

#if defined(CONFIG_SUPPORT_SDMMC_COMMAND)
static ssize_t emmc_extcsd_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    U16_T                  u16Err = 0, u16_i = 0;
    U16_T                  u16SlotNo = p_sdmmc_host->sdmmc_slot->slotNo;

    CamOsMutexLock(&sdmmc_mutex[u16SlotNo]);
    Apply_PAGE_BUFFER();
    u16Err = eMMC_GetExtCSD(p_sdmmc_host->sdmmc_slot, gu8EMMC_SectorBuf);
    CamOsMutexUnlock(&sdmmc_mutex[u16SlotNo]);

    if (u16Err)
        pr_err("eMMC_%d read extcsd error:0x%08x ! \n", u16SlotNo, u16Err);

    for (u16_i = 0; u16_i < 512; u16_i++)
    {
        if (0 == u16_i % 16)
        {
            sdmmc_print(KERN_ERR "");
            sdmmc_print(KERN_ERR KERN_CONT "%03Xh:| ", u16_i);
        }

        sdmmc_print(KERN_ERR KERN_CONT " 0x%02X", gu8EMMC_SectorBuf[u16_i]);
    }
    sdmmc_print("\r\n");

    return 0;
}

static ssize_t eMMC_extcsd_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    U32_T                  index, value, temp;
    U16_T                  u16SlotNo = p_sdmmc_host->sdmmc_slot->slotNo;
    U16_T                  u16Err    = 0;

    if (buf == NULL)
        return -EINVAL;

    temp = sscanf(buf, "%x %x", &index, &value);
    if (temp != 2)
        goto EPMT;

    if (index > 0x1FF || value > 0xFF)
    {
        pr_err("\r\n>> eMMC_%d Invalid parameter <<\r\n", u16SlotNo);
        goto EPMT;
    }

    CamOsMutexLock(&sdmmc_mutex[u16SlotNo]);
    u16Err = eMMC_ModifyExtCSD(p_sdmmc_host->sdmmc_slot->ipOrder, eMMC_ExtCSD_WByte, index, value);
    CamOsMutexUnlock(&sdmmc_mutex[u16SlotNo]);

    if (u16Err)
    {
        pr_err("eMMC_%d error(%X): set extcsd fail ! \n", u16SlotNo, u16Err);
        return u16Err;
    }
    pr_err("eMMC_%d: set extcsd index 0x%x value 0x%x success.\n", u16SlotNo, index, value);

    return count;

EPMT:
    pr_err("%s usage:\n", __FUNCTION__);
    pr_err("echo 'index value' > eMMC_extcsd \n");
    pr_err("[index:0-0x1FF] [value:0x0-0xFF]\n");
    return -EINVAL;
}

DEVICE_ATTR(eMMC_extcsd, S_IRUSR | S_IWUSR, emmc_extcsd_show, eMMC_extcsd_store);

static ssize_t emmc_bootbus_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    U16_T                  u16Err       = 0;
    U16_T                  u16SlotNo    = p_sdmmc_host->sdmmc_slot->slotNo;

    CamOsMutexLock(&sdmmc_mutex[u16SlotNo]);
    Apply_PAGE_BUFFER();
    u16Err = eMMC_GetExtCSD(p_sdmmc_host->sdmmc_slot, gu8EMMC_SectorBuf);
    CamOsMutexUnlock(&sdmmc_mutex[u16SlotNo]);

    if (u16Err)
        pr_err("eMMC_%d read boot_bus error:0x%08x ! \n", u16SlotNo, u16Err);

    pr_err("eMMC_%d boot_bus : %d bit!\n", u16SlotNo,
           ((gu8EMMC_SectorBuf[EXT_CSD_BOOT_BUS_WIDTH] & 0x3) == 0)   ? 1
           : ((gu8EMMC_SectorBuf[EXT_CSD_BOOT_BUS_WIDTH] & 0x3) == 1) ? 4
           : ((gu8EMMC_SectorBuf[EXT_CSD_BOOT_BUS_WIDTH] & 0x3) == 2) ? 8
                                                                      : 0xffff);
    return 0;
}

static ssize_t eMMC_bootbus_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    U32_T                  bootbus, temp;
    U16_T                  u16SlotNo = p_sdmmc_host->sdmmc_slot->slotNo;
    U16_T                  u16Err    = 0;

    if (buf == NULL)
        return -EINVAL;

    temp = sscanf(buf, "%d", &bootbus);
    if (temp != 1)
        goto EPMT;

    if (bootbus == 0x0)
    {
        pr_err("\r\n>> eMMC_%d Select 1x bus width <<\r\n", u16SlotNo);
    }
    else if (bootbus == 0x1)
    {
        pr_err("\r\n>> eMMC_%d Select 4x bus width <<\r\n", u16SlotNo);
    }
    else if (bootbus == 0x2)
    {
        pr_err("\r\n>> eMMC_%d Select 8x bus width <<\r\n", u16SlotNo);
    }
    else
    {
        pr_err("\r\n>> eMMC_%d Invalid parameter <<\r\n", u16SlotNo);
        goto EPMT;
    }

    CamOsMutexLock(&sdmmc_mutex[u16SlotNo]);
    u16Err = eMMC_ModifyExtCSD(p_sdmmc_host->sdmmc_slot->ipOrder, eMMC_ExtCSD_WByte, EXT_CSD_BOOT_BUS_WIDTH,
                               EXT_CSD_BOOT_BUS_WIDTH_MODE(0) | EXT_CSD_BOOT_BUS_WIDTH_RESET(0)
                                   | EXT_CSD_BOOT_BUS_WIDTH_WIDTH(bootbus));
    CamOsMutexUnlock(&sdmmc_mutex[u16SlotNo]);

    if (u16Err)
    {
        pr_err("eMMC_%d error(%X): set boot bus width fail ! \n", u16SlotNo, u16Err);
        return u16Err;
    }

    return count;

EPMT:
    pr_err("%s usage:\n", __FUNCTION__);
    pr_err("echo 'bootbus' > eMMC_bootbus \n");
    pr_err("[bootbus] [0]-> 1 bit mode, [1]-> 4 bit mode, [2]-> 8 bit mode\n");
    return -EINVAL;
}

DEVICE_ATTR(eMMC_bootbus, S_IRUSR | S_IWUSR, emmc_bootbus_show, eMMC_bootbus_store);

static ssize_t emmc_partconf_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    U16_T                  u16Err       = 0;
    U16_T                  u16SlotNo    = p_sdmmc_host->sdmmc_slot->slotNo;

    CamOsMutexLock(&sdmmc_mutex[u16SlotNo]);
    Apply_PAGE_BUFFER();
    u16Err = eMMC_GetExtCSD(p_sdmmc_host->sdmmc_slot, gu8EMMC_SectorBuf);
    CamOsMutexUnlock(&sdmmc_mutex[u16SlotNo]);

    if (u16Err)
        prtstring("eMMC_%d read boot part config error:0x%08x ! \n", u16SlotNo, u16Err);

    prtstring("eMMC_%d partconf : %s!\n", u16SlotNo,
              (((gu8EMMC_SectorBuf[EXT_CSD_PART_CONF] >> 3) & 7) == 0)   ? "don't support boot"
              : (((gu8EMMC_SectorBuf[EXT_CSD_PART_CONF] >> 3) & 7) == 1) ? "boot1"
              : (((gu8EMMC_SectorBuf[EXT_CSD_PART_CONF] >> 3) & 7) == 2) ? "boot2"
              : (((gu8EMMC_SectorBuf[EXT_CSD_PART_CONF] >> 3) & 7) == 7) ? "UDA"
                                                                         : "Unknow");
    return 0;
}

static ssize_t eMMC_partconf_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    U32_T                  partconf, temp;
    U16_T                  u16SlotNo = p_sdmmc_host->sdmmc_slot->slotNo;
    U16_T                  u16Err    = 0;

    if (buf == NULL)
        return -EINVAL;

    temp = sscanf(buf, "%d", &partconf);
    if (temp != 1)
        goto EPMT;

    if (partconf == 0x0)
    {
        pr_err("\r\n>> eMMC_%d Do not support boot <<\r\n", u16SlotNo);
    }
    else if (partconf == 0x1)
    {
        pr_err("\r\n>> eMMC_%d Select boot partition 1 <<\r\n", u16SlotNo);
    }
    else if (partconf == 0x2)
    {
        pr_err("\r\n>> eMMC_%d Select boot partition 2 <<\r\n", u16SlotNo);
    }
    else if (partconf == 0x7)
    {
        pr_err("\r\n>> eMMC_%d Select UDA partition <<\r\n", u16SlotNo);
    }
    else
    {
        pr_err("\r\n>> eMMC_%d Invalid parameter <<\r\n", u16SlotNo);
        goto EPMT;
    }

    CamOsMutexLock(&sdmmc_mutex[u16SlotNo]);
    u16Err = eMMC_ModifyExtCSD(p_sdmmc_host->sdmmc_slot->ipOrder, eMMC_ExtCSD_WByte, EXT_CSD_PART_CONF,
                               EXT_CSD_BOOT_ACK(0) | EXT_CSD_BOOT_PART_NUM(partconf) | EXT_CSD_PARTITION_ACCESS(0));
    CamOsMutexUnlock(&sdmmc_mutex[u16SlotNo]);

    if (u16Err)
    {
        pr_err("eMMC_%d error(%X): set boot part config fail ! \n", u16SlotNo, u16Err);
        return u16Err;
    }

    return count;

EPMT:
    pr_err("%s usage:\n", __FUNCTION__);
    pr_err("echo 'partconf' > eMMC_partconf \n");
    pr_err(
        "[partconf] [0]-> don't support boot, [1]-> boot0 partition, [2]-> boot1 partiton, [7]-> UDA "
        "partiton\n");
    return -EINVAL;
}

DEVICE_ATTR(eMMC_partconf, S_IRUSR | S_IWUSR, emmc_partconf_show, eMMC_partconf_store);

static ssize_t emmc_hwreset_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    U16_T                  u16Err       = 0;
    U16_T                  u16SlotNo    = p_sdmmc_host->sdmmc_slot->slotNo;

    CamOsMutexLock(&sdmmc_mutex[u16SlotNo]);
    Apply_PAGE_BUFFER();
    u16Err = eMMC_GetExtCSD(p_sdmmc_host->sdmmc_slot, gu8EMMC_SectorBuf);
    CamOsMutexUnlock(&sdmmc_mutex[u16SlotNo]);

    if (u16Err)
        pr_err("eMMC_%d read read RST_n enable error:0x%08x ! \n", u16SlotNo, u16Err);

    prtstring("\033[7;33meMMC_%d RST_n enable : %d!\033[m\r\n", u16SlotNo,
              (gu8EMMC_SectorBuf[EXT_CSD_RST_n_FUNCTION] & 0x3));

    if ((gu8EMMC_SectorBuf[EXT_CSD_RST_n_FUNCTION] & 0x3) == 2)
        prtstring("\033[7;31mWARNING: RST_n signal is permanently disabled!!!\033[m\r\n");

    return 0;
}

static ssize_t eMMC_hwreset_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    U32_T                  slotNum, temp;
    U16_T                  u16SlotNo = p_sdmmc_host->sdmmc_slot->slotNo;
    U16_T                  u16Err    = 0;

    if (buf == NULL)
        return -EINVAL;

    temp = sscanf(buf, "%d", &slotNum);
    if (temp != 1)
        slotNum = u16SlotNo;

    CamOsMutexLock(&sdmmc_mutex[u16SlotNo]);
    u16Err = eMMC_ModifyExtCSD(p_sdmmc_host->sdmmc_slot->ipOrder, eMMC_ExtCSD_WByte, EXT_CSD_RST_n_FUNCTION,
                               EXT_CSD_PER_ENABLED);
    CamOsMutexUnlock(&sdmmc_mutex[u16SlotNo]);

    if (u16Err)
    {
        pr_err("eMMC Err: %Xh, eMMC, set Ext_CSD[162]: %Xh fail\n", u16Err, EXT_CSD_PER_ENABLED);
        return u16Err;
    }

    prtstring("\033[7;32mset Ext_CSD[162]: %Xh, RST_n signal is permanently enabled!!!\033[m\r\n\n",
              EXT_CSD_PER_ENABLED);

    return count;
}

DEVICE_ATTR(eMMC_hwreset, S_IRUSR | S_IWUSR, emmc_hwreset_show, eMMC_hwreset_store);

/*static ssize_t emmc_get_wr_spend_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    U8 u8_i;
    prtstring();

    prtstring("eMMC Read spend time:");
    for (u8_i = 0; u8_i < 5; u8_i++)
        printk(" %llu(ns) ", gu64_Read_spend[u8_i]);
    prtstring("\n");

    prtstring("eMMC Write spend time:");
    for (u8_i = 0; u8_i < 5; u8_i++)
        printk(" %llu(ns) ", gu64_Write_spend[u8_i]);
    prtstring("\n");

    return 0;
}

DEVICE_ATTR(debug_eMMC_get_rw_time, S_IRUSR, emmc_get_wr_spend_show, NULL);*/

static ssize_t eMMC_write_protect_store(struct device *dev, struct device_attribute *attr, const char *buf,
                                        size_t count)
{
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    U16_T                  u16Err       = 0, u16_temp;
    U32_T                  u32AddressWp, u320ption, u32BLKCnt = 1;
    U16_T                  u16SlotNo = p_sdmmc_host->sdmmc_slot->slotNo;

    u16_temp = sscanf(buf, "%d %x %x", &u320ption, &u32AddressWp, &u32BLKCnt);
    if ((u16_temp != 3))
    {
        pr_err(
            "echo [otption] [address] <size> > eMMC_write_protect \n"
            "  [otption]\n"
            "    [0]     -Set the eMMC address of the group to be 'write protect'\n"
            "    [1]     -Clear the eMMC address of the group remove 'write protect'\n"
            "    [2]     -Ask the eMMC address of the group whether it's in 'write protect'?\n"
            "    [3]     -ASK the eMMC address of the group about the 'write protect' type\n"
            "[address] and <size> is in block\n");
        return -EINVAL;
    }

    CamOsMutexLock(&sdmmc_mutex[u16SlotNo]);

    Apply_PAGE_BUFFER();
    u16Err = eMMC_USER_WriteProtect_Option(p_sdmmc_host->sdmmc_slot, u32AddressWp, u32BLKCnt, u320ption);
    if (u16Err < 0)
        return count;

    if (u320ption == 2)
        prtstring("eMMC_%d, USER part address(0x%08x)'s write protection is %d(0:invalid, 1:valid)\n", u16SlotNo,
                  u32AddressWp, u16Err);
    else if (u320ption == 3)
        prtstring(
            "eMMC_%d, USER part address(0x%08x)'s write protection type is %d(0:not protected, 1:temporary, "
            "2:power-on, 3:permanent)\n",
            u16SlotNo, u32AddressWp, u16Err);

    CamOsMutexUnlock(&sdmmc_mutex[u16SlotNo]);
    return count;
}

DEVICE_ATTR(eMMC_write_protect, S_IWUSR, NULL, eMMC_write_protect_store);

static ssize_t eMMC_erase_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    U16_T                  u16Err       = 0;
    U32_T                  u32EraseStartBlk, u32EraseBlkCnt, temp;
    U16_T                  u16SlotNo = p_sdmmc_host->sdmmc_slot->slotNo;

    if (buf == NULL)
        return -EINVAL;

    temp = sscanf(buf, "%x %x", &u32EraseStartBlk, &u32EraseBlkCnt);
    if (temp != 2 || u32EraseBlkCnt == 0)
        goto EPMT;

    CamOsMutexLock(&sdmmc_mutex[u16SlotNo]);

    u16Err = eMMC_EraseBlock(p_sdmmc_host->sdmmc_slot, u32EraseStartBlk, u32EraseStartBlk + u32EraseBlkCnt - 1);
    if (u16Err)
        pr_err("erase emmc addr 0x%x size 0x%x fail!!\r\n", u32EraseStartBlk, u32EraseBlkCnt);
    else
        prtstring("erase emmc addr 0x%x size 0x%x blocks success.\r\n", u32EraseStartBlk, u32EraseBlkCnt);

    CamOsMutexUnlock(&sdmmc_mutex[u16SlotNo]);

    return count;

EPMT:
    pr_err("%s usage:\n", __FUNCTION__);
    pr_err("echo 'EraseStartBlk' 'EraseBlkCnt' > eMMC_bootbus \n");
    return -EINVAL;
}

DEVICE_ATTR(eMMC_erase, S_IWUSR, NULL, eMMC_erase_store);

extern U8_T *  dma_test_buf0, *dma_test_buf1;
static ssize_t sdmmc_rw_block_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    U16_T                  u16Err = 0, i = 0;
    U32_T                  u32Mode, u32BlkCnt, u32Pattern, temp;
    U16_T                  u16SlotNo = p_sdmmc_host->sdmmc_slot->slotNo;

    if (buf == NULL)
        return -EINVAL;

    temp = sscanf(buf, "%u %u %x", &u32Mode, &u32BlkCnt, &u32Pattern);
    if (temp != 3 || u32Mode > 3 || u32BlkCnt > 12 || u32BlkCnt == 0)
        goto EPMT;

    BUFFER_DMA_Alloc(dev);
    CamOsMutexLock(&sdmmc_mutex[u16SlotNo]);

    if (u32Mode == 1 || u32Mode == 2)
    {
        for (i = 0; i < 512; i++)
            dma_test_buf0[i] = (u32Pattern & 0xff);

        for (i = 0; i < u32BlkCnt; i++)
        {
            u16Err = SDMMC_WriteData(p_sdmmc_host->sdmmc_slot, 30000, 1, dma_test_buf0);
            if (u16Err)
            {
                pr_err("%s write data fail\n", __FUNCTION__);
                goto END;
            }
        }
        pr_err("write block count = %u, pattern = 0x%x [OK]\n", u32BlkCnt, (u32Pattern & 0xff));
    }

    if (u32Mode == 0 || u32Mode == 2)
    {
        for (i = 0; i < u32BlkCnt; i++)
        {
            u16Err = SDMMC_ReadData(p_sdmmc_host->sdmmc_slot, 30000, 1, dma_test_buf1);
            if (u16Err)
            {
                pr_err("%s read data fail\n", __FUNCTION__);
                goto END;
            }
        }
        pr_err("read block count = %u, pattern = 0x%x [OK]\n", u32BlkCnt, dma_test_buf1[0]);
    }

END:
    CamOsMutexUnlock(&sdmmc_mutex[u16SlotNo]);
    BUFFER_DMA_FREE(dev);
    return count;
EPMT:
    pr_err("%s usage:\n", __FUNCTION__);
    pr_err("echo \"0/1/2(rd/wd/rw) 1-12(block count) 0xxx(8bit pattern)\" > SDMMC_rw_block\n");
    return -EINVAL;
}

DEVICE_ATTR(sdmmc_rw_block, S_IWUSR, NULL, sdmmc_rw_block_store);
#endif

static ssize_t sdmmc_reset_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    U32_T                  u32_slotNum  = -1, u32_temp;
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);

    u32_temp = sscanf(buf, "%d", &u32_slotNum);
    if (u32_temp != 1)
    {
        return -EINVAL;
    }

    if (u32_slotNum == p_sdmmc_host->sdmmc_slot->slotNo)
    {
        if (gu32_SdmmcStatus[p_sdmmc_host->sdmmc_slot->ipOrder] == EV_OTHER_ERR)
        {
            printk("Err : No card detected in current slot! \r\n");
            return -ENODEV;
        }

        mmc_claim_host(p_sdmmc_host->sdmmc_slot->mmc);
#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 18, 0)
        mmc_hw_reset(p_sdmmc_host->sdmmc_slot->mmc->card);
#else
        mmc_hw_reset(p_sdmmc_host->sdmmc_slot->mmc);
#endif
        mmc_release_host(p_sdmmc_host->sdmmc_slot->mmc);
    }
    else
    {
        printk("Err : Please enter a current number[ %d ] to trigger the reset! \r\n",
               p_sdmmc_host->sdmmc_slot->slotNo);
    }

    return count;
}
DEVICE_ATTR(sdmmc_reset, S_IWUSR, NULL, sdmmc_reset_store);

static ssize_t sdmmc_rescan_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    U32_T                  u32_slotNum  = -1, u32_temp;
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);

    u32_temp = sscanf(buf, "%d", &u32_slotNum);
    if (u32_temp != 1)
    {
        return -EINVAL;
    }

    if (u32_slotNum == p_sdmmc_host->sdmmc_slot->ipOrder)
    {
        p_sdmmc_host->sdmmc_slot->mmc->rescan_entered = 0;
        mmc_detect_change(p_sdmmc_host->sdmmc_slot->mmc, 0);
    }
    else
    {
        printk("Err : Please enter a current number[ %d ] to rescan card! \r\n", p_sdmmc_host->sdmmc_slot->ipOrder);
    }

    return count;
}
DEVICE_ATTR(sdmmc_rescan, S_IWUSR, NULL, sdmmc_rescan_store);

static ssize_t sdmmc_driving_control_store(struct device *dev, struct device_attribute *attr, const char *buf,
                                           size_t count)
{
    U32_T                  u32_temp, u32_slotNum, u32_drvlevel;
    char                   signalline[10];
    DrvCtrlType            eClkDrvRes, eCmdDrvRes, eDataDrvRes;
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    struct sgs_mmc_priv *  p_mmc_priv   = p_sdmmc_host->sdmmc_slot->p_mmc_priv;

    u32_temp = sscanf(buf, "%d %s %d", &u32_slotNum, signalline, &u32_drvlevel);
    if (u32_temp != 3)
    {
        u32_slotNum = p_mmc_priv->u8_slotNo;
        if (u32_temp == 2)
        {
            u32_temp = sscanf(buf, "%s %d", signalline, &u32_drvlevel);
            if (u32_temp != 2)
                goto EPMT;
        }
        else if (u32_temp == 1)
        {
            strcpy(signalline, "all");
            u32_temp = sscanf(buf, "%d", &u32_drvlevel);
            if (u32_temp != 1)
                goto EPMT;
        }
        else
            goto EPMT;
    }
    else if (u32_slotNum != p_mmc_priv->u8_slotNo)
    {
        printk("Err : Please enter a current number[ %d ] to control driving! \r\n", p_mmc_priv->u8_slotNo);
        goto EPMT;
    }

    CamOsMutexLock(&sdmmc_mutex[u32_slotNum]);

    eClkDrvRes  = p_mmc_priv->mmc_pinDrv.eDrvClk;
    eCmdDrvRes  = p_mmc_priv->mmc_pinDrv.eDrvCmd;
    eDataDrvRes = p_mmc_priv->mmc_pinDrv.eDrvData;

    if ((strcmp(signalline, "clk") == 0) || (strcmp(signalline, "CLK") == 0))
    {
        p_mmc_priv->mmc_pinDrv.eDrvClk = u32_drvlevel;
        if (Hal_Check_ClkCmd_Interrelate(p_mmc_priv->mmc_PMuxInfo.u8_ipOrder, p_mmc_priv->mmc_PMuxInfo.u8_padOrder))
            p_mmc_priv->mmc_pinDrv.eDrvCmd = u32_drvlevel;
    }
    else if ((strcmp(signalline, "cmd") == 0) || (strcmp(signalline, "CMD") == 0))
    {
        p_mmc_priv->mmc_pinDrv.eDrvCmd = u32_drvlevel;
        if (Hal_Check_ClkCmd_Interrelate(p_mmc_priv->mmc_PMuxInfo.u8_ipOrder, p_mmc_priv->mmc_PMuxInfo.u8_padOrder))
            p_mmc_priv->mmc_pinDrv.eDrvClk = u32_drvlevel;
    }
    else if ((strcmp(signalline, "data") == 0) || (strcmp(signalline, "DATA") == 0))
        p_mmc_priv->mmc_pinDrv.eDrvData = u32_drvlevel;
    else if (strcmp(signalline, "all") == 0)
    {
        p_mmc_priv->mmc_pinDrv.eDrvClk  = u32_drvlevel;
        p_mmc_priv->mmc_pinDrv.eDrvCmd  = u32_drvlevel;
        p_mmc_priv->mmc_pinDrv.eDrvData = u32_drvlevel;
    }

    Hal_CARD_DrvCtrlPin(p_mmc_priv->mmc_PMuxInfo, p_mmc_priv->mmc_pinDrv);

    p_mmc_priv->mmc_pinDrv.eDrvClk  = eClkDrvRes;
    p_mmc_priv->mmc_pinDrv.eDrvCmd  = eCmdDrvRes;
    p_mmc_priv->mmc_pinDrv.eDrvData = eDataDrvRes;

    CamOsMutexUnlock(&sdmmc_mutex[u32_slotNum]);

    return count;

EPMT:
    pr_err("%s usage:\n", __FUNCTION__);
    pr_err(
        "echo [slotIndex] <signalLine> [drvLevel] > sdmmc_driving_control    set <signalLine> driving control level is "
        "[drvLevel] for slot sd[slotIndex]\n");
    pr_err(
        "echo [slotIndex]  [drvLevel] > sdmmc_driving_control                set all signal line's driving control "
        "level is [drvLevel] for slot sd[slotIndex]\n");
    pr_err(
        "echo <signalLine> [drvLevel] > sdmmc_driving_control                set <signalLine> driving control level is "
        "[drvLevel] when slotnum = 1.\n");
    pr_err(
        "echo [drvLevel] > sdmmc_driving_control                             set all signal line's driving control "
        "level is [drvLevel] when slotnum = 1.\n");
    pr_err("    operation [slotIndex]   is current slotno. \n");
    pr_err("    operation <singalLine>  is \"clk\" \"cmd\" \"data\" \"all\" \n");
    pr_err("    operation [drvLevel]    is number:0-7. \n");

    return -EINVAL;
}
DEVICE_ATTR(set_sdmmc_driving_control, S_IWUSR, NULL, sdmmc_driving_control_store);

static ssize_t sdmmc_sscparam_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    struct sgs_mmc_priv *  p_mmc_priv   = p_sdmmc_host->sdmmc_slot->p_mmc_priv;
    struct sgs_sdmmc_slot *p_sdmmc_slot = p_sdmmc_host->sdmmc_slot;
    U32_T                  u32_sscmodulation, u32_sscdeviation;
    const U32_T            u32_pllset = 2359296; // 0x240000 /* set before */
    U32_T                  u32Switch  = 0;
    IpOrder                eIP        = p_sdmmc_slot->ipOrder;
    char *                 copy, *argv[2];
    int                    argc, ret;

    if (buf == NULL)
        return -EINVAL;

    copy = kstrdup(buf, GFP_KERNEL);
    if (copy)
    {
        sdmmc_parse_args(copy, &argc, argv, " \n", 2);
        if (argc == 2)
        {
            ret = kstrtouint(argv[0], 0, &u32_sscmodulation);
            ret = kstrtouint(argv[1], 0, &u32_sscdeviation);
            kfree(copy);
            if (ret)
                goto EPMT;
        }
        else if (argc == 1)
        {
            ret = kstrtouint(argv[0], 0, &u32Switch);
            kfree(copy);
            if (ret)
                goto EPMT;

            if ((u32Switch != 0) && (u32Switch != 1))
                goto EPMT;

            if (u32Switch == 0)
            {
                gb_SynPllSSCSwitch[eIP] = FALSE;
                Hal_SDMMC_ClkCtrl(eIP, FALSE, 0); // disable clock first to avoid unexpected clock rate output
                Hal_CARD_SetClock(&p_mmc_priv->mmc_PMuxInfo, 300000);
                Hal_CARD_SetClock(&p_mmc_priv->mmc_PMuxInfo, p_sdmmc_slot->currRealClk);
                Hal_SDMMC_ClkCtrl(eIP, TRUE, 10); // enable clock
                return count;
            }
            else if (u32Switch == 1)
            {
                gb_SynPllSSCSwitch[eIP] = TRUE;
                u32_sscmodulation       = 20;
                u32_sscdeviation        = 3000;
            }
        }
        else
        {
            kfree(copy);
            goto EPMT;
        }
    }
    else
    {
        printk("no mem avail\n");
        goto EPMT;
    }

    if (u32_sscmodulation > 40 || u32_sscmodulation < 20)
    {
        printk("\nmodulation param invalid!\n");
        goto EPMT;
    }

    if (u32_sscdeviation > 3001 || u32_sscdeviation < 1000)
    {
        printk("\ndeviation param invalid!\n");
        goto EPMT;
    }

    if (!gb_SynPllSSCSwitch[eIP])
    {
        printk("err: mmc_%u have not enable ssc func!\n", p_mmc_priv->u8_slotNo);
        return -EINVAL;
    }

    gu16_SynPllSSCSpan = (U16_T)(((U64_T)432 * 1000 * 131072) / ((U64_T)u32_pllset * u32_sscmodulation));
    gu16_SynPllSSCStep = (U16_T)(((U64_T)u32_pllset * u32_sscdeviation) / ((U64_T)100000 * gu16_SynPllSSCSpan));

    printk("\nclk is %u\n", p_sdmmc_slot->currRealClk);
    printk("ssc param setting...\n");
    Hal_SDMMC_ClkCtrl(eIP, FALSE, 0); // disable clock first to avoid unexpected clock rate output
    Hal_CARD_SetClock(&p_mmc_priv->mmc_PMuxInfo, p_sdmmc_slot->currRealClk);
    Hal_SDMMC_ClkCtrl(eIP, TRUE, 10); // enable clock

    printk("ssc set param span:[%x], and step:[%x], finish.\n", gu16_SynPllSSCSpan, gu16_SynPllSSCStep);
    return count;

EPMT:
    pr_err("\nssc set param usage:\n");
    pr_err("1. echo [modulation] [deviation] > sdmmc_setssc    \n");
    pr_err("    operation [modulation]  value is between [20, 40], origin default is 20 \n");
    pr_err("    operation [deviation]   value is between [1000, 3001], origin default is 3001 \n");
    pr_err("    e.g. echo 20 1001 > sdmmc_setssc \n");
    pr_err("2. echo [slotIndex] [disable ssc] > sdmmc_setssc    \n");
    pr_err("    disable: e.g. echo 0 > sdmmc_setssc \n");
    pr_err("    enable: e.g. echo 1 > sdmmc_setssc \n");

    return -EINVAL;
}
DEVICE_ATTR(sdmmc_setssc, S_IWUSR, NULL, sdmmc_sscparam_store);

static U32_T sdmmc_clk_phase_map(U32_T mode, U32_T phase, U32_T eight_phase)
{
    if (mode == 4)
    {
        if (phase == 0)
        {
            return 0;
        }
        else if (phase == 1)
        {
            return 90;
        }
        else if (phase == 2)
        {
            return 180;
        }
        else if (phase == 3)
        {
            return 270;
        }
    }
    else if (mode == 8)
    {
        if (eight_phase == 0)
        {
            if (phase == 0)
            {
                return 0;
            }
            else if (phase == 1)
            {
                return 45;
            }
            else if (phase == 2)
            {
                return 90;
            }
            else if (phase == 3)
            {
                return 135;
            }
        }
        else if (eight_phase == 1)
        {
            if (phase == 0)
            {
                return 180;
            }
            else if (phase == 1)
            {
                return 225;
            }
            else if (phase == 2)
            {
                return 270;
            }
            else if (phase == 3)
            {
                return 315;
            }
        }
    }

    pr_err("\nsdmmc_clk_phase_map: param invalid!\n");
    return 0;
}

static ssize_t sdmmc_clk_phase_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    struct sgs_mmc_priv *  p_mmc_priv   = p_sdmmc_host->sdmmc_slot->p_mmc_priv;

    if (p_mmc_priv->mmc_clkPha.u8_eightPhaEn == 1)
    {
        pr_err("\ntx clk eight phase: %u°\n",
               sdmmc_clk_phase_map(8, p_mmc_priv->mmc_clkPha.eClkPha_TX, p_mmc_priv->mmc_clkPha.u8_eightPha_TX));
        pr_err("rx clk eight phase: %u°\n",
               sdmmc_clk_phase_map(8, p_mmc_priv->mmc_clkPha.eClkPha_RX, p_mmc_priv->mmc_clkPha.u8_eightPha_RX));
    }
    else if (p_mmc_priv->mmc_clkPha.u8_clkPhaEn == 1)
    {
        pr_err("\ntx clk phase: %u°\n", sdmmc_clk_phase_map(4, p_mmc_priv->mmc_clkPha.eClkPha_TX, 0));
        pr_err("rx clk phase: %u°\n", sdmmc_clk_phase_map(4, p_mmc_priv->mmc_clkPha.eClkPha_RX, 0));
    }
    else
    {
        pr_err("\nThe clk phase is turned off.\n");
    }

    return 0;
}

static ssize_t sdmmc_clk_phase_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    struct sgs_sdmmc_host *p_sdmmc_host = dev_get_drvdata(dev);
    struct sgs_mmc_priv *  p_mmc_priv   = p_sdmmc_host->sdmmc_slot->p_mmc_priv;
    struct sgs_sdmmc_slot *p_sdmmc_slot = p_sdmmc_host->sdmmc_slot;
    U32_T                  u32_mode, u32_rx_phase, u32_tx_phase, u32_rx_eight_phase, u32_tx_eight_phase;
    char *                 copy, *argv[5];
    int                    argc, ret;

    if (buf == NULL)
        return -EINVAL;

    copy = kstrdup(buf, GFP_KERNEL);
    if (copy)
    {
        sdmmc_parse_args(copy, &argc, argv, " \n", 5);
        if (argc == 5)
        {
            ret = kstrtouint(argv[0], 0, &u32_mode);
            ret = kstrtouint(argv[1], 0, &u32_tx_phase);
            ret = kstrtouint(argv[2], 0, &u32_rx_phase);
            ret = kstrtouint(argv[3], 0, &u32_tx_eight_phase);
            ret = kstrtouint(argv[4], 0, &u32_rx_eight_phase);
            kfree(copy);
            if (ret)
                goto EPMT;
            if (u32_mode != 8 || u32_tx_phase > 3 || u32_rx_phase > 3 || u32_tx_eight_phase > 1
                || u32_rx_eight_phase > 1)
            {
                goto EPMT;
            }
            p_mmc_priv->mmc_clkPha.u8_clkPhaEn    = 1;
            p_mmc_priv->mmc_clkPha.u8_eightPhaEn  = 1;
            p_mmc_priv->mmc_clkPha.eClkPha_TX     = u32_tx_phase;
            p_mmc_priv->mmc_clkPha.eClkPha_RX     = u32_rx_phase;
            p_mmc_priv->mmc_clkPha.u8_eightPha_TX = u32_tx_eight_phase;
            p_mmc_priv->mmc_clkPha.u8_eightPha_RX = u32_rx_eight_phase;

            pr_err("\nset clk eight-phase.\n");
        }
        else if (argc == 3)
        {
            ret = kstrtouint(argv[0], 0, &u32_mode);
            ret = kstrtouint(argv[1], 0, &u32_tx_phase);
            ret = kstrtouint(argv[2], 0, &u32_rx_phase);
            kfree(copy);
            if (ret)
                goto EPMT;
            if (u32_mode != 4 || u32_tx_phase > 3 || u32_rx_phase > 3)
            {
                goto EPMT;
            }

            p_mmc_priv->mmc_clkPha.u8_clkPhaEn   = 1;
            p_mmc_priv->mmc_clkPha.u8_eightPhaEn = 0;
            p_mmc_priv->mmc_clkPha.eClkPha_TX    = u32_tx_phase;
            p_mmc_priv->mmc_clkPha.eClkPha_RX    = u32_rx_phase;
            pr_err("\nset clk phase.\n");
        }
        else if (argc == 1)
        {
            ret = kstrtouint(argv[0], 0, &u32_mode);
            kfree(copy);
            if (ret)
                goto EPMT;
            if (u32_mode == 0)
            {
                p_mmc_priv->mmc_clkPha.u8_clkPhaEn   = 0;
                p_mmc_priv->mmc_clkPha.u8_eightPhaEn = 0;
                pr_err("\ndisable clk phase.\n");
            }
            else if (u32_mode == 4)
            {
                p_mmc_priv->mmc_clkPha.u8_clkPhaEn   = 1;
                p_mmc_priv->mmc_clkPha.u8_eightPhaEn = 0;
                pr_err("\nenable clk phase.\n");
            }
            else
            {
                p_mmc_priv->mmc_clkPha.u8_clkPhaEn   = 1;
                p_mmc_priv->mmc_clkPha.u8_eightPhaEn = 1;
                pr_err("\nenable clk eight-phase.\n");
            }
        }
        else
        {
            goto EPMT;
        }
    }
    else
    {
        printk("no mem avail\n");
        goto EPMT;
    }

    Hal_SDMMC_ClkCtrl(p_sdmmc_slot->ipOrder, FALSE, 0); // disable clock first to avoid unexpected clock rate output
    Hal_CARD_SetClock(&p_mmc_priv->mmc_PMuxInfo, p_sdmmc_slot->currRealClk);
    Hal_SDMMC_ClkCtrl(p_sdmmc_slot->ipOrder, TRUE, 10); // enable clock

    return count;
EPMT:
    pr_err("\nset phase param usage:\n");
    pr_err("1. echo [mode] [tx-clk-phase] [rx-clk-phase] [tx-eight-phase] [rx-eight-phase] > sdmmc_clk_phase    \n");
    pr_err("    operation [mode]               is phase mode:4 or 8.\n");
    pr_err("    operation [tx/rx-clk-phase]    value is between [0, 3].\n");
    pr_err("    operation [tx/rx-eight-phase]  value is between [0, 1].\n");
    pr_err("    e.g. Four-phase mode(180°): \n");
    pr_err("            echo 4 2 2 > sdmmc_clk_phase \n");
    pr_err("    e.g. Eight-phase mode(180°): \n");
    pr_err("            echo 8 0 0 1 1 > sdmmc_clk_phase \n");
    pr_err("2. echo [enable/disable clk phase] > sdmmc_clk_phase    \n");
    pr_err("    disable: e.g. echo 0 > sdmmc_clk_phase \n");
    pr_err("    enable: e.g. echo [4/8] > sdmmc_clk_phase \n");

    return -EINVAL;
}
DEVICE_ATTR(sdmmc_clk_phase, S_IRUSR | S_IWUSR, sdmmc_clk_phase_show, sdmmc_clk_phase_store);

static struct attribute *sgs_sdmmc_attr[] = {
    &dev_attr_debug_get_sdmmc_clock.attr,
    &dev_attr_debug_get_sdmmc_status.attr,
#if defined(CONFIG_SUPPORT_SDMMC_COMMAND)
    &dev_attr_eMMC_extcsd.attr,
    &dev_attr_eMMC_bootbus.attr,
    &dev_attr_eMMC_partconf.attr,
    &dev_attr_eMMC_hwreset.attr,
    &dev_attr_eMMC_write_protect.attr,
    &dev_attr_eMMC_erase.attr,
    &dev_attr_sdmmc_rw_block.attr,
#endif
    &dev_attr_sdmmc_reset.attr,
    &dev_attr_sdmmc_rescan.attr,
    &dev_attr_set_sdmmc_driving_control.attr,
    &dev_attr_sdmmc_setssc.attr,
    &dev_attr_sdmmc_clk_phase.attr,
    NULL,
};

struct attribute_group sgs_sdmmc_debug_attr_grp = {
    .attrs = sgs_sdmmc_attr,
};
