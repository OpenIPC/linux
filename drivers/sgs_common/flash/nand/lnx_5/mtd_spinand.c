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

#include <linux/string.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/spinlock.h>
#include <linux/printk.h>
#include <linux/platform_device.h>
#include <linux/dma-mapping.h>
#include <linux/delay.h>
#include <linux/sched.h>
#include <linux/mtd/mtd.h>
#include <linux/mtd/rawnand.h>
#include <linux/mtd/partitions.h>
#include <linux/version.h>
#include <linux/slab.h>
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/types.h>
#include <linux/crc32.h>
#include <linux/kdebug.h>
#include <linux/notifier.h>
#include <ms_platform.h>
#include <mtdcore.h>
#include <cam_sysfs.h>
#include <ms_msys.h>
#include <generated/uapi/linux/version.h>
#include <nand/raw/internals.h>
#include <cis.h>
#include <drv_flash_os_impl.h>
#include <spi_flash_controller.h>
#include <drv_fcie.h>
#include <mdrv_spinand.h>
#include <drv_fsp_qspi.h>

struct command_ops
{
    u32 command_ctrl;
    u32 r_ptr;
    u32 w_ptr;
    u32 buf_size;
};

struct bdma_alloc
{
    dma_addr_t  bdma_phy_addr;
    const char *DMEM_BDMA_INPUT;
    u8 *        bdma_vir_addr;
};

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG

#define CONFIG_MAX_RECORD_PAGES CONFIG_SGS_FLASH_RECORD_MAX

struct spinand_err_record
{
    u32 page;
    u32 cnt;
    u8  flag;
};

struct spinand_notifier
{
    struct notifier_block      panic_nb;
    struct notifier_block      die_nb;
    struct platform_device *   pdev;
    u8 *                       emsg_buf;
    u8                         option;
    struct spinand_err_record *p_fail_record;
    struct spinand_err_record *e_fail_record;
    struct spinand_err_record *ecc_err_record;
};

enum spinand_debug_label
{
    DEBUG_REG        = 0x01,
    DEBUG_SPEC       = 0x02,
    DEBUG_BAD_BLK    = 0x04,
    DEBUG_ERR_RECORD = 0x08,
    DEBUG_HELP       = 0x80,
    DEBUG_ALL        = 0x7F
};
#endif
#endif

struct sgs_spinand_chip
{
    struct mutex             lock;
    struct nand_chip         nand;
    struct mtd_ooblayout_ops nand_ooblayout;
    struct command_ops       command_ops;
    struct spinand_handle    handle;
#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG
    struct spinand_notifier notifier;
    struct device *         spinand_debug_dev;
#endif
#endif
    u8 *cis_mapping_buffer;
    u8 *fcie_buffer;
    u8 *bdma_buf;
    u8  bus;
#ifdef CONFIG_SGS_WRITE_PROTECT
    u8 *wpt_buf;
#endif
};

#if 1
#define spi_nand_msg(fmt, ...) printk(KERN_NOTICE "%s: " fmt "\n", __func__, ##__VA_ARGS__)
#define spi_nand_debug(fmt, ...)
#else
#define spi_nand_msg(fmt, ...)
#define spi_nand_debug(fmt, ...) printk(KERN_NOTICE "%s: " fmt "\n", __func__, ##__VA_ARGS__)
#endif

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG

static const char *help_msg =
    "---------------------------------------\n"
    "| spinand sysfs debug interface usage |\n"
    "---------------------------------------\n"
    "[show spinand debug info]:\n"
    "  cat <path>/debug\n"
    "[set spinand debug info options]:\n"
    "  echo 'help'       > <path>/debug # show this help\n"
    "  echo '[-]record'  > <path>/debug # disable|enable show err record for P_FAIL E_FAIL and ECC Error\n"
    "  echo '[-]spec'    > <path>/debug # disable|enable show the specification of flash\n"
    "  echo '[-]bad'     > <path>/debug # disable|enable show block list of flash\n"
    "  echo '[-]reg'     > <path>/debug # disable|enable show status register\n";

void sgs_spinand_err_record(struct spinand_err_record *record, u32 page)
{
    int i;
    for (i = 0; i < CONFIG_MAX_RECORD_PAGES; i++)
    {
        if (!record[i].flag)
        {
            record[i].cnt  = 1;
            record[i].page = page;
            record[i].flag = 1;
            break;
        }
        if (record[i].page == page)
        {
            record[i].cnt++;
            break;
        }
    }
}

