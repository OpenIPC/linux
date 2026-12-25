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

#include <linux/gpio.h>
#include <linux/of_device.h>
#include <linux/module.h>
#include <drv_gpio_io.h>
#include <hal_gpio.h>
#include <drv_gpio.h>
#include <gpio.h>

#define gpio_print(fmt, args...)
#define gpio_error(fmt, args...) printk("\n[GPIO][%05d] " fmt, __LINE__, ##args)

#ifdef CONFIG_PM_SLEEP
typedef enum
{
    GPIO_INVAILD = 0,
    GPIO_OUT,
    GPIO_IN,
} gpio_dir_e;

typedef enum
{
    GPIO_HIZ = 0,
    GPIO_UP,
    GPIO_DOWN,
} gpio_pull_e;

typedef struct
{
    u8 isreq;
    u8 dir;
    u8 val;
    u8 drv;
    u8 pull;
} gpio_state_e;
#endif

static struct device *dev;

#ifdef CONFIG_PM_SLEEP
static gpio_state_e gpio_state_table[GPIO_NR];
#endif

u8 camdriver_gpio_request(void *chip, u8 offset)
{
#ifdef CONFIG_PM_SLEEP
    if (drv_gpio_check(offset))
    {
        gpio_state_table[offset].isreq = TRUE;
    }
    else
    {
        gpio_error("Invalid gpio index:%u\n", offset);
    }
#endif
    drv_gpio_pad_set(offset);
    gpio_print("[camdriver-gpio]camdriver_gpio_request offset=%d\n", offset);
    return 0;
}

void camdriver_gpio_free(void *chip, u8 offset)
{
#ifdef CONFIG_PM_SLEEP
    if (drv_gpio_check(offset))
    {
        gpio_state_table[offset].isreq = FALSE;
    }
    else
    {
        gpio_error("Invalid gpio index:%u\n", offset);
    }
#endif
    drv_gpio_pad_clr(offset);
    gpio_print("[camdriver-gpio]camdriver_gpio_free\n");
}

void camdriver_gpio_set(void *chip, u8 offset, u8 value)
{
#ifdef CONFIG_PM_SLEEP
    if (drv_gpio_check(offset))
    {
        gpio_state_table[offset].val = value;
    }
    else
    {
        gpio_error("Invalid gpio index:%u\n", offset);
    }
#endif
    if (value == 0)
    {
        drv_gpio_pull_low(offset);
    }
    else
    {
        drv_gpio_pull_high(offset);
    }
    gpio_print("[camdriver-gpio]camdriver_gpio_set\n");
}

u8 camdriver_gpio_get(void *chip, u8 offset)
{
    u8 pad_level = 0;
    gpio_print("[camdriver-gpio]camdriver_gpio_get\n");
    drv_gpio_pad_read(offset, &pad_level);
    return pad_level;
}

u8 camdriver_gpio_direction_input(void *chip, u8 offset)
{
#ifdef CONFIG_PM_SLEEP
    if (drv_gpio_check(offset))
    {
        gpio_state_table[offset].dir = GPIO_IN;
    }
    else
    {
        gpio_error("Invalid gpio index:%u\n", offset);
    }
#endif
    gpio_print("[camdriver-gpio]camdriver_gpio_direction_input\n");
    drv_gpio_pad_odn(offset);
    return 0;
}

u8 camdriver_gpio_direction_output(void *chip, u8 offset, u8 value)
{
#ifdef CONFIG_PM_SLEEP
    if (drv_gpio_check(offset))
    {
        gpio_state_table[offset].val = value;
        gpio_state_table[offset].dir = GPIO_OUT;
    }
    else
    {
        gpio_error("Invalid gpio index:%u\n", offset);
    }
#endif
    if (value == 0)
    {
        drv_gpio_pull_low(offset);
    }
    else
    {
        drv_gpio_pull_high(offset);
    }
    drv_gpio_pad_oen(offset);
    gpio_print("[camdriver-gpio]camdriver_gpio_direction_output\n");
    return 0;
}

u8 camdriver_gpio_drv_set(void *chip, u8 offset, u8 value)
{
#ifdef CONFIG_PM_SLEEP
    if (drv_gpio_check(offset))
    {
        gpio_state_table[offset].drv = value;
    }
    else
    {
        gpio_error("Invalid gpio index:%u\n", offset);
    }
#endif
    return drv_gpio_drv_set(offset, value);
}

