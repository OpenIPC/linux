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

#include <linux/init.h>
#include <linux/module.h>
#include <linux/device.h>
#include <linux/interrupt.h>
#include <linux/mutex.h>
#include <linux/version.h>
#include <linux/mtd/mtd.h>
#include <linux/mtd/partitions.h>
#include <linux/mtd/split_layout.h>
#include <linux/slab.h>
#include <linux/delay.h>
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/kdebug.h>
#include <linux/notifier.h>
#include <ms_platform.h>
#include <ms_msys.h>
#include <cam_sysfs.h>
#include <drv_flash_os_impl.h>
#include <spi_flash_controller.h>
#include <cis.h>
#include <mdrv_spinor.h>
#include <drv_fsp_qspi.h>
#include "../nor-bank.h"

#define FLASH_DBG 0

#define BLOCK_ERASE_SIZE 0x10000

#if FLASH_DBG
#define spi_nor_msg(fmt, ...) printk(KERN_NOTICE "%s: " fmt "\n", __func__, ##__VA_ARGS__)
#define spi_nor_debug(fmt, ...)
#else
#define spi_nor_msg(fmt, ...)   printk(KERN_NOTICE "%s: " fmt "\n", __func__, ##__VA_ARGS__)
#define spi_nor_debug(fmt, ...) printk(KERN_NOTICE "%s: " fmt "\n", __func__, ##__VA_ARGS__)
#endif

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG
struct spinor_notifier
{
    struct notifier_block   panic_nb;
    struct notifier_block   die_nb;
    struct platform_device *pdev;
    u8 *                    emsg_buf;
    u8                      option;
};

enum spinor_debug_label
{
    DEBUG_REG  = 0x01,
    DEBUG_SPEC = 0x02,
    DEBUG_HELP = 0x80,
    DEBUG_ALL  = 0x7F
};
#endif
#endif

struct sgs_spinor_chip
{
    struct mutex         lock;
    struct mtd_info      mtd;
    struct spinor_handle handle;
#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG
    struct spinor_notifier notifier;
    struct device *        spinor_debug_dev;
#endif
#endif
    u8 *nri_buf;
    u8 *cis_mapping_buffer;
    u8 *bdma_buf;
    u8  suspended;
#ifdef CONFIG_SGS_WRITE_PROTECT
    u8 *wpt_buf;
#endif
};

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG

static const char *help_msg =
    "--------------------------------------\n"
    "| spinor sysfs debug interface usage |\n"
    "--------------------------------------\n"
    "[show spinor debug info]:\n"
    "  cat <path>/debug\n"
    "[set spinor debug info options]:\n"
    "  echo 'help'       > <path>/debug # show this help\n"
    "  echo '[-]spec'    > <path>/debug # disable|enable show the specification of flash\n"
    "  echo '[-]reg'     > <path>/debug # disable|enable show status register\n";