int sgs_spinand_debug_message(struct sgs_spinand_chip *chip, u8 *buf, u32 size, u8 option)
{
    int                        i;
    u8 *                       str           = buf;
    u8 *                       end           = buf + CONFIG_FLASH_ERR_MESG_SIZE;
    spinand_sni_t *            sni           = chip->handle.sni;
    spinand_info_t *           info          = &sni->spinand_info;
    spinand_ext_profile_t *    profile       = &sni->spinand_ext_info.profile;
    spinand_ext_config_t *     ext_config    = &profile->ext_config;
    flash_cmd_set_t            cmd           = {0};
    u32                        block_size    = info->blk_page_cnt * info->page_byte_cnt;
    u32                        total_size    = block_size * info->blk_cnt;
    u32                        bad_block_cnt = 0;
    struct spinand_err_record *record        = NULL;

    memset(buf, 0, size);
    if (option == 0 || option & DEBUG_HELP)
    {
        str += scnprintf(str, end - str, help_msg);
    }

    if (option & DEBUG_SPEC)
    {
        str += scnprintf(str, end - str, "[Flash Spec]\r\n");
        str += scnprintf(str, end - str, "**************************************************\r\n");
        str += scnprintf(str, end - str, "ID                    ");
        for (i = 0; i < info->id_byte_cnt; i++)
        {
            str += scnprintf(str, end - str, "0x%02x ", info->id[i]);
        }
        str += scnprintf(str, end - str, "\r\n");
        str += scnprintf(str, end - str, "Plane cnt             %d\r\n", info->plane_cnt);
        str += scnprintf(str, end - str, "Clk set               %-10d Mhz\r\n", info->max_clk);
        str += scnprintf(str, end - str, "Spare Size            0x%-8X Bytes\r\n", info->spare_byte_cnt);
        str += scnprintf(str, end - str, "Page Size             0x%-8X Bytes\r\n", info->page_byte_cnt);
        str += scnprintf(str, end - str, "Block Size            0x%-8X Bytes\r\n", block_size);
        str += scnprintf(str, end - str, "Total Size            0x%-8X Bytes\r\n", total_size);
        cmd = profile->access.read;
        str += scnprintf(str, end - str, "Read cmd              cmd %02X + addr %d + dummy %d\r\n", cmd.command,
                         cmd.address_bytes ? cmd.address_bytes : 2, cmd.dummy);
        cmd = profile->access.program;
        str += scnprintf(str, end - str, "Program cmd           cmd %02X + addr %d + dummy %d\r\n", cmd.command,
                         cmd.address_bytes ? cmd.address_bytes : 2, cmd.dummy);
        cmd = profile->access.random;
        str += scnprintf(str, end - str, "Random program cmd    cmd %02X + addr %d + dummy %d\r\n", cmd.command,
                         cmd.address_bytes ? cmd.address_bytes : 2, cmd.dummy);

        switch (profile->access.cr_mode.cr_type)
        {
            case SPINAND_NONE_BUF_MODE:
                str += scnprintf(str, end - str, "CR mode               %s\r\n", "non-buffer mode");
                cmd = profile->access.cr_mode.cr_profile.none_buf_mode.load;
                str += scnprintf(str, end - str, "CR load cmd           cmd %02X + addr %d + dummy %d\r\n", cmd.command,
                                 cmd.address_bytes, cmd.dummy);
                break;
            case SPINAND_BUF_MODE:
                str += scnprintf(str, end - str, "CR mode               %s\r\n", "buffer mode");
                cmd = profile->access.cr_mode.cr_profile.buf_mode.next_page;
                str += scnprintf(str, end - str, "next page             cmd %02X + addr %d + dummy %d\r\n", cmd.command,
                                 cmd.address_bytes, cmd.dummy);
                cmd = profile->access.cr_mode.cr_profile.buf_mode.last_page;
                str += scnprintf(str, end - str, "last page             cmd %02X + addr %d + dummy %d\r\n", cmd.command,
                                 cmd.address_bytes, cmd.dummy);
                break;
            default:
                str += scnprintf(str, end - str, "CR mode               %s\r\n", "disable");
                break;
        }
        str += scnprintf(str, end - str, "-------------------------------------------------- \r\n");
        str += scnprintf(str, end - str, "\r\n");
    }

    if (option & DEBUG_REG)
    {
        cmd.command       = SPI_NAND_CMD_GF;
        cmd.address_bytes = 1;
        cmd.data_bytes    = 1;
        cmd.value         = 0xff;

        str += scnprintf(str, end - str, "[Reg Status]\r\n");
        cmd.address = 0xA0;
        str += scnprintf(str, end - str, "A0: 0x%02X   ", mdrv_spinand_get_reg_status(&chip->handle, &cmd));
        cmd.address = 0xB0;
        str += scnprintf(str, end - str, "B0: 0x%02X   ", mdrv_spinand_get_reg_status(&chip->handle, &cmd));
        cmd.address = 0xC0;
        str += scnprintf(str, end - str, "C0: 0x%02X   ", mdrv_spinand_get_reg_status(&chip->handle, &cmd));
        str += scnprintf(str, end - str, "\r\n");
        str += scnprintf(str, end - str, "*******************************\r\n");

        cmd.address = SPI_NAND_REG_STAT;
        if (profile->ecc_config.ecc_status.value)
        {
            cmd.value = profile->ecc_config.ecc_status.value;
        }
        else
        {
            cmd.value = ECC_STATUS_MASK;
        }
        str +=
            scnprintf(str, end - str, "ECC status        0x%x\r\n", mdrv_spinand_get_reg_status(&chip->handle, &cmd));

        cmd.value = SPI_NAND_STAT_P_FAIL;
        str +=
            scnprintf(str, end - str, "P_FAIL            0x%x\r\n", mdrv_spinand_get_reg_status(&chip->handle, &cmd));

        cmd.value = SPI_NAND_STAT_E_FAIL;
        str +=
            scnprintf(str, end - str, "E_FAIL            0x%x\r\n", mdrv_spinand_get_reg_status(&chip->handle, &cmd));

        cmd.value = SPI_NAND_STAT_WEL;
        str += scnprintf(str, end - str, "WEL               %s\r\n",
                         mdrv_spinand_get_reg_status(&chip->handle, &cmd) ? "enable" : "disable");

        cmd.value = SPI_NAND_STAT_OIP;
        str += scnprintf(str, end - str, "OIP               %s\r\n",
                         mdrv_spinand_get_reg_status(&chip->handle, &cmd) ? "busy" : "idle");

        if (profile->flags & SPINAND_NEED_QE)
        {
            cmd = profile->access.qe_status;
            str += scnprintf(str, end - str, "QE                %s\r\n",
                             mdrv_spinand_get_reg_status(&chip->handle, &cmd) ? "enable" : "disable");
        }
        else
        {
            str += scnprintf(str, end - str, "QE                %s\r\n", "don't need qe");
        }

        cmd = ext_config->ecc_enabled;
        str += scnprintf(str, end - str, "ECC               %s\r\n",
                         mdrv_spinand_get_reg_status(&chip->handle, &cmd) ? "enable" : "disable");

        cmd = ext_config->otp.otp_enabled;
        str += scnprintf(str, end - str, "OTP               %s\r\n",
                         mdrv_spinand_get_reg_status(&chip->handle, &cmd) ? "enable" : "disable");

        cmd = ext_config->otp.otp_lock;
        str += scnprintf(str, end - str, "OTP lock          %s\r\n",
                         mdrv_spinand_get_reg_status(&chip->handle, &cmd) ? "enable" : "disable");

        cmd = ext_config->protect_status.blockStatus.blocks;
        str +=
            scnprintf(str, end - str, "Prot block        0x%x\r\n", mdrv_spinand_get_reg_status(&chip->handle, &cmd));

        cmd = ext_config->protect_status.blockStatus.complement;
        str +=
            scnprintf(str, end - str, "Prot comp         0x%x\r\n", mdrv_spinand_get_reg_status(&chip->handle, &cmd));

        cmd = ext_config->protect_status.blockStatus.topBottom;
        str +=
            scnprintf(str, end - str, "Prot top          0x%x\r\n", mdrv_spinand_get_reg_status(&chip->handle, &cmd));

        switch (profile->access.cr_mode.cr_type)
        {
            case SPINAND_NONE_BUF_MODE:
                cmd = profile->access.cr_mode.cr_profile.none_buf_mode.none_buf_mode_code;
                str += scnprintf(str, end - str, "Nonbuf mode       %s\r\n",
                                 mdrv_spinand_get_reg_status(&chip->handle, &cmd) ? "disable" : "enable");
                break;
            case SPINAND_BUF_MODE:
                cmd = profile->access.cr_mode.cr_profile.buf_mode.check_busy;
                str += scnprintf(str, end - str, "buf mode busy     %s\r\n",
                                 mdrv_spinand_get_reg_status(&chip->handle, &cmd) ? "idle" : "busy");
                break;
            default:
                break;
        }
        str += scnprintf(str, end - str, "-------------------------------\r\n");
        str += scnprintf(str, end - str, "\r\n");
    }

    if (option & DEBUG_BAD_BLK)
    {
        str += scnprintf(str, end - str, "[Bad block list]\r\n");
        str += scnprintf(str, end - str, "*******************************\r\n");
        for (i = 0; i < total_size; i += block_size)
        {
            if (mdrv_spinand_block_isbad(&chip->handle, i / info->page_byte_cnt))
            {
                bad_block_cnt++;
                str += scnprintf(str, end - str, "0x%08X\r\n", i);
            }
        }
        str += scnprintf(str, end - str, "total: %d\r\n", bad_block_cnt);
        str += scnprintf(str, end - str, "-------------------------------\r\n");
        str += scnprintf(str, end - str, "\r\n");
    }

    if (option & DEBUG_ERR_RECORD)
    {
        str += scnprintf(str, end - str, "[ERR Record]\r\n");
        str += scnprintf(str, end - str, "type        page        count\r\n");
        str += scnprintf(str, end - str, "*********************************\r\n");
        for (i = 0; i < CONFIG_MAX_RECORD_PAGES; i++)
        {
            record = &chip->notifier.e_fail_record[i];
            if (record->flag)
            {
                str += scnprintf(str, end - str, "%-12s0x%-10X%d\r\n", "E_FAIL", record->page, record->cnt);
            }
        }
        for (i = 0; i < CONFIG_MAX_RECORD_PAGES; i++)
        {
            record = &chip->notifier.p_fail_record[i];
            if (record->flag)
            {
                str += scnprintf(str, end - str, "%-12s0x%-10X%d\r\n", "P_FAIL", record->page, record->cnt);
            }
        }
        for (i = 0; i < CONFIG_MAX_RECORD_PAGES; i++)
        {
            record = &chip->notifier.ecc_err_record[i];
            if (record->flag)
            {
                str += scnprintf(str, end - str, "%-12s0x%-10X%d\r\n", "ECC_ERR", record->page, record->cnt);
            }
        }

        str += scnprintf(str, end - str, "---------------------------------\r\n");
    }

    str += scnprintf(str, end - str, "\r\n");
    return (str - buf);
}

static int sgs_spinand_panic_handler(struct notifier_block *self, unsigned long event, void *data)
{
    struct spinand_notifier *notifier     = container_of(self, struct spinand_notifier, panic_nb);
    struct platform_device * pdev         = notifier->pdev;
    struct mtd_info *        mtd          = platform_get_drvdata(pdev);
    struct sgs_spinand_chip *spinand_chip = (struct sgs_spinand_chip *)mtd->priv;
    u8 *                     buf          = notifier->emsg_buf;

    flash_impl_long_print("[SPINAND] Kernel panic occurred!\r\n");
    sgs_spinand_debug_message(spinand_chip, buf, CONFIG_FLASH_ERR_MESG_SIZE, DEBUG_ALL);
    flash_impl_long_print(buf);

    return 0;
}

static int sgs_spinand_die_handler(struct notifier_block *self, unsigned long event, void *data)
{
    struct spinand_notifier *notifier     = container_of(self, struct spinand_notifier, panic_nb);
    struct platform_device * pdev         = notifier->pdev;
    struct mtd_info *        mtd          = platform_get_drvdata(pdev);
    struct sgs_spinand_chip *spinand_chip = (struct sgs_spinand_chip *)mtd->priv;
    u8 *                     buf          = notifier->emsg_buf;

    flash_impl_long_print("[SPINAND] Kernel die occurred!\r\n");
    sgs_spinand_debug_message(spinand_chip, buf, CONFIG_FLASH_ERR_MESG_SIZE, DEBUG_ALL);
    flash_impl_long_print(buf);

    return 0;
}

static ssize_t sgs_spinand_debug_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    struct sgs_spinand_chip *chip     = dev_get_drvdata(dev);
    struct spinand_notifier *notifier = &chip->notifier;
    int                      enable   = 1;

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
        notifier->option |= DEBUG_HELP;
    }
    else if (!strncmp("spec", buf, strlen("spec")))
    {
        if (enable)
        {
            notifier->option |= DEBUG_SPEC;
        }
        else
        {
            notifier->option &= ~DEBUG_SPEC;
        }
    }
    else if (!strncmp("reg", buf, strlen("reg")))
    {
        if (enable)
        {
            notifier->option |= DEBUG_REG;
        }
        else
        {
            notifier->option &= ~DEBUG_REG;
        }
    }
    else if (!strncmp("bad", buf, strlen("bad")))
    {
        if (enable)
        {
            notifier->option |= DEBUG_BAD_BLK;
        }
        else
        {
            notifier->option &= ~DEBUG_BAD_BLK;
        }
    }
    else if (!strncmp("record", buf, strlen("record")))
    {
        if (enable)
        {
            notifier->option |= DEBUG_ERR_RECORD;
        }
        else
        {
            notifier->option &= ~DEBUG_ERR_RECORD;
        }
    }
    else
    {
        return -EINVAL;
    }
    return n;
}

