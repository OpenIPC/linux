/*
 * drv_keypad.c- Sgs
 *
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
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

#include <linux/platform_device.h>
#include <linux/interrupt.h>
#include <linux/of_irq.h>
#include <linux/irq.h>
#include <linux/vmalloc.h>
#include <linux/of.h>
#include <linux/kernel.h>
#include <linux/err.h>
#include <linux/proc_fs.h>
#include <linux/input.h>
#include <linux/of_platform.h>
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/slab.h>
#include <linux/bitops.h>

#include <ms_platform.h>
#include "hal_keypad.h"
#include "gpio.h"
#include "drv_gpio.h"
#include "padmux.h"

#define CONFIG_WORKQUEL
#define CONFIG_KEYPADTS

#define DEBUG_FORCE_IRQ (0) // clear keypad force in isr

static U32 debug_msg = FALSE; // TRUE or FALSE

#define DRV_KEYPAD_DEBUG(format, args...) \
    do                                    \
    {                                     \
        if (debug_msg)                    \
            printk(format, ##args);       \
    } while (0)
#define DRV_KEYPAD_ERROR(format, args...) \
    do                                    \
    {                                     \
        printk(format, ##args);           \
    } while (0)

#define DEFAULT_DEBOUNCE_TIME 5        // ms unit
#define KEYPADINPUTCLK        12000000 // 12M
#define KEYPADADJUSTCLK       32000    // 32khz

/* ms unit. max.170(form designer)-min.42(form net) (0x1f0-0x7c) */
#define KEYPAD_ALIGNTIMELENGTH 100 // 0x64

/**
 * drv_keypadcalc_debounce - returns debounce num access to clk
 * @clk: clk of keypad
 *
 * debounce time = (setting number) * 4096 / (clk)
 * Return value of this function set to register glitch time num
 */
#define drv_keypadcalc_DEBOUNCE(clk) (clk * DEFAULT_DEBOUNCE_TIME / 4096 / 1000)

/**
 * drv_keypadcalc_scanrate - returns scanrate num access to scanclk
 * @scanclk: clk of keypad adjust CLK
 *
 * scan_rate time = (input clk rate) / (setting number +1).
 * Return value of this function set to register scan_rate time num.
 */
#define drv_keypadcalc_SCANRATE(scanclk) (KEYPADINPUTCLK / scanclk - 1)

/**
 * drv_keypadcalc_ALIGN - returns align num access to ALIGN_NUM
 * @ALIGN_NUM: time of align(ms unit).
 *
 * Align time length is (setting number) / (deglitch function clock);
 * When testing FPGA ,the align time length is (setting number) * 4096 / (FPGA clk);
 * Return value of this function set to register scan_rate time num.
 */
#define drv_keypadcalc_ALIGN(ALIGN_NUM) (ALIGN_NUM * KEYPADINPUTCLK / 4096 / 1000)

#define drv_CHECK_TABLE(row, col)                                                             \
    {                                                                                         \
        do                                                                                    \
        {                                                                                     \
            if (row >= KEYPAD_MAXROWNUM || col >= KEYPAD_MAXROWNUM)                           \
            {                                                                                 \
                printk(KERN_ERR "%s %d[row,col][%d,%d]\n", __FUNCTION__, __LINE__, row, col); \
                return 0;                                                                     \
            }                                                                                 \
        } while (0);                                                                          \
    }

S32 drv_keypad_init(struct ms_keypad_drvdata *ddata);

#ifdef CONFIG_KEYPADTS
static U32 keypad_desc[KEYPAD_MAXROWNUM][KEYPAD_MAXCOLNUM] = {};

#else

static U32 keypad_desc[KEYPAD_MAXROWNUM][KEYPAD_MAXCOLNUM] = {
    {KEY_ESC, KEY_8, KEY_W, KEY_P, KEY_F, KEY_GRAVE, KEY_N, KEY_SPACE},
    {KEY_1, KEY_9, KEY_E, KEY_LEFTBRACE, KEY_G, KEY_LEFTSHIFT, KEY_M, KEY_CAPSLOCK},
    {KEY_2, KEY_0, KEY_R, KEY_RIGHTBRACE, KEY_H, KEY_BACKSLASH, KEY_COMMA, KEY_F1},
    {KEY_3, KEY_MINUS, KEY_T, KEY_ENTER, KEY_J, KEY_Z, KEY_DOT, KEY_F2},
    {KEY_4, KEY_EQUAL, KEY_Y, KEY_LEFTCTRL, KEY_K, KEY_X, KEY_SLASH, KEY_F3},
    {KEY_5, KEY_BACKSPACE, KEY_U, KEY_A, KEY_L, KEY_C, KEY_RIGHTSHIFT, KEY_F4},
    {KEY_6, KEY_TAB, KEY_I, KEY_S, KEY_SEMICOLON, KEY_V, KEY_KPASTERISK, KEY_F5},
    {KEY_7, KEY_Q, KEY_O, KEY_D, KEY_APOSTROPHE, KEY_B, KEY_LEFTALT, KEY_F6},
};

#endif

static int drv_keypad_clk(struct platform_device *pdev, bool clkon);

/********************************keypad clock*************************************/

