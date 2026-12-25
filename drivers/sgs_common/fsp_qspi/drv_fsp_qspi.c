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
#include <spi_flash_controller.h>
#include <drv_fsp_qspi.h>
#include <hal_fsp_qspi.h>

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FSP_QSPI_DEBUG

#define CONFIG_RECORD_MAX_CNT CONFIG_SGS_FSP_QSPI_RECORD_MAX

struct transfer_record
{
    u8                      command;
    u8                      cs_select;
    u8                      bdma_en;
    struct spiflash_msg_cmd cmd;
    u8                      data[4];
    u32                     data_size;
};

struct record_ring
{
    struct transfer_record *buffer;
    size_t                  head;
    size_t                  size;
};

struct fsp_qspi_notifier
{
    u8                       inited;
    u8 *                     emsg_buf;
    u8                       option;
    struct notifier_block    panic_nb;
    struct notifier_block    die_nb;
    struct fsp_qspi_control *control;
    struct device *          fsp_qspi_dev;
    struct record_ring       record_ring;
    u32                      record_cnt;
};

enum fsp_qspi_debug_label
{
    DEBUG_REG      = 0x01,
    DEBUG_PIN_MODE = 0x02,
    DEBUG_PAD_DRV  = 0x04,
    DEBUG_RECORD   = 0x08,
    DEBUG_SETTING  = 0x10,
    DEBUG_HELP     = 0x80,
    DEBUG_ALL      = 0x7F
};

#endif
#endif

struct fsp_qspi_control
{
    u8                      bdma_en;
    struct fsp_qspi_hal     hal;
    struct spiflash_control ctrl;
    struct fsp_qspi_bus     bus_info;
#ifdef __KERNEL__
#ifdef CONFIG_SGS_FSP_QSPI_DEBUG
    struct device *          fsp_qspi_debug_dev;
    struct fsp_qspi_notifier notifier;
#endif
#endif
    CamOsTsem_t  bdma_sem;
    CamOsTsem_t  fsp_qspi_sem;
    CamOsMutex_t lock;
};

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FSP_QSPI_DEBUG

static const char *help_msg =
    "----------------------------------------\n"
    "| fsp_qspi sysfs debug interface usage |\n"
    "----------------------------------------\n"
    "[show fsp_qspi debug info]:\n"
    "  cat <path>/debug\n"
    "[set fsp_qspi debug info options]:\n"
    "  echo 'help'       > <path>/debug # show this help\n"
    "  echo '[-]record'  > <path>/debug # disable|enable show transfer record\n"
    "  echo '[-]setting' > <path>/debug # disable|enable show setting of qspi\n"
    "  echo '[-]mode'    > <path>/debug # disable|enable show IO0-IO3 input or output mode\n"
    "  echo '[-]driving' > <path>/debug # disable|enable show pad driving\n"
    "  echo '[-]reg'     > <path>/debug # disable|enable show raw register value\n";

void sgs_fsp_qspi_record(struct fsp_qspi_notifier *notifier, struct spiflash_msg *msg, u8 overwrite)
{
    u32                     copy_size;
    struct transfer_record *new_record;

    if (!overwrite)
    {
        if (notifier->record_ring.head == notifier->record_ring.size)
        {
            notifier->record_ring.head = 0;
        }
        new_record = notifier->record_ring.buffer + notifier->record_ring.head + 1;
        notifier->record_cnt++;
        if (notifier->record_cnt >= notifier->record_ring.size)
        {
            notifier->record_cnt = notifier->record_ring.size;
        }
        notifier->record_ring.head++;
        if (notifier->record_ring.head >= notifier->record_ring.size)
        {
            notifier->record_ring.head = 0;
        }
    }

    new_record            = notifier->record_ring.buffer + notifier->record_ring.head;
    new_record->command   = msg->command;
    new_record->cmd       = msg->cmd;
    new_record->data_size = msg->size;
    new_record->bdma_en   = msg->bdma_en;
    new_record->cs_select = msg->cs_select;
    memset(new_record->data, 0, sizeof(new_record->data));
    if (msg->buffer)
    {
        copy_size = msg->size > sizeof(new_record->data) ? sizeof(new_record->data) : msg->size;
        memcpy(new_record->data, msg->buffer, copy_size);
    }
}