static ssize_t sgs_spinand_debug_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    u32                      textlen  = 0;
    struct sgs_spinand_chip *chip     = dev_get_drvdata(dev);
    struct spinand_notifier *notifier = &chip->notifier;
    u8 *                     str      = notifier->emsg_buf;

    textlen = sgs_spinand_debug_message(chip, str, CONFIG_FLASH_ERR_MESG_SIZE, notifier->option);

    memcpy(buf, str, textlen);

    return textlen;
}

static DEVICE_ATTR(debug, 0644, sgs_spinand_debug_show, sgs_spinand_debug_store);
#endif
#endif

static u8 sgs_spinand_read_byte(struct nand_chip *chip)
{
    u8                       u8_byte;
    u8 *                     data;
    struct mtd_info *        mtd          = nand_to_mtd(chip);
    struct sgs_spinand_chip *spinand_chip = (struct sgs_spinand_chip *)mtd->priv;

    if (mtd->oops_panic_write)
    {
        while (1)
        {
            if (mutex_trylock(&spinand_chip->lock))
            {
                break;
            }
        }
        mdrv_spinand_set_polling_mode(&spinand_chip->handle, mtd->oops_panic_write);
        mdrv_spinand_hw_wait_done(&spinand_chip->handle);
    }
    else
    {
        mutex_lock(&spinand_chip->lock);
    }

    data = spinand_chip->bdma_buf;

    u8_byte = data[spinand_chip->command_ops.r_ptr];

    spinand_chip->command_ops.r_ptr += 1;

    if (spinand_chip->command_ops.r_ptr == spinand_chip->command_ops.w_ptr)
    {
        spinand_chip->command_ops.r_ptr = 0;
    }

    mutex_unlock(&spinand_chip->lock);
    return u8_byte;
}

static void sgs_spinand_read_buf(struct nand_chip *chip, u8 *buf, int len)
{
    u32                      read_byte;
    struct mtd_info *        mtd          = nand_to_mtd(chip);
    struct sgs_spinand_chip *spinand_chip = mtd->priv;

    if (mtd->oops_panic_write)
    {
        while (1)
        {
            if (mutex_trylock(&spinand_chip->lock))
            {
                break;
            }
        }
        mdrv_spinand_set_polling_mode(&spinand_chip->handle, mtd->oops_panic_write);
        mdrv_spinand_hw_wait_done(&spinand_chip->handle);
    }
    else
    {
        mutex_lock(&spinand_chip->lock);
    }

    while (len != 0)
    {
        read_byte = (spinand_chip->command_ops.w_ptr - spinand_chip->command_ops.r_ptr);
        read_byte = (read_byte > len) ? len : read_byte;

        memcpy((void *)buf, (const void *)(spinand_chip->bdma_buf + spinand_chip->command_ops.r_ptr), read_byte);

        len -= read_byte;
        buf += read_byte;
        spinand_chip->command_ops.r_ptr += read_byte;

        if (spinand_chip->command_ops.r_ptr == spinand_chip->command_ops.w_ptr)
        {
            spinand_chip->command_ops.r_ptr = 0;
        }
    }
    mutex_unlock(&spinand_chip->lock);
}

static void sgs_spinand_select_chip(struct nand_chip *chip, int cs)
{
    spi_nand_debug("sgs_spinand_select_chip  Not support\r\n");
}

static void sgs_spinand_cmd_ctrl(struct nand_chip *chip, int dat, unsigned int ctrl)
{
    spi_nand_debug("sgs_spinand_cmd_ctrl Not support\r\n");
}

static int sgs_spinand_dev_ready(struct nand_chip *chip)
{
    spi_nand_debug("sgs_spinand_dev_ready Not support\r\n");

    return 1;
}

static void sgs_spinand_cmdfunc(struct nand_chip *chip, unsigned command, int column, int page_addr)
{
    struct mtd_info *        mtd          = nand_to_mtd(chip);
    struct sgs_spinand_chip *spinand_chip = (struct sgs_spinand_chip *)mtd->priv;

    if (mtd->oops_panic_write)
    {
        while (1)
        {
            if (mutex_trylock(&spinand_chip->lock))
            {
                break;
            }
        }
        mdrv_spinand_set_polling_mode(&spinand_chip->handle, mtd->oops_panic_write);
        mdrv_spinand_hw_wait_done(&spinand_chip->handle);
    }
    else
    {
        mutex_lock(&spinand_chip->lock);
    }

    spinand_chip->command_ops.r_ptr = 0;

    switch (command)
    {
        case NAND_CMD_STATUS:
            spi_nand_debug("NAND_CMD_STATUS");
            spinand_chip->command_ops.command_ctrl = NAND_CMD_STATUS;
            spinand_chip->command_ops.w_ptr        = 1;
            mdrv_spinand_read_status(&spinand_chip->handle, spinand_chip->bdma_buf);
            break;

        case NAND_CMD_READOOB:
            spi_nand_debug("NAND_CMD_READOOB %d", column);
            spinand_chip->command_ops.command_ctrl = NAND_CMD_READOOB;
            spinand_chip->command_ops.w_ptr        = 1;
            mdrv_spinand_page_read(&spinand_chip->handle, page_addr, (u16)(column + mtd->writesize),
                                   spinand_chip->bdma_buf, 1);
            break;

        case NAND_CMD_READID:
            spi_nand_debug("NAND_CMD_READID");
            spinand_chip->command_ops.command_ctrl = NAND_CMD_READID;
            spinand_chip->command_ops.w_ptr        = 6;
            mdrv_spinand_read_id(&spinand_chip->handle, spinand_chip->bdma_buf, 6);
            break;

        case NAND_CMD_ERASE2:
            spi_nand_debug("NAND_CMD_ERASE2");
            break;

        case NAND_CMD_ERASE1:
            spi_nand_debug("NAND_CMD_ERASE1, page_addr: 0x%x", page_addr);
            if (ERR_SPINAND_E_FAIL == mdrv_spinand_block_erase(&spinand_chip->handle, page_addr))
            {
#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG
                sgs_spinand_err_record(spinand_chip->notifier.e_fail_record, page_addr);
#endif
#endif
            }

            break;

        case NAND_CMD_RESET:
            spi_nand_debug("NAND_CMD_RESET");
            mdrv_spinand_reset(&spinand_chip->handle);
            mdrv_spinand_setup(&spinand_chip->handle);
            break;

        default:
            printk("unsupported command %02Xh", command);
            break;
    }
    mutex_unlock(&spinand_chip->lock);
    return;
}

static int sgs_spinand_waitfunc(struct nand_chip *chip)
{
    u8                       status;
    struct mtd_info *        mtd          = nand_to_mtd(chip);
    struct sgs_spinand_chip *spinand_chip = mtd->priv;

    if (mtd->oops_panic_write)
    {
        while (1)
        {
            if (mutex_trylock(&spinand_chip->lock))
            {
                break;
            }
        }
        mdrv_spinand_set_polling_mode(&spinand_chip->handle, mtd->oops_panic_write);
        mdrv_spinand_hw_wait_done(&spinand_chip->handle);
    }
    else
    {
        mutex_lock(&spinand_chip->lock);
    }

    spi_nand_debug("sgs_spinand_waitfunc\r\n");

    status = mdrv_spinand_read_status(&spinand_chip->handle, NULL);

    mutex_unlock(&spinand_chip->lock);
    return (ERR_SPINAND_E_FAIL > status) ? NAND_STATUS_READY : NAND_STATUS_FAIL;
}

static void sgs_spinand_ecc_hwctl(struct nand_chip *chip, int mode)
{
    spi_nand_debug(" sgs_spinand_ecc_hwctl Not support");
}

static int sgs_spinand_ecc_calculate(struct nand_chip *chip, const uint8_t *dat, uint8_t *ecc_code)
{
    spi_nand_debug("sgs_spinand_ecc_calculate Not support");
    return 0;
}

static int sgs_spinand_ecc_correct(struct nand_chip *chip, uint8_t *dat, uint8_t *read_ecc, uint8_t *calc_ecc)
{
    spi_nand_debug(" sgs_spinand_ecc_correct Not support");
    return 0;
}