static ssize_t keypad_show(struct device *dev, struct device_attribute *attr, char *buf)
{
    struct platform_device *  pdev  = to_platform_device(dev);
    struct ms_keypad_drvdata *ddata = platform_get_drvdata(pdev);
    // ssize_t error;
    char *str = buf;
    char *end = buf + PAGE_SIZE * 2;

    str += CamOsSnprintf(str, end - str, "======================== Keypad Msg ========================\n");
    str += CamOsSnprintf(str, end - str, "Irq_num : %u\n", ddata->data->irq);
    str += CamOsSnprintf(str, end - str, "mode : %u\n", ddata->data->modesel);
    str += CamOsSnprintf(str, end - str, "debounce : %u\n", ddata->data->debounce);
    str += CamOsSnprintf(str, end - str, "submode(for mode3) : %u\n", ddata->data->submode);
    str += CamOsSnprintf(str, end - str, "standard : %u\n", ddata->pdata->ms_keypadts->keypad_standard);
    str += CamOsSnprintf(str, end - str, "row : %u\n", ddata->data->row);
    str += CamOsSnprintf(str, end - str, "col : %u\n", ddata->data->col);
    str += CamOsSnprintf(str, end - str, "rawstatus : %u\n", ddata->data->rawstatus);
    str += CamOsSnprintf(str, end - str, "scan clock : %u\n", ddata->data->scanclk);

    str += CamOsSnprintf(str, end - str, "===================== Keypad Extra Msg =====================\n");
    str += CamOsSnprintf(str, end - str, "align : %hd\n", ddata->data->align);

    str += CamOsSnprintf(str, end - str, "======================== Keypad Msg ========================\n");
    return (str - buf);
}
static ssize_t keypad_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
    struct platform_device *  pdev     = to_platform_device(dev);
    struct ms_keypad_drvdata *ddata    = platform_get_drvdata(pdev);
    U8                        initflag = 0;
    if (NULL != buf)
    {
        char *pBuf  = (char *)buf;
        char *p_val = NULL;
        char *pName = NULL;
        while (1)
        {
            pName = strsep(&pBuf, "=");
            if (pName != NULL && strncmp(pName, "mode", 4) == 0)
            {
                p_val = strsep(&pBuf, " ");
                if (NULL == p_val)
                    goto printf_usage;
                ddata->data->modesel = CamOsStrtol(p_val, NULL, 10);
                if (NULL == pBuf)
                {
                    initflag = 1;
                    break;
                }
            }
            else if (pName != NULL && strncmp(pName, "clk", 3) == 0)
            {
                int num;
                p_val = strsep(&pBuf, " ");
                if (NULL == p_val)
                    goto printf_usage;
                num = CamOsStrtol(p_val, NULL, 10);
                if (num == 0 || num == 1)
                {
                    drv_keypad_clk(pdev, num);
                    pr_info("keypad clk set seccess.\n");
                }
                if (NULL == pBuf)
                {
                    break;
                }
            }
            else if (pName != NULL && strncmp(pName, "debounce", 8) == 0)
            {
                p_val = strsep(&pBuf, " ");
                if (NULL == p_val)
                    goto printf_usage;
                ddata->data->debounce = CamOsStrtol(p_val, NULL, 10);
                if (NULL == pBuf)
                {
                    initflag = 1;
                    break;
                }
            }
            else if (pName != NULL && strncmp(pName, "scanclk", 7) == 0)
            {
                p_val = strsep(&pBuf, " ");
                if (NULL == p_val)
                    goto printf_usage;
                ddata->data->scanclk = CamOsStrtol(p_val, NULL, 10);
                if (NULL == pBuf)
                {
                    initflag = 1;
                    break;
                }
            }
            else if (pName != NULL && strncmp(pName, "force", 5) == 0)
            {
                p_val = strsep(&pBuf, " ");
                if (NULL == p_val)
                    goto printf_usage;
                ddata->data->force = CamOsStrtol(p_val, NULL, 10);
                if (NULL == pBuf)
                {
                    initflag = 1;
                    break;
                }
            }
            else if (pName != NULL && strncmp(pName, "dbg", 3) == 0)
            {
                p_val = strsep(&pBuf, " ");
                if (NULL == p_val)
                {
                    goto printf_usage;
                }
                debug_msg = CamOsStrtol(p_val, NULL, 10);
                if (debug_msg != 0)
                {
                    debug_msg = 1;
                }
                pr_info("keypad_store change debugmsg = %d\n", debug_msg);
                if (NULL == pBuf)
                    break;
            }
            else if (pName != NULL && strncmp(pName, "submode", 7) == 0)
            {
                p_val = strsep(&pBuf, " ");
                if (NULL == p_val)
                    goto printf_usage;
                ddata->data->submode = CamOsStrtol(p_val, NULL, 10);
                if (NULL == pBuf)
                {
                    initflag = 1;
                    break;
                }
            }
            else if (pName != NULL && strncmp(pName, "standard", 8) == 0)
            {
                p_val = strsep(&pBuf, " ");
                if (NULL == p_val)
                {
                    goto printf_usage;
                }
                ddata->pdata->ms_keypadts->keypad_standard = CamOsStrtol(p_val, NULL, 10);
                switch (ddata->pdata->ms_keypadts->keypad_standard)
                {
                    case E_KP_STANDARD_MODE_7x7:
                    case E_KP_STANDARD_MODE_7x7_2:
                        ddata->data->row = STANDARD_KEYPADNUM_7;
                        ddata->data->col = STANDARD_KEYPADNUM_7;
                        break;
                    case E_KP_STANDARD_MODE_6x6:
                        ddata->data->row = STANDARD_KEYPADNUM_6;
                        ddata->data->col = STANDARD_KEYPADNUM_6;
                        break;
                    case E_KP_STANDARD_MODE_5x5:
                    case E_KP_STANDARD_MODE_5x5_2:
                        ddata->data->row = STANDARD_KEYPADNUM_5;
                        ddata->data->col = STANDARD_KEYPADNUM_5;
                        break;
                    case E_KP_STANDARD_MODE_4x4:
                        ddata->data->row = STANDARD_KEYPADNUM_4;
                        ddata->data->col = STANDARD_KEYPADNUM_4;
                        break;
                    case E_KP_STANDARD_MODE_3x3:
                        ddata->data->row = STANDARD_KEYPADNUM_3;
                        ddata->data->col = STANDARD_KEYPADNUM_3;
                        break;
                    default:
                        pr_info("[notice] KeyPad standard select failed\n");
                        return KEYPAD_FAILED;
                        break;
                }
                if (NULL == pBuf)
                {
                    initflag = 1;
                    break;
                }
            }
            else if (pName != NULL && strncmp(pName, "row", 3) == 0)
            {
                p_val = strsep(&pBuf, " ");
                if (NULL == p_val)
                {
                    goto printf_usage;
                }
                ddata->data->row = CamOsStrtol(p_val, NULL, 10);
                if (NULL == pBuf)
                {
                    initflag = 1;
                    break;
                }
            }
            else if (pName != NULL && strncmp(pName, "col", 3) == 0)
            {
                p_val = strsep(&pBuf, " ");
                if (NULL == p_val)
                {
                    goto printf_usage;
                }
                ddata->data->col = CamOsStrtol(p_val, NULL, 10);
                if (NULL == pBuf)
                {
                    initflag = 1;
                    break;
                }
            }
            else if (pName != NULL && strncmp(pName, "raw", 3) == 0)
            {
                p_val = strsep(&pBuf, " ");
                if (NULL == p_val)
                {
                    goto printf_usage;
                }
                ddata->data->rawstatus = CamOsStrtol(p_val, NULL, 10);
                if (NULL == pBuf)
                {
                    initflag = 1;
                    break;
                }
            }
            else if (pName != NULL && strncmp(pName, "align", 5) == 0)
            {
                p_val = strsep(&pBuf, " ");
                if (NULL == p_val)
                {
                    goto printf_usage;
                }
                ddata->data->align = CamOsStrtol(p_val, NULL, 10);
                if (NULL == pBuf)
                {
                    initflag = 1;
                    break;
                }
            }
            else
                goto printf_usage;
        }
    }
    else
        goto printf_usage;

    if (initflag == 1)
    {
        drv_keypad_init(ddata);
        pr_info("keypad_store call drv_keypad_init success\n");
    }
    return count;

