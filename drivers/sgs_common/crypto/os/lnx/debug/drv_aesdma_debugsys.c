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
#include "drv_aesdma_internal.h"
#include "drv_aesdma.h"
#include "hal_aesdma.h"
#include "alg_aesdma.h"
#include "akcipher_ioctl.h"

static struct class *          sgs_class;
static dev_t                   debug_devt;
static struct device *         debug_dev;
extern struct platform_device *g_drv_aesdma_pdev;
static struct class *          sgs_class;
static int                     debug_options;
static const char *            help_msg =
    "-------------------------------------\n"
    "| aesdma sysfs debug interface usage |\n"
    "-------------------------------------\n"
    "[show aesdma debug info]:\n"
    "  cat <path>/debug\n"
    "[set aesdma debug info options]:\n"
    "  echo 'help'     > <path>/debug # show this help\n"
    "  echo '[-]state' > <path>/debug # disable|enable show all aesdma state\n"
    "  echo '[-]statistic' > <path>/debug # disable|enable show all aesdma statistic\n"
    "  echo '[-]reg'   > <path>/debug # disable|enable show all aesdma raw register value\n";

enum debug_option
{
    SHOW_HELP   = 0b00000001,
    BASIC_STATE = 0b00000010,
    DUMP_REG    = 0b00000100,
    STATISTICS  = 0b00001000,
};