int sgs_fsp_qspi_debug_message(struct fsp_qspi_control *control, u8 *buf, u32 size, u8 option)
{
    struct transfer_record *record;
    struct record_ring *    record_ring;
    u32                     count = 0;
    u32                     fill  = 0;
    int                     i;

    u32 *base = NULL;
    memset(buf, 0, size);
    if (option == 0 || option & DEBUG_HELP)
    {
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE, help_msg);
    }

    if (option & DEBUG_SETTING)
    {
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "[%s]\r\n", "Setting");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "****************************\r\n");
#ifdef CONFIG_SGS_FSP_QSPI_HWCS
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-16s%s\r\n", "cs mode", "hardware cs");
#else
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-16s%s\r\n", "cs mode", "software cs");
#endif
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-16s%s\r\n", "fsp interrupt",
                         control->hal.fsp_interrupt_en ? "enable" : "disable");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-16s%s\r\n", "bdma interrupt",
                         control->hal.bdma_interrupt_en ? "enable" : "disable");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-16s%s\r\n", "cs timeout",
                         control->hal.cs_timeout_en ? "enable" : "disable");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-16s0x%04x\r\n", "timeout value",
                         control->hal.cs_timeout_value);
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "----------------------------\r\n");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "\r\n");
    }

    if (option & DEBUG_PAD_DRV)
    {
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "[%s]\r\n", "PAD driving");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%4s%4s%4s%4s%4s%4s\r\n", "CK", "CZ", "DI",
                         "DO", "HLD", "WP");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "****************************\r\n");
        fill +=
            snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%4d", hal_fsp_qspi_get_ck_drv(&control->hal));
        fill +=
            snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%4d", hal_fsp_qspi_get_cz_drv(&control->hal));
        fill +=
            snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%4d", hal_fsp_qspi_get_di_drv(&control->hal));
        fill +=
            snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%4d", hal_fsp_qspi_get_do_drv(&control->hal));
        fill +=
            snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%4d", hal_fsp_qspi_get_hld_drv(&control->hal));
        fill +=
            snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%4d", hal_fsp_qspi_get_wpz_drv(&control->hal));
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "\r\n");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "----------------------------\r\n");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "\r\n");
    }

    if (option & DEBUG_PIN_MODE)
    {
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "[%s]\r\n", "INPUT/OUTPUT mode");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%6s%6s%6s%6s\r\n", "DI", "DO", "HLD", "WP");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "****************************\r\n");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%6s",
                         hal_fsp_qspi_get_di_mode(&control->hal) ? "in" : "out");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%6s",
                         hal_fsp_qspi_get_do_mode(&control->hal) ? "in" : "out");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%6s",
                         hal_fsp_qspi_get_hld_mode(&control->hal) ? "in" : "out");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%6s",
                         hal_fsp_qspi_get_wpn_mode(&control->hal) ? "in" : "out");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "\r\n");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "----------------------------\r\n");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "\r\n");
    }

    if (option & DEBUG_REG)
    {
        base = (u32 *)control->hal.fsp_base;
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "[%#lx] %s\r\n",
                         ((unsigned long)base & 0xFFFFFF) >> 9, "FSP");
        for (i = 0; i < 128; i++)
        {
            if ((i == 0) || ((i % 8) == 0))
            {
                fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%02x:", i);
            }

            fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, " 0x%04x", *(base + i));

            if (((i + 1) % 8) == 0)
            {
                fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "\r\n");
            }
        }

        base = (u32 *)control->hal.qspi_base;
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "[%#lx] %s\r\n",
                         ((unsigned long)base & 0xFFFFFF) >> 9, "QSPI");
        for (i = 0; i < 128; i++)
        {
            if ((i == 0) || ((i % 8) == 0))
            {
                fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%02x:", i);
            }

            fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, " 0x%04x", *(base + i));

            if (((i + 1) % 8) == 0)
            {
                fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "\r\n");
            }
        }

        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "\r\n");
    }

    if (option & DEBUG_RECORD)
    {
        record_ring = &control->notifier.record_ring;
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "[%s]\r\n", "Transfer Record");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-4s%-5s%-10s%-6s%-12s%-7s%-12s%-16s\r\n",
                         "id", "cs", "command", " cmd", "address", "dummy", " data", "  size");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill,
                         "****************************************************************\r\n");
        for (count = 0; count < control->notifier.record_cnt; count++)
        {
            record = &record_ring->buffer[(record_ring->head + record_ring->size - count) % record_ring->size];
            fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-4d", count);
            fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, " %-4d", record->cs_select);
            switch (record->command)
            {
                case SPIFLASH_COMMAND_WRITE_STATUS:
                    fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-10s", "WSTATUS");
                    break;
                case SPIFLASH_COMMAND_READ_STATUS:
                    fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-10s", "RSTATUS");
                    break;
                case SPIFLASH_COMMAND_CHECK_STATUS:
                    fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-10s", "CSTATUS");
                    break;
                case SPIFLASH_COMMAND_PROGRAM:
                    fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-10s", "PROGRAM");
                    break;
#if defined(CONFIG_SGS_FSP_QSPI_SZDEC_SUPPORT)
                case SPIFLASH_COMMAND_READ_TO_SZDEC:
                    fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-15s", "READ_TO_SZDEC");
                    break;
#endif
                case SPIFLASH_COMMAND_READ:
                    fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-10s", "READ");
                    break;
                default:
                    fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-10s", "UNKNOW");
            }

            fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, " %02X   ", record->cmd.cmd);

            if (record->cmd.addr_bytes)
            {
                fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "0x%0*X%*s",
                                 record->cmd.addr_bytes * 2, record->cmd.address, 10 - record->cmd.addr_bytes * 2, "");
            }
            else
            {
                fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-12s", "NA");
            }

            fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "0x%02X   ", record->cmd.dummy);

            if (record->data_size == 0)
            {
                fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "%-12s", " NA");
            }
            else
            {
                for (i = 0; i < record->data_size && i < 4; i++)
                {
                    fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, " %02X", record->data[i]);
                }
                for (; i < 4; i++)
                {
                    fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "   ");
                }
            }

            fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "  0x%-8X   ", record->data_size);
            fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "\r\n");
        }

        fill +=
            snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "Total: %d\r\n", control->notifier.record_cnt);
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill,
                         "----------------------------------------------------------------\r\n");
        fill += snprintf(buf + fill, CONFIG_FSP_QSPI_ERR_MESG_SIZE - fill, "\r\n");
    }

    return fill;
}

