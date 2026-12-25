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

#include <linux/device.h>
#include "drv_aesdma_internal.h"
#include "drv_aesdma.h"
#include "hal_aesdma.h"

static ssize_t aesdma_debug_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    char *p_buf  = (char *)buf;
    char *p_val  = NULL;
    char *p_name = NULL;

    if (NULL == buf)
    {
        goto aesdma_debug_usage;
    }

    while (1)
    {
        p_name = strsep(&p_buf, "=");
#ifdef SUPPORT_DRV_AESDMA_RNG_INIT
        if (p_name != NULL && strlen(p_name) == 3 && strncmp(p_name, "rng", strlen("rng")) == 0)
        {
            unsigned long num;
            p_val = strsep(&p_buf, " ");
            if (NULL == p_val)
            {
                goto aesdma_debug_usage;
            }
            num = CamOsStrtoul(p_val, NULL, 10);
            if (!drv_aesdma_set_feature(DRV_AESDMA_FEATURE_RNG_INIT, num))
            {
                if (drv_aesdma_get_feature(DRV_AESDMA_FEATURE_RNG_INIT) == num)
                {
                    drv_aesdma_log_error("[%s %d] Set rng_init %lu SUCCESS \r\n", __FUNCTION__, __LINE__, num);
                }
            }

            if (NULL == p_buf)
            {
                break;
            }
        }
#endif /* SUPPORT_DRV_AESDMA_RNG_INIT */

#ifdef SUPPORT_DRV_AESDMA_SCA
        if (p_name != NULL && strlen(p_name) == 3 && strncmp(p_name, "sca", strlen("sca")) == 0)
        {
            unsigned long num;
            p_val = strsep(&p_buf, " ");
            if (NULL == p_val)
            {
                goto aesdma_debug_usage;
            }
            num = CamOsStrtoul(p_val, NULL, 10);
            if (!drv_aesdma_set_feature(DRV_AESDMA_FEATURE_SCA, num))
            {
                if (drv_aesdma_get_feature(DRV_AESDMA_FEATURE_SCA) == num)
                {
                    drv_aesdma_log_error("[%s %d] Set sca %lu SUCCESS \r\n", __FUNCTION__, __LINE__, num);
                }
            }

            if (NULL == p_buf)
            {
                break;
            }
        }
#endif /* SUPPORT_DRV_AESDMA_SCA */

#ifdef SUPPORT_DRV_AESDMA_MCG
        if (p_name != NULL && strlen(p_name) == 3 && strncmp(p_name, "mcg", strlen("mcg")) == 0)
        {
            unsigned long num;
            p_val = strsep(&p_buf, " ");
            if (NULL == p_val)
            {
                goto aesdma_debug_usage;
            }
            num = CamOsStrtoul(p_val, NULL, 10);
            if (!drv_aesdma_set_feature(DRV_AESDMA_FEATURE_MCG, num))
            {
                if (drv_aesdma_get_feature(DRV_AESDMA_FEATURE_MCG) == num)
                {
                    drv_aesdma_log_error("[%s %d] Set mcg %lu SUCCESS \r\n", __FUNCTION__, __LINE__, num);
                }
            }

            if (NULL == p_buf)
            {
                break;
            }
        }
#endif /* SUPPORT_DRV_AESDMA_MCG */

#ifdef SUPPORT_DRV_AESDMA_PA
        if (p_name != NULL && strlen(p_name) == 2 && strncmp(p_name, "pa", strlen("pa")) == 0)
        {
            unsigned long num;
            p_val = strsep(&p_buf, " ");
            if (NULL == p_val)
            {
                goto aesdma_debug_usage;
            }
            num = CamOsStrtoul(p_val, NULL, 10);
            if (!drv_aesdma_set_feature(DRV_AESDMA_FEATURE_PA, num))
            {
                if (drv_aesdma_get_feature(DRV_AESDMA_FEATURE_PA) == num)
                {
                    drv_aesdma_log_error("[%s %d] Set pa %lu SUCCESS \r\n", __FUNCTION__, __LINE__, num);
                }
            }

            if (NULL == p_buf)
            {
                break;
            }
        }
#endif /* SUPPORT_DRV_AESDMA_PA */

#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
        if (p_name != NULL && strlen(p_name) == 10 && strncmp(p_name, "mround_num", strlen("mround_num")) == 0)
        {
            unsigned int num;
            p_val = strsep(&p_buf, " ");
            if (NULL == p_val)
            {
                goto aesdma_debug_usage;
            }
            num = CamOsStrtoul(p_val, NULL, 10);
            if (!drv_aesdma_set_feature(DRV_AESDMA_FEATURE_MROUND, num))
            {
                if (drv_aesdma_get_feature(DRV_AESDMA_FEATURE_MROUND) == num)
                {
                    drv_aesdma_log_error("[%s %d] Set mround_num %d SUCCESS \r\n", __FUNCTION__, __LINE__, num);
                }
            }

            if (NULL == p_buf)
            {
                break;
            }
        }
#endif /* SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND */

#ifndef CONFIG_SGS_AESDMA_OPTEE
        if (p_name != NULL && strlen(p_name) == 8 && strcmp(p_name, "wadr_irq") == 0)
        {
            unsigned long num;
            p_val = strsep(&p_buf, " ");
            if (NULL == p_val)
            {
                goto aesdma_debug_usage;
            }
            num = CamOsStrtoul(p_val, NULL, 10);
            if (num == drv_aesdma_get_irq_state_index(HAL_AESDMA_IRQ_INDEX_WADR_ERR))
            {
                drv_aesdma_log_error("[%s %d] Already set wadr_irq %lu SUCCESS\r\n", __FUNCTION__, __LINE__, num);
            }
            else
            {
                if (!drv_aesdma_set_irq_state_index(HAL_AESDMA_IRQ_INDEX_WADR_ERR, num))
                {
                    if (drv_aesdma_get_irq_state_index(HAL_AESDMA_IRQ_INDEX_WADR_ERR) == num)
                    {
                        drv_aesdma_log_error("[%s %d] Set wadr_irq %lu SUCCESS \r\n", __FUNCTION__, __LINE__, num);
                    }
                }
            }

            if (NULL == p_buf)
            {
                break;
            }
        }

        if (p_name != NULL && strlen(p_name) == 6 && strcmp(p_name, "ps_irq") == 0)
        {
            unsigned long num;
            p_val = strsep(&p_buf, " ");
            if (NULL == p_val)
            {
                goto aesdma_debug_usage;
            }
            num = CamOsStrtoul(p_val, NULL, 10);
            if (num == drv_aesdma_get_irq_state_index(HAL_AESDMA_IRQ_INDEX_PS))
            {
                drv_aesdma_log_error("[%s %d] Already set ps_irq %lu SUCCESS\r\n", __FUNCTION__, __LINE__, num);
            }
            else
            {
                if (!drv_aesdma_set_irq_state_index(HAL_AESDMA_IRQ_INDEX_PS, num))
                {
                    if (drv_aesdma_get_irq_state_index(HAL_AESDMA_IRQ_INDEX_PS) == num)
                    {
                        drv_aesdma_log_error("[%s %d] Set ps_irq %lu SUCCESS \r\n", __FUNCTION__, __LINE__, num);
                    }
                }
            }

            if (NULL == p_buf)
            {
                break;
            }
        }
#endif /* CONFIG_SGS_AESDMA_OPTEE */

        if (p_name != NULL && strlen(p_name) == 16
            && strncmp(p_name, "aesdma_clk_state", strlen("aesdma_clk_state")) == 0)
        {
            unsigned long num;
            p_val = strsep(&p_buf, " ");
            if (NULL == p_val)
            {
                goto aesdma_debug_usage;
            }
            num = CamOsStrtoul(p_val, NULL, 10);
            if (!drv_aesdma_set_clk_state_index(HAL_AESDMA_CLK_INDEX_AESDMA, num))
            {
                if (drv_aesdma_get_clk_state_index(HAL_AESDMA_CLK_INDEX_AESDMA) == num)
                {
                    drv_aesdma_log_error("[%s %d] Set aesdma_clk_state %lu SUCCESS \r\n", __FUNCTION__, __LINE__, num);
                }
            }

            if (NULL == p_buf)
            {
                break;
            }
        }

        if (p_name != NULL && strlen(p_name) == 15
            && strncmp(p_name, "aesdma_clk_freq", strlen("aesdma_clk_freq")) == 0)
        {
            unsigned long num;
            p_val = strsep(&p_buf, " ");
            if (NULL == p_val)
            {
                goto aesdma_debug_usage;
            }
            num = CamOsStrtoul(p_val, NULL, 10);
            if (!drv_aesdma_set_clk_freq_index(HAL_AESDMA_CLK_INDEX_AESDMA, num))
            {
                if (drv_aesdma_get_clk_freq_index(HAL_AESDMA_CLK_INDEX_AESDMA) == num)
                {
                    drv_aesdma_log_error("[%s %d] Set aesdma_clk_freq %lu SUCCESS \r\n", __FUNCTION__, __LINE__, num);
                }
            }

            if (NULL == p_buf)
            {
                break;
            }
        }

        if (p_name != NULL && strlen(p_name) == 13 && strncmp(p_name, "rng_clk_state", strlen("rng_clk_state")) == 0)
        {
            unsigned long num;
            p_val = strsep(&p_buf, " ");
            if (NULL == p_val)
            {
                goto aesdma_debug_usage;
            }
            num = CamOsStrtoul(p_val, NULL, 10);
            if (!drv_aesdma_set_clk_state_index(HAL_AESDMA_CLK_INDEX_RNG, num))
            {
                if (drv_aesdma_get_clk_state_index(HAL_AESDMA_CLK_INDEX_RNG) == num)
                {
                    drv_aesdma_log_error("[%s %d] Set rng_clk_state %lu SUCCESS \r\n", __FUNCTION__, __LINE__, num);
                }
            }

            if (NULL == p_buf)
            {
                break;
            }
        }

        if (p_name != NULL && strlen(p_name) == 12 && strncmp(p_name, "rng_clk_freq", strlen("rng_clk_freq")) == 0)
        {
            unsigned long num;
            p_val = strsep(&p_buf, " ");
            if (NULL == p_val)
            {
                goto aesdma_debug_usage;
            }
            num = CamOsStrtoul(p_val, NULL, 10);
            if (!drv_aesdma_set_clk_freq_index(HAL_AESDMA_CLK_INDEX_RNG, num))
            {
                if (drv_aesdma_get_clk_freq_index(HAL_AESDMA_CLK_INDEX_RNG) == num)
                {
                    drv_aesdma_log_error("[%s %d] Set rng_clk_freq %lu SUCCESS \r\n", __FUNCTION__, __LINE__, num);
                }
            }

            if (NULL == p_buf)
            {
                break;
            }
        }

        if (p_name != NULL && strlen(p_name) == 16
            && strncmp(p_name, "skcipher_timeout", strlen("skcipher_timeout")) == 0)
        {
            unsigned long num;
            p_val = strsep(&p_buf, " ");
            if (NULL == p_val)
            {
                goto aesdma_debug_usage;
            }
            num = CamOsStrtoul(p_val, NULL, 10);

            drv_aesdma_set_skcipher_timeout(num);
            if (drv_aesdma_get_skcipher_timeout() == num)
            {
                drv_aesdma_log_error("[%s %d] Set skcipher_timeout %lu SUCCESS \r\n", __FUNCTION__, __LINE__, num);
            }

            if (NULL == p_buf)
            {
                break;
            }
        }

        if (p_name != NULL && strlen(p_name) == 16
            && strncmp(p_name, "akcipher_timeout", strlen("akcipher_timeout")) == 0)
        {
            unsigned long num;
            p_val = strsep(&p_buf, " ");
            if (NULL == p_val)
            {
                goto aesdma_debug_usage;
            }
            num = CamOsStrtoul(p_val, NULL, 10);

            drv_aesdma_set_akcipher_timeout(num);
            if (drv_aesdma_get_akcipher_timeout() == num)
            {
                drv_aesdma_log_error("[%s %d] Set akcipher_timeout %lu SUCCESS \r\n", __FUNCTION__, __LINE__, num);
            }

            if (NULL == p_buf)
            {
                break;
            }
        }

        if (p_name != NULL && strlen(p_name) == 12 && strncmp(p_name, "hash_timeout", strlen("hash_timeout")) == 0)
        {
            unsigned long num;
            p_val = strsep(&p_buf, " ");
            if (NULL == p_val)
            {
                goto aesdma_debug_usage;
            }
            num = CamOsStrtoul(p_val, NULL, 10);

            drv_aesdma_set_hash_timeout(num);
            if (drv_aesdma_get_hash_timeout() == num)
            {
                drv_aesdma_log_error("[%s %d] Set hash_timeout %lu SUCCESS \r\n", __FUNCTION__, __LINE__, num);
            }

            if (NULL == p_buf)
            {
                break;
            }
        }

        if (p_name != NULL && strlen(p_name) == 9 && strncmp(p_name, "log_level", strlen("log_level")) == 0)
        {
            unsigned long num;
            p_val = strsep(&p_buf, " ");
            if (NULL == p_val)
            {
                goto aesdma_debug_usage;
            }
            num = CamOsStrtoul(p_val, NULL, 10);
            if (!drv_aesdma_set_log_level(num))
            {
                if (drv_aesdma_get_log_level() == num)
                {
                    drv_aesdma_log_error("[%s %d] Set log_level %lu SUCCESS \r\n", __FUNCTION__, __LINE__, num);
                }
            }

            if (NULL == p_buf)
            {
                break;
            }
        }

        if (p_name == NULL)
        {
            goto aesdma_debug_usage;
        }
    }

    return count;