int sgs_spinor_debug_message(struct sgs_spinor_chip *chip, u8 *buf, u32 size, u8 option)
{
    int             i;
    u8 *            str  = buf;
    u8 *            end  = buf + CONFIG_FLASH_ERR_MESG_SIZE;
    spinor_nri_t *  nri  = chip->handle.nri;
    spinor_info_t * info = &nri->spinor_info;
    flash_cmd_set_t cmd  = {0};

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
        str += scnprintf(str, end - str, "Clk set               %-10d Mhz\r\n", info->max_clk);
        str += scnprintf(str, end - str, "Page Size             0x%-8X Bytes\r\n", info->page_byte_cnt);
        str += scnprintf(str, end - str, "Sector Size           0x%-8X Bytes\r\n", info->sector_byte_cnt);
        str += scnprintf(str, end - str, "Block Size            0x%-8X Bytes\r\n", info->blk_bytes_cnt);
        str += scnprintf(str, end - str, "Total Size            0x%-8X Bytes\r\n", info->capacity);
        cmd = info->read_data;
        str += scnprintf(str, end - str, "Read cmd              cmd %02X + addr %d + dummy %d\r\n", cmd.command,
                         cmd.address_bytes, cmd.dummy);
        cmd = info->read_data;
        str += scnprintf(str, end - str, "program cmd           cmd %02X + addr %d + dummy %d\r\n", cmd.command,
                         cmd.address_bytes, cmd.dummy);

        str += scnprintf(str, end - str, "-------------------------------------------------- \r\n");
        str += scnprintf(str, end - str, "\r\n");
    }

    if (option & DEBUG_REG)
    {
        cmd.address_bytes = 0;
        cmd.address       = 0;
        cmd.dummy         = 0;
        cmd.data_bytes    = 1;
        cmd.value         = 0xff;

        str += scnprintf(str, end - str, "[Reg Status]\r\n");

        cmd.command = SPI_NOR_CMD_RDSR;
        str += scnprintf(str, end - str, "SR1: 0x%02X  ", mdrv_spinor_get_reg_status(&chip->handle, &cmd));
        cmd.command = SPI_NOR_CMD_RDSR2;
        str += scnprintf(str, end - str, "SR2: 0x%02X  ", mdrv_spinor_get_reg_status(&chip->handle, &cmd));
        cmd.command = SPI_NOR_CMD_RDSR3;
        str += scnprintf(str, end - str, "SR3: 0x%02X  ", mdrv_spinor_get_reg_status(&chip->handle, &cmd));
        str += scnprintf(str, end - str, "\r\n");
        str += scnprintf(str, end - str, "*******************************\r\n");

        cmd.command = SPI_NOR_CMD_RDSR;
        cmd.value   = SPI_NOR_BUSY;
        str += scnprintf(str, end - str, "OIP               %s\r\n",
                         mdrv_spinor_get_reg_status(&chip->handle, &cmd) ? "busy" : "idle");

        cmd.value = SPI_NOR_WEL;
        str += scnprintf(str, end - str, "WEL               %s\r\n",
                         mdrv_spinor_get_reg_status(&chip->handle, &cmd) ? "enable" : "disable");

        if (info->qe.need_qe)
        {
            cmd = info->qe.r_quad_enabled;
            str += scnprintf(str, end - str, "QE                %s\r\n",
                             mdrv_spinor_get_reg_status(&chip->handle, &cmd) ? "enable" : "disable");
        }
        else
        {
            str += scnprintf(str, end - str, "QE                %s\r\n", "don't need qe");
        }

        cmd = info->r_protect_status.block_status.blocks;
        str += scnprintf(str, end - str, "Prot block        0x%x\r\n", mdrv_spinor_get_reg_status(&chip->handle, &cmd));

        cmd = info->r_protect_status.block_status.complement;
        str += scnprintf(str, end - str, "Prot comp         0x%x\r\n", mdrv_spinor_get_reg_status(&chip->handle, &cmd));

        cmd = info->r_protect_status.block_status.topBottom;
        str += scnprintf(str, end - str, "Prot top          0x%x\r\n", mdrv_spinor_get_reg_status(&chip->handle, &cmd));

        str += scnprintf(str, end - str, "-------------------------------\r\n");
        str += scnprintf(str, end - str, "\r\n");
    }

    return (str - buf);
}

static int sgs_spinor_panic_handler(struct notifier_block *self, unsigned long event, void *data)
{
    struct spinor_notifier *notifier    = container_of(self, struct spinor_notifier, panic_nb);
    struct platform_device *pdev        = notifier->pdev;
    struct mtd_info *       mtd         = platform_get_drvdata(pdev);
    struct sgs_spinor_chip *spinor_chip = (struct sgs_spinor_chip *)mtd->priv;
    u8 *                    buf         = notifier->emsg_buf;

    flash_impl_long_print("[SPINOR] Kernel panic occurred!\r\n");
    sgs_spinor_debug_message(spinor_chip, buf, CONFIG_FLASH_ERR_MESG_SIZE, DEBUG_ALL);
    flash_impl_long_print(buf);

    return 0;
}

static int sgs_spinor_die_handler(struct notifier_block *self, unsigned long event, void *data)
{
    struct spinor_notifier *notifier    = container_of(self, struct spinor_notifier, die_nb);
    struct platform_device *pdev        = notifier->pdev;
    struct mtd_info *       mtd         = platform_get_drvdata(pdev);
    struct sgs_spinor_chip *spinor_chip = (struct sgs_spinor_chip *)mtd->priv;
    u8 *                    buf         = notifier->emsg_buf;

    flash_impl_long_print("[SPINOR] Kernel die occurred!\r\n");
    sgs_spinor_debug_message(spinor_chip, buf, CONFIG_FLASH_ERR_MESG_SIZE, DEBUG_ALL);
    flash_impl_long_print(buf);

    return 0;
}

static ssize_t sgs_spinor_debug_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    struct sgs_spinor_chip *chip     = dev_get_drvdata(dev);
    struct spinor_notifier *notifier = &chip->notifier;
    int                     enable   = 1;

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
    else
    {
        return -EINVAL;
    }
    return n;
}

static ssize_t sgs_spinor_debug_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    u32                     textlen  = 0;
    struct sgs_spinor_chip *chip     = dev_get_drvdata(dev);
    struct spinor_notifier *notifier = &chip->notifier;
    u8 *                    str      = notifier->emsg_buf;

    textlen = sgs_spinor_debug_message(chip, str, CONFIG_FLASH_ERR_MESG_SIZE, notifier->option);

    memcpy(buf, str, textlen);

    return textlen;
}