static int sgs_fsp_qspi_die_handler(struct notifier_block *self, unsigned long event, void *data)
{
    u32                       textlen  = 0;
    struct fsp_qspi_notifier *notifier = container_of(self, struct fsp_qspi_notifier, panic_nb);
    struct fsp_qspi_control * control  = notifier->control;
    u8 *                      buf      = notifier->emsg_buf;

    fsp_qspi_impl_long_print("[FSP_QSPI] Kernel panic occurred!\r\n");
    textlen = sgs_fsp_qspi_debug_message(control, buf, CONFIG_FSP_QSPI_ERR_MESG_SIZE, DEBUG_ALL);

    fsp_qspi_impl_long_print(buf);

    return 0;
}

static int sgs_fsp_qspi_panic_handler(struct notifier_block *self, unsigned long event, void *data)
{
    sgs_fsp_qspi_die_handler(self, event, data);
    return 0;
}

static ssize_t sgs_fsp_qspi_debug_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    struct fsp_qspi_notifier *notifier = dev_get_drvdata(dev);
    int                       enable   = 1;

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
    else if (!strncmp("mode", buf, strlen("mode")))
    {
        if (enable)
        {
            notifier->option |= DEBUG_PIN_MODE;
        }
        else
        {
            notifier->option &= ~DEBUG_PIN_MODE;
        }
    }
    else if (!strncmp("driving", buf, strlen("driving")))
    {
        if (enable)
        {
            notifier->option |= DEBUG_PAD_DRV;
        }
        else
        {
            notifier->option &= ~DEBUG_PAD_DRV;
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
    else if (!strncmp("record", buf, strlen("record")))
    {
        if (enable)
        {
            notifier->option |= DEBUG_RECORD;
        }
        else
        {
            notifier->option &= ~DEBUG_RECORD;
        }
    }
    else if (!strncmp("setting", buf, strlen("setting")))
    {
        if (enable)
        {
            notifier->option |= DEBUG_SETTING;
        }
        else
        {
            notifier->option &= ~DEBUG_SETTING;
        }
    }
    else
    {
        return -EINVAL;
    }
    return n;
}

static ssize_t sgs_fsp_qspi_debug_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    u32                       textlen  = 0;
    struct fsp_qspi_notifier *notifier = dev_get_drvdata(dev);
    struct fsp_qspi_control * control  = notifier->control;

    u8 *str = notifier->emsg_buf;

    textlen = sgs_fsp_qspi_debug_message(control, str, CONFIG_FSP_QSPI_ERR_MESG_SIZE, notifier->option);

    memcpy(buf, str, textlen);

    return textlen;
}