// /sys/bus/platform/devices/1f201400.keypad/   -->P5
// /sys/bus/platform/devices/1f201400.keypad/   -->P3
printf_usage:
    pr_info("keypad_store usage for example:\n");
    pr_info("   echo debounce=xx > keypad\n");
    pr_info("   echo dbg=xx > keypad\n");
    pr_info("   echo debounce=xx dbg=xx > keypad\n");
    return count;
}

static DEVICE_ATTR(keypad, S_IWUSR | S_IRUGO, keypad_show, keypad_store);

/**************************************keypad clock*******************************************/

static struct attribute *keypad_attrs[] = {
    &dev_attr_keypad.attr,
    NULL,
};

static struct attribute_group keypad_attr_group = {
    .attrs = keypad_attrs,
};

/**
 * drv_keypad_hex2bit() - Returns bits of buttons Numbering
 * @val: data of register
 *
 * @Returns Number of success
 */
static U32 drv_keypad_hex2bit(U32 val, U32 *bits)
{
    U32 i;
    U32 cnt = 0;
    for (i = 0; i <= 3; i++)
    {
        if ((val >> i) & BIT0)
        {
            bits[cnt] = i;
            cnt++;
        }
    }
    return 0;
}

/**
 * drv_keypad_GetRulenum() - Returns Number of buttons Numbering
 * @value: Button numbers of keypadnote
 * @rulenum: Store the col&row nums for get access report value
 *
 * max supprose four key pressed simultaneously. rulenum only alloc four space
 * @Returns Number of success
 */
static U32 drv_keypad_GetRulenum(U32 value, U32 keymode, struct ms_keypad_rulenum *rulenum)
{
    int keyvalue = value;

    if (keyvalue <= KEPYAD_MAXKEYNUM_TWOSTATUS)
        rulenum->keyValue = keyvalue;
    else
        rulenum->keyValue = (keyvalue - KEPYAD_MAXKEYNUM_TWOSTATUS);

    if (keymode == E_KP_STATUS_MODE_3)
    {
        rulenum->col = 0;
        rulenum->row = 0;
        return TRUE;
    }

    if (keyvalue >= KEPYAD_MAXKEYNUM)
        keyvalue -= KEPYAD_MAXKEYNUM;

    rulenum->col = keyvalue / KEYPAD_MAXCOLNUM;
    rulenum->row = keyvalue % KEYPAD_MAXROWNUM;
    drv_CHECK_TABLE(rulenum->col, rulenum->row);

    return TRUE;
}
/**
 * drv_keypad_GetPressedkey() - Returns Number of buttons pressed simultaneously
 * @data: pointer to ms_keypad_date
 * @stagecode Button release or press
 * max supprose four key pressed simultaneously
 * @Returns Number of buttons pressed simultaneously
 */