static DEVICE_ATTR(debug, 0644, sgs_spinor_debug_show, sgs_spinor_debug_store);
#endif
#endif

static void sgs_spinor_release_device(struct sgs_spinor_chip *spinor_chip)
{
    mutex_unlock(&spinor_chip->lock);
}

static int sgs_spinor_get_device(struct sgs_spinor_chip *spinor_chip)
{
    mutex_lock(&spinor_chip->lock);
    if (spinor_chip->suspended)
    {
        mutex_unlock(&spinor_chip->lock);
        return -EBUSY;
    }

    return 0;
}

static void sgs_spinor_reboot(struct mtd_info *mtd)
{
    struct sgs_spinor_chip *spinor_chip = (struct sgs_spinor_chip *)mtd->priv;

    mutex_lock(&spinor_chip->lock);
    spinor_chip->suspended = 1;
    mutex_unlock(&spinor_chip->lock);
}

/* Erase flash fully or part of it */
static int sgs_spinor_erase(struct mtd_info *mtd, struct erase_info *instr)
{
    struct sgs_spinor_chip *spinor_chip = (struct sgs_spinor_chip *)mtd->priv;
    uint64_t                addr_temp, len_temp;
    u8                      status       = 0;
    u32                     bytes_offset = 0;
    u32                     size         = 0;
    int                     ret          = 0;

    /* sanity checks */
    if (!instr->len)
    {
        return 0;
    }

    /* range and alignment check */
    if (instr->addr + instr->len > mtd->size)
    {
        return -EINVAL;
    }

    addr_temp = instr->addr;
    len_temp  = instr->len;
    if ((do_div(addr_temp, mtd->erasesize) != 0) || (do_div(len_temp, mtd->erasesize) != 0))
    {
        return -EINVAL;
    }

    ret = sgs_spinor_get_device(spinor_chip);
    if (ret)
    {
        return ret;
    }

    bytes_offset = instr->addr;
    size         = instr->len;

    status = mdrv_spinor_erase(&spinor_chip->handle, bytes_offset, size);

    if (ERR_SPINOR_DEVICE_FAILURE == status)
    {
        spi_nor_msg(KERN_ERR "[FLASH_ERR] erase fail\r\n");
        instr->state = MTD_ERASE_FAILED;
        sgs_spinor_release_device(spinor_chip);
        return -EIO;
    }

    if (ERR_SPINOR_INVALID == status)
    {
        instr->state = MTD_ERASE_FAILED;
        sgs_spinor_release_device(spinor_chip);
        return -EINVAL;
    }

    sgs_spinor_release_device(spinor_chip);

    instr->state = MTD_ERASE_DONE;
    mtd_erase_callback(instr);

    return 0;
}

/*
 * Read an address range from the flash chip.  The address range
 * may be any size provided it is within the physical boundaries.
 */
static int sgs_spinor_read(struct mtd_info *mtd, loff_t from, size_t len, size_t *retlen, u_char *buf)
{
    struct sgs_spinor_chip *spinor_chip = (struct sgs_spinor_chip *)mtd->priv;
    u8                      status      = 0;
    u8                      aligne_size = 0;
    u32                     aligne_addr = 0;
    u32                     read_size;
    int                     ret = 0;

    /* sanity checks */
    if (!len)
    {
        return 0;
    }
    if (from + len > spinor_chip->mtd.size)
    {
        return -EINVAL;
    }

    ret = sgs_spinor_get_device(spinor_chip);
    if (ret)
    {
        return ret;
    }

    *retlen = len;

#if !defined(CONFIG_FLASH_FIX_BDMA_ALIGN)
    aligne_size = from % CONFIG_FLASH_ADDR_ALIGN;
#endif

    if (aligne_size)
    {
        aligne_addr = from - aligne_size;
        len += aligne_size;
    }
    else
    {
        aligne_addr = from;
    }

    while (0 != len)
    {
        read_size = BLOCK_ERASE_SIZE;
        if (len < read_size)
        {
            read_size = len;
        }
        status = mdrv_spinor_read(&spinor_chip->handle, aligne_addr, spinor_chip->bdma_buf, read_size);
        if (ERR_SPINOR_SUCCESS != status)
        {
            *retlen = 0;
            sgs_spinor_release_device(spinor_chip);
            return (-EIO);
        }

        memcpy((void *)buf, (const void *)(spinor_chip->bdma_buf + aligne_size), (read_size - aligne_size));

        len -= read_size;
        buf = buf + read_size - aligne_size;
        aligne_addr += read_size;
        aligne_size = 0;
    }

    sgs_spinor_release_device(spinor_chip);
    return 0;
}