aesdma_debug_usage:
    CamOsPrintf("aesdma debug node usage:\n");
    CamOsPrintf("echo rng=1 > /sys/bus/platform/devices/soc/soc:aesdma/debug   <start rng init>\n");
    CamOsPrintf("echo sca=1 > /sys/bus/platform/devices/soc/soc:aesdma/debug   <open sca function>\n");
    CamOsPrintf("echo mcg=1 > /sys/bus/platform/devices/soc/soc:aesdma/debug   <open mcg function>\n");
    CamOsPrintf("echo pa=1  > /sys/bus/platform/devices/soc/soc:aesdma/debug   <open pa function>\n");
    CamOsPrintf(
        "echo mround_num=0  > /sys/bus/platform/devices/soc/soc:aesdma/debug   <set multi_round_num, 0: DISABLE; "
        "1/2/3:mround_num>\n");

#ifndef CONFIG_SGS_AESDMA_OPTEE
    CamOsPrintf("echo wadr_irq=1 > /sys/bus/platform/devices/soc/soc:aesdma/debug   <open aes interrupt>\n");
    CamOsPrintf("echo ps_irq=1 > /sys/bus/platform/devices/soc/soc:aesdma/debug   <open sha/rsa interrupt>\n");
#endif /* CONFIG_SGS_AESDMA_OPTEE */

    CamOsPrintf("echo aesdma_clk_state=1 > /sys/bus/platform/devices/soc/soc:aesdma/debug   <open aesdma clk>\n");
    CamOsPrintf(
        "echo aesdma_clk_freq=216000000 > /sys/bus/platform/devices/soc/soc:aesdma/debug   <set aesdma frequency>\n");
    CamOsPrintf("echo rng_clk_state=1 > /sys/bus/platform/devices/soc/soc:aesdma/debug   <open rng clk>\n");
    CamOsPrintf("echo rng_clk_freq=288000000 > /sys/bus/platform/devices/soc/soc:aesdma/debug   <set rng frequency>\n");
    CamOsPrintf(
        "echo skcipher_timeout=5000 > /sys/bus/platform/devices/soc/soc:aesdma/debug   <set skcipher timeout "
        "value(ms)>\n");
    CamOsPrintf(
        "echo akcipher_timeout=5000 > /sys/bus/platform/devices/soc/soc:aesdma/debug   <set akcipher timeout "
        "value(ms)>\n");
    CamOsPrintf(
        "echo hash_timeout=5000 > /sys/bus/platform/devices/soc/soc:aesdma/debug   <set hash timeout value(ms)>\n");
    CamOsPrintf("echo log_level=3 > /sys/bus/platform/devices/soc/soc:aesdma/debug   <set log_level to debug>\n");
    CamOsPrintf("\n");
    return count;
}