static S32 drv_keypad_GetPressedkey(struct ms_keypad_date *data, U32 *stagecode, U32 arycnt, U32 type,
                                    U32 s_value[8 * MAX_GROUP])
{
    S32 pressedcnt = 0; /* cnt of pressed simultaneously num*/
    U32 tmp        = 0;
    U32 i = 0, j = 0;
    U32 begin = 0, end = 3;
    U32 value0 = 0, value1 = 0, value2 = 0, value3 = 0;
    U32 bits[4];

    DRV_KEYPAD_DEBUG("\npress  :   %.4x %.4x %.4x %.4x \n", s_value[0 + arycnt * 8], s_value[1 + arycnt * 8],
                     s_value[2 + arycnt * 8], s_value[3 + arycnt * 8]);
    DRV_KEYPAD_DEBUG("release:   %.4x %.4x %.4x %.4x \n", s_value[4 + arycnt * 8], s_value[5 + arycnt * 8],
                     s_value[6 + arycnt * 8], s_value[7 + arycnt * 8]);

    if (data->modesel == E_KP_STATUS_MODE_0 && type == E_KP_STATUS_RELEASE)
    {
        begin = 4;
        end   = 7;
    }
    else if (data->modesel == E_KP_STATUS_MODE_3)
    {
        value0 = s_value[0 + arycnt * ONE_GROUP_MEMBER] & 0x00ff;

        if (!drv_keypad_GetRulenum(value0, data->modesel, &data->rulenum[0][0]))
            return 0;

        if (data->submode == E_KP_STATUS_MODE3_PRESS || data->submode == E_KP_STATUS_MODE3_RELEASE)
            *stagecode = 0;
        else if (data->submode == E_KP_STATUS_MODE3_ALL)
        {
            if (value0 <= 0x80)
                *stagecode = 0;
            else
                *stagecode = 4;
        }
        return 1;
    }

    for (i = begin; i <= end; i++)
    {
        /* 4bit per judgment.total 16bit*/
        for (j = 0; j < REG_ONE_GROUP_MEMBER; j++)
        {
            tmp = ((s_value[i + arycnt * ONE_GROUP_MEMBER]) >> (REG_ONE_GROUP_MEMBER * j))
                  & 0xf; /* judgment 4bit of register value */
            if (tmp == 0)
                continue;
            *stagecode = i;
            switch (tmp)
            {
                case 0x1:
                case 0x2:
                case 0x4:
                case 0x8:
                {
                    if (pressedcnt > 3) // If pressed more than 4 buttons at the same time. return
                        return 0;
                    memset(&bits[0], 0, sizeof(bits));
                    drv_keypad_hex2bit(tmp, &bits[0]);
                    value0 = i * REGBITNUM + bits[0] + (j * REG_ONE_GROUP_MEMBER);
                    if (!drv_keypad_GetRulenum(value0, data->modesel, &data->rulenum[arycnt][pressedcnt++]))
                        return 0;
                    continue;
                }
                case 0x3:
                case 0x5:
                case 0x9:
                case 0x6:
                case 0xA:
                case 0xC:
                {
                    if (pressedcnt > 2) // If pressed more than 4 buttons at the same time. return
                        return 0;

                    memset(&bits[0], 0, sizeof(bits));
                    drv_keypad_hex2bit(tmp, &bits[0]);
                    value0 = i * REGBITNUM + bits[0] + (j * REG_ONE_GROUP_MEMBER);
                    value1 = i * REGBITNUM + bits[1] + (j * REG_ONE_GROUP_MEMBER);
                    if (!drv_keypad_GetRulenum(value0, data->modesel, &data->rulenum[arycnt][pressedcnt++]))
                        return 0;
                    if (!drv_keypad_GetRulenum(value1, data->modesel, &data->rulenum[arycnt][pressedcnt++]))
                        return 0;
                    continue;
                }
                case 0x7:
                case 0xB:
                case 0xd:
                case 0xe:
                {
                    if (pressedcnt > 1) // If pressed more than 4 buttons at the same time. return
                        return 0;

                    memset(&bits[0], 0, sizeof(bits));
                    drv_keypad_hex2bit(tmp, &bits[0]);
                    value0 = i * REGBITNUM + bits[0] + (j * REG_ONE_GROUP_MEMBER);
                    value1 = i * REGBITNUM + bits[1] + (j * REG_ONE_GROUP_MEMBER);
                    value2 = i * REGBITNUM + bits[2] + (j * REG_ONE_GROUP_MEMBER);

                    if (!drv_keypad_GetRulenum(value0, data->modesel, &data->rulenum[arycnt][pressedcnt++]))
                        return 0;
                    if (!drv_keypad_GetRulenum(value1, data->modesel, &data->rulenum[arycnt][pressedcnt++]))
                        return 0;
                    if (!drv_keypad_GetRulenum(value2, data->modesel, &data->rulenum[arycnt][pressedcnt++]))
                        return 0;
                    continue;
                }
                case 0xf:
                {
                    if (pressedcnt != 0) // If pressed more than 4 buttons at the same time. return
                        return 0;
                    value0 = i * REGBITNUM + 0 + (j * REG_ONE_GROUP_MEMBER);
                    value1 = i * REGBITNUM + 1 + (j * REG_ONE_GROUP_MEMBER);
                    value2 = i * REGBITNUM + 2 + (j * REG_ONE_GROUP_MEMBER);
                    value3 = i * REGBITNUM + 3 + (j * REG_ONE_GROUP_MEMBER);
                    if (!drv_keypad_GetRulenum(value0, data->modesel, &data->rulenum[arycnt][pressedcnt++]))
                        return 0;
                    if (!drv_keypad_GetRulenum(value1, data->modesel, &data->rulenum[arycnt][pressedcnt++]))
                        return 0;
                    if (!drv_keypad_GetRulenum(value2, data->modesel, &data->rulenum[arycnt][pressedcnt++]))
                        return 0;
                    if (!drv_keypad_GetRulenum(value3, data->modesel, &data->rulenum[arycnt][pressedcnt++]))
                        return 0;
                    break;
                }
                default:
                    return 0;
            }
        }
    }

    return pressedcnt;
}

/**
 * drv_keypadreport_event() - report keypad pressed value
 * @ddata: pointer to ms_keypad_drvdata
 *
 * pressed_num: how much of simultaneously pressed key num
 * max supprose four key pressed simultaneously
 * @Returns void
 */