/*
 * Write an address range to the flash chip.  Data must be written in
 * FLASH_PAGESIZE chunks.  The address range may be any size provided
 * it is within the physical boundaries.
 */
static int sgs_spinor_write(struct mtd_info *mtd, loff_t to, size_t len, size_t *retlen, const u_char *buf)
{
    struct sgs_spinor_chip *spinor_chip = (struct sgs_spinor_chip *)mtd->priv;
    u32                     write_size  = 0;
    int                     ret         = 0;

    if (retlen)
    {
        *retlen = 0;
    }

    /* sanity checks */
    if (!len)
    {
        return 0;
    }
    if (to + len > spinor_chip->mtd.size)
    {
        return -EINVAL;
    }

    ret = sgs_spinor_get_device(spinor_chip);
    if (ret)
    {
        return ret;
    }

    *retlen = len; // if success,return the input length

    while (0 != len)
    {
        write_size = BLOCK_ERASE_SIZE;
        if (len < write_size)
        {
            write_size = len;
        }

        memcpy((void *)spinor_chip->bdma_buf, (const void *)(buf), write_size);
        if (ERR_SPINOR_SUCCESS != mdrv_spinor_program(&spinor_chip->handle, to, spinor_chip->bdma_buf, write_size))
        {
            *retlen = 0;
            sgs_spinor_release_device(spinor_chip);
            return (-EIO);
        }

        len -= write_size;
        buf += write_size;
        to += write_size;
    }

    sgs_spinor_release_device(spinor_chip);
    return 0;
}

/*
 * Write an address range to the flash chip.  Data must be written in
 * FLASH_PAGESIZE chunks.  The address range may be any size provided
 * it is within the physical boundaries.
 */
static int sgs_spinor_panic_write(struct mtd_info *mtd, loff_t to, size_t len, size_t *retlen, const u_char *buf)
{
    struct sgs_spinor_chip *spinor_chip = (struct sgs_spinor_chip *)mtd->priv;
    u32                     write_size  = 0;
    // int                     ret         = 0;

    if (retlen)
    {
        *retlen = 0;
    }

    /* sanity checks */
    if (!len)
    {
        return 0;
    }
    if (to + len > spinor_chip->mtd.size)
    {
        return -EINVAL;
    }

    while (1)
    {
        if (mutex_trylock(&spinor_chip->lock))
        {
            break;
        }
    }
    mdrv_spinor_set_polling_mode(&spinor_chip->handle, 1);
    mdrv_spinor_hw_wait_done(&spinor_chip->handle);
    spinor_chip->handle.ext_addr = 0xFF;

    *retlen = len; // if success,return the input length

    while (0 != len)
    {
        write_size = BLOCK_ERASE_SIZE;
        if (len < write_size)
        {
            write_size = len;
        }

        memcpy((void *)spinor_chip->bdma_buf, (const void *)(buf), write_size);
        if (ERR_SPINOR_SUCCESS != mdrv_spinor_program(&spinor_chip->handle, to, spinor_chip->bdma_buf, write_size))
        {
            *retlen = 0;
            sgs_spinor_release_device(spinor_chip);
            return (-EIO);
        }

        len -= write_size;
        buf += write_size;
        to += write_size;
    }

    if (spinor_chip->handle.ext_addr)
        mdrv_spinor_set_bank(&spinor_chip->handle, 0);

    sgs_spinor_release_device(spinor_chip);
    return 0;
}

#ifdef CONFIG_SGS_WRITE_PROTECT
static int sgs_spinor_str_split(char **arr, char *str, char *del, int num)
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

static int sgs_spinor_lock(struct mtd_info *mtd, loff_t ofs, uint64_t len)
{
    int                     ret;
    struct sgs_spinor_chip *spinor_chip = mtd->priv;

    mutex_lock(&spinor_chip->lock);

    ret = mdrv_spinor_lock(&spinor_chip->handle, mtd->part.offset + ofs, len - 1);

    mutex_unlock(&spinor_chip->lock);

    return ret;
}

static int sgs_spinor_unlock(struct mtd_info *mtd, loff_t ofs, uint64_t len)
{
    int                     ret;
    struct sgs_spinor_chip *spinor_chip = mtd->priv;

    mutex_lock(&spinor_chip->lock);

    ret = mdrv_spinor_unlock(&spinor_chip->handle, mtd->part.offset + ofs, len - 1);

    mutex_unlock(&spinor_chip->lock);

    return ret;
}