static u32 show_state(char *str)
{
    char *cursor  = str;
    int   pg_size = 4096;

    cursor += snprintf(cursor, pg_size, "------------------------------------------------------------\n");
    cursor += snprintf(cursor, pg_size, "| Driver State                                             |\n");
    cursor += snprintf(cursor, pg_size, "------------------------------------------------------------\n");
    cursor += snprintf(cursor, pg_size, "Reg Base\n");
    cursor += snprintf(cursor, pg_size, "* %-14s%#lx\n", "aesdma:", CONFIG_RIU_BASE_ADDRESS + (AESDMA_BASE_ADDR << 1));
    cursor +=
        snprintf(cursor, pg_size, "* %-14s%#lx\n", "aesdma2:", CONFIG_RIU_BASE_ADDRESS + (AESDMA2_BASE_ADDR << 1));
    cursor += snprintf(cursor, pg_size, "* %-14s%#lx\n", "rng:", CONFIG_RIU_BASE_ADDRESS + (RNG_BASE_ADDR << 1));
    cursor += snprintf(cursor, pg_size, "Init State\n");
#ifdef SUPPORT_DRV_AESDMA_RNG_INIT
    cursor += snprintf(cursor, pg_size, "* %-14s%s\n",
                       "rng_init:", drv_aesdma_get_feature(DRV_AESDMA_FEATURE_RNG_INIT) ? "on" : "off");
#else
    cursor += snprintf(cursor, pg_size, "* %-14s%s\n", "rng_init:", "unsupport");
#endif
#ifdef SUPPORT_DRV_AESDMA_SCA
    cursor +=
        snprintf(cursor, pg_size, "* %-14s%s\n", "sca:", drv_aesdma_get_feature(DRV_AESDMA_FEATURE_SCA) ? "on" : "off");
#else
    cursor += snprintf(cursor, pg_size, "* %-14s%s\n", "sca:", "unsupport");
#endif
#ifdef SUPPORT_DRV_AESDMA_MCM
    cursor += snprintf(cursor, pg_size, "* %-14s0x%02x\n", "mcm:", hal_aesdma_get_mcm());
#else
    cursor += snprintf(cursor, pg_size, "* %-14s%s\n", "mcm:", "unsupport");
#endif
#ifdef SUPPORT_DRV_AESDMA_MCG
    cursor +=
        snprintf(cursor, pg_size, "* %-14s%s\n", "mcg:", drv_aesdma_get_feature(DRV_AESDMA_FEATURE_MCG) ? "on" : "off");
#else
    cursor += snprintf(cursor, pg_size, "* %-14s%s\n", "mcg:", "unsupport");
#endif
#ifdef SUPPORT_DRV_AESDMA_PA
    cursor +=
        snprintf(cursor, pg_size, "* %-14s%s\n", "pa:", drv_aesdma_get_feature(DRV_AESDMA_FEATURE_PA) ? "on" : "off");
#else
    cursor += snprintf(cursor, pg_size, "* %-14s%s\n", "pa:", "unsupport");
#endif

#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
    cursor +=
        snprintf(cursor, pg_size, "* %-22s%u\n", "mround_num:", drv_aesdma_get_feature(DRV_AESDMA_FEATURE_MROUND));
#else
    cursor += snprintf(cursor, pg_size, "* %-14s%s\n", "mround_num:", "unsupport");
#endif
#ifndef CONFIG_SGS_AESDMA_OPTEE
    cursor += snprintf(cursor, pg_size, "Irq State\n");
    cursor += snprintf(cursor, pg_size, "* %-22s%u(%s)\n",
                       "skcipher_irq:", drv_aesdma_get_irq_index(HAL_AESDMA_IRQ_INDEX_WADR_ERR),
                       drv_aesdma_get_irq_state_index(HAL_AESDMA_IRQ_INDEX_WADR_ERR) ? "requested" : "unrequested");
    cursor += snprintf(cursor, pg_size, "* %-22s%u(%s)\n",
                       "hash_akcipher_irq:", drv_aesdma_get_irq_index(HAL_AESDMA_IRQ_INDEX_PS),
                       drv_aesdma_get_irq_state_index(HAL_AESDMA_IRQ_INDEX_PS) ? "requested" : "unrequested");
#endif /* CONFIG_SGS_AESDMA_OPTEE */
    cursor += snprintf(cursor, pg_size, "Timeout\n");
    cursor += snprintf(cursor, pg_size, "* %-22s%u\n", "skcipher_timeout(ms):", drv_aesdma_get_skcipher_timeout());
    cursor += snprintf(cursor, pg_size, "* %-22s%u\n", "hash_timeout(ms):", drv_aesdma_get_hash_timeout());
    cursor += snprintf(cursor, pg_size, "* %-22s%u\n", "akcipher_timeout(ms):", drv_aesdma_get_akcipher_timeout());
    cursor += snprintf(cursor, pg_size, "Algorithm State\n");
    cursor +=
        snprintf(cursor, pg_size, "* %-14s%s\n", "skcipher:", drv_skcipher_alg_state() ? "registered" : "unregistered");
    cursor += snprintf(cursor, pg_size, "* %-14s%s\n", "hash:", drv_hash_alg_state() ? "registered" : "unregistered");
    cursor += snprintf(cursor, pg_size, "* %-14s%s\n", "rng:", drv_rng_alg_state() ? "registered" : "unregistered");
#ifndef CONFIG_SGS_AESDMA_OPTEE
    cursor += snprintf(cursor, pg_size, "IP State\n");
    cursor += snprintf(cursor, pg_size, "* %-14s%s\n", "skcipher:", hal_skcipher_done() ? "idle" : "running");
    cursor += snprintf(cursor, pg_size, "* %-14s%s\n", "hash:", hal_hash_busy() ? "running" : "idle");
    cursor += snprintf(cursor, pg_size, "* %-14s%s\n", "akcipher:", hal_akcipher_busy() ? "running" : "idle");
    cursor += snprintf(cursor, pg_size, "* %-14s%s\n", "rng:", hal_rng_ready() ? "ready" : "not ready");
#endif /* CONFIG_SGS_AESDMA_OPTEE */

    return cursor - str;
}