static void drv_keypadreport_event(struct ms_keypad_drvdata *ddata)
{
    struct input_dev *input       = ddata->input;
    U32               code        = 0;
    U32               pressed_num = 0;
    U32               row = 0, col = 0;
    U32               key;
    u32               i;
    unsigned long     flags;
    u32               isrcnt, type[MAX_GROUP];
    U32               s_value[ONE_GROUP_MEMBER * MAX_GROUP];

    spin_lock_irqsave(&ddata->lock, flags);

    if (ddata->data->isrcnt == 0)
    {
        spin_unlock_irqrestore(&ddata->lock, flags);
        return;
    }
    isrcnt = ddata->data->isrcnt;
    memcpy(type, ddata->data->type, sizeof(type));

    if (isrcnt > MAX_REPORT)
    {
        printk(KERN_ERR "[keypad][%s][%d]should never happen  isrcnt:%d\n", __FUNCTION__, __LINE__, isrcnt);
        spin_unlock_irqrestore(&ddata->lock, flags);
        return;
    }

    memcpy(&s_value, &ddata->data->s_value, sizeof(ddata->data->s_value));
    memset(&ddata->data->s_value[0], 0, sizeof(ddata->data->s_value));
    ddata->data->isrcnt = 0;
    memset(ddata->data->type, 0, sizeof(ddata->data->type));

    spin_unlock_irqrestore(&ddata->lock, flags);

    for (i = 0; i < isrcnt; i++)
    {
        pressed_num = drv_keypad_GetPressedkey(ddata->data, &code, i, type[i], s_value);

        DRV_KEYPAD_DEBUG("isrcnt=%d !simultaneously pressed=%d \n", i, pressed_num);
        DRV_KEYPAD_DEBUG("%s %d code=%d type=%d\n", __FUNCTION__, __LINE__, code, type[i]);

        if (pressed_num <= 4)
        {
            for (key = 1; key <= pressed_num; key++)
            {
                row = ddata->data->rulenum[i][key - 1].row;
                col = ddata->data->rulenum[i][key - 1].col;
                if (row > KEYPAD_MAXROWNUM || col > KEYPAD_MAXROWNUM)
                {
                    printk(KERN_ERR "%s %d[row,col][%d,%d]\n", __FUNCTION__, __LINE__, row, col);
                    return;
                }
                if (ddata->data->modesel != E_KP_STATUS_MODE_3)
                    DRV_KEYPAD_DEBUG("row col:[%d %d],report [%d]\n", row, col, keypad_desc[row][col]);
                else
                    DRV_KEYPAD_DEBUG("report [%d]\n", ddata->data->rulenum[i][key - 1].keyValue);
                if (code < 4)
                {
                    /* pressed : value: 0-release event, 1-pressed event
                     * when in mode 0 There are pressed or release have ISR.
                     * when in mode mode 1|2|3 There only pressed/release have one ISR.
                     * So in mode 1|2|3. there are all in code less than four No matter release or pressed
                     */
                    if (ddata->data->modesel == E_KP_STATUS_MODE_0)
                    {
                        input_event(input, EV_KEY, keypad_desc[row][col], 1);
                        input_sync(input);
                    }
                    else if (ddata->data->modesel == E_KP_STATUS_MODE_1 || ddata->data->modesel == E_KP_STATUS_MODE_2)
                    {
                        input_event(input, EV_KEY, keypad_desc[row][col], 1);
                        input_sync(input);
                        input_event(input, EV_KEY, keypad_desc[row][col], 0);
                        input_sync(input);
                    }
                    else if (ddata->data->modesel == E_KP_STATUS_MODE_3)
                    {
                        if (hal_KeyPad_Get_Mode3_sel() == E_KP_STATUS_MODE3_ALL)
                        {
                            input_event(input, EV_KEY, ddata->data->rulenum[i][key - 1].keyValue, 1);
                            input_sync(input);
                        }
                        else
                        {
                            input_event(input, EV_KEY, ddata->data->rulenum[i][key - 1].keyValue, 1);
                            input_sync(input);
                            input_event(input, EV_KEY, ddata->data->rulenum[i][key - 1].keyValue, 0);
                            input_sync(input);
                        }
                    }
                    else
                        DRV_KEYPAD_DEBUG("keypad ERROR\n");
                }
                else
                {
                    /* release : value: 0-release, 1-pressed
                     * when code Greater than 4.mode 1|2|3 no enrty. so it's only for mode 0.
                     */
                    if (ddata->data->modesel == E_KP_STATUS_MODE_0)
                    {
                        input_event(input, EV_KEY, keypad_desc[row][col], 0);
                        input_sync(input);
                    }
                    else if (ddata->data->modesel == E_KP_STATUS_MODE_3
                             && hal_KeyPad_Get_Mode3_sel() == E_KP_STATUS_MODE3_ALL)
                    {
                        input_event(input, EV_KEY, ddata->data->rulenum[i][key - 1].keyValue, 0);
                        input_sync(input);
                    }
                }
            }
        }
    }

    memset(ddata->data->rulenum, 0, sizeof(ddata->data->rulenum));
    DRV_KEYPAD_DEBUG("%s end. %d \n", __FUNCTION__, __LINE__);

    return;
}

#ifdef CONFIG_WORKQUEL

static void drv_keypadworkfunc(struct work_struct *work)
{
    struct ms_keypad_drvdata *ddata = container_of(work, struct ms_keypad_drvdata, work);

    drv_keypadreport_event(ddata);

    return;
}
#else
static void drv_keypad_timer_function(unsigned long data)
{
    struct ms_keypad_drvdata *ddata = (struct ms_keypad_drvdata *)data;

    drv_keypadreport_event(ddata);
    return;
}
#endif

irqreturn_t keypadIsr(int irq, void *priv)
{
    struct ms_keypad_drvdata *ddata = priv;
    U32                       stage = 0, begin = 0, end = 0, value = 0;
    unsigned long             flags;

    if (ddata->data->modesel == E_KP_STATUS_MODE_0)
    {
        /* keypad pressed*/
        if (hal_KeyPad_GetTwoStatusFlag() == E_KP_STATUS_PRESSED)
        {
            begin = 0;
            end   = 3;
        }
        else
        {
            begin = 4;
            end   = 7;
        }
    }
    else if (ddata->data->modesel == E_KP_STATUS_MODE_3)
    {
        begin = 0;
        end   = 0;
    }
    else
    {
        begin = 0;
        end   = 3;
    }

    spin_lock_irqsave(&ddata->lock, flags);

    for (stage = begin; stage <= end; stage++)
    {
        if (ddata->data->isrcnt == MAX_GROUP)
            ddata->data->isrcnt = 0;
        hal_KeyPad_GetFinal_Stage(stage, &value);
        ddata->data->s_value[stage + (ddata->data->isrcnt) * ONE_GROUP_MEMBER] = value;

        /*
        if( ddata->data->modesel == E_KP_STATUS_MODE_3 && value != 0 )
            ddata->data->pressed_Hiskey[stage] = value;
        */

        // hal_KeyPad_GetRaw_Stage(stage,&value);
        // ddata->data->r_value[stage] = value;
    }
    ddata->data->type[ddata->data->isrcnt] = hal_KeyPad_GetTwoStatusFlag();
    ddata->data->isrcnt++;
    spin_unlock_irqrestore(&ddata->lock, flags);

#ifdef CONFIG_WORKQUEL
    schedule_work(&ddata->work);
#else
    mod_timer(&ddata->keypad_timer, jiffies + HZ / 1000); // 1ms
#endif

    hal_KeyPad_ClearIrq();

#if DEBUG_FORCE_IRQ
    hal_KeyPad_Clear_Force();
#endif
    // return IRQ_NONE;
    return IRQ_HANDLED;
}