static int sgs_spinand_ecc_read_page_raw(struct nand_chip *chip, uint8_t *buf, int oob_required, int page)
{
    struct mtd_info *        mtd          = nand_to_mtd(chip);
    struct sgs_spinand_chip *spinand_chip = mtd->priv;
    u8 *                     data;
    u32                      read_size;

    if (mtd->oops_panic_write)
    {
        while (1)
        {
            if (mutex_trylock(&spinand_chip->lock))
            {
                break;
            }
        }
        mdrv_spinand_set_polling_mode(&spinand_chip->handle, mtd->oops_panic_write);
        mdrv_spinand_hw_wait_done(&spinand_chip->handle);
    }
    else
    {
        mutex_lock(&spinand_chip->lock);
    }

    data      = spinand_chip->bdma_buf;
    read_size = oob_required ? (mtd->writesize + mtd->oobsize) : mtd->writesize;

    if (ERR_SPINAND_TIMEOUT <= mdrv_spinand_page_read_raw(&spinand_chip->handle, page, 0, data, read_size))
    {
        mutex_unlock(&spinand_chip->lock);
        return -EIO;
    }

    memcpy((void *)buf, (const void *)data, mtd->writesize);
    if (oob_required)
    {
        memcpy((void *)(chip->oob_poi), (const void *)(data + mtd->writesize), mtd->oobsize);
    }

    mutex_unlock(&spinand_chip->lock);
    return 0;
}

static int sgs_spinand_ecc_write_page_raw(struct nand_chip *chip, const uint8_t *buf, int oob_required, int page)
{
    u8                       ret          = 0;
    struct mtd_info *        mtd          = nand_to_mtd(chip);
    struct sgs_spinand_chip *spinand_chip = mtd->priv;
    u8 *                     data;
    u32                      write_size;

    FLASH_IMPL_UNUSED_VAR(ret);

    if (mtd->oops_panic_write)
    {
        while (1)
        {
            if (mutex_trylock(&spinand_chip->lock))
            {
                break;
            }
        }
        mdrv_spinand_set_polling_mode(&spinand_chip->handle, mtd->oops_panic_write);
        mdrv_spinand_hw_wait_done(&spinand_chip->handle);
    }
    else
    {
        mutex_lock(&spinand_chip->lock);
    }

    spi_nand_debug("sgs_spinand_ecc_write_page_raw\r\n");

    data       = spinand_chip->bdma_buf;
    write_size = oob_required ? (mtd->writesize + mtd->oobsize) : mtd->writesize;

    memcpy((void *)data, (const void *)buf, mtd->writesize);
    if (oob_required)
    {
        memcpy((void *)(data + mtd->writesize), (const void *)(chip->oob_poi), mtd->oobsize);
    }

    ret = mdrv_spinand_page_program_raw(&spinand_chip->handle, page, 0, data, write_size);

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG
    if (ERR_SPINAND_P_FAIL == ret)
    {
        sgs_spinand_err_record(spinand_chip->notifier.p_fail_record, page);
    }
#endif
#endif

    if (ERR_SPINAND_SUCCESS != ret)
    {
        mutex_unlock(&spinand_chip->lock);
        return -EIO;
    }

    mutex_unlock(&spinand_chip->lock);
    return 0;
}

static int sgs_spinand_ecc_read_page(struct nand_chip *chip, uint8_t *buf, int oob_required, int page)
{
    struct mtd_info *        mtd          = nand_to_mtd(chip);
    struct sgs_spinand_chip *spinand_chip = mtd->priv;
    u8                       status;
    u8 *                     data;
    u32                      read_size;

    if (mtd->oops_panic_write)
    {
        while (1)
        {
            if (mutex_trylock(&spinand_chip->lock))
            {
                break;
            }
        }
        mdrv_spinand_set_polling_mode(&spinand_chip->handle, mtd->oops_panic_write);
        mdrv_spinand_hw_wait_done(&spinand_chip->handle);
    }
    else
    {
        mutex_lock(&spinand_chip->lock);
    }

    data      = spinand_chip->bdma_buf;
    read_size = oob_required ? (mtd->writesize + mtd->oobsize) : mtd->writesize;

    status = mdrv_spinand_page_read(&spinand_chip->handle, page, 0, data, read_size);

    memcpy((void *)buf, (const void *)data, mtd->writesize);
    if (oob_required)
    {
        memcpy((void *)(chip->oob_poi), (const void *)(data + mtd->writesize), mtd->oobsize);
    }

    if (ERR_SPINAND_ECC_NOT_CORRECTED == status)
    {
#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG
        sgs_spinand_err_record(spinand_chip->notifier.ecc_err_record, page);
#endif
#endif
        mtd->ecc_stats.failed++;
        spi_nand_msg("ecc failed");
    }
    else if (ERR_SPINAND_ECC_CORRECTED == status)
    {
        mtd->ecc_stats.corrected++;
    }
    else if (ERR_SPINAND_TIMEOUT <= status)
    {
        mutex_unlock(&spinand_chip->lock);
        return -EIO;
    }

    mutex_unlock(&spinand_chip->lock);
    return (ERR_SPINAND_ECC_CORRECTED == status) ? 1 : 0;
}

static int sgs_spinand_ecc_read_subpage(struct nand_chip *chip, uint32_t offs, uint32_t len, uint8_t *buf, int page)
{
    struct mtd_info *        mtd          = nand_to_mtd(chip);
    struct sgs_spinand_chip *spinand_chip = mtd->priv;
    u8                       status;
    u8 *                     data;
    u8                       len_align = 0;
    u8                       off_align = 0;
    u16                      column;
    u32                      size;

    if (mtd->oops_panic_write)
    {
        while (1)
        {
            if (mutex_trylock(&spinand_chip->lock))
            {
                break;
            }
        }
        mdrv_spinand_set_polling_mode(&spinand_chip->handle, mtd->oops_panic_write);
        mdrv_spinand_hw_wait_done(&spinand_chip->handle);
    }
    else
    {
        mutex_lock(&spinand_chip->lock);
    }

    spi_nand_debug("page = 0x%x, offs = 0x%x, len = 0x%x", page, offs, len);

    data = spinand_chip->bdma_buf;

    off_align = offs - ((offs >> CONFIG_ALIGN_BIT) << CONFIG_ALIGN_BIT);
    column    = offs - off_align;

    size      = len + off_align;
    len_align = CONFIG_FLASH_ADDR_ALIGN - (size - ((size >> CONFIG_ALIGN_BIT) << CONFIG_ALIGN_BIT));
    size      = size + len_align;

    if (size > mtd->writesize)
    {
        size = mtd->writesize;
    }

    status = mdrv_spinand_page_read(&spinand_chip->handle, page, (u16)column, data, size);

    memcpy((void *)(buf + offs), (const void *)(data + off_align), len);

    if (ERR_SPINAND_ECC_NOT_CORRECTED == status)
    {
#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG
        sgs_spinand_err_record(spinand_chip->notifier.ecc_err_record, page);
#endif
#endif
        mtd->ecc_stats.failed++;
        spi_nand_msg("ecc failed");
    }
    else if (ERR_SPINAND_ECC_CORRECTED == status)
    {
        mtd->ecc_stats.corrected++;
    }
    else if (ERR_SPINAND_TIMEOUT <= status)
    {
        mutex_unlock(&spinand_chip->lock);
        return -EIO;
    }

    mutex_unlock(&spinand_chip->lock);
    return (ERR_SPINAND_ECC_CORRECTED == status) ? 1 : 0;
}

static int sgs_spinand_ecc_write_subpage(struct nand_chip *chip, uint32_t offset, uint32_t data_len,
                                         const uint8_t *data_buf, int oob_required, int page)
{
    int                      ret          = 0;
    struct mtd_info *        mtd          = nand_to_mtd(chip);
    struct sgs_spinand_chip *spinand_chip = mtd->priv;
    u8 *                     data;
    u32                      write_size;

    FLASH_IMPL_UNUSED_VAR(ret);

    if (mtd->oops_panic_write)
    {
        while (1)
        {
            if (mutex_trylock(&spinand_chip->lock))
            {
                break;
            }
        }
        mdrv_spinand_set_polling_mode(&spinand_chip->handle, mtd->oops_panic_write);
        mdrv_spinand_hw_wait_done(&spinand_chip->handle);
    }
    else
    {
        mutex_lock(&spinand_chip->lock);
    }

    spi_nand_debug("sgs_spinand_ecc_write_subpage\r\n");

    data       = spinand_chip->bdma_buf;
    write_size = oob_required ? (data_len + mtd->oobsize) : data_len;

    memcpy((void *)data, (const void *)data_buf, data_len);
    if (oob_required)
    {
        memcpy((void *)(data + data_len), (const void *)(chip->oob_poi), mtd->oobsize);
    }

    ret = mdrv_spinand_page_program(&spinand_chip->handle, page, (u16)offset, data, write_size);

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG
    if (ERR_SPINAND_P_FAIL == ret)
    {
        sgs_spinand_err_record(spinand_chip->notifier.p_fail_record, page);
    }
#endif
#endif

    if (ERR_SPINAND_SUCCESS != ret)
    {
        mutex_unlock(&spinand_chip->lock);
        return -EIO;
    }

    mutex_unlock(&spinand_chip->lock);
    return 0;
}