static int sgs_spinor_is_locked(struct mtd_info *mtd, loff_t ofs, uint64_t len)
{
    int                     ret;
    struct sgs_spinor_chip *spinor_chip = mtd->priv;

    mutex_lock(&spinor_chip->lock);

    ret = mdrv_spinor_is_locked(&spinor_chip->handle, mtd->part.offset + ofs, len - 1);

    mutex_unlock(&spinor_chip->lock);

    if (ret != 0)
    {
        return ret;
    }
    return 0;
}

static ssize_t sgs_spinor_get_protected(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    int                     lock_index;
    u8                      i;
    u8                      spinor_table_len        = 0;
    u16                     buff_len                = 0;
    u32                     st                      = 0;
    u32                     ed                      = 0;
    spinor_wp_table_t *     spinor_wp_table         = NULL;
    spinor_ext_protect_t *  spinor_ext_protect_info = NULL;
    u8                      tmp_data[128];
    struct kobject *        pkobj;
    struct device *         dev         = NULL;
    struct mtd_info *       mtd         = NULL;
    struct mtd_info *       master      = NULL;
    struct sgs_spinor_chip *spinor_chip = NULL;
    struct spinor_handle *  handle      = NULL;

    pkobj                   = kobj;
    dev                     = container_of(pkobj, struct device, kobj);
    mtd                     = dev_get_drvdata(dev);
    master                  = mtd_get_master(mtd);
    spinor_chip             = master->priv;
    handle                  = &spinor_chip->handle;
    spinor_ext_protect_info = &handle->nri->spinor_ext_profile.spinor_ext_protect;
    spinor_table_len        = handle->spinor_wp_tbl;
    spinor_wp_table         = handle->spinor_wp_table;

    if (spinor_ext_protect_info->protect_mode == SPINOR_NORMAL_MODE)
    {
        if ((!spinor_wp_table) || (!spinor_table_len))
        {
            return -EIO;
        }

        lock_index = mdrv_spinor_get_current_wp_area(handle, &st, &ed);

        memset(tmp_data, 0, 128);

        buff_len += scnprintf(tmp_data, sizeof(tmp_data) - buff_len,
                              "  BP    TB    CMP    SEC    start_addr    endaddr\r\n"
                              "-----------------------------------------------------\r\n");

        strncat(buf, tmp_data, 128);

        for (i = 0; i < spinor_table_len; i++)
        {
            memset(tmp_data, 0, 128);

            buff_len +=
                scnprintf(tmp_data, sizeof(tmp_data) - buff_len, "%s%02x    %x      %x      %x     %08x      %08x\r\n",
                          (i + 1 == lock_index) ? "* " : "  ", spinor_wp_table[i].BPs_enable,
                          spinor_wp_table[i].TB_enable, spinor_wp_table[i].CMP_enable, spinor_wp_table[i].SEC_enable,
                          spinor_wp_table[i].start_addr, spinor_wp_table[i].end_addr);

            strncat(buf, tmp_data, 128);
        }

        return buff_len;
    }
    if (spinor_ext_protect_info->protect_mode == SPINOR_WPS_MODE)
    {
        return scnprintf(
            buf, 4096,
            "[FLASH] This is write protect select (WPS) mode ! user can lock any blocks by this mode\r\n"
            "        thus the area (start address and length) must align to block size\r\n"
            "        specially, if the area contains first or end of block in the storage, the lock particle within "
            "them will be sector size\r\n"
            "[FLASH] flash sector size is 0x%x, flash block size is 0x%x\r\n"
            "[FLASH] if you wanna see current protected status, 'echo islocked [start] [len] > protect' to see lock "
            "status\r\n",
            handle->nri->spinor_info.blk_bytes_cnt, handle->nri->spinor_info.sector_byte_cnt);
    }

    return 0;
}