/**
 * drv_keypadMaskAllEN() - For disable mask key interrupt
 * @num: set to zero it's will simultaneously set all keymask.
 *       if need modify one key.set num
 * @Enbale: mask the key. if TURE No matter the key is pressed or not, irq will not arise.
 * Key num correspondence num please access to keypadnote
 * @Returns void
 */
static void drv_keypadMaskAllEN(U32 num, bool Enbale)
{
    U32 i;
    if (num == 0)
    {
        for (i = 1; i <= KEPYAD_MAXKEYNUM_TWOSTATUS; i++)
        {
            hal_KeyPad_SetMask(i - 1, Enbale);
        }
    }
    else
        hal_KeyPad_SetMask(num, Enbale);
    return;
}

/**
 * drv_keypadSetForce() -For Force key interrupt
 * @num: set to zero it's will simultaneously set all keyForce.
 *       if need modify one key.set num
 * @Enbale: Force the key. if TURE No matter the key is pressed or not, irq will arise
 * Key num correspondence num please access to keypadnote
 * @Returns void
 */
static void drv_keypadSetForce(U32 num, bool Enbale)
{
    S32 i;
    if (num == 0)
    {
        for (i = 1; i <= KEPYAD_MAXKEYNUM_TWOSTATUS; i++)
        {
            hal_KeyPad_SetForce(i - 1, Enbale);
        }
    }
    else
        hal_KeyPad_SetForce(num, Enbale);
    return;
}

/**
 * drv_keypadGlhrALLEN() -For enbale keypad glictch time form HW.
 * @Enbale: glictch the key.for disable glictch remove if needed
 * @Returns void
 */
static void drv_keypadGlhrALLEN(bool Enbale)
{
    S32 i;
    for (i = 0; i < KEPYAD_MAXKEYNUM; i++)
    {
        hal_KeyPad_SetGlhrEN(i, Enbale);
    }
    return;
}

/**
 * drv_keypadSetColRowNum() -set keypad Col&column amount
 * @row: for keypad row amount.
 * @col: for keypad column amount.
 * @Returns void
 */
static void drv_keypadSetColRowNum(U32 row, U32 col)
{
    hal_KeyPad_SetColNum(col);
    hal_KeyPad_SetRowNum(row);
    return;
}

/**
 * drv_keypadReset() -Reset keypad if need.
 * it will clear irq and already pressed key register value
 * @Returns void
 */
static void drv_keypadReset(void)
{
    hal_KeyPad_RST(TRUE);
    hal_KeyPad_RST(FALSE);
    return;
}

/**
 * drv_keypad_init() -init keypad if change mode or glictch time etc.
 * @ddata: pointer to drvdata
 * alignnum only set in mode1 or mode2.in other mode should be reset.
 * @Returns KEYPAD_SUCCESS
 */
S32 drv_keypad_init(struct ms_keypad_drvdata *ddata)
{
    S32 scanrate = 0;
    mutex_lock(&ddata->disable_lock);

    drv_keypadReset();

    drv_keypadSetColRowNum(ddata->data->row, ddata->data->col);
    drv_keypadMaskAllEN(0, FALSE); // TRUE
    /*select raw status OFFSET:0027*/
    hal_KeyPad_SetRawSel(ddata->data->rawstatus);

    scanrate = drv_keypadcalc_SCANRATE(ddata->data->scanclk);
    hal_KeyPad_SetScanDfs(scanrate);
    hal_KeyPad_SetGlhrmDfs(scanrate);
    hal_KeyPad_ModeSel((KEYPAD_STATUS_MODE)ddata->data->modesel);

    if (ddata->data->modesel != E_KP_STATUS_MODE_3)
    {
        U32 aligncalc = 0;
        aligncalc     = drv_keypadcalc_ALIGN(ddata->data->align);
        hal_KeyPad_KEYPAD_ALIGN_NUM(aligncalc);
    }
    else
    {
        hal_KeyPad_KEYPAD_ALIGN_NUM(0);
        hal_KeyPad_Mode3_sel(ddata->data->submode);
    }

    drv_keypadGlhrALLEN(TRUE);
    drv_keypadSetForce(0, ddata->data->force);
    // drv_keypadSetForce(0, TRUE);
    hal_KeyPad_SetGlhrNum(ddata->data->debounce);
    hal_KeyPad_EnableScan(TRUE);
    // hal_keypad_pinmux(ddata->pdata->ms_keypadts->keypad_standard);
    if (hal_KeyPad_Gpio_Init(ddata->pdata->ms_keypadts->keypad_standard))
    {
        DRV_KEYPAD_ERROR("KeyPad_Gpio_Init FAIL,keypad_standard invalid!\n");
        return KEYPAD_FAILED;
    }
    if (ddata->data->modesel == E_KP_STATUS_MODE_3)
    {
        DRV_KEYPAD_ERROR("This mode Only supprose single key press at the same time!\n");
    }

    mutex_unlock(&ddata->disable_lock);

    return KEYPAD_SUCCESS;
}

/*
 * Translate OpenFirmware node properties into platform_data
 */
static struct ms_keypad_platform_data *drv_keypad_get_devtree_pdata(struct device *dev)
{
    struct device_node *            node;
    struct ms_keypad_platform_data *pdata;
    struct ms_keypad_dts_s *        keypad;
    U32                             error = 0;
#ifdef CONFIG_KEYPADTS
    char            keypadname[12];
    U32             keypadvalue[8];
    U32             i, j;
    struct resource res;
#endif

    node = dev->of_node;
    if (!node)
        return ERR_PTR(-ENODEV);

    pdata = devm_kzalloc(dev, sizeof(struct ms_keypad_platform_data), GFP_KERNEL);
    if (pdata == NULL)
    {
        dev_err(dev, "Failed to allocate pdata memory\n");
        return ERR_PTR(-ENODEV);
    }

    keypad = devm_kzalloc(dev, sizeof(struct ms_keypad_dts_s), GFP_KERNEL);
    if (keypad == NULL)
    {
        dev_err(dev, "Failed to allocate dts memory\n");
        return ERR_PTR(-ENODEV);
    }