static u32 show_statistic(char *str)
{
    char *cursor  = str;
    int   pg_size = 4096;

    u64 skc_tdata     = drv_aesdma_get_skcipher_tdata();
    u64 skc_ttime     = drv_aesdma_get_skcipher_ttime();
    u64 skc_tspeed    = skc_tdata / skc_ttime;
    u64 skc_tspeed_d  = (skc_tdata * 100 / skc_ttime) % 100;
    u64 skc_ldata     = drv_aesdma_get_skcipher_ldata();
    u64 skc_ltime     = drv_aesdma_get_skcipher_ltime();
    u64 skc_lspeed    = skc_ldata / skc_ltime;
    u64 skc_lspeed_d  = (skc_ldata * 100 / skc_ltime) % 100;
    u64 hash_tdata    = drv_aesdma_get_hash_tdata();
    u64 hash_ttime    = drv_aesdma_get_hash_ttime();
    u64 hash_tspeed   = hash_tdata / hash_ttime;
    u64 hash_tspeed_d = (hash_tdata * 100 / hash_ttime) % 100;
    u64 hash_ldata    = drv_aesdma_get_hash_ldata();
    u64 hash_ltime    = drv_aesdma_get_hash_ltime();
    u64 hash_lspeed   = hash_ldata / hash_ltime;
    u64 hash_lspeed_d = (hash_ldata * 100 / hash_ltime) % 100;
    u64 akc_tdata     = drv_aesdma_get_akcipher_tdata();
    u64 akc_ttime     = drv_aesdma_get_akcipher_ttime();
    u64 akc_tspeed    = akc_tdata / akc_ttime;
    u64 akc_tspeed_d  = (akc_tdata * 100 / akc_ttime) % 100;
    u64 akc_ldata     = drv_aesdma_get_akcipher_ldata();
    u64 akc_ltime     = drv_aesdma_get_akcipher_ltime();
    u64 akc_lspeed    = akc_ldata / akc_ltime;
    u64 akc_lspeed_d  = (akc_ldata * 100 / akc_ltime) % 100;

    cursor += snprintf(cursor, pg_size, "------------------------------------------------------------\n");
    cursor += snprintf(cursor, pg_size, "| Statistic                                                |\n");
    cursor += snprintf(cursor, pg_size, "------------------------------------------------------------\n");
    cursor += snprintf(cursor, pg_size, "%-16s%-16s%-16s\n", "Calculate Count", "Trig", "Irq");
    cursor += snprintf(cursor, pg_size, "* %-14s%-16llu%-16llu\n", "skcipher:", drv_aesdma_get_skcipher_count(),
                       drv_aesdma_get_skcipher_icount());
    cursor += snprintf(cursor, pg_size, "* %-14s%-16llu%-16llu\n", "hash:", drv_aesdma_get_hash_count(),
                       drv_aesdma_get_hash_icount());
    cursor += snprintf(cursor, pg_size, "* %-14s%-16llu%-16llu\n", "akcipher:", drv_aesdma_get_akcipher_count(),
                       drv_aesdma_get_akcipher_icount());
    cursor += snprintf(cursor, pg_size, "%-16s%-16s%-16s%-16s\n", "Workload", "Data(Bytes)", "Time(us)", "Speed(MB/s)");
    cursor += snprintf(cursor, pg_size, "-total\n");
    cursor += snprintf(cursor, pg_size, "* %-14s%-16llu%-16llu%llu.%02llu\n", "skcipher:", skc_tdata, skc_ttime,
                       skc_tspeed, skc_tspeed_d);
    cursor += snprintf(cursor, pg_size, "* %-14s%-16llu%-16llu%llu.%02llu\n", "hash:", hash_tdata, hash_ttime,
                       hash_tspeed, hash_tspeed_d);
    cursor += snprintf(cursor, pg_size, "* %-14s%-16llu%-16llu%llu.%02llu\n", "akcipher:", akc_tdata, akc_ttime,
                       akc_tspeed, akc_tspeed_d);
    cursor += snprintf(cursor, pg_size, "* %-14s%-16llu\n", "rng:", 2 * drv_aesdma_get_rng_count());
    cursor += snprintf(cursor, pg_size, "-last\n");
    cursor += snprintf(cursor, pg_size, "* %-14s%-16llu%-16llu%llu.%02llu\n", "skcipher:", skc_ldata, skc_ltime,
                       skc_lspeed, skc_lspeed_d);
    cursor += snprintf(cursor, pg_size, "* %-14s%-16llu%-16llu%llu.%02llu\n", "hash:", hash_ldata, hash_ltime,
                       hash_lspeed, hash_lspeed_d);
    cursor += snprintf(cursor, pg_size, "* %-14s%-16llu%-16llu%llu.%02llu\n", "akcipher:", akc_ldata, akc_ltime,
                       akc_lspeed, akc_lspeed_d);
    cursor += snprintf(cursor, pg_size, "* %-14s%-16llu\n", "rng:", drv_aesdma_get_rng_count() ? 2ULL : 0ULL);
    return cursor - str;
}