static int sgs_spinand_ecc_write_page(struct nand_chip *chip, const uint8_t *buf, int oob_required, int page)
{
    int                      ret          = 0;
    struct mtd_info *        mtd          = nand_to_mtd(chip);
    struct sgs_spinand_chip *spinand_chip = mtd->priv;
    u8 *                     data;
    u32                      write_size;

    FLASH_IMPL_UNUSED_VAR(ret);

    if (mtd->oops_panic_write)
    {
        while (1)
        {
            if (mutex_trylock(&spinand_chip->lock))
            {
                break;
            }
        }
        mdrv_spinand_set_polling_mode(&spinand_chip->handle, mtd->oops_panic_write);
        mdrv_spinand_hw_wait_done(&spinand_chip->handle);
    }
    else
    {
        mutex_lock(&spinand_chip->lock);
    }

    spi_nand_debug("sgs_spinand_ecc_write_page\r\n");

    data       = spinand_chip->bdma_buf;
    write_size = oob_required ? (mtd->writesize + mtd->oobsize) : mtd->writesize;

    memcpy((void *)data, (const void *)buf, mtd->writesize);
    if (oob_required)
    {
        memcpy((void *)(data + mtd->writesize), (const void *)(chip->oob_poi), mtd->oobsize);
    }

    ret = mdrv_spinand_page_program(&spinand_chip->handle, page, 0, data, write_size);

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG
    if (ERR_SPINAND_P_FAIL == ret)
    {
        sgs_spinand_err_record(spinand_chip->notifier.p_fail_record, page);
    }
#endif
#endif

    if (ERR_SPINAND_SUCCESS != ret)
    {
        mutex_unlock(&spinand_chip->lock);
        return -EIO;
    }

    mutex_unlock(&spinand_chip->lock);
    return 0;
}

static int sgs_spinand_read_oob_std(struct nand_chip *chip, int page)
{
    struct mtd_info *        mtd          = nand_to_mtd(chip);
    struct sgs_spinand_chip *spinand_chip = mtd->priv;
    u8 *                     data;

    if (mtd->oops_panic_write)
    {
        while (1)
        {
            if (mutex_trylock(&spinand_chip->lock))
            {
                break;
            }
        }
        mdrv_spinand_set_polling_mode(&spinand_chip->handle, mtd->oops_panic_write);
        mdrv_spinand_hw_wait_done(&spinand_chip->handle);
    }
    else
    {
        mutex_lock(&spinand_chip->lock);
    }

    data = spinand_chip->bdma_buf;

    if (ERR_SPINAND_TIMEOUT
        <= mdrv_spinand_page_read(&spinand_chip->handle, page, (u16)(mtd->writesize), data, mtd->oobsize))
    {
        mutex_unlock(&spinand_chip->lock);
        return -EIO;
    }

    memcpy((void *)(chip->oob_poi), (const void *)data, mtd->oobsize);

    mutex_unlock(&spinand_chip->lock);
    return 0;
}

static int sgs_spinand_write_oob_std(struct nand_chip *chip, int page)
{
    int                      ret          = 0;
    struct mtd_info *        mtd          = nand_to_mtd(chip);
    struct sgs_spinand_chip *spinand_chip = mtd->priv;
    u8 *                     data;

    FLASH_IMPL_UNUSED_VAR(ret);

    if (mtd->oops_panic_write)
    {
        while (1)
        {
            if (mutex_trylock(&spinand_chip->lock))
            {
                break;
            }
        }
        mdrv_spinand_set_polling_mode(&spinand_chip->handle, mtd->oops_panic_write);
        mdrv_spinand_hw_wait_done(&spinand_chip->handle);
    }
    else
    {
        mutex_lock(&spinand_chip->lock);
    }

    data = spinand_chip->bdma_buf;

    memcpy((void *)data, (const void *)chip->oob_poi, mtd->oobsize);

    ret = mdrv_spinand_page_program(&spinand_chip->handle, page, (u16)(mtd->writesize), data, mtd->oobsize);

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG
    if (ERR_SPINAND_P_FAIL == ret)
    {
        sgs_spinand_err_record(spinand_chip->notifier.p_fail_record, page);
    }
#endif
#endif

    if (ERR_SPINAND_SUCCESS != ret)
    {
        mutex_unlock(&spinand_chip->lock);
        return -EIO;
    }

    mutex_unlock(&spinand_chip->lock);
    return 0;
}

#ifdef CONFIG_SGS_WRITE_PROTECT
static int sgs_spinand_str_split(char **arr, char *str, char *del, int num)
{
    int   cnt   = 0;
    char *cur   = str;
    char *token = NULL;

    token = strsep(&cur, del);
    while (token && (cnt != num))
    {
        arr[cnt] = token;
        token    = strsep(&cur, del);
        cnt++;
    }

    return cnt;
}

static int sgs_spinand_lock(struct nand_chip *chip, loff_t ofs, uint64_t len)
{
    int                      ret;
    struct mtd_info *        mtd          = nand_to_mtd(chip);
    struct sgs_spinand_chip *spinand_chip = mtd->priv;

    mutex_lock(&spinand_chip->lock);

    ret = mdrv_spinand_lock(&spinand_chip->handle, mtd->part.offset + ofs, len - 1);

    mutex_unlock(&spinand_chip->lock);

    return ret;
}

static int sgs_spinand_unlock(struct nand_chip *chip, loff_t ofs, uint64_t len)
{
    int                      ret;
    struct mtd_info *        mtd          = nand_to_mtd(chip);
    struct sgs_spinand_chip *spinand_chip = mtd->priv;

    mutex_lock(&spinand_chip->lock);

    ret = mdrv_spinand_unlock(&spinand_chip->handle, mtd->part.offset + ofs, len - 1);

    mutex_unlock(&spinand_chip->lock);

    return ret;
}

static int sgs_spinand_is_locked(struct mtd_info *mtd, loff_t ofs, uint64_t len)
{
    int                      ret;
    struct sgs_spinand_chip *spinand_chip = mtd->priv;

    mutex_lock(&spinand_chip->lock);

    ret = mdrv_spinand_is_locked(&spinand_chip->handle, mtd->part.offset + ofs, len - 1);

    mutex_unlock(&spinand_chip->lock);

    if (ret != 0)
    {
        return ret;
    }
    return 0;
}
#endif

static int sgs_spinand_ooblayout_ecc(struct mtd_info *mtd, int section, struct mtd_oob_region *oobecc)
{
    struct sgs_spinand_chip *spinand_chip = mtd->priv;
    u32                      start        = 0;
    u32                      length       = 0;

    mutex_lock(&spinand_chip->lock);

    if (section > 0xFF)
    {
        mutex_unlock(&spinand_chip->lock);
        return -ERANGE;
    }

    if (ERR_SPINAND_SUCCESS
        != mdrv_spinand_get_ecc_region(&spinand_chip->handle, &start, &length, (u8)(section & 0xFF)))
    {
        mutex_unlock(&spinand_chip->lock);
        return -ERANGE;
    }

    oobecc->offset = start;
    oobecc->length = length;

    mutex_unlock(&spinand_chip->lock);

    return 0;
}

static int sgs_spinand_ooblayout_free(struct mtd_info *mtd, int section, struct mtd_oob_region *oobfree)
{
    struct sgs_spinand_chip *spinand_chip = mtd->priv;
    u32                      start        = 0;
    u32                      length       = 0;

    mutex_lock(&spinand_chip->lock);

    if (section > 0xFF)
    {
        mutex_unlock(&spinand_chip->lock);
        return -ERANGE;
    }

    if (ERR_SPINAND_SUCCESS
        != mdrv_spinand_get_user_region(&spinand_chip->handle, &start, &length, (u8)(section & 0xFF)))
    {
        mutex_unlock(&spinand_chip->lock);
        return -ERANGE;
    }

    oobfree->offset = start;
    oobfree->length = length;

    mutex_unlock(&spinand_chip->lock);

    return 0;
}

static int sgs_spinand_get_fact_prot_info(struct mtd_info *mtd, size_t len, size_t *retlen, struct otp_info *buf)
{
    unsigned int             start, length;
    struct sgs_spinand_chip *spinand_chip = mtd->priv;

    if (ERR_SPINAND_SUCCESS != mdrv_spinand_get_otp_layout(&spinand_chip->handle, &start, &length, 0))
    {
        return -EIO;
    }

    *retlen = 0;

    if (length)
    {
        buf[0].start  = start;
        buf[0].length = length;
        buf[0].locked = 1;
        *retlen       = sizeof(struct otp_info);
    }

    return 0;
}

static int sgs_spinand_get_user_prot_info(struct mtd_info *mtd, size_t len, size_t *retlen, struct otp_info *buf)
{
    unsigned int             start, length;
    struct sgs_spinand_chip *spinand_chip = (struct sgs_spinand_chip *)mtd->priv;

    if (ERR_SPINAND_SUCCESS != mdrv_spinand_get_otp_layout(&spinand_chip->handle, &start, &length, 1))
    {
        return -EIO;
    }

    mutex_lock(&spinand_chip->lock);
    *retlen = 0;

    if (length)
    {
        buf[0].start  = start;
        buf[0].length = length;
        buf[0].locked = mdrv_spinand_get_otp_lock(&spinand_chip->handle);
        *retlen       = sizeof(struct otp_info);
    }
    mutex_unlock(&spinand_chip->lock);

    return 0;
}