static DEVICE_ATTR(debug, 0644, sgs_fsp_qspi_debug_show, sgs_fsp_qspi_debug_store);
#endif
#endif

#if defined(CAM_OS_LINUX_KERNEL)
irqreturn_t sgs_fsp_qspi_interrupt(u32 irq, void *dev_id)
{
    struct fsp_qspi_control *master = dev_id;
    u8                       done   = hal_fsp_qspi_is_done(&master->hal);

    if (done)
    {
        hal_fsp_qspi_clear_interrupt(&master->hal);
        CamOsTsemUp(&master->fsp_qspi_sem);
    }

    return IRQ_HANDLED;
}
#elif defined(CAM_OS_RTK)
void sgs_fsp_qspi_interrupt(u32 irq, void *dev_id)
{
    struct fsp_qspi_control *master = dev_id;
    u8                       done   = hal_fsp_qspi_is_done(&master->hal);

    if (done)
    {
        hal_fsp_qspi_clear_interrupt(&master->hal);
        CamOsTsemUp(&master->fsp_qspi_sem);
    }
}
#endif

static void drv_fsp_qspi_hw_wait_done(struct spiflash_control *ctrl)
{
    struct fsp_qspi_control *master = (struct fsp_qspi_control *)ctrl->priv;

    hal_fsp_qspi_hw_wait_done(&master->hal);
}

static s32 drv_fsp_qspi_wait_done(struct fsp_qspi_hal *fsp_qspi, u32 timeout)
{
    struct fsp_qspi_control *master = FSP_QSPI_IMPL_CONTAINER_OF(fsp_qspi, struct fsp_qspi_control, hal);

    if (CAM_OS_TIMEOUT == CamOsTsemTimedDown(&master->fsp_qspi_sem, timeout))
        return -1;

    return 0;
}

static s32 drv_fsp_qspi_wait_bdma_done(struct fsp_qspi_hal *fsp_qspi)
{
    struct fsp_qspi_control *master = FSP_QSPI_IMPL_CONTAINER_OF(fsp_qspi, struct fsp_qspi_control, hal);

    if (CAM_OS_TIMEOUT == CamOsTsemTimedDown(&master->bdma_sem, 5000))
    {
        return -1;
    }

    return 0;
}

static void drv_fsp_qspi_bdma_callback(void *data)
{
    struct fsp_qspi_hal *    fsp_qspi = (struct fsp_qspi_hal *)data;
    struct fsp_qspi_control *master   = FSP_QSPI_IMPL_CONTAINER_OF(fsp_qspi, struct fsp_qspi_control, hal);

    CamOsTsemUp(&master->bdma_sem);
}

static void drv_fsp_qspi_set_rate(struct fsp_qspi_hal *hal, u32 rate, u8 spi_pll_en)
{
    struct fsp_qspi_control *master = FSP_QSPI_IMPL_CONTAINER_OF(hal, struct fsp_qspi_control, hal);

    fsp_qspi_impl_set_rate(&master->bus_info, rate, spi_pll_en);
}

#if defined(CONFIG_SGS_FSP_QSPI_SZDEC_SUPPORT)
static u32 drv_fsp_qspi_read_data_to_szdec(struct spiflash_control *ctrl, struct spiflash_msg *msg)
{
    u32                      read_size = 0;
    struct fsp_qspi_control *master    = (struct fsp_qspi_control *)ctrl->priv;

    if (!master->bdma_en || !msg->bdma_en)
    {
        return 0;
    }

    hal_fsp_qspi_pull_cs(&master->hal, 0);

    read_size =
        hal_fsp_qspi_bdma_read_to_xzdec(&master->hal, (struct fsp_qspi_command *)&msg->cmd, msg->buffer, msg->size);

    hal_fsp_qspi_pull_cs(&master->hal, 1);

    return read_size;
}
#endif