static u32 show_reg(char *str)
{
    const unsigned int *aesdma_base  = (void *)CONFIG_RIU_BASE_ADDRESS + (AESDMA_BASE_ADDR << 1);
    const unsigned int *aesdma2_base = (void *)CONFIG_RIU_BASE_ADDRESS + (AESDMA2_BASE_ADDR << 1);
    const unsigned int *rng_base     = (void *)CONFIG_RIU_BASE_ADDRESS + (RNG_BASE_ADDR << 1);
    char *              cursor       = str;
    int                 i            = 0;
    int                 pg_size      = 4096;

    cursor += snprintf(cursor, pg_size, "------------------------------------------------------------\n");
    cursor += snprintf(cursor, pg_size, "| Raw Register State                                       |\n");
    cursor += snprintf(cursor, pg_size, "------------------------------------------------------------\n");
    cursor += snprintf(cursor, pg_size, "AESDMA:%#04x\n", AESDMA_BASE_ADDR >> 8);
    for (i = 0; i < 0x80; i++)
    {
        if ((i == 0) || ((i % 8) == 0))
        {
            cursor += snprintf(cursor, pg_size, "%02x:", i);
        }

        cursor += snprintf(cursor, pg_size, " 0x%04x", *(aesdma_base + i));

        if (((i + 1) % 8) == 0)
        {
            cursor += snprintf(cursor, pg_size, "\n");
        }
    }
    cursor += snprintf(cursor, pg_size, "AESDMA2:%#04x\n", AESDMA2_BASE_ADDR >> 8);
    for (i = 0; i < 0x40; i++)
    {
        if ((i == 0) || ((i % 8) == 0))
        {
            cursor += snprintf(cursor, pg_size, "%02x:", i);
        }

        cursor += snprintf(cursor, pg_size, " 0x%04x", *(aesdma2_base + i));

        if (((i + 1) % 8) == 0)
        {
            cursor += snprintf(cursor, pg_size, "\n");
        }
    }
    cursor += snprintf(cursor, pg_size, "RNG:%#04x\n", RNG_BASE_ADDR >> 8);
    for (i = 0; i < 0x40; i++)
    {
        if ((i == 0) || ((i % 8) == 0))
        {
            cursor += snprintf(cursor, pg_size, "%02x:", i);
        }

        cursor += snprintf(cursor, pg_size, " 0x%04x", *(rng_base + i));

        if (((i + 1) % 8) == 0)
        {
            cursor += snprintf(cursor, pg_size, "\n");
        }
    }
    return cursor - str;
}

ssize_t sgs_aesdma_debug_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t n)
{
    int enable = 1;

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
        debug_options |= SHOW_HELP;
    }
    else if (!strncmp("state", buf, strlen("state")))
    {
        if (enable)
        {
            debug_options |= BASIC_STATE;
        }
        else
        {
            debug_options &= ~BASIC_STATE;
        }
    }
    else if (!strncmp("statistic", buf, strlen("statistic")))
    {
        if (enable)
        {
            debug_options |= STATISTICS;
        }
        else
        {
            debug_options &= ~STATISTICS;
        }
    }
    else if (!strncmp("reg", buf, strlen("reg")))
    {
        if (enable)
        {
            debug_options |= DUMP_REG;
        }
        else
        {
            debug_options &= ~DUMP_REG;
        }
    }
    else
    {
        return -EINVAL;
    }

    return n;
}

ssize_t sgs_aesdma_debug_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    int fill = 0;

    if ((!debug_options) || (debug_options & SHOW_HELP))
    {
        debug_options &= ~SHOW_HELP;
        fill += snprintf(buf + fill, 4096, help_msg);
        return fill;
    }

    if (debug_options & BASIC_STATE)
    {
        fill += show_state(buf + fill);
    }

    if (debug_options & STATISTICS)
    {
        fill += show_statistic(buf + fill);
    }

    if (debug_options & DUMP_REG)
    {
        fill += show_reg(buf + fill);
    }

    return fill;
}
static DEVICE_ATTR(debug, 0644, sgs_aesdma_debug_show, sgs_aesdma_debug_store);

int drv_aesdma_debugsys_init(void)
{
    int ret = 0;

    ret = alloc_chrdev_region(&debug_devt, 0, 1, "aesdma");
    if (ret)
    {
        drv_aesdma_log_error("failed to alloc aesdma char device (%d)\n", ret);
        goto fail0;
    }

    if (!sgs_class)
    {
        sgs_class = msys_get_sysfs_class();
    }
    debug_dev = device_create(sgs_class, NULL, debug_devt, NULL, "aesdma");
    if (IS_ERR(debug_dev))
    {
        goto fail1;
    }
    device_create_file(debug_dev, &dev_attr_debug);
    return DRV_AESDMA_SUCCESS;

fail1:
    unregister_chrdev_region(debug_devt, 1);
fail0:
    return DRV_AESDMA_FAIL;
}

void drv_aesdma_debugsys_deinit(void)
{
    device_remove_file(debug_dev, &dev_attr_debug);
    device_destroy(sgs_class, debug_devt);
    unregister_chrdev_region(debug_devt, 1);
}