static ssize_t aesdma_debug_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    char *str     = buf;
    int   pg_size = 4096;

    str += snprintf(str, pg_size, "============================= AESDMA IP ATTR ===============================\n");
#ifdef SUPPORT_DRV_AESDMA_RNG_INIT
    str += snprintf(str, pg_size, "rng_init : %s\n",
                    drv_aesdma_get_feature(DRV_AESDMA_FEATURE_RNG_INIT) ? "ENABLE" : "DISABLE");
#endif
#ifdef SUPPORT_DRV_AESDMA_SCA
    str += snprintf(str, pg_size, "sca : %s\n", drv_aesdma_get_feature(DRV_AESDMA_FEATURE_SCA) ? "ENABLE" : "DISABLE");
#endif
#ifdef SUPPORT_DRV_AESDMA_MCG
    str += snprintf(str, pg_size, "mcg : %s\n", drv_aesdma_get_feature(DRV_AESDMA_FEATURE_MCG) ? "ENABLE" : "DISABLE");
#endif
#ifdef SUPPORT_DRV_AESDMA_PA
    str += snprintf(str, pg_size, "pa : %s\n", drv_aesdma_get_feature(DRV_AESDMA_FEATURE_PA) ? "ENABLE" : "DISABLE");
#endif
#ifdef SUPPORT_DRV_SKCIPHER_MULTIPLE_ROUND
    str += snprintf(str, pg_size, "mround_num : %d\n", drv_aesdma_get_feature(DRV_AESDMA_FEATURE_MROUND));