u8 camdriver_gpio_pull_up(void *chip, u8 offset)
{
#ifdef CONFIG_PM_SLEEP
    if (drv_gpio_check(offset))
    {
        gpio_state_table[offset].pull = GPIO_UP;
    }
    else
    {
        gpio_error("Invalid gpio index:%u\n", offset);
    }
#endif
    return drv_gpio_pull_up(offset);
}

u8 camdriver_gpio_pull_down(void *chip, u8 offset)
{
#ifdef CONFIG_PM_SLEEP
    if (drv_gpio_check(offset))
    {
        gpio_state_table[offset].pull = GPIO_DOWN;
    }
    else
    {
        gpio_error("Invalid gpio index:%u\n", offset);
    }
#endif
    return drv_gpio_pull_down(offset);
}

u8 camdriver_gpio_to_irq(void *chip, u8 offset)
{
    int virq;

    virq = drv_gpio_to_irq(offset);
    if (virq < 0)
    {
        return -ENXIO;
    }

    gpio_print("%s virq:%d \n", __FUNCTION__, virq);
    return virq;
}

u8 camdriver_gpio_get_direction(void *chip, u8 offset)
{
    u8 status = 0;
    drv_gpio_pad_in_out(offset, &status);
    return status;
}

int camdriver_gpio_get_reg_cfg(void *chip, unsigned offset, void *cfg)
{
    return drv_gpio_get_reg_cfg(offset, cfg);
}

static int _camdriver_gpio_request(struct gpio_chip *chip, unsigned offset)
{
    return camdriver_gpio_request(chip, offset);
}

static void _camdriver_gpio_free(struct gpio_chip *chip, unsigned offset)
{
    return camdriver_gpio_free(chip, offset);
}

static int _camdriver_gpio_direction_input(struct gpio_chip *chip, unsigned offset)
{
    return camdriver_gpio_direction_input(chip, offset);
}

static int _camdriver_gpio_get(struct gpio_chip *chip, unsigned offset)
{
    return camdriver_gpio_get(chip, offset);
}

static int _camdriver_gpio_direction_output(struct gpio_chip *chip, unsigned offset, int value)
{
    return camdriver_gpio_direction_output(chip, offset, value);
}

static void _camdriver_gpio_set(struct gpio_chip *chip, unsigned offset, int value)
{
    return camdriver_gpio_set(chip, offset, value);
}

static int _camdriver_gpio_to_irq(struct gpio_chip *chip, unsigned offset)
{
    return camdriver_gpio_to_irq(chip, offset);
}

static int _camdriver_gpio_get_direction(struct gpio_chip *chip, unsigned offset)
{
    return camdriver_gpio_get_direction(chip, offset);
}

static struct gpio_chip camdriver_gpio_chip = {
    .label            = "gpio",
    .request          = _camdriver_gpio_request,
    .free             = _camdriver_gpio_free,
    .direction_input  = _camdriver_gpio_direction_input,
    .get              = _camdriver_gpio_get,
    .direction_output = _camdriver_gpio_direction_output,
    .set              = _camdriver_gpio_set,
    .to_irq           = _camdriver_gpio_to_irq,
    .get_direction    = _camdriver_gpio_get_direction,
    .base             = 0,
};

static const struct of_device_id camdriver_gpio_of_match[] = {
    {.compatible = "sgs,gpio"},
    {},
};

static int camdriver_gpio_probe(struct platform_device *pdev)
{
    const struct of_device_id *match;
    int                        ret;

    dev = &pdev->dev;
    gpio_print("\n++[camdriver-gpio]camdriver_gpio_probe start\n");

    match = of_match_device(camdriver_gpio_of_match, &pdev->dev);
    if (!match)
    {
        printk("Err:[gpio] No dev found\n");
        return -ENODEV;
    }

    camdriver_gpio_chip.ngpio   = GPIO_NR;
    camdriver_gpio_chip.of_node = pdev->dev.of_node;
    ret                         = gpiochip_add(&camdriver_gpio_chip);
    if (ret < 0)
    {
        printk("[gpio] add err\n");
        return ret;
    }

    gpio_print("--[camdriver-gpio]camdriver_gpio_probe end\n");

    drv_gpio_init();
    printk(KERN_WARNING "GPIO: probe end");
    return 0;
}

#ifdef CONFIG_PM_SLEEP
static int camdriver_gpio_suspend(struct device *dev)
{
    return 0;
}