static int sgs_spinand_read_fact_prot_reg(struct mtd_info *mtd, loff_t from, size_t len, size_t *retlen, u_char *buf)
{
    unsigned int             start, length, end;
    struct sgs_spinand_chip *spinand_chip = (struct sgs_spinand_chip *)mtd->priv;
    unsigned int             page, column;

    if (ERR_SPINAND_SUCCESS != mdrv_spinand_get_otp_layout(&spinand_chip->handle, &start, &length, 0))
    {
        return -EIO;
    }

    if (buf == NULL)
    {
        return ERR_SPINAND_SUCCESS;
    }

    end = start + length;
    if (from < start || from >= end)
    {
        *retlen = 0;
        return -EFAULT;
    }

    len    = min_t(size_t, end - from, len);
    page   = (u32)from / mtd->writesize;
    column = (u32)from % mtd->writesize;

    mutex_lock(&spinand_chip->lock);
    *retlen = mdrv_spinand_read_otp(&spinand_chip->handle, page, column, buf, len);
    mutex_unlock(&spinand_chip->lock);

    return 0;
}

static int sgs_spinand_read_user_prot_reg(struct mtd_info *mtd, loff_t from, size_t len, size_t *retlen, u_char *buf)
{
    unsigned int             start, length, end;
    struct sgs_spinand_chip *spinand_chip = mtd->priv;
    unsigned int             page, column;

    if (ERR_SPINAND_SUCCESS != mdrv_spinand_get_otp_layout(&spinand_chip->handle, &start, &length, 1))
    {
        return -EIO;
    }

    if (buf == NULL)
    {
        return 0;
    }

    end = start + length;
    from += start;
    if (from < start || from >= end)
    {
        *retlen = 0;
        return -EFAULT;
    }

    len    = min_t(size_t, end - from, len);
    page   = (u32)from / mtd->writesize;
    column = (u32)from % mtd->writesize;

    mutex_lock(&spinand_chip->lock);
    *retlen = mdrv_spinand_read_otp(&spinand_chip->handle, page, column, buf, len);
    mutex_unlock(&spinand_chip->lock);

    return 0;
}

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 12, 0)
static int sgs_spinand_write_user_prot_reg(struct mtd_info *mtd, loff_t to, size_t len, size_t *retlen,
                                           const u_char *buf)
#else
static int sgs_spinand_write_user_prot_reg(struct mtd_info *mtd, loff_t to, size_t len, size_t *retlen, u_char *buf)
#endif
{
    unsigned int             start, length, end;
    struct sgs_spinand_chip *spinand_chip = mtd->priv;
    unsigned int             page, column;

    if (ERR_SPINAND_SUCCESS != mdrv_spinand_get_otp_layout(&spinand_chip->handle, &start, &length, 1))
    {
        return -EIO;
    }

    if (buf == NULL)
    {
        return 0;
    }

    end = start + length;
    to += start;
    if (to < start || to >= end)
    {
        *retlen = 0;
        return -EFAULT;
    }

    len    = min_t(size_t, end - to, len);
    page   = (u32)to / mtd->writesize;
    column = (u32)to % mtd->writesize;
    mutex_lock(&spinand_chip->lock);
    *retlen = mdrv_spinand_write_otp(&spinand_chip->handle, page, column, buf, len);
    mutex_unlock(&spinand_chip->lock);

    return 0;
}

static int sgs_spinand_lock_user_prot_reg(struct mtd_info *mtd, loff_t from, size_t len)
{
    int                      ret;
    unsigned int             start, length;
    struct sgs_spinand_chip *spinand_chip = mtd->priv;

    if (ERR_SPINAND_SUCCESS != mdrv_spinand_get_otp_layout(&spinand_chip->handle, &start, &length, 1))
    {
        return -EIO;
    }

    if (from != start || len != length)
    {
        return -EFAULT;
    }

    mutex_lock(&spinand_chip->lock);
    ret = mdrv_spinand_set_otp_lock(&spinand_chip->handle);
    mutex_unlock(&spinand_chip->lock);

    return (ret != ERR_SPINAND_SUCCESS) ? -EIO : ret;
}

static int sgs_spinand_attach_chip(struct nand_chip *chip)
{
    /*The nand_scan_ident will change the value of bits_per_cell,
    so we should change it back for the flow of nand_scan_tail*/
    if (chip)
    {
        chip->base.memorg.bits_per_cell = 1;
    }
    else
    {
        return -EIO;
    }

    return 0;
}

static const struct nand_controller_ops sgs_spinand_controller_ops = {
    .attach_chip = sgs_spinand_attach_chip,
};

#ifdef CONFIG_SGS_WRITE_PROTECT
static ssize_t sgs_spinand_get_protected(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    int                      lock_index;
    u8                       i;
    u8 *                     spinand_table_len = NULL;
    u32                      buff_len          = 0;
    u32                      st                = 0;
    u32                      ed                = 0;
    spinand_wp_table_t *     spinand_wp_table  = NULL;
    u8                       tmp_data[128];
    struct kobject *         pkobj;
    struct device *          dev          = NULL;
    struct mtd_info *        mtd          = NULL;
    struct mtd_info *        master       = NULL;
    struct sgs_spinand_chip *spinand_chip = NULL;
    struct spinand_handle *  handle       = NULL;

    pkobj             = kobj;
    dev               = container_of(pkobj, struct device, kobj);
    mtd               = dev_get_drvdata(dev);
    master            = mtd_get_master(mtd);
    spinand_chip      = master->priv;
    handle            = &spinand_chip->handle;
    spinand_wp_table  = handle->spinand_wp_table;
    spinand_table_len = &handle->spinand_wp_tbl;

    if ((!spinand_wp_table) || (!(*spinand_table_len)))
    {
        return -EIO;
    }

    lock_index = mdrv_spinand_get_current_wp_area(handle, &st, &ed);

    memset(tmp_data, 0, 128);

    buff_len += scnprintf(tmp_data, sizeof(tmp_data) - buff_len,
                          "  BP    TB    CMP    start_addr   endaddr\r\n"
                          "---------------------------------------------\r\n");

    strncat(buf, tmp_data, 128);

    for (i = 0; i < *spinand_table_len; i++)
    {
        memset(tmp_data, 0, 128);

        buff_len += scnprintf(tmp_data, sizeof(tmp_data) - buff_len, "%s%02x    %x      %x     %08x     %08x\r\n",
                              (i + 1 == lock_index) ? "* " : "  ", spinand_wp_table[i].BPs_enable,
                              spinand_wp_table[i].TB_enable, spinand_wp_table[i].CMP_enable,
                              spinand_wp_table[i].start_addr, spinand_wp_table[i].end_addr);

        strncat(buf, tmp_data, 128);
    }

    return buff_len;
}

static ssize_t sgs_spinand_set_protect(struct kobject *kobj, struct kobj_attribute *attr, const char *buf, size_t count)
{
    int                      ret          = 0;
    int                      buf_cnt      = 0;
    char                     del[]        = " ";
    char *                   argv[8]      = {NULL};
    u32                      ofs          = 0;
    u32                      len          = 0;
    struct kobject *         pkobj        = NULL;
    struct device *          dev          = NULL;
    struct mtd_info *        mtd          = NULL;
    struct mtd_info *        master       = NULL;
    struct sgs_spinand_chip *spinand_chip = NULL;
    struct spinand_handle *  handle       = NULL;

    pkobj        = kobj;
    dev          = container_of(pkobj, struct device, kobj);
    mtd          = dev_get_drvdata(dev);
    master       = mtd_get_master(mtd);
    spinand_chip = master->priv;
    handle       = &spinand_chip->handle;

    buf_cnt = sgs_spinand_str_split(argv, (char *)buf, del, 3);

    if (buf_cnt != 3)
    {
        goto param_fail;
    }

    ret = kstrtou32(argv[1], 0, &ofs);
    if (ret)
    {
        printk("[FLASH]fail to get the enable value\n");
        goto param_fail;
    }

    ret = kstrtou32(argv[2], 0, &len);
    if (ret)
    {
        printk("[FLASH]fail to get the enable value\n");
        goto param_fail;
    }

    if (!strncmp(argv[0], "lock", 4))
    {
        ret = mdrv_spinand_lock(handle, ofs, len);
    }
    else if (!strncmp(argv[0], "unlock", 6))
    {
        ret = mdrv_spinand_unlock(handle, ofs, len);
    }
    else if (!strncmp(argv[0], "islocked", 8))
    {
        ret = mdrv_spinand_is_locked(handle, ofs, len);
    }
    else
    {
        goto param_fail;
    }

    if (ret < 0)
    {
        return -EIO;
    }

    return count;

param_fail:
    printk(
        "[FLASH] unrecognized param, set instruct 'echo lock/unlock/islocked [start] [len]' to operate specify "
        "blocks\r\n");

    return -EIO;
}
#endif

#ifdef CONFIG_SGS_WRITE_PROTECT
static struct kobj_attribute flash_write_protect_attribute =
    __ATTR(protect, 0644, sgs_spinand_get_protected, sgs_spinand_set_protect);
#endif