static ssize_t sgs_spinor_set_protect(struct kobject *kobj, struct kobj_attribute *attr, const char *buf, size_t count)
{
    u32                     ret      = 0;
    int                     buf_cnt  = 0;
    char                    del[]    = " ";
    char *                  argv[8]  = {NULL};
    u32                     st       = 0;
    u32                     len      = 0;
    u8                      func[20] = {0};
    struct kobject *        pkobj;
    struct device *         dev         = NULL;
    struct mtd_info *       mtd         = NULL;
    struct mtd_info *       master      = NULL;
    struct sgs_spinor_chip *spinor_chip = NULL;
    struct spinor_handle *  handle      = NULL;

    pkobj       = kobj;
    dev         = container_of(pkobj, struct device, kobj);
    mtd         = dev_get_drvdata(dev);
    master      = mtd_get_master(mtd);
    spinor_chip = master->priv;
    handle      = &spinor_chip->handle;

    buf_cnt = sgs_spinor_str_split(argv, (char *)buf, del, 3);

    if (buf_cnt != 3)
    {
        goto param_fail;
    }

    ret = kstrtou32(argv[1], 0, &st);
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

    if (!strncmp(func, "lock", 4))
    {
        ret = mdrv_spinor_lock(handle, st, len);
    }
    else if (!strncmp(func, "unlock", 6))
    {
        ret = mdrv_spinor_unlock(handle, st, len);
    }
    else if (!strncmp(func, "islocked", 8))
    {
        ret = mdrv_spinor_is_locked(handle, st, len);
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

static struct kobj_attribute flash_write_protect_attribute =
    __ATTR(protect, 0644, sgs_spinor_get_protected, sgs_spinor_set_protect);
#endif

static int sgs_spinor_probe(struct platform_device *pdev)
{
    int                     ret         = 0;
    u8 *                    name        = NULL;
    u32                     index       = 0;
    u32                     cs_select   = 0;
    struct sgs_spinor_chip *spinor_chip = NULL;
    flash_nor_info_t        st_flash_nor_info;
#ifdef CONFIG_SGS_WRITE_PROTECT
    struct mtd_info *child = NULL;
    struct mtd_info *next  = NULL;
#endif

    if (flash_impl_get_boot_storage() == FLASH_BOOT_STORAGE_NAND)
        return -ENODEV;

    do
    {
        if (CamofPropertyReadU32(pdev->dev.of_node, "cs-select", &cs_select))
        {
            break;
        }

        if (CamofPropertyReadU32(pdev->dev.of_node, "engine", &index))
        {
            break;
        }

        spinor_chip = (struct sgs_spinor_chip *)kzalloc(sizeof(struct sgs_spinor_chip), GFP_KERNEL);
        if (NULL == spinor_chip)
        {
            break;
        }

        spinor_chip->nri_buf = (u8 *)kzalloc(CIS_PAGE_SIZE, GFP_KERNEL);
        if (NULL == spinor_chip->nri_buf)
        {
            break;
        }

        spinor_chip->cis_mapping_buffer = (u8 *)kzalloc(CIS_PAGE_SIZE * CIS_MAPPING_CNT, GFP_KERNEL);
        if (NULL == spinor_chip->cis_mapping_buffer)
        {
            break;
        }

        name = (u8 *)kzalloc(8, GFP_KERNEL);
        if (NULL == name)
        {
            break;
        }

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG

        spinor_chip->notifier.emsg_buf = kzalloc(CONFIG_FLASH_ERR_MESG_SIZE, GFP_KERNEL);
        if (NULL == spinor_chip->notifier.emsg_buf)
        {
            break;
        }

        spinor_chip->notifier.pdev                   = pdev;
        spinor_chip->notifier.panic_nb.notifier_call = sgs_spinor_panic_handler;
        spinor_chip->notifier.panic_nb.priority      = 0;
        spinor_chip->notifier.die_nb.notifier_call   = sgs_spinor_die_handler;
        spinor_chip->notifier.die_nb.priority        = 0;

        printk("[FLASH] Debug message buffer: 0x%px!\r\n", spinor_chip->notifier.emsg_buf);

        atomic_notifier_chain_register(&panic_notifier_list, &spinor_chip->notifier.panic_nb);
        register_die_notifier(&spinor_chip->notifier.die_nb);
#endif
#endif

        if (FSP_QSPI_SUCCESSFUL != drv_fsp_qspi_register(index))
        {
            printk("[FLASH] register fsp-qspi fail!\r\n");
            break;
        }

        drv_fsp_qspi_init(index);

        spinor_chip->handle.nri           = (spinor_nri_t *)spinor_chip->nri_buf;
        spinor_chip->handle.msg.cs_select = cs_select;
        spinor_chip->handle.ctrl_id       = spiflash_get_master(index);

        mdrv_spinor_setup_by_default(&spinor_chip->handle);

        if (ERR_SPINOR_SUCCESS != mdrv_spinor_reset(&spinor_chip->handle))
        {
            printk("[FLASH] reset fail\r\n");
            break;
        }

        sgs_cis_init(spinor_chip->cis_mapping_buffer, CIS_MAPPING_CNT, NULL, 0, 1);

        if (!sgs_cis_get_nri(&spinor_chip->handle)
            && (flash_impl_get_boot_storage() != FLASH_BOOT_STORAGE_NOR
                || !mdrv_spinor_generic_nri(&spinor_chip->handle)))
        {
            printk("[FLASH] No sni!\r\n");
            break;
        }

        if (mdrv_spinor_hardware_init(&spinor_chip->handle))
        {
            spi_nor_msg("[sgs_spinor_probe] flash init failed!\n");
            break;
        }

        mdrv_spinor_info(&spinor_chip->handle, &st_flash_nor_info);

        spinor_chip->bdma_buf = (u8 *)kzalloc(BLOCK_ERASE_SIZE, GFP_KERNEL);
        if (NULL == spinor_chip->bdma_buf)
        {
            break;
        }

        mutex_init(&spinor_chip->lock);

#ifdef CONFIG_SGS_WRITE_PROTECT
        if (spinor_chip->handle.nri->spinor_ext_profile.spinor_ext_protect.protect_mode == 0)
        {
            spinor_chip->wpt_buf = (u8 *)kzalloc(SPI_FLASH_MAX_WP_TBL * sizeof(spinor_wp_table_t), GFP_KERNEL);
            if (NULL == spinor_chip->wpt_buf)
            {
                break;
            }

            memset(spinor_chip->wpt_buf, 0, SPI_FLASH_MAX_WP_TBL * sizeof(spinor_wp_table_t));

            sgs_spinor_get_protect_table(&spinor_chip->handle, spinor_chip->wpt_buf);
        }
#endif

        strncpy((char *)name, "nor0", 8);
        name[3]                       = '0' + (index << 1) + cs_select;
        spinor_chip->mtd.name         = name;
        spinor_chip->mtd.priv         = spinor_chip;
        spinor_chip->mtd.type         = MTD_NORFLASH;
        spinor_chip->mtd.writesize    = 1;
        spinor_chip->mtd.writebufsize = spinor_chip->mtd.writesize;
        spinor_chip->mtd.flags        = MTD_CAP_NORFLASH;
        spinor_chip->mtd.size         = nor_bank_size(st_flash_nor_info.capacity, &spinor_chip->handle,
                                                      mdrv_spinor_set_bank, mdrv_spinor_get_bank);
        spinor_chip->mtd._erase       = sgs_spinor_erase;
        spinor_chip->mtd._read        = sgs_spinor_read;
        spinor_chip->mtd._write       = sgs_spinor_write;
        spinor_chip->mtd._panic_write = sgs_spinor_panic_write;
        spinor_chip->mtd._reboot      = sgs_spinor_reboot;
        nor_bank_init(&spinor_chip->mtd);
        spinor_chip->mtd.erasesize    = mdrv_spinor_erase_size(&spinor_chip->handle);
#ifdef CONFIG_SGS_WRITE_PROTECT
        spinor_chip->mtd._lock      = sgs_spinor_lock;
        spinor_chip->mtd._unlock    = sgs_spinor_unlock;
        spinor_chip->mtd._is_locked = sgs_spinor_is_locked;
#endif
        spi_nor_msg(KERN_DEBUG
                    "mtd .name = %s, .size = 0x%.8x (%uMiB)\n"
                    " .erasesize = 0x%.8x .numeraseregions = %d\n",
                    spinor_chip->mtd.name, (unsigned int)spinor_chip->mtd.size,
                    (unsigned int)spinor_chip->mtd.size / (1024 * 1024), (unsigned int)spinor_chip->mtd.erasesize,
                    spinor_chip->mtd.numeraseregions);

        platform_set_drvdata(pdev, &spinor_chip->mtd);

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG
        if (!spinor_chip->spinor_debug_dev)
        {
            spinor_chip->spinor_debug_dev =
                device_create(msys_get_sysfs_class(), NULL, MKDEV(0, 0), spinor_chip, spinor_chip->mtd.name);
            if (IS_ERR(spinor_chip->spinor_debug_dev))
            {
                CamOsPrintf("[%s] fail to create debug dev\n", __func__);
            }
            else
            {
                device_create_file(spinor_chip->spinor_debug_dev, &dev_attr_debug);
            }
        }
#endif
#endif

        ret = mtd_split_layout_register(&spinor_chip->mtd);
        if (ret == -EBUSY)
            return ret;
        if (ret < 0)
            printk(KERN_WARNING "split NOR layout not registered (%d), taking the command line's partitions\n", ret);
        if (ret)
            ret = mtd_device_register(&spinor_chip->mtd, NULL, 0);

#ifdef CONFIG_SGS_WRITE_PROTECT
        list_for_each_entry_safe(child, next, &spinor_chip->mtd.partitions, part.node)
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

    if (spinor_chip && spinor_chip->cis_mapping_buffer)
    {
        sgs_cis_deinit();
        kfree((void *)spinor_chip->cis_mapping_buffer);
    }

    if (spinor_chip && spinor_chip->bdma_buf)
    {
        kfree((void *)spinor_chip->bdma_buf);
    }

    if (spinor_chip && spinor_chip->nri_buf)
    {
        kfree((void *)spinor_chip->nri_buf);
    }

    if (spinor_chip)
    {
        kfree((void *)spinor_chip);
    }

    if (name)
    {
        kfree((void *)name);
    }

    return -ENOMEM;
}

static int sgs_spinor_remove(struct platform_device *pdev)
{
    struct mtd_info *       mtd;
    struct sgs_spinor_chip *spinor_chip;

    mtd         = platform_get_drvdata(pdev);
    spinor_chip = (struct sgs_spinor_chip *)mtd->priv;

    sgs_cis_deinit();

    if (spinor_chip && spinor_chip->cis_mapping_buffer)
    {
        kfree((void *)spinor_chip->cis_mapping_buffer);
    }

    if (spinor_chip && spinor_chip->bdma_buf)
    {
        kfree((void *)spinor_chip->bdma_buf);
    }

    if (spinor_chip && spinor_chip->nri_buf)
    {
        kfree((void *)spinor_chip->nri_buf);
    }

    if (spinor_chip)
    {
        kfree((void *)spinor_chip);
    }

    platform_set_drvdata(pdev, NULL);

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FLASH_DEBUG
    if (spinor_chip->notifier.emsg_buf)
    {
        kfree(spinor_chip->notifier.emsg_buf);
    }
    atomic_notifier_chain_unregister(&panic_notifier_list, &spinor_chip->notifier.panic_nb);
    unregister_die_notifier(&spinor_chip->notifier.die_nb);
#endif
#endif

    return 0;
}

static void sgs_spinor_shutdown(struct platform_device *pdev)
{
    struct mtd_info *       mtd;
    struct sgs_spinor_chip *spinor_chip;

    mtd         = platform_get_drvdata(pdev);
    spinor_chip = (struct sgs_spinor_chip *)mtd->priv;

    if (sgs_spinor_get_device(spinor_chip))
    {
        spi_nor_msg(KERN_ERR "[FLASH_ERR] get device fail!\r\n");
        return;
    }

    if (mdrv_spinor_check_busy(&spinor_chip->handle))
    {
        spi_nor_msg(KERN_ERR "[FLASH_ERR] flash in busy shotdown!\r\n");
    }

    sgs_spinor_release_device(spinor_chip);
}

static int sgs_spinor_suspend(struct device *dev)
{
    struct sgs_spinor_chip *spinor_chip;
    struct mtd_info *       mtd;

    mtd         = dev_get_drvdata(dev);
    spinor_chip = (struct sgs_spinor_chip *)mtd->priv;

    if (drv_fsp_qspi_suspend(spinor_chip->handle.ctrl_id))
    {
        spi_nor_msg(KERN_ERR "[FLASH_ERR] fsp qspi suspend fail!\r\n");
    }

    spi_nor_msg("%s:%d enter \n", __func__, __LINE__);

    return 0;
}

static int sgs_spinor_resume(struct device *dev)
{
    struct sgs_spinor_chip *spinor_chip;
    struct mtd_info *       mtd;

    mtd         = dev_get_drvdata(dev);
    spinor_chip = (struct sgs_spinor_chip *)mtd->priv;

    if (ERR_SPINOR_SUCCESS != mdrv_spinor_reset(&spinor_chip->handle))
    {
        printk("[FLASH] reset fail\r\n");
        return -EIO;
    }

    if (mdrv_spinor_hardware_init(&spinor_chip->handle))
    {
        spi_nor_msg("[sgs_spinor_resume] flash init failed!\n");
        return -EIO;
    }

    return 0;
}

static const struct of_device_id sgs_spinor_of_device_ids[] = {
    {.compatible = "sgs-norflash"},
    {},
};

static const struct dev_pm_ops sgs_norflash_pm_ops = {
    .resume  = sgs_spinor_resume,
    .suspend = sgs_spinor_suspend,
};

static struct platform_driver sgs_norflash_driver = {
    .probe    = sgs_spinor_probe,
    .remove   = sgs_spinor_remove,
    .shutdown = sgs_spinor_shutdown,
    .driver =
        {
            .name           = "sgs-norflash",
            .suppress_bind_attrs = true,
            .owner          = THIS_MODULE,
            .of_match_table = sgs_spinor_of_device_ids,
            .pm             = &sgs_norflash_pm_ops,
        },
};

module_platform_driver(sgs_norflash_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Tao.Zhou");
MODULE_DESCRIPTION("MTD Sgs driver for spi flash chips");