#endif

#ifndef CONFIG_SGS_AESDMA_OPTEE
    str += snprintf(str, pg_size, "============================= AESDMA IRQS ==================================\n");
    str += snprintf(str, pg_size, "aesdma_irq_nums : %d\n", HAL_AESDMA_IRQS_NUM_MAX);
    str += snprintf(str, pg_size, "wadr_err_irq state : %s,interrupt number : %u\n",
                    drv_aesdma_get_irq_state_index(HAL_AESDMA_IRQ_INDEX_WADR_ERR) ? "ENABLE" : "DISABLE",
                    drv_aesdma_get_irq_index(HAL_AESDMA_IRQ_INDEX_WADR_ERR));
    str += snprintf(str, pg_size, "ps_irq       state : %s,interrupt number : %u\n",
                    drv_aesdma_get_irq_state_index(HAL_AESDMA_IRQ_INDEX_PS) ? "ENABLE" : "DISABLE",
                    drv_aesdma_get_irq_index(HAL_AESDMA_IRQ_INDEX_PS));
#endif /* CONFIG_SGS_AESDMA_OPTEE */

    str += snprintf(str, pg_size, "============================= AESDMA CLKS ==================================\n");
    str += snprintf(str, pg_size, "aesdma_clk_nums : %d\n", HAL_AESDMA_CLKS_NUM_MAX);
    str += snprintf(str, pg_size, "aesdma_clk   state : %s,freq : %lu\n",
                    drv_aesdma_get_clk_state_index(HAL_AESDMA_CLK_INDEX_AESDMA) ? "ENABLE" : "DISABLE",
                    drv_aesdma_get_clk_freq_index(HAL_AESDMA_CLK_INDEX_AESDMA));
    str += snprintf(str, pg_size, "rng_clk      state : %s,freq : %lu\n",
                    drv_aesdma_get_clk_state_index(HAL_AESDMA_CLK_INDEX_RNG) ? "ENABLE" : "DISABLE",
                    drv_aesdma_get_clk_freq_index(HAL_AESDMA_CLK_INDEX_RNG));
    str += snprintf(str, pg_size, "============================= CALCULATE COUNT ===============================\n");
    str += snprintf(str, pg_size, "skcipher_count : %lld\n", drv_aesdma_get_skcipher_count());
    str += snprintf(str, pg_size, "hash_count : %lld\n", drv_aesdma_get_hash_count());
    str += snprintf(str, pg_size, "akcipher_count : %lld\n", drv_aesdma_get_akcipher_count());
    str += snprintf(str, pg_size, "rng_count : %lld\n", drv_aesdma_get_rng_count());
    str += snprintf(str, pg_size, "============================= TIMEOUT INFO ===============================\n");
    str += snprintf(str, pg_size, "skcipher_timeout : %d\n", drv_aesdma_get_skcipher_timeout());
    str += snprintf(str, pg_size, "hash_timeout : %d\n", drv_aesdma_get_hash_timeout());
    str += snprintf(str, pg_size, "akcipher_timeout : %d\n", drv_aesdma_get_akcipher_timeout());
    str += snprintf(str, pg_size, "============================= OTHER ========================================\n");
    str += snprintf(str, pg_size, "log_level : %d\n", drv_aesdma_get_log_level());

    return str - buf;
}

static DEVICE_ATTR(debug, S_IRUSR | S_IWUSR, aesdma_debug_show, aesdma_debug_store);

static struct attribute *drv_aesdma_attr[] = {
    &dev_attr_debug.attr,
    NULL,
};

struct attribute_group drv_aesdma_debug_attr_grp = {
    .attrs = drv_aesdma_attr,
};
