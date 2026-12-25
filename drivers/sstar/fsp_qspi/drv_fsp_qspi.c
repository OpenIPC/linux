/*
 * drv_fsp_qspi.c- Sigmastar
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

#include <linux/string.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/printk.h>
#include <linux/platform_device.h>
#include <linux/dma-mapping.h>
#include <linux/delay.h>
#include <linux/sched.h>
#include <linux/version.h>
#include <linux/slab.h>
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/types.h>
#include <linux/crc32.h>
#include <ms_platform.h>
#include <ms_msys.h>
#include <generated/uapi/linux/version.h>
#include <cam_sysfs.h>
#include <drv_flash_os_impl.h>
#include <spi_flash_controller.h>
#include <hal_fsp_qspi.h>

struct fsp_qspi_control
{
    u8                      use_sw_cs;
    u8                      bdma_en;
    struct fsp_qspi_hal     hal;
    struct spiflash_control ctrl;
    CamOsTsem_t             fsp_qspi_sem;
    CamOsTsem_t             fsp_qspi_bdma_sem;
};

void sstar_fsp_qspi_interrupt(u32 irq, void *dev_id)
{
    struct fsp_qspi_control *master = dev_id;

    CamOsTsemUp(&master->fsp_qspi_sem);

    return;
}

s32 sstar_fsp_qspi_wait_done(struct fsp_qspi_hal *fsp_qspi)
{
    struct fsp_qspi_control *master = container_of(fsp_qspi, struct fsp_qspi_control, hal);

    CamOsTsemDown(&master->fsp_qspi_sem);

    return 0;
}

static s32 sstar_fsp_qspi_wait_bdma_done(struct fsp_qspi_hal *fsp_qspi)
{
    struct fsp_qspi_control *master = container_of(fsp_qspi, struct fsp_qspi_control, hal);

    CamOsTsemDown(&master->fsp_qspi_bdma_sem);

    return 0;
}

static void sstar_fsp_qspi_bdma_callback(void *data)
{
    struct fsp_qspi_hal *    fsp_qspi = (struct fsp_qspi_hal *)data;
    struct fsp_qspi_control *master   = container_of(fsp_qspi, struct fsp_qspi_control, hal);

    CamOsTsemUp(&master->fsp_qspi_bdma_sem);
}

static u32 sstar_fsp_qspi_read_data(struct spiflash_control *ctrl, struct spiflash_msg *msg)
{
    u32                      read_size = 0;
    u32                      read_left = msg->size;
    struct fsp_qspi_control *master    = (struct fsp_qspi_control *)ctrl->priv;

    if (master->use_sw_cs)
    {
        hal_fsp_qspi_pull_cs(&master->hal, 0);
    }

    if (!master->bdma_en || !msg->bdma_en)
    {
        hal_fsp_qspi_write(&master->hal, (struct fsp_qspi_command *)&msg->cmd, NULL, 0);
    }

    do
    {
        if (master->bdma_en && msg->bdma_en)
        {
            if (SPIFLASH_COMMAND_READ == msg->command)
                read_size =
                    hal_fsp_qspi_bdma_read(&master->hal, (struct fsp_qspi_command *)&msg->cmd, msg->buffer, read_left);
#if defined(CONFIG_FLASH_XZDEC)
            else if (SPIFLASH_COMMAND_READ_TO_XZDEC == msg->command)
                read_size = hal_fsp_qspi_bdma_read_to_xzdec(&master->hal, (struct fsp_qspi_command *)&msg->cmd,
                                                            msg->buffer, read_left);
#endif
        }
        else
        {
#if defined(CONFIG_FLASH_XZDEC)
            if (SPIFLASH_COMMAND_READ_TO_XZDEC == msg->command)
                break;
#endif

            read_size = hal_fsp_qspi_read(&master->hal, (struct fsp_qspi_command *)&msg->cmd, msg->buffer, read_left);
        }

        if (!read_size)
            break;

        msg->buffer += read_size;
        msg->cmd.address += read_size;
        read_left -= read_size;
    } while (read_left);

    if (master->use_sw_cs)
    {
        hal_fsp_qspi_pull_cs(&master->hal, 1);
    }

    return (msg->size - read_left);
}

static u32 sstar_fsp_qspi_program_data(struct spiflash_control *ctrl, struct spiflash_msg *msg)
{
    u32                      write_size = 0;
    u32                      write_left = msg->size;
    struct fsp_qspi_control *master     = (struct fsp_qspi_control *)ctrl->priv;

    if (master->use_sw_cs)
    {
        hal_fsp_qspi_pull_cs(&master->hal, 0);
        hal_fsp_qspi_write(&master->hal, (struct fsp_qspi_command *)&msg->cmd, NULL, 0);
    }

    do
    {
        if (master->bdma_en && msg->bdma_en)
        {
            write_size =
                hal_fsp_qspi_bdma_write(&master->hal, (struct fsp_qspi_command *)&msg->cmd, msg->buffer, write_left);
        }
        else
        {
            write_size =
                hal_fsp_qspi_write(&master->hal, (struct fsp_qspi_command *)&msg->cmd, msg->buffer, write_left);
        }

        if (!write_size)
            break;

        msg->buffer += write_size;
        msg->cmd.address += write_size;
        write_left -= write_size;
    } while (write_left);

    if (master->use_sw_cs)
    {
        hal_fsp_qspi_pull_cs(&master->hal, 1);
    }

    return (msg->size - write_left);
}

static s8 sstar_fsp_qspi_transfer(struct spiflash_control *ctrl, struct spiflash_msg *msg)
{
    u8                       ret    = 0;
    struct fsp_qspi_control *master = (struct fsp_qspi_control *)ctrl->priv;

    switch (msg->command)
    {
        case SPIFLASH_COMMAND_WRITE_STATUS:
            if (master->use_sw_cs)
            {
                hal_fsp_qspi_pull_cs(&master->hal, 0);
            }

            if (msg->size
                != hal_fsp_qspi_write(&master->hal, (struct fsp_qspi_command *)&msg->cmd, msg->buffer, msg->size))
            {
                ret = -1;
            }

            if (master->use_sw_cs)
            {
                hal_fsp_qspi_pull_cs(&master->hal, 1);
            }
            break;
        case SPIFLASH_COMMAND_READ_STATUS:
            if (master->use_sw_cs)
            {
                hal_fsp_qspi_pull_cs(&master->hal, 0);
            }

            if (msg->size
                != hal_fsp_qspi_read(&master->hal, (struct fsp_qspi_command *)&msg->cmd, msg->buffer, msg->size))
            {
                ret = -1;
            }

            if (master->use_sw_cs)
            {
                hal_fsp_qspi_pull_cs(&master->hal, 1);
            }
            break;
        case SPIFLASH_COMMAND_PROGRAM:
            if (msg->size != sstar_fsp_qspi_program_data(ctrl, msg))
            {
                ret = -1;
            }
            break;
        case SPIFLASH_COMMAND_READ_TO_XZDEC:
        case SPIFLASH_COMMAND_READ:
            if (msg->size != sstar_fsp_qspi_read_data(ctrl, msg))
            {
                ret = -1;
            }
            break;
        default:
            flash_impl_printf("no support spiflash command!!!\n");
            ret = -1;
    }

    return ret;
}

static s8 sstar_fsp_qspi_setup(struct spiflash_control *ctrl, struct spiflash_config *config)
{
    struct fsp_qspi_control *master = (struct fsp_qspi_control *)ctrl->priv;

    hal_fsp_qspi_set_rate(&master->hal, config->rate, config->cmd);

    if (master->hal.need_autok && (config->have_phase == 1))
    {
        hal_fsp_qspi_set_phase(&master->hal, config->phase);
        master->hal.need_autok = 0;
    }

    return 0;
}

#if defined(CONFIG_SSTAR_FLASH_AUTOK)
static u8 sstar_fsp_qspi_need_autok(struct spiflash_control *ctrl)
{
    struct fsp_qspi_control *master = (struct fsp_qspi_control *)ctrl->priv;

    return master->hal.need_autok;
}

static u8 sstar_fsp_qspi_try_phase(struct spiflash_control *ctrl, u8 (*parrtern_check)(void))
{
    struct fsp_qspi_control *master = (struct fsp_qspi_control *)ctrl->priv;

    flash_impl_printf("start try phase...\r\n");

    return hal_fsp_qspi_try_phase(&master->hal, parrtern_check);
}
#endif

static int sstar_fsp_qspi_probe(struct platform_device *pdev)
{
    s32                      ret;
    u32                      engine;
    u32                      cs_num;
    u32                      dma;
    struct fsp_qspi_control *master = NULL;
    struct resource *        resource_msg[2];

    resource_msg[0] = platform_get_resource(pdev, IORESOURCE_MEM, 0);
    if (!resource_msg[0])
    {
        ret = -ENOMEM;
        goto err_out;
    }

    resource_msg[1] = platform_get_resource(pdev, IORESOURCE_MEM, 1);
    if (!resource_msg[1])
    {
        ret = -ENOMEM;
        goto err_out;
    }

    if (NULL == (master = kmalloc(sizeof(struct fsp_qspi_control), GFP_KERNEL)))
    {
        ret = -ENOMEM;
        goto err_out;
    }

    ret = CamofPropertyReadU32(pdev->dev.of_node, "cs-num", &cs_num);
    if (ret)
    {
        ret = -ENOENT;
        goto err_out;
    }

    ret = CamofPropertyReadU32(pdev->dev.of_node, "engine", &engine);
    if (ret)
    {
        ret = -ENOENT;
        goto err_out;
    }

    ret = CamofPropertyReadU32(pdev->dev.of_node, "dma", &dma);
    if (ret)
    {
        dma = 0;
    }

    master->hal.fsp_base  = resource_msg[0]->start;
    master->hal.qspi_base = resource_msg[1]->start;

    master->use_sw_cs          = 1;
    master->bdma_en            = dma;
    master->hal.interrupt_en   = 1;
    master->hal.rate           = 0;
    master->hal.rate_dtr       = 0;
    master->hal.rate_str       = 0;
    master->hal.wait_bdma_done = sstar_fsp_qspi_wait_bdma_done;
    master->hal.bdma_callback  = sstar_fsp_qspi_bdma_callback;
    master->hal.set_rate       = NULL;

    master->ctrl.engine       = engine;
    master->ctrl.cs_num       = cs_num;
    master->ctrl.priv         = master;
    master->ctrl.boot_storage = hal_fsp_qspi_is_boot_storage(&master->hal);
    master->ctrl.transfer     = sstar_fsp_qspi_transfer;
    master->ctrl.setup        = sstar_fsp_qspi_setup;
#if defined(CONFIG_SSTAR_FLASH_AUTOK)
    master->ctrl.need_autok = sstar_fsp_qspi_need_autok;
    master->ctrl.try_phase  = sstar_fsp_qspi_try_phase;
#endif

    CamOsTsemInit(&master->fsp_qspi_sem, 0);
    CamOsTsemInit(&master->fsp_qspi_bdma_sem, 0);

    hal_fsp_qspi_init(&master->hal);

    if (master->bdma_en)
    {
        hal_bdma_initialize(0);
    }

    if (master->use_sw_cs)
    {
        hal_fsp_qspi_set_timeout(&master->hal, 0, 0);
        hal_fsp_qspi_use_sw_cs(&master->hal, 1);
        hal_fsp_qspi_pull_cs(&master->hal, 1);
    }
    else
    {
        hal_fsp_qspi_use_sw_cs(&master->hal, 0);
        hal_fsp_qspi_set_timeout(&master->hal, 1, 0);
    }

    spiflash_register_master(&master->ctrl);

    platform_set_drvdata(pdev, master);

    return 0;

err_out:
    if (master)
    {
        kfree((void *)master);
    }

    return ret;
}

static int sstar_fsp_qspi_remove(struct platform_device *pdev)
{
    struct fsp_qspi_control *master = platform_get_drvdata(pdev);

    spiflash_unregister_master(&master->ctrl);

    kfree(master);

    return 0;
}

static void sstar_fsp_qspi_shutdown(struct platform_device *pdev) {}

static int sstar_fsp_qspi_suspend(struct device *dev)
{
    return 0;
}

static int sstar_fsp_qspi_resume(struct device *dev)
{
    struct fsp_qspi_control *master = dev_get_drvdata(dev);

    hal_fsp_qspi_init(&master->hal);

    if (master->use_sw_cs)
    {
        hal_fsp_qspi_set_timeout(&master->hal, 0, 0);
        hal_fsp_qspi_use_sw_cs(&master->hal, 1);
        hal_fsp_qspi_pull_cs(&master->hal, 1);
    }
    else
    {
        hal_fsp_qspi_use_sw_cs(&master->hal, 0);
        hal_fsp_qspi_set_timeout(&master->hal, 1, 0);
    }

    return 0;
}

static const struct of_device_id fsp_qspi_of_dt_ids[] = {{.compatible = "sstar,fsp-qspi"}, {/* sentinel */}};

static const struct dev_pm_ops sstar_fsp_qspi_pm_ops = {
    .resume_early = sstar_fsp_qspi_resume,
    .suspend_late = sstar_fsp_qspi_suspend,
};

static struct platform_driver sstar_fsp_qspi_driver = {
    .probe    = sstar_fsp_qspi_probe,
    .remove   = sstar_fsp_qspi_remove,
    .shutdown = sstar_fsp_qspi_shutdown,
    .driver =
        {
            .name           = "sstar-fsp_qspi",
            .owner          = THIS_MODULE,
            .of_match_table = fsp_qspi_of_dt_ids,
            .pm             = &sstar_fsp_qspi_pm_ops,
        },
};

module_platform_driver(sstar_fsp_qspi_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("SSTAR");
MODULE_DESCRIPTION("Sstar FSP QSPI driver");