static u32 sgs_fsp_qspi_read_data(struct spiflash_control *ctrl, struct spiflash_msg *msg)
{
    u32                      read_size        = 0;
    u32                      read_start       = msg->cmd.address;
    u32                      read_left        = msg->size;
    struct fsp_qspi_control *master           = (struct fsp_qspi_control *)ctrl->priv;
    u32                      cs_timeout_value = master->hal.cs_timeout_value;
    u32                      cs_timeout_en    = master->hal.cs_timeout_en;

    hal_fsp_qspi_pull_cs(&master->hal, 0);

    if (!master->bdma_en || !msg->bdma_en)
    {
        hal_fsp_qspi_write(&master->hal, (struct fsp_qspi_command *)&msg->cmd, NULL, 0);
    }

    do
    {
        if (master->bdma_en && msg->bdma_en)
        {
            if (cs_timeout_en)
            {
                hal_fsp_qspi_set_timeout(&master->hal, 0, 0);
            }
            read_size =
                hal_fsp_qspi_bdma_read(&master->hal, (struct fsp_qspi_command *)&msg->cmd, msg->buffer, read_left);
            if (cs_timeout_en)
            {
                hal_fsp_qspi_set_timeout(&master->hal, 1, cs_timeout_value);
            }
        }
        else
        {
            read_size = hal_fsp_qspi_read(&master->hal, (struct fsp_qspi_command *)&msg->cmd, msg->buffer, read_left);
        }

        if (!read_size)
        {
            break;
        }

        msg->buffer += read_size;
        msg->cmd.address += read_size;
        read_left -= read_size;
    } while (read_left);

    msg->cmd.address = read_start;

    hal_fsp_qspi_pull_cs(&master->hal, 1);

    return (msg->size - read_left);
}

#if defined(CONFIG_SGS_FSP_QSPI_PROGRAM_SUPPORT)
static u32 drv_fsp_qspi_program_data(struct spiflash_control *ctrl, struct spiflash_msg *msg)
{
    u32                      write_size       = 0;
    u32                      write_start      = msg->cmd.address;
    u32                      write_left       = msg->size;
    struct fsp_qspi_control *master           = (struct fsp_qspi_control *)ctrl->priv;
    u32                      cs_timeout_value = master->hal.cs_timeout_value;
    u32                      cs_timeout_en    = master->hal.cs_timeout_en;

    hal_fsp_qspi_pull_cs(&master->hal, 0);

#ifndef CONFIG_SGS_FSP_QSPI_HWCS
    hal_fsp_qspi_write(&master->hal, (struct fsp_qspi_command *)&msg->cmd, NULL, 0);
#endif /* ifndef CONFIG_SGS_FSP_QSPI_HWCS */

    do
    {
        if (master->bdma_en && msg->bdma_en)
        {
            if (cs_timeout_en)
            {
                hal_fsp_qspi_set_timeout(&master->hal, 0, 0);
            }
            write_size =
                hal_fsp_qspi_bdma_write(&master->hal, (struct fsp_qspi_command *)&msg->cmd, msg->buffer, write_left);
            if (cs_timeout_en)
            {
                hal_fsp_qspi_set_timeout(&master->hal, 1, cs_timeout_value);
            }
        }
        else
        {
            write_size =
                hal_fsp_qspi_write(&master->hal, (struct fsp_qspi_command *)&msg->cmd, msg->buffer, write_left);
        }

        if (!write_size)
        {
            break;
        }

        msg->buffer += write_size;
        msg->cmd.address += write_size;
        write_left -= write_size;
    } while (write_left);

    msg->cmd.address = write_start;

    hal_fsp_qspi_pull_cs(&master->hal, 1);

    return (msg->size - write_left);
}
#endif