static int camdriver_gpio_resume(struct device *dev)
{
    int i;
    for (i = 0; i < GPIO_NR; i++)
    {
        if (gpio_state_table[i].isreq == TRUE)
        {
            drv_gpio_pad_set(i);
            if (gpio_state_table[i].dir == GPIO_IN)
            {
                drv_gpio_pad_odn(i);
            }
            else if (gpio_state_table[i].dir == GPIO_OUT)
            {
                if (gpio_state_table[i].val == 0)
                {
                    drv_gpio_pull_low(i);
                }
                else
                {
                    drv_gpio_pull_high(i);
                }
                drv_gpio_pad_oen(i);
            }
            drv_gpio_drv_set(i, gpio_state_table[i].drv);
            if (gpio_state_table[i].pull == GPIO_UP)
            {
                drv_gpio_pull_up(i);
            }
            else if (gpio_state_table[i].pull == GPIO_DOWN)
            {
                drv_gpio_pull_down(i);
            }
        }
    }
    return 0;
}
#else
#define camdriver_gpio_suspend NULL
#define camdriver_gpio_resume  NULL
#endif

static const struct dev_pm_ops camdriver_gpio_pm_ops = {
    .suspend = camdriver_gpio_suspend,
    .resume  = camdriver_gpio_resume,
};

static struct platform_driver camdriver_gpio_driver = {
    .driver =
        {
            .name           = "gpio",
            .owner          = THIS_MODULE,
            .of_match_table = camdriver_gpio_of_match,
            .pm             = &camdriver_gpio_pm_ops,
        },
    .probe = camdriver_gpio_probe,
};

void mod_gpio_init(void)
{
    // GPIO chiptop initialization
    drv_gpio_init();
}

static int __init camdriver_gpio_init(void)
{
    return platform_driver_register(&camdriver_gpio_driver);
}
postcore_initcall(camdriver_gpio_init);

EXPORT_SYMBOL(drv_gpio_init);
EXPORT_SYMBOL(drv_gpio_pad_set);
EXPORT_SYMBOL(drv_gpio_pad_clr);
EXPORT_SYMBOL(drv_gpio_padgroupmode_set);
EXPORT_SYMBOL(drv_gpio_pad_val_set);
EXPORT_SYMBOL(drv_gpio_pad_val_get);
EXPORT_SYMBOL(drv_gpio_vol_val_set);
EXPORT_SYMBOL(drv_gpio_pad_val_check);
EXPORT_SYMBOL(drv_gpio_pad_oen);
EXPORT_SYMBOL(drv_gpio_pad_odn);
EXPORT_SYMBOL(drv_gpio_pad_read);
EXPORT_SYMBOL(drv_gpio_pad_in_out);
EXPORT_SYMBOL(drv_gpio_pull_high);
EXPORT_SYMBOL(drv_gpio_pull_low);
EXPORT_SYMBOL(drv_gpio_pull_up);
EXPORT_SYMBOL(drv_gpio_pull_down);
EXPORT_SYMBOL(drv_gpio_pull_off);
EXPORT_SYMBOL(drv_gpio_pull_status);
EXPORT_SYMBOL(drv_gpio_set_high);
EXPORT_SYMBOL(drv_gpio_set_low);
EXPORT_SYMBOL(drv_gpio_drv_set);
EXPORT_SYMBOL(drv_gpio_drv_get);
EXPORT_SYMBOL(drv_gpio_to_irq);
EXPORT_SYMBOL(drv_gpio_get_check_count);
EXPORT_SYMBOL(drv_gpio_get_check_info);
EXPORT_SYMBOL(drv_gpio_name_to_num);
EXPORT_SYMBOL(drv_gpio_padmode_to_val);
EXPORT_SYMBOL(drv_gpio_padmode_to_padindex);
EXPORT_SYMBOL(camdriver_gpio_to_irq);
EXPORT_SYMBOL(camdriver_gpio_direction_output);
EXPORT_SYMBOL(camdriver_gpio_request);
EXPORT_SYMBOL(camdriver_gpio_free);
EXPORT_SYMBOL(camdriver_gpio_set);
EXPORT_SYMBOL(camdriver_gpio_get);
EXPORT_SYMBOL(camdriver_gpio_direction_input);
EXPORT_SYMBOL(camdriver_gpio_drv_set);
EXPORT_SYMBOL(camdriver_gpio_pull_up);
EXPORT_SYMBOL(camdriver_gpio_pull_down);
EXPORT_SYMBOL(camdriver_gpio_get_reg_cfg);

MODULE_AUTHOR("SGS");
MODULE_DESCRIPTION("GPIO driver");
MODULE_LICENSE("GPL");