    /*
        keypad->keypad_rowcol = devm_kzalloc(dev, 2 * sizeof(*keypad->keypad_rowcol), GFP_KERNEL);
        if (keypad->keypad_rowcol == NULL )
        {
            dev_err(dev, "Failed to allocate rowcol memory\n");
            return ERR_PTR(-EINVAL);
        }

        if((error != of_property_read_u32_array(node, "numsel", keypad->keypad_rowcol, 2)))
        {
            dev_err(dev, "Failed to allocate numsel memory\n");
            return ERR_PTR(-EINVAL);
        }
    */

    pdata->ms_keypadts = keypad;

    pdata->ms_keypadts->irq = irq_of_parse_and_map(node, 0);
    if (!pdata->ms_keypadts->irq)
    {
        dev_err(dev, "Failed to get keypad irq\n");
        return ERR_PTR(-EINVAL);
    }

    if (of_property_read_u32(node, "keypadmode", &keypad->keypadmode))
    {
        dev_err(dev, "Failed to get keypadmode.default set mdoe0.\n");
        keypad->keypadmode = 0;
    }

    if (of_address_to_resource(node, 0, &res))
    {
        dev_err(dev, "Failed to get keypad reg.\n");
        return ERR_PTR(-EINVAL);
    }
    hal_KeyPad_SetKeypadIOBase((u64)IO_ADDRESS(res.start));

    // if (of_property_read_u32(node, "reg", &keypad_io_base))
    // {
    //     dev_err(dev, "Failed to get keypad reg.\n");
    // }
    // hal_KeyPad_SetKeypadIOBase(IO_ADDRESS(keypad_io_base));

    // if (of_property_read_u32(node, "debounce",&keypad->debounce))
    {
        keypad->debounce = drv_keypadcalc_DEBOUNCE(KEYPADINPUTCLK);
    }
#ifdef CONFIG_KEYPADTS

    for (i = 0; i < KEYPAD_MAXROWNUM; i++)
    {
        sprintf(keypadname, "keypad-row%d", i + 1);
        if ((error != of_property_read_u32_array(node, keypadname, keypadvalue, 8)))
        {
            dev_err(dev, "Failed to get %s\n", keypadname);
            return ERR_PTR(-EINVAL);
        }
        for (j = 0; j < KEYPAD_MAXCOLNUM; j++)
        {
            keypad_desc[i][j] = keypadvalue[j];
        }
    }

#endif

    return pdata;
}

static int drv_keypad_clk(struct platform_device *pdev, bool clkon)
{
    int          ret = 0;
    int          num_parents, i;
    struct clk **Keypad_clks;
    num_parents = of_clk_get_parent_count(pdev->dev.of_node);
    if (num_parents < 0)
    {
        printk("[%s] Fail to get parent count! Error Number : %d\n", __func__, num_parents);
        ret = -ENOENT;
        return 0;
    }

    Keypad_clks = kzalloc((sizeof(struct clk *) * num_parents), GFP_KERNEL);
    if (!Keypad_clks)
    {
        ret = -ENOMEM;
        return 0;
    }
    for (i = 0; i < num_parents; i++)
    {
        Keypad_clks[i] = of_clk_get(pdev->dev.of_node, i);
        if (IS_ERR(Keypad_clks[i]))
        {
            printk("[%s] Fail to get clk!\n", __func__);
            ret = -ENOENT;
        }
        else if (clkon == TRUE)
        {
            clk_prepare_enable(Keypad_clks[i]);
            if (i == 0)
                clk_set_rate(Keypad_clks[i], 12000000);
        }
        else if (clkon == FALSE)
        {
            clk_disable_unprepare(Keypad_clks[i]);
        }

        clk_put(Keypad_clks[i]);
    }

    kfree(Keypad_clks);
    if (ret)
    {
        return 0;
    }
    return 0;
}