static s8 drv_fsp_qspi_transfer(struct spiflash_control *ctrl, struct spiflash_msg *msg)
{
    u8                       ret    = 0;
    struct fsp_qspi_control *master = (struct fsp_qspi_control *)ctrl->priv;

    master->hal.polling_en = msg->polling_mode;

    if (master->hal.polling_en)
    {
        while (1)
        {
            if (CamOsMutexTryLock(&master->lock))
            {
                break;
            }
        }
    }
    else
    {
        CamOsMutexLock(&master->lock);
    }

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FSP_QSPI_DEBUG
    sgs_fsp_qspi_record(&master->notifier, msg, 0);
#endif
#endif

    hal_fsp_qspi_chip_select(&master->hal, msg->cs_select, msg->cmd.cmd);

    switch (msg->command)
    {
        case SPIFLASH_COMMAND_WRITE_STATUS:
            hal_fsp_qspi_pull_cs(&master->hal, 0);

            if (msg->size
                != hal_fsp_qspi_write(&master->hal, (struct fsp_qspi_command *)&msg->cmd, msg->buffer, msg->size))
            {
                ret = -1;
            }

            hal_fsp_qspi_pull_cs(&master->hal, 1);
            break;
        case SPIFLASH_COMMAND_READ_STATUS:
            hal_fsp_qspi_pull_cs(&master->hal, 0);

            if (msg->size
                != hal_fsp_qspi_read(&master->hal, (struct fsp_qspi_command *)&msg->cmd, msg->buffer, msg->size))
            {
                ret = -1;
            }

            hal_fsp_qspi_pull_cs(&master->hal, 1);
            break;
#if defined(CONFIG_SGS_FSP_QSPI_PROGRAM_SUPPORT)
        case SPIFLASH_COMMAND_PROGRAM:
            if (msg->size != drv_fsp_qspi_program_data(ctrl, msg))
            {
                ret = -1;
            }
            break;
#endif
#if defined(CONFIG_SGS_FSP_QSPI_SZDEC_SUPPORT)
        case SPIFLASH_COMMAND_READ_TO_SZDEC:
            if (msg->size != drv_fsp_qspi_read_data_to_szdec(ctrl, msg))
            {
                ret = -1;
            }
            break;
#endif
        case SPIFLASH_COMMAND_READ:

            if (msg->size != sgs_fsp_qspi_read_data(ctrl, msg))
            {
                ret = -1;
            }
            break;
        case SPIFLASH_COMMAND_CHECK_STATUS:

            if (hal_fsp_qspi_check_status(&master->hal, (struct fsp_qspi_command *)&msg->cmd, msg->buffer, msg->size,
                                          msg->timeout))
            {
                ret = -1;
            }
            break;
        default:
            FSP_QSPI_IMPL_LOG_ERR("no support spiflash command!!!\n");
            ret = -1;
    }

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FSP_QSPI_DEBUG
    sgs_fsp_qspi_record(&master->notifier, msg, 1);
#endif
#endif

    CamOsMutexUnlock(&master->lock);
    return ret;
}

static s8 drv_fsp_qspi_setup(struct spiflash_control *ctrl, struct spiflash_config *config)
{
    struct fsp_qspi_control *master = (struct fsp_qspi_control *)ctrl->priv;

    CamOsMutexLock(&master->lock);

    hal_fsp_qspi_set_rate(&master->hal, config->cs_select, config->rate, config->cmd);

    if (config->cs_select < master->ctrl.cs_num)
    {
        if (master->hal.ctrl[config->cs_select].need_autok && (config->have_phase == 1))
        {
            hal_fsp_qspi_set_phase(&master->hal, config->phase);
            master->hal.ctrl[config->cs_select].need_autok = 0;
        }
    }
    else
    {
        FSP_QSPI_IMPL_LOG_ERR("use wrong cs num!!!\n");
    }

    CamOsMutexUnlock(&master->lock);

    return 0;
}