static int sgs_spinand_probe(struct platform_device *pdev)
{
    u8  dev_id    = 0;
    int ret       = 0;
    u32 index     = 0;
    u32 cs_select = 0;
#if defined(CONFIG_FLASH_SOC_ECC)
    u32 fcie_interface = 0;
#endif
    u32                    flash_size = 0;
    struct nand_flash_dev *type       = NULL;
    struct mtd_info *      mtd        = NULL;
#ifdef CONFIG_SGS_WRITE_PROTECT
    struct mtd_info *child = NULL;
    struct mtd_info *next  = NULL;
#endif
    struct sgs_spinand_chip *spinand_chip = NULL;
    flash_nand_info_t        st_flash_nand_info;

    do
    {
        ret = CamofPropertyReadU32(pdev->dev.of_node, "cs-select", &cs_select);
        if (ret)
        {
            break;
        }

        ret = CamofPropertyReadU32(pdev->dev.of_node, "engine", &index);
        if (ret)
        {
            break;
        }

        spinand_chip = (struct sgs_spinand_chip *)kzalloc(sizeof(struct sgs_spinand_chip), GFP_KERNEL);
        if (NULL == spinand_chip)
        {
            break;
        }

        spinand_chip->cis_mapping_buffer = kzalloc(CIS_PAGE_SIZE * CIS_MAPPING_CNT, GFP_KERNEL);
        if (NULL == spinand_chip->cis_mapping_buffer)
        {
            break;
        }
#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG

        spinand_chip->notifier.emsg_buf = kzalloc(CONFIG_FLASH_ERR_MESG_SIZE, GFP_KERNEL);
        if (NULL == spinand_chip->notifier.emsg_buf)
        {
            break;
        }

        spinand_chip->notifier.e_fail_record =
            kzalloc(CONFIG_MAX_RECORD_PAGES * sizeof(struct spinand_err_record), GFP_KERNEL);
        if (NULL == spinand_chip->notifier.e_fail_record)
        {
            break;
        }

        spinand_chip->notifier.p_fail_record =
            kzalloc(CONFIG_MAX_RECORD_PAGES * sizeof(struct spinand_err_record), GFP_KERNEL);
        if (NULL == spinand_chip->notifier.p_fail_record)
        {
            break;
        }

        spinand_chip->notifier.ecc_err_record =
            kzalloc(CONFIG_MAX_RECORD_PAGES * sizeof(struct spinand_err_record), GFP_KERNEL);
        if (NULL == spinand_chip->notifier.ecc_err_record)
        {
            break;
        }

        printk("[FLASH] Debug message buffer: 0x%px!\r\n", spinand_chip->notifier.emsg_buf);
        printk("[FLASH] Debug e_fail record: 0x%px!\r\n", spinand_chip->notifier.e_fail_record);
        printk("[FLASH] Debug p_fail record: 0x%px!\r\n", spinand_chip->notifier.p_fail_record);
        printk("[FLASH] Debug ecc error record: 0x%px!\r\n", spinand_chip->notifier.ecc_err_record);

        spinand_chip->notifier.pdev                   = pdev;
        spinand_chip->notifier.panic_nb.notifier_call = sgs_spinand_panic_handler;
        spinand_chip->notifier.panic_nb.priority      = 0;
        spinand_chip->notifier.die_nb.notifier_call   = sgs_spinand_die_handler;
        spinand_chip->notifier.die_nb.priority        = 0;

        atomic_notifier_chain_register(&panic_notifier_list, &spinand_chip->notifier.panic_nb);
        register_die_notifier(&spinand_chip->notifier.die_nb);
#endif
#endif
        if (FSP_QSPI_SUCCESSFUL != drv_fsp_qspi_register(index))
        {
            printk("[FLASH] register fsp-qspi fail!\r\n");
            break;
        }

        drv_fsp_qspi_init(index);

        spinand_chip->bus                  = index;
        spinand_chip->handle.msg.cs_select = cs_select;
        spinand_chip->handle.ctrl_id       = spiflash_get_master(index);

        mtd       = nand_to_mtd(&spinand_chip->nand);
        mtd->priv = spinand_chip;

        // load sni by default
        mdrv_spinand_setup_by_default(&spinand_chip->handle);

#if defined(CONFIG_FLASH_SOC_ECC)
        if (!CamofPropertyReadU32(pdev->dev.of_node, "fcie-interface", &fcie_interface))
        {
            spinand_chip->handle.fcie_if = fcie_interface & 0xFF;
        }

        if (spinand_chip->handle.soc_ecc_en)
        {
            if (FCIE_SUCCESS != drv_fcie_init(spinand_chip->handle.fcie_if))
            {
                break;
            }

            spinand_chip->fcie_buffer = (u8 *)kzalloc(FCIE_ECC_BUFFER_SIZE, GFP_KERNEL);
            if (NULL == spinand_chip->fcie_buffer)
            {
                break;
            }
        }
#endif

        sgs_cis_init(spinand_chip->cis_mapping_buffer, CIS_MAPPING_CNT, spinand_chip->fcie_buffer, FCIE_ECC_PATH_MIU,
                     1);

        if (!sgs_cis_get_sni(&spinand_chip->handle))
        {
            printk("[FLASH] No sni!\r\n");
            break;
        }

        if (ERR_SPINAND_SUCCESS != mdrv_spinand_hardware_init(&spinand_chip->handle))
        {
            break;
        }

#if defined(CONFIG_FLASH_SOC_ECC)
        if (spinand_chip->handle.soc_ecc_en)
        {
            if (ERR_SPINAND_SUCCESS
                != mdrv_spinand_soc_ecc_init(&spinand_chip->handle, FCIE_ECC_PATH_MIU, 0, spinand_chip->fcie_buffer))
            {
                break;
            }
        }
#endif

#ifdef CONFIG_SGS_WRITE_PROTECT
        spinand_chip->wpt_buf = kzalloc(SPI_FLASH_MAX_WP_TBL * sizeof(spinand_wp_table_t), GFP_KERNEL);
        if (NULL == spinand_chip->wpt_buf)
        {
            break;
        }

        memset(spinand_chip->wpt_buf, 0, SPI_FLASH_MAX_WP_TBL * sizeof(spinand_wp_table_t));

        sgs_spinand_get_protect_table(&spinand_chip->handle, spinand_chip->wpt_buf);
#endif

        mdrv_spinand_info(&spinand_chip->handle, &st_flash_nand_info);

        flash_size = st_flash_nand_info.capacity;

        dev_id = 0xEE;

        for (type = nand_flash_ids; type->name != NULL; type++)
        {
            if (dev_id == type->dev_id)
            {
                printk("[FLASH] dev_id = 0x%x\r\n", type->dev_id);
                type->mfr_id = st_flash_nand_info.id[0];
                type->dev_id = st_flash_nand_info.id[1];
                type->id_len = st_flash_nand_info.id_byte_cnt;
                strncpy(type->id, st_flash_nand_info.id, st_flash_nand_info.id_byte_cnt);
                type->chipsize        = flash_size >> 20;
                type->pagesize        = st_flash_nand_info.page_size;
                type->oobsize         = st_flash_nand_info.oob_size;
                type->erasesize       = st_flash_nand_info.block_size;
                type->ecc.strength_ds = st_flash_nand_info.sector_size;
                type->ecc.step_ds     = st_flash_nand_info.page_size / st_flash_nand_info.sector_size;
                printk("[FLASH] mfr_id = 0x%x, dev_id= 0x%x id_len = 0x%x\r\n", type->id[0], type->id[1], type->id_len);
                break;
            }
        }

        spinand_chip->bdma_buf = (u8 *)kzalloc(st_flash_nand_info.page_size + st_flash_nand_info.oob_size, GFP_KERNEL);
        if (NULL == spinand_chip->bdma_buf)
        {
            break;
        }

        mutex_init(&spinand_chip->lock);

        spinand_chip->nand.options = NAND_BROKEN_XD | NAND_SKIP_BBTSCAN | NAND_SUBPAGE_READ | NAND_NO_SUBPAGE_WRITE;
        spinand_chip->nand.legacy.read_byte = sgs_spinand_read_byte;
        // nand->read_word = spi_nand_read_word;
        spinand_chip->nand.legacy.read_buf             = sgs_spinand_read_buf;
        spinand_chip->nand.legacy.select_chip          = sgs_spinand_select_chip;
        spinand_chip->nand.legacy.cmd_ctrl             = sgs_spinand_cmd_ctrl;
        spinand_chip->nand.legacy.dev_ready            = sgs_spinand_dev_ready;
        spinand_chip->nand.legacy.cmdfunc              = sgs_spinand_cmdfunc;
        spinand_chip->nand.legacy.waitfunc             = sgs_spinand_waitfunc;
        spinand_chip->nand.legacy.dummy_controller.ops = &sgs_spinand_controller_ops;
        spinand_chip->nand.legacy.chip_delay           = 0;
        spinand_chip->nand.ecc.engine_type             = NAND_ECC_ENGINE_TYPE_ON_DIE;
        spinand_chip->nand.bbt_options                 = NAND_BBT_USE_FLASH;
        spinand_chip->nand.ecc.size                    = st_flash_nand_info.sector_size;
        spinand_chip->nand.ecc.steps                   = st_flash_nand_info.page_size / spinand_chip->nand.ecc.size;
        spinand_chip->nand.ecc.strength                = spinand_chip->nand.ecc.steps;
        spinand_chip->nand.ecc.hwctl                   = sgs_spinand_ecc_hwctl;
        spinand_chip->nand.ecc.calculate               = sgs_spinand_ecc_calculate;
        spinand_chip->nand.ecc.correct                 = sgs_spinand_ecc_correct;
        spinand_chip->nand.ecc.read_page_raw           = sgs_spinand_ecc_read_page_raw;
        spinand_chip->nand.ecc.write_page_raw          = sgs_spinand_ecc_write_page_raw;
        spinand_chip->nand.ecc.read_page               = sgs_spinand_ecc_read_page;
        spinand_chip->nand.ecc.read_subpage            = sgs_spinand_ecc_read_subpage;
        spinand_chip->nand.ecc.write_page              = sgs_spinand_ecc_write_page;
        spinand_chip->nand.ecc.write_subpage           = sgs_spinand_ecc_write_subpage;
        spinand_chip->nand.ecc.read_oob                = sgs_spinand_read_oob_std;
        spinand_chip->nand.ecc.write_oob               = sgs_spinand_write_oob_std;
        spinand_chip->nand.priv                        = NULL;
#ifdef CONFIG_SGS_WRITE_PROTECT
        spinand_chip->nand.ops.lock_area   = sgs_spinand_lock;
        spinand_chip->nand.ops.unlock_area = sgs_spinand_unlock;
#endif

        if (mdrv_spinand_is_support_otp(&spinand_chip->handle))
        {
            mtd->_get_fact_prot_info  = sgs_spinand_get_fact_prot_info;
            mtd->_read_fact_prot_reg  = sgs_spinand_read_fact_prot_reg;
            mtd->_get_user_prot_info  = sgs_spinand_get_user_prot_info;
            mtd->_read_user_prot_reg  = sgs_spinand_read_user_prot_reg;
            mtd->_write_user_prot_reg = sgs_spinand_write_user_prot_reg;
            mtd->_lock_user_prot_reg  = sgs_spinand_lock_user_prot_reg;
        }

        spinand_chip->nand_ooblayout.ecc  = sgs_spinand_ooblayout_ecc;
        spinand_chip->nand_ooblayout.free = sgs_spinand_ooblayout_free;

        mtd->ooblayout         = &spinand_chip->nand_ooblayout;
        mtd->bitflip_threshold = 0xFF;
#ifdef CONFIG_SGS_WRITE_PROTECT
        mtd->_is_locked = sgs_spinand_is_locked;
#endif

        if (mdrv_spinand_is_support_ubibbm(&spinand_chip->handle))
        {
            mtd->bitflip_threshold = 1;
        }

        mtd->name  = "nand0";
        mtd->owner = THIS_MODULE;

        if (0 != nand_scan(&spinand_chip->nand, 1))
        {
            break;
        }

        if (!spinand_chip->handle.sni->spinand_ext_configuration.oob_config.oob_en)
        {
            mtd->ooblayout = NULL;
        }

        platform_set_drvdata(pdev, mtd);
#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG
        if (!spinand_chip->spinand_debug_dev)
        {
            spinand_chip->spinand_debug_dev =
                device_create(msys_get_sysfs_class(), NULL, MKDEV(0, 0), spinand_chip, mtd->name);
            if (IS_ERR(spinand_chip->spinand_debug_dev))
            {
                CamOsPrintf("[%s] fail to create debug dev\n", __func__);
            }
            else
            {
                device_create_file(spinand_chip->spinand_debug_dev, &dev_attr_debug);
            }
        }
#endif
#endif
        ret = mtd_device_register(mtd, NULL, 0);
        if (ret)
        {
            break;
        }

#ifdef CONFIG_SGS_WRITE_PROTECT
        list_for_each_entry_safe(child, next, &mtd->partitions, part.node)
        {
            ret = sysfs_create_file(&child->dev.kobj, &flash_write_protect_attribute.attr);
            if (ret)
            {
                kobject_put(&child->dev.kobj);
            }
        }
#endif

        return ret;
    } while (0);

    if (spinand_chip && spinand_chip->bdma_buf)
    {
        kfree((void *)spinand_chip->bdma_buf);
    }

    if (spinand_chip && spinand_chip->fcie_buffer)
    {
        kfree((void *)spinand_chip->fcie_buffer);
    }

    if (spinand_chip && spinand_chip->cis_mapping_buffer)
    {
        kfree((void *)spinand_chip->cis_mapping_buffer);
    }

    if (spinand_chip)
    {
        kfree((void *)spinand_chip);
    }

    return -1;
}