static S32 drv_keypad_probe(struct platform_device *pdev)
{
    S32                             s32Ret, i, j;
    struct input_dev *              input;
    struct device *                 dev   = &pdev->dev;
    struct ms_keypad_platform_data *pdata = dev_get_platdata(dev);
    struct ms_keypad_drvdata *      ddata;
    struct ms_keypad_date *         data;
    int                             ret = 0;

    DRV_KEYPAD_DEBUG("[notice] KeyPad probe\n");

    if (!pdata)
    {
        pdata = drv_keypad_get_devtree_pdata(dev);
        if (IS_ERR(pdata))
            return PTR_ERR(pdata);
    }

    /* suppose 4 key */
    data = devm_kzalloc(dev, sizeof(struct ms_keypad_date), GFP_KERNEL);
    if (!data)
    {
        dev_err(dev, "Failed to allocate date\n");
        ret = -ENOMEM;
        goto fail0;
    }

    ddata = devm_kzalloc(dev, sizeof(struct ms_keypad_drvdata), GFP_KERNEL);
    if (!ddata)
    {
        dev_err(dev, "Failed to allocate drvdata\n");
        ret = -ENOMEM;
        goto fail1;
    }

    input = devm_input_allocate_device(dev);
    if (!input)
    {
        dev_err(dev, "Failed to allocate input device\n");
        ret = -ENOMEM;
        goto fail2;
    }
    drv_keypad_clk(pdev, TRUE);

    platform_set_drvdata(pdev, ddata);
    input_set_drvdata(input, ddata);

    ddata->data  = data;
    ddata->pdata = pdata;
    ddata->input = input;

    input->name       = pdata->name ?: pdev->name;
    input->phys       = "keypad/input0";
    input->dev.parent = &pdev->dev;
    input->id.bustype = BUS_HOST;
    input->id.vendor  = 0x0001;
    input->id.product = 0x0001;
    input->id.version = 0x0100;

    ddata->data->irq       = pdata->ms_keypadts->irq;
    ddata->data->modesel   = pdata->ms_keypadts->keypadmode;
    ddata->data->debounce  = pdata->ms_keypadts->debounce;
    ddata->data->scanclk   = KEYPADADJUSTCLK;
    ddata->data->align     = KEYPAD_ALIGNTIMELENGTH;
    ddata->data->force     = 0;
    ddata->data->submode   = 0;
    ddata->data->rawstatus = 0;

    ddata->pdata->ms_keypadts->keypad_standard = hal_KeyPad_Padmux2Standard(hal_KeyPad_Get_Padmux());
    if (ddata->pdata->ms_keypadts->keypad_standard == E_KP_STANDARD_MODE_7x7)
    {
        ddata->data->row = STANDARD_KEYPADNUM_7;
        ddata->data->col = STANDARD_KEYPADNUM_7;
    }
    else if (ddata->pdata->ms_keypadts->keypad_standard == E_KP_STANDARD_MODE_4x4)
    {
        ddata->data->row = STANDARD_KEYPADNUM_4;
        ddata->data->col = STANDARD_KEYPADNUM_4;
    }
    else if (ddata->pdata->ms_keypadts->keypad_standard == E_KP_STANDARD_MODE_3x3)
    {
        ddata->data->row = STANDARD_KEYPADNUM_3;
        ddata->data->col = STANDARD_KEYPADNUM_3;
    }
    else if (ddata->pdata->ms_keypadts->keypad_standard == E_KP_STANDARD_MODE_6x6)
    {
        ddata->data->row = STANDARD_KEYPADNUM_6;
        ddata->data->col = STANDARD_KEYPADNUM_6;
    }
    else if (ddata->pdata->ms_keypadts->keypad_standard == E_KP_STANDARD_MODE_5x5)
    {
        ddata->data->row = STANDARD_KEYPADNUM_5;
        ddata->data->col = STANDARD_KEYPADNUM_5;
    }
    else
    {
        DRV_KEYPAD_ERROR("[notice] KeyPad standard select failed on dtsi\n");
        ret = KEYPAD_FAILED;
        goto fail3;
    }

    set_bit(EV_KEY, input->evbit);
    for (i = 0; i < ddata->data->col; i++)
    {
        for (j = 0; j < ddata->data->row; j++)
        {
            set_bit(keypad_desc[i][j], input->keybit);
        }
    }

    s32Ret = input_register_device(input);
    if (s32Ret)
    {
        dev_err(dev, "Unable to register input device, error: %d\n", s32Ret);
        ret = -EBUSY;
        goto fail3;
    }

    s32Ret = sysfs_create_group(&pdev->dev.kobj, &keypad_attr_group);
    if (s32Ret)
    {
        dev_err(dev, "Unable to export keys/switches, error: %d\n", s32Ret);
        ret = -EBUSY;
        goto fail3;
    }

    mutex_init(&ddata->disable_lock);
    spin_lock_init(&ddata->lock);

#ifdef CONFIG_WORKQUEL
    INIT_WORK(&ddata->work, drv_keypadworkfunc);
#else
    setup_timer(&ddata->keypad_timer, drv_keypad_timer_function, (unsigned long)ddata);
#endif

    drv_keypad_init(ddata);
    DRV_KEYPAD_DEBUG("keypad_Isr = %d\n", ddata->pdata->ms_keypadts->irq);

    s32Ret = CamOsIrqRequest(ddata->data->irq, (CamOsIrqHandler)keypadIsr, "keypad_Isr0", ddata);
    if (s32Ret != 0)
    {
        dev_err(dev, "Unable to request irq %d, error: %d\n", ddata->data->irq, s32Ret);
        ret = -EBUSY;
        goto fail3;
    }

    return KEYPAD_SUCCESS;

fail3:
    input_free_device(input);
fail2:
    devm_kfree(dev, ddata);
fail1:
    devm_kfree(dev, data);
fail0:
    return ret;
}

static S32 drv_keypad_remove(struct platform_device *pdev)
{
    struct ms_keypad_drvdata *ddata = platform_get_drvdata(pdev);
    struct input_dev *        input = ddata->input;

    free_irq(ddata->data->irq, ddata);
#ifdef CONFIG_WORKQUEL
    cancel_work_sync(&ddata->work);
#else
    del_timer_sync(&ddata->keypad_timer);
#endif
    input_unregister_device(input);
    input_free_device(input);

    sysfs_remove_group(&pdev->dev.kobj, &keypad_attr_group);
    DRV_KEYPAD_DEBUG("%s success\n", __FUNCTION__);
    return 0;
}

static const struct of_device_id drv_keypad_of_match_table[] = {{.compatible = "sgs,keypad"}, {}};

#ifdef CONFIG_PM_SLEEP
static int drv_keypad_suspend(struct platform_device *pdev, pm_message_t state)
{
    struct ms_keypad_drvdata *ddata = platform_get_drvdata(pdev);
    CamOsIrqDisable(ddata->data->irq);
    drv_keypad_clk(pdev, FALSE);
    if (hal_KeyPad_Gpio_Suspend(ddata->pdata->ms_keypadts->keypad_standard))
    {
        DRV_KEYPAD_DEBUG("Keypad Gpio Suspend fail\n");
    }
    return 0;
}
static int drv_keypad_resume(struct platform_device *pdev)
{
    struct ms_keypad_drvdata *ddata = platform_get_drvdata(pdev);
    drv_keypad_init(ddata);
    drv_keypad_clk(pdev, TRUE);
    if (ddata->data->irq)
    {
        CamOsIrqEnable(ddata->data->irq);
    }
    return 0;
}
#endif

static struct platform_driver drv_keypad_platform_driver = {
    .remove = drv_keypad_remove,
    .probe  = drv_keypad_probe,
#ifdef CONFIG_PM_SLEEP
    .suspend = drv_keypad_suspend,
    .resume  = drv_keypad_resume,
#endif
    .driver =
        {
            .name           = "sgs,keypad",
            .owner          = THIS_MODULE,
            .of_match_table = drv_keypad_of_match_table,
        },
};

module_platform_driver(drv_keypad_platform_driver);

MODULE_AUTHOR("Sgs Technology, Inc.");
MODULE_DESCRIPTION("Driver for Sgs keypad");
MODULE_LICENSE("GPL v2");