s8 drv_fsp_qspi_register(u8 bus)
{
    s8                       ret      = FSP_QSPI_SUCCESSFUL;
    u8                       str[100] = {0};
    struct fsp_qspi_control *master   = NULL;

    memset(str, 0, sizeof(str));

    if (spiflash_get_ctrl(bus))
    {
        return FSP_QSPI_ERROR;
    }

    master = (struct fsp_qspi_control *)FSP_QSPI_IMPL_ALLOC(sizeof(struct fsp_qspi_control));
    if (NULL == master)
    {
        return FSP_QSPI_ERROR;
    }

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FSP_QSPI_DEBUG
    if (!master->notifier.inited)
    {
        master->notifier.control  = master;
        master->notifier.emsg_buf = FSP_QSPI_IMPL_ALLOC(CONFIG_FSP_QSPI_ERR_MESG_SIZE);
        if (NULL == master->notifier.emsg_buf)
        {
            goto err_out;
        }
        printk("[FSP_QSPI] Debug message buffer: 0x%px!\r\n", master->notifier.emsg_buf);

        master->notifier.record_ring.buffer =
            FSP_QSPI_IMPL_ALLOC(CONFIG_RECORD_MAX_CNT * sizeof(struct transfer_record));
        if (NULL == (master->notifier.record_ring.buffer))
        {
            goto err_out;
        }
        printk("[FSP_QSPI] Debug transfer record ring buffer: 0x%px!\r\n", master->notifier.record_ring.buffer);

        master->notifier.record_cnt             = 0;
        master->notifier.record_ring.size       = CONFIG_RECORD_MAX_CNT;
        master->notifier.record_ring.head       = 0;
        master->notifier.inited                 = 1;
        master->notifier.control                = master;
        master->notifier.panic_nb.notifier_call = sgs_fsp_qspi_panic_handler;
        master->notifier.panic_nb.priority      = 1;
        master->notifier.die_nb.notifier_call   = sgs_fsp_qspi_die_handler;
        master->notifier.die_nb.priority        = 1;

        atomic_notifier_chain_register(&panic_notifier_list, &master->notifier.panic_nb);
        register_die_notifier(&master->notifier.die_nb);
    }
#endif
#endif

    if (fsp_qspi_impl_get_bus_info(bus, &master->bus_info))
    {
        ret = FSP_QSPI_ERROR;
        goto err_out;
    }

    master->bdma_en = master->bus_info.dma_enable;

    master->hal.ctrl =
        (struct fsp_qspi_ctrl_hal *)FSP_QSPI_IMPL_ALLOC(master->bus_info.cs_num * sizeof(struct fsp_qspi_ctrl_hal));
    if (NULL == master->hal.ctrl)
    {
        ret = FSP_QSPI_ERROR;
        goto err_out;
    }

    memset(master->hal.ctrl, 0x0, master->bus_info.cs_num * sizeof(struct fsp_qspi_ctrl_hal));

    master->hal.fsp_base          = master->bus_info.fsp_base;
    master->hal.qspi_base         = master->bus_info.qspi_base;
    master->hal.fsp_interrupt_en  = master->bus_info.fsp_interrupt_enable;
    master->hal.bdma_interrupt_en = master->bus_info.bdma_interrupt_enable;
    master->hal.rate              = 0;
    master->hal.wait_done         = drv_fsp_qspi_wait_done;
    master->hal.wait_bdma_done    = drv_fsp_qspi_wait_bdma_done;
    master->hal.bdma_callback     = drv_fsp_qspi_bdma_callback;
    master->hal.set_rate          = NULL;

    master->ctrl.engine       = master->bus_info.engine;
    master->ctrl.cs_num       = master->bus_info.cs_num;
    master->ctrl.boot_storage = hal_fsp_qspi_is_boot_storage(&master->hal);
    master->ctrl.transfer     = drv_fsp_qspi_transfer;
    master->ctrl.hw_wait_done = drv_fsp_qspi_hw_wait_done;
    master->ctrl.setup        = drv_fsp_qspi_setup;
    master->ctrl.priv         = master;

    spiflash_register_master(&master->ctrl);

    CamOsMutexInit(&master->lock);
    CamOsTsemInit(&master->bdma_sem, 0);
    CamOsTsemInit(&master->fsp_qspi_sem, 0);

    if (master->bus_info.fsp_interrupt_enable && master->bus_info.irq_num)
    {
        ret = FSP_QSPI_IMPL_REQUEST_IRQ(master->bus_info.irq_num, sgs_fsp_qspi_interrupt, "fsp", (void *)master);
        if (ret == 0)
        {
            CamOsPrintf("[FSP] fsp interrupt registered\n");
        }
        else
        {
            CamOsPrintf("[FSP] fsp interrupt register fail!!!\n");
            goto err_out;
        }
    }

#if defined(CAM_OS_LINUX_KERNEL)
#ifdef CONFIG_SGS_FSP_QSPI_DEBUG
    if (!master->fsp_qspi_debug_dev)
    {
        memset(str, 0, sizeof(str));
        snprintf(str, sizeof(str), "fspqspi_%d", bus);
        master->fsp_qspi_debug_dev = device_create(msys_get_sysfs_class(), NULL, MKDEV(0, 0), &master->notifier, str);
        if (IS_ERR(master->fsp_qspi_debug_dev))
        {
            CamOsPrintf("[%s] fail to create debug dev\n", __func__);
        }
        else
        {
            device_create_file(master->fsp_qspi_debug_dev, &dev_attr_debug);
        }
        master->notifier.fsp_qspi_dev = master->fsp_qspi_debug_dev;
    }
#endif
#endif

    return FSP_QSPI_SUCCESSFUL;

err_out:
    if (master)
    {
        FSP_QSPI_IMPL_FREE((void *)master);
    }

    return ret;
}