static int sgs_spinand_remove(struct platform_device *pdev)
{
    struct sgs_spinand_chip *spinand_chip;
    struct mtd_info *        mtd;

    mtd          = platform_get_drvdata(pdev);
    spinand_chip = (struct sgs_spinand_chip *)mtd->priv;

    sgs_cis_deinit();

    drv_fsp_qspi_deinit(spinand_chip->bus);
    drv_fsp_qspi_unregister(spinand_chip->bus);
#if defined(CONFIG_FLASH_SOC_ECC)
    drv_fcie_deinit(spinand_chip->handle.fcie_if);
#endif

    mutex_destroy(&spinand_chip->lock);

    if (spinand_chip && spinand_chip->bdma_buf)
    {
        kfree((void *)spinand_chip->bdma_buf);
    }

    if (spinand_chip && spinand_chip->cis_mapping_buffer)
    {
        kfree((void *)spinand_chip->cis_mapping_buffer);
    }

    if (spinand_chip)
    {
        kfree((void *)spinand_chip);
    }

    platform_set_drvdata(pdev, NULL);

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG
    if (spinand_chip->notifier.emsg_buf)
    {
        kfree(spinand_chip->notifier.emsg_buf);
    }

    if (spinand_chip->notifier.e_fail_record)
    {
        kfree(spinand_chip->notifier.e_fail_record);
    }

    if (spinand_chip->notifier.p_fail_record)
    {
        kfree(spinand_chip->notifier.p_fail_record);
    }

    if (spinand_chip->notifier.ecc_err_record)
    {
        kfree(spinand_chip->notifier.ecc_err_record);
    }

    atomic_notifier_chain_unregister(&panic_notifier_list, &spinand_chip->notifier.panic_nb);
    unregister_die_notifier(&spinand_chip->notifier.die_nb);
#endif
#endif

    return 0;
}

static void sgs_spinand_shutdown(struct platform_device *pdev)
{
    struct sgs_spinand_chip *spinand_chip;
    struct mtd_info *          mtd;

    mtd          = platform_get_drvdata(pdev);
    spinand_chip = (struct sgs_spinand_chip *)mtd->priv;

    mutex_lock(&spinand_chip->lock);

    if (mdrv_spinand_check_busy(&spinand_chip->handle))
    {
        spi_nand_debug(KERN_ERR "[FLASH_ERR] flash in busy shotdown!\r\n");
    }

    mutex_unlock(&spinand_chip->lock);

    spi_nand_debug("%s:%d enter \n", __func__, __LINE__);
}

static int sgs_spinand_suspend(struct device *dev)
{
    struct sgs_spinand_chip *spinand_chip;
    struct mtd_info *        mtd;

    mtd          = dev_get_drvdata(dev);
    spinand_chip = (struct sgs_spinand_chip *)mtd->priv;

    if (drv_fsp_qspi_suspend(spinand_chip->bus))
    {
        spi_nand_debug(KERN_ERR "[FLASH_ERR] fsp qspi suspend fail!\r\n");
    }

    spi_nand_debug("%s:%d enter \n", __func__, __LINE__);
    return 0;
}

static int sgs_spinand_resume(struct device *dev)
{
    struct sgs_spinand_chip *spinand_chip;
    struct mtd_info *        mtd;

    mtd          = dev_get_drvdata(dev);
    spinand_chip = (struct sgs_spinand_chip *)mtd->priv;

    mdrv_spinand_setup(&spinand_chip->handle);
    return 0;
}

static const struct of_device_id spinand_of_dt_ids[] = {{.compatible = "sgs-nandflash"}, {/* sentinel */}};

static const struct dev_pm_ops sgs_nandflash_pm_ops = {
    .resume  = sgs_spinand_resume,
    .suspend = sgs_spinand_suspend,
};

static struct platform_driver sgs_nandflash_driver = {
    .probe    = sgs_spinand_probe,
    .remove   = sgs_spinand_remove,
    .shutdown = sgs_spinand_shutdown,
    .driver =
        {
            .name           = "sgs-nandflash",
            .owner          = THIS_MODULE,
            .of_match_table = spinand_of_dt_ids,
            .pm             = &sgs_nandflash_pm_ops,
        },
};

module_platform_driver(sgs_nandflash_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("SGS");
MODULE_DESCRIPTION("Sgs MTD SPI NAND driver");