s8 drv_fsp_qspi_unregister(u8 bus)
{
    struct spiflash_control *ctrl   = spiflash_get_ctrl(bus);
    struct fsp_qspi_control *master = NULL;

    if (ctrl)
    {
        master = FSP_QSPI_IMPL_CONTAINER_OF(ctrl, struct fsp_qspi_control, ctrl);

        CamOsMutexDestroy(&master->lock);
        CamOsTsemDeinit(&master->bdma_sem);
        CamOsTsemDeinit(&master->fsp_qspi_sem);
        spiflash_unregister_master(ctrl);
        FSP_QSPI_IMPL_FREE(master->hal.ctrl);
        FSP_QSPI_IMPL_FREE(master);
#if defined(FSP_QSPI_USE_DMA_BUFFER)
        if (master->dma_buffer)
            FSP_QSPI_IMPL_DMA_FREE(master->dma_buffer);
#endif
    }
    else
    {
        return FSP_QSPI_NO_DEVICE;
    }

#ifdef __KERNEL__
#ifdef CONFIG_SGS_FSP_QSPI_DEBUG
    if (master->notifier.inited)
    {
        FSP_QSPI_IMPL_FREE(master->notifier.record_ring.buffer);
        FSP_QSPI_IMPL_FREE(master->notifier.emsg_buf);
        atomic_notifier_chain_unregister(&panic_notifier_list, &master->notifier.panic_nb);
        unregister_die_notifier(&master->notifier.die_nb);
    }
#endif
#endif
    return FSP_QSPI_SUCCESSFUL;
}

s8 drv_fsp_qspi_init(u8 bus)
{
    struct spiflash_control *ctrl   = spiflash_get_ctrl(bus);
    struct fsp_qspi_control *master = NULL;

    if (ctrl)
    {
        master = FSP_QSPI_IMPL_CONTAINER_OF(ctrl, struct fsp_qspi_control, ctrl);

        fsp_qspi_impl_clk_prepare(&master->bus_info);
        master->hal.set_rate = master->bus_info.fsp_qspi_clk ? drv_fsp_qspi_set_rate : NULL;

        hal_fsp_qspi_init(&master->hal);

#ifdef CONFIG_SGS_FSP_QSPI_HWCS
        hal_fsp_qspi_use_sw_cs(&master->hal, 0);
        hal_fsp_qspi_set_timeout(&master->hal, 1, 0x0030);
#else
        hal_fsp_qspi_set_timeout(&master->hal, 0, 0x0);
        hal_fsp_qspi_use_sw_cs(&master->hal, 1);
        hal_fsp_qspi_pull_cs(&master->hal, 1);
#endif /* ifdef CONFIG_SGS_FSP_QSPI_HWCS */
    }
    else
    {
        return FSP_QSPI_NO_DEVICE;
    }

    return FSP_QSPI_SUCCESSFUL;
}

s8 drv_fsp_qspi_deinit(u8 bus)
{
    struct spiflash_control *ctrl   = spiflash_get_ctrl(bus);
    struct fsp_qspi_control *master = NULL;

    if (ctrl)
    {
        master = FSP_QSPI_IMPL_CONTAINER_OF(ctrl, struct fsp_qspi_control, ctrl);

        fsp_qspi_impl_clk_unprepare(&master->bus_info);
    }
    else
    {
        return FSP_QSPI_NO_DEVICE;
    }

    return FSP_QSPI_SUCCESSFUL;
}

s8 drv_fsp_qspi_suspend(u8 bus)
{
    struct fsp_qspi_control *master = NULL;
    struct fsp_qspi_hal *    hal    = NULL;
    struct spiflash_control *ctrl   = NULL;

    ctrl = spiflash_get_ctrl(bus);

    if (ctrl)
    {
        master    = FSP_QSPI_IMPL_CONTAINER_OF(ctrl, struct fsp_qspi_control, ctrl);
        hal       = &master->hal;
        hal->rate = 0;
    }
    else
    {
        return FSP_QSPI_NO_DEVICE;
    }

    return FSP_QSPI_SUCCESSFUL;
}

EXPORT_SYMBOL_GPL(drv_fsp_qspi_register);
EXPORT_SYMBOL_GPL(drv_fsp_qspi_unregister);
EXPORT_SYMBOL_GPL(drv_fsp_qspi_init);
EXPORT_SYMBOL_GPL(drv_fsp_qspi_deinit);
EXPORT_SYMBOL_GPL(drv_fsp_qspi_suspend);
