/*
    PAD controller

    Sets the PAD control of each pin.

    @file       pad.c
    @ingroup    mIDrvSys_PAD
    @note       Nothing

    Copyright   Novatek Microelectronics Corp. 2012.  All rights reserved.
*/

#include <plat/pad.h>
#include "ns02501_pinmux.h"
#include <linux/soc/nvt/rcw_macro.h>

#define __MODULE__    rtos_pad
// #include <kwrap/debug.h>
// unsigned int rtos_pad_debug_level = NVT_DBG_WRN;

//static u32 top_reg0;

static u32 TOP_PAD_REG_BASE;
#define PAD_GETREG(ofs)         INW(TOP_PAD_REG_BASE + (ofs))
#define PAD_SETREG(ofs,value)   OUTW(TOP_PAD_REG_BASE + (ofs), value)

static DEFINE_SPINLOCK(pad_lock);
#define loc_cpu(flags) spin_lock_irqsave(&pad_lock, flags)
#define unl_cpu(flags) spin_unlock_irqrestore(&pad_lock, flags)

// #define pr_err(fmt, args...)         DBG_ERR(fmt, ##args)
#define msleep(x)                    vos_util_delay_ms(x)


/**
    Set a pin pull up/down/keeper.

    Set a pin pull up/down/keeper.

    @param[in]  pin Pin name. For example PAD_PIN_xxxx. See pad.h.
    @param[in]  pulltype PAD_NONE or PAD_PULLUP or PAD_PULLDOWN or PAD_KEEPER

    @return
        - @b E_OK: Done with no error
        - Others: Error occured.
*/
ER pad_set_pull_updown(PAD_PIN pin, PAD_PULL pulltype)
{
	UINT32 dw_offset, bit_offset;
	REGVALUE reg_data;
	unsigned long flags = 0;


	if (pin > PAD_PIN_MAX) {
		pr_err("%s: Not Existed PAD_PIN %d\r\n", __func__, pin);
		return E_NOEXS;
	}

	bit_offset = pin & 0x1F;
	dw_offset = (pin >> 5);

	loc_cpu(flags);
	reg_data = PAD_GETREG(PAD_PUPD0_REG_OFS + (dw_offset << 2));
	reg_data &= ~(0x3 << bit_offset);
	PAD_SETREG(PAD_PUPD0_REG_OFS + (dw_offset << 2), reg_data);
	reg_data |= (pulltype << bit_offset);
	PAD_SETREG(PAD_PUPD0_REG_OFS + (dw_offset << 2), reg_data);
	unl_cpu(flags);

	return E_OK;
}
EXPORT_SYMBOL(pad_set_pull_updown);

/**
    Get a pin pull up/down/keeper

    Get a pin pull up/down/keeper

    @param[in]      pin         Pin name. For example PAD_PIN_xxxx. See pad.h.
    @param[out]     pulltype    PAD_NONE or PAD_PULLUP or PAD_PULLDOWN or PAD_KEEPER

    @return
        - @b E_OK: Done with no error
        - Others: Error occured.
*/
ER pad_get_pull_updown(PAD_PIN pin, PAD_PULL *pulltype)
{
	UINT32 dw_offset, bit_offset;
	REGVALUE reg_data;


	if (pin > PAD_PIN_MAX) {
		pr_err("%s: Not Existed PAD_PIN %d\r\n", __func__, pin);
		return E_NOEXS;
	}

	bit_offset = pin & 0x1F;
	dw_offset = (pin >> 5);

	reg_data = PAD_GETREG(PAD_PUPD0_REG_OFS + (dw_offset << 2));
	*pulltype = ((reg_data >> bit_offset) & 0x3);

	return E_OK;
}
EXPORT_SYMBOL(pad_get_pull_updown);

/**
    Set driving/sink.

    Set driving/sink.

    @param[in] name     For example PAD_DS_xxxx. See pad.h.
    @param[in] driving  PAD_DRIVINGSINK_xxMA. See pad.h.

    @return
        - @b E_OK: Done with no error
        - Others: Error occured.
*/
ER pad_set_drivingsink(PAD_DS name, PAD_DRIVINGSINK driving)
{
	UINT32 dw_offset, bit_offset;
	REGVALUE reg_data;
	unsigned long flags = 0;

	if (name > PAD_DS_MAX) {
		pr_err("%s: Not Existed PAD_DS %d\r\n", __func__, name);
		return E_NOEXS;
	}

	bit_offset = name & 0x1F;
	dw_offset = (name >> 5);

	loc_cpu(flags);
	reg_data = PAD_GETREG(PAD_PUPD0_REG_OFS + (dw_offset << 2));

	if ((dw_offset << 5) == PAD_2L_DS_HSIGPIO_BASE) {
		/* 2 level case */
		reg_data &= ~(0x1 << bit_offset);
	} else if (((dw_offset << 5) >= PAD_8L_DS_CGPIO_BASE) && ((dw_offset << 5) <= PAD_8L_DS_SGPIO_BASE)) {
		/* 8 level case */
		reg_data &= ~(0xf << bit_offset);
	} else {
		/* 4 level case */
		reg_data &= ~(0x3 << bit_offset);
	}

	PAD_SETREG(PAD_PUPD0_REG_OFS + (dw_offset << 2), reg_data);
	reg_data |= (driving << bit_offset);
	PAD_SETREG(PAD_PUPD0_REG_OFS + (dw_offset << 2), reg_data);
	unl_cpu(flags);

	return E_OK;
}
EXPORT_SYMBOL(pad_set_drivingsink);

/**
    Get driving/sink.

    Get driving/sink.

    @param[in]  name        For example PAD_DS_xxxx. See pad.h.
    @param[out] driving     PAD_DRIVINGSINK_xxMA. See pad.h.

    @return
        - @b E_OK: Done with no error
        - Others: Error occured.
*/
ER pad_get_drivingsink(PAD_DS name, PAD_DRIVINGSINK *driving)
{
	UINT32 dw_offset, bit_offset;
	REGVALUE reg_data;

	if (name > PAD_DS_MAX) {
		pr_err("%s: Not Existed PAD_DS %d\r\n", __func__, name);
		return E_NOEXS;
	}

	bit_offset = name & 0x1F;
	dw_offset = (name >> 5);

	reg_data = PAD_GETREG(PAD_PUPD0_REG_OFS + (dw_offset << 2));

	if (((dw_offset << 5) == PAD_2L_DS_HSIGPIO_BASE)) {
		/* 2 level case */
		*driving = ((reg_data >> bit_offset) & 0x1);
	} else if (((dw_offset << 5) >= PAD_8L_DS_CGPIO_BASE) && ((dw_offset << 5) <= PAD_8L_DS_SGPIO_BASE)) {
		/* 8 level case */
		*driving = ((reg_data >> bit_offset) & 0xf);

	} else {
		/* 4 level case */
		*driving = ((reg_data >> bit_offset) & 0x3);
	}

	return E_OK;
}
EXPORT_SYMBOL(pad_get_drivingsink);

#define ADC_POWER0_BIT 0
#define ADC_SEL_BIT 1
#define ADC_OPSEL_BIT 2
#define ADC_PULLDOWN_BIT 3
#define ADC_REGULATOR_EN_BIT 4
#define ADC_VAD_BIT 5
/**
    Set pad power.

    Set pad power.

    @param[in] pad_power  pointer to pad power struct

    @return
        - @b E_OK: Done with no error
        - Others: Error occured.
*/
ER pad_set_power(PAD_POWER_STRUCT *pad_power)
{
	REGVALUE pwr0_reg;
	unsigned long flags = 0;

	if (pad_power == NULL) {
		pr_err("%s: Not Existed PAD_POWER_STRUCT\r\n", __func__);
		return E_NOEXS;
	}

	pwr0_reg = PAD_GETREG(PAD_PWR0_REG_OFS);

	if (pad_power->pad_power_id == PAD_POWERID_ADC) {
		if (pad_power->pad_vad & PAD_VAD_2P4V)
			return E_PAR;

		//ADC_POWER0
		pwr0_reg &= ~(0x1 << ADC_POWER0_BIT);
		pwr0_reg |= (pad_power->pad_power << ADC_POWER0_BIT);
		//ADC_SEL
		pwr0_reg &= ~(0x1 << ADC_SEL_BIT);
		pwr0_reg |= (pad_power->bias_current << ADC_SEL_BIT);

		//ADC_OPSEL
		pwr0_reg &= ~(0x1 << ADC_OPSEL_BIT);
		pwr0_reg |= (pad_power->opa_gain << ADC_OPSEL_BIT);

		//ADC_PULLDOWN
		pwr0_reg &= ~(0x1 << ADC_PULLDOWN_BIT);
		pwr0_reg |= (pad_power->pull_down << ADC_PULLDOWN_BIT);

		//ADC_REGULATOR_EN
		pwr0_reg &= ~(0x1 << ADC_REGULATOR_EN_BIT);
		pwr0_reg |= (pad_power->enable << ADC_REGULATOR_EN_BIT);

		//ADC_VAD
		pwr0_reg &= ~(0x3 << ADC_VAD_BIT);
		pwr0_reg |= (pad_power->pad_vad << ADC_VAD_BIT);

		loc_cpu(flags);
		PAD_SETREG(PAD_PWR0_REG_OFS, pwr0_reg);
		unl_cpu(flags);

		return E_OK;
	} else {
		pr_err("%s: Not Existed PAD_POWERID\r\n", __func__);
		return E_NOEXS;
	}
}
EXPORT_SYMBOL(pad_set_power);

/**
    Get pad power.

    get pad power.

    @param[in] pad_power  pointer to pad power struct
*/
void pad_get_power(PAD_POWER_STRUCT *pad_power)
{
	REGVALUE pwr0_reg;

	pwr0_reg = PAD_GETREG(PAD_PWR0_REG_OFS);

	if (pad_power->pad_power_id == PAD_POWERID_ADC) {
		pwr0_reg = PAD_GETREG(PAD_PWR0_REG_OFS);

		pad_power->pad_power = (pwr0_reg >> ADC_POWER0_BIT) & 0x1;
		pad_power->bias_current = (pwr0_reg >> ADC_SEL_BIT) & 0x1;
		pad_power->opa_gain = (pwr0_reg >> ADC_OPSEL_BIT) & 0x1;
		pad_power->pull_down =  (pwr0_reg >> ADC_PULLDOWN_BIT) & 0x1;
		pad_power->enable = (pwr0_reg >> ADC_REGULATOR_EN_BIT) & 0x1;
		pad_power->pad_vad = (pwr0_reg >> ADC_VAD_BIT) & 0x3;;
	}
}
EXPORT_SYMBOL(pad_get_power);

void pad_preset(struct nvt_pinctrl_info *info)
{
	TOP_PAD_REG_BASE = (unsigned long) info->pad_base;
}

void pad_show(void)
{

	CHAR pull_type[4][32] = {"\033[0;37mNone\033[0m", "\033[0;36mPullDown\033[0m", "\033[0;33mPullUp\033[0m", "\033[1;33mStrong PullUp\033[0m"};
	UINT32 index, pinMax, uiPullType = 0, uiPadLevel = 0;
	pr_info("%-12s | %-10s | %-15s\r\n", "Pin Name", "Pull", "Driving");
	pr_info("============================================\r\n");

	// C_GPIO
	pinMax = 19;
	for (index = 0; index <= pinMax; index++) {
		pad_get_drivingsink(PAD_DS_CGPIO0 + (4*index), &uiPadLevel);
		pad_get_pull_updown(PAD_PIN_CGPIO0 + (2*index), &uiPullType);
		pr_info("C_GPIO_%02d     | %-2d %-19s | 0x%-6x\r\n", index, uiPullType, pull_type[uiPullType], uiPadLevel);
	}
	pinMax = 4;
	for (index = 0; index <= pinMax; index++) {
		pad_get_drivingsink(PAD_DS_CGPIO20 + (2*index), &uiPadLevel);
		pad_get_pull_updown(PAD_PIN_CGPIO0 + (2*index), &uiPullType);
		pr_info("C_GPIO_%02d     | %-2d %-19s | 0x%-6x\r\n", index + 20, uiPullType, pull_type[uiPullType], uiPadLevel);
	}

    //HSI_GPIO
    pinMax = 9;
	for (index = 0; index <= pinMax; index++) {
		pad_get_drivingsink(PAD_DS_HSIGPIO0 + (1*index), &uiPadLevel);
		pad_get_pull_updown(PAD_PIN_HSIGPIO0 + (2*index), &uiPullType);
		pr_info("HSI_GPIO_%02d   | %-2d %-17s | 0x%-6x\r\n", index, uiPullType, pull_type[uiPullType], uiPadLevel);
	}
	pinMax = 1;
	for (index = 0; index <= pinMax; index++) {
		pad_get_drivingsink(PAD_DS_HSIGPIO10 + (2*index), &uiPadLevel);
		pad_get_pull_updown(PAD_PIN_HSIGPIO0 + (2*index), &uiPullType);
		pr_info("HSI_GPIO_%02d   | %-2d %-17s | 0x%-6x\r\n", index + 10, uiPullType, pull_type[uiPullType], uiPadLevel);
	}

	//DSI_GPIO
	pinMax = 10;
	for (index = 0; index <= pinMax; index++) {
		pad_get_drivingsink(PAD_DS_DSIGPIO0 + (1*index), &uiPadLevel);
		pad_get_pull_updown(PAD_PIN_DSIGPIO0 + (2*index), &uiPullType);
		pr_info("DSI_GPIO_%02d   | %-2d %-17s | 0x%-6x\r\n", index, uiPullType, pull_type[uiPullType], uiPadLevel);
	}

    //S_GPIO
	pad_get_drivingsink(PAD_DS_SGPIO0, &uiPadLevel);
	pad_get_pull_updown(PAD_PIN_SGPIO0 + (2*index), &uiPullType);
	pr_info("S_GPIO_%02d     | %-2d %-19s | 0x%-6x\r\n", 0, uiPullType, pull_type[uiPullType], uiPadLevel);
	pinMax = 7;
	for (index = 0; index <= pinMax; index++) {
		pad_get_drivingsink(PAD_DS_SGPIO0, &uiPadLevel);
		pad_get_pull_updown(PAD_PIN_SGPIO0 + (2*index), &uiPullType);
		pr_info("S_GPIO_%02d     | %-2d %-19s | 0x%-6x\r\n", index + 1, uiPullType, pull_type[uiPullType], uiPadLevel);
	}

    //L_GPIO
	pinMax = 9;
	for (index = 0; index <= pinMax; index++) {
		pad_get_drivingsink(PAD_DS_LGPIO0 + (1*index), &uiPadLevel);
		pad_get_pull_updown(PAD_PIN_LGPIO0 + (2*index), &uiPullType);
		pr_info("L_GPIO_%02d     | %-2d %-19s | 0x%-6x\r\n", index, uiPullType, pull_type[uiPullType], uiPadLevel);
	}

    // A_GPIO
	pinMax = 3;
	for (index = 0; index <= pinMax; index++) {
		pad_get_drivingsink(PAD_DS_AGPIO0 + (1*index), &uiPadLevel);
		pad_get_pull_updown(PAD_PIN_AGPIO0 + (2*index), &uiPullType);
		pr_info("A_GPIO_%02d     | %-2d %-19s | 0x%-6x\r\n", index, uiPullType, pull_type[uiPullType], uiPadLevel);
	}

	// P_GPIO
	pinMax = 24;
	for (index = 0; index <= pinMax; index++) {
		pad_get_drivingsink(PAD_DS_PGPIO0 + (2*index), &uiPadLevel);
		pad_get_pull_updown(PAD_PIN_PGPIO0 + (2*index), &uiPullType);
		pr_info("P_GPIO_%02d     | %-2d %-19s | 0x%-6x\r\n", index, uiPullType, pull_type[uiPullType], uiPadLevel);
	}

	// D_GPIO
	pinMax = 7;
	for (index = 0; index <= pinMax; index++) {
		pad_get_drivingsink(PAD_DS_DGPIO0 + (2*index), &uiPadLevel);
		pad_get_pull_updown(PAD_PIN_DGPIO0 + (2*index), &uiPullType);
		if(index == 12)
		pr_info("SYS_RST  : %d(%s)    \r\n", uiPullType, pull_type[uiPullType]);
		else
		pr_info("D_GPIO_%02d     | %-2d %-19s | 0x%-6x\r\n", index, uiPullType, pull_type[uiPullType], uiPadLevel);
	}
}

#if IS_ENABLED(CONFIG_PM)
#define TOTAL_PAD 105 //{C_GPIO_NUM, P_GPIO_NUM, D_GPIO_NUM, S_GPIO_NUM, HSI_GPIO_NUM, DSI_GPIO_NUM, L_GPIO_NUM, A_GPIO_NUM};
static int PAD_PUPD_REG[TOTAL_PAD] = {
	//CGPIO
	PAD_PIN_CGPIO0, PAD_PIN_CGPIO1, PAD_PIN_CGPIO2, PAD_PIN_CGPIO3, PAD_PIN_CGPIO4, PAD_PIN_CGPIO5, PAD_PIN_CGPIO6,
	PAD_PIN_CGPIO7, PAD_PIN_CGPIO8, PAD_PIN_CGPIO9, PAD_PIN_CGPIO10, PAD_PIN_CGPIO11, PAD_PIN_CGPIO12,
	PAD_PIN_CGPIO13, PAD_PIN_CGPIO14, PAD_PIN_CGPIO15, PAD_PIN_CGPIO16, PAD_PIN_CGPIO17, PAD_PIN_CGPIO18,
	PAD_PIN_CGPIO19, PAD_PIN_CGPIO20, PAD_PIN_CGPIO21, PAD_PIN_CGPIO22, PAD_PIN_CGPIO23, PAD_PIN_CGPIO24,
	//PGPIO
	PAD_PIN_PGPIO0, PAD_PIN_PGPIO1, PAD_PIN_PGPIO2, PAD_PIN_PGPIO3, PAD_PIN_PGPIO4, PAD_PIN_PGPIO5, PAD_PIN_PGPIO6,
	PAD_PIN_PGPIO7, PAD_PIN_PGPIO8, PAD_PIN_PGPIO9, PAD_PIN_PGPIO10, PAD_PIN_PGPIO11, PAD_PIN_PGPIO12,
	PAD_PIN_PGPIO13, PAD_PIN_PGPIO14, PAD_PIN_PGPIO15, PAD_PIN_PGPIO16, PAD_PIN_PGPIO17, PAD_PIN_PGPIO18,
	PAD_PIN_PGPIO19, PAD_PIN_PGPIO20, PAD_PIN_PGPIO21, PAD_PIN_PGPIO22, PAD_PIN_PGPIO23, PAD_PIN_PGPIO24, PAD_PIN_PGPIO25,
	//DGPIO
	PAD_PIN_DGPIO0, PAD_PIN_DGPIO1, PAD_PIN_DGPIO2, PAD_PIN_DGPIO3, PAD_PIN_DGPIO4, PAD_PIN_DGPIO5, PAD_PIN_DGPIO6, PAD_PIN_DGPIO7,
	//SGPIO
	PAD_PIN_SGPIO0, PAD_PIN_SGPIO1, PAD_PIN_SGPIO2, PAD_PIN_SGPIO3, PAD_PIN_SGPIO4, PAD_PIN_SGPIO5, PAD_PIN_SGPIO6, PAD_PIN_SGPIO7, PAD_PIN_SGPIO8,
	//HSIGPIO
	PAD_PIN_HSIGPIO0, PAD_PIN_HSIGPIO1, PAD_PIN_HSIGPIO2, PAD_PIN_HSIGPIO3, PAD_PIN_HSIGPIO4, PAD_PIN_HSIGPIO5, PAD_PIN_HSIGPIO6,
	PAD_PIN_HSIGPIO7, PAD_PIN_HSIGPIO8, PAD_PIN_HSIGPIO9, PAD_PIN_HSIGPIO10, PAD_PIN_HSIGPIO11,
	//DSIGPIO
	PAD_PIN_DSIGPIO0, PAD_PIN_DSIGPIO1, PAD_PIN_DSIGPIO2, PAD_PIN_DSIGPIO3, PAD_PIN_DSIGPIO4, PAD_PIN_DSIGPIO5, PAD_PIN_DSIGPIO6,
	PAD_PIN_DSIGPIO7, PAD_PIN_DSIGPIO8, PAD_PIN_DSIGPIO9, PAD_PIN_DSIGPIO10,
	//LGPIO
	PAD_PIN_LGPIO0, PAD_PIN_LGPIO1, PAD_PIN_LGPIO2, PAD_PIN_LGPIO3, PAD_PIN_LGPIO4, PAD_PIN_LGPIO5, PAD_PIN_LGPIO6,
	PAD_PIN_LGPIO7, PAD_PIN_LGPIO8, PAD_PIN_LGPIO9,
	//AGPIO
	PAD_PIN_AGPIO0, PAD_PIN_AGPIO1, PAD_PIN_AGPIO2, PAD_PIN_AGPIO3,
};

static int PAD_DS_REG[TOTAL_PAD] = {
	//CGPIO
	PAD_DS_CGPIO0, PAD_DS_CGPIO1, PAD_DS_CGPIO2, PAD_DS_CGPIO3, PAD_DS_CGPIO4, PAD_DS_CGPIO5, PAD_DS_CGPIO6,
	PAD_DS_CGPIO7, PAD_DS_CGPIO8, PAD_DS_CGPIO9, PAD_DS_CGPIO10, PAD_DS_CGPIO11, PAD_DS_CGPIO12,
	PAD_DS_CGPIO13, PAD_DS_CGPIO14, PAD_DS_CGPIO15, PAD_DS_CGPIO16, PAD_DS_CGPIO17, PAD_DS_CGPIO18,
	PAD_DS_CGPIO19, PAD_DS_CGPIO20, PAD_DS_CGPIO21, PAD_DS_CGPIO22, PAD_DS_CGPIO23, PAD_DS_CGPIO24,
	//PGPIO
	PAD_DS_PGPIO0, PAD_DS_PGPIO1, PAD_DS_PGPIO2, PAD_DS_PGPIO3, PAD_DS_PGPIO4, PAD_DS_PGPIO5, PAD_DS_PGPIO6,
	PAD_DS_PGPIO7, PAD_DS_PGPIO8, PAD_DS_PGPIO9, PAD_DS_PGPIO10, PAD_DS_PGPIO11, PAD_DS_PGPIO12,
	PAD_DS_PGPIO13, PAD_DS_PGPIO14, PAD_DS_PGPIO15, PAD_DS_PGPIO16, PAD_DS_PGPIO17, PAD_DS_PGPIO18,
	PAD_DS_PGPIO19, PAD_DS_PGPIO20, PAD_DS_PGPIO21, PAD_DS_PGPIO22, PAD_DS_PGPIO23, PAD_DS_PGPIO24, PAD_DS_PGPIO25,
	//DGPIO
	PAD_DS_DGPIO0, PAD_DS_DGPIO1, PAD_DS_DGPIO2, PAD_DS_DGPIO3, PAD_DS_DGPIO4, PAD_DS_DGPIO5, PAD_DS_DGPIO6, PAD_DS_DGPIO7,
	//SGPIO
	PAD_DS_SGPIO0, PAD_DS_SGPIO1, PAD_DS_SGPIO2, PAD_DS_SGPIO3, PAD_DS_SGPIO4, PAD_DS_SGPIO5, PAD_DS_SGPIO6, PAD_DS_SGPIO7, PAD_DS_SGPIO8,
	//HSIGPIO
	PAD_DS_HSIGPIO0, PAD_DS_HSIGPIO1, PAD_DS_HSIGPIO2, PAD_DS_HSIGPIO3, PAD_DS_HSIGPIO4, PAD_DS_HSIGPIO5, PAD_DS_HSIGPIO6,
	PAD_DS_HSIGPIO7, PAD_DS_HSIGPIO8, PAD_DS_HSIGPIO9, PAD_DS_HSIGPIO10, PAD_DS_HSIGPIO11,
	//DSIGPIO
	PAD_DS_DSIGPIO0, PAD_DS_DSIGPIO1, PAD_DS_DSIGPIO2, PAD_DS_DSIGPIO3, PAD_DS_DSIGPIO4, PAD_DS_DSIGPIO5, PAD_DS_DSIGPIO6,
	PAD_DS_DSIGPIO7, PAD_DS_DSIGPIO8, PAD_DS_DSIGPIO9, PAD_DS_DSIGPIO10,
	//LGPIO
	PAD_DS_LGPIO0, PAD_DS_LGPIO1, PAD_DS_LGPIO2, PAD_DS_LGPIO3, PAD_DS_LGPIO4, PAD_DS_LGPIO5, PAD_DS_LGPIO6,
	PAD_DS_LGPIO7, PAD_DS_LGPIO8, PAD_DS_LGPIO9,
	//AGPIO
	PAD_DS_AGPIO0, PAD_DS_AGPIO1, PAD_DS_AGPIO2, PAD_DS_AGPIO3,
};

int pad_suspend(struct nvt_pinctrl_info *info)
{
	PAD_DRIVINGSINK driving[1]={0};
	PAD_PULL pull[1]={0};
	unsigned long nr_pad;

	//1. Confirm pad register of PUPD & DS
	for(nr_pad = 0; nr_pad < TOTAL_PAD; nr_pad++){
		info->pad[nr_pad].pad_gpio_pin = PAD_PUPD_REG[nr_pad];
		info->pad[nr_pad].pad_ds_pin = PAD_DS_REG[nr_pad];
	}

	//2. Read Register & Save information
	for(nr_pad = 0; nr_pad < TOTAL_PAD; nr_pad++){
		pad_get_drivingsink(info->pad[nr_pad].pad_ds_pin ,driving);
		info->pad[nr_pad].driving = *driving;
		pad_get_pull_updown(info->pad[nr_pad].pad_gpio_pin,pull);
		info->pad[nr_pad].direction = *pull;
	}

	#if 0 //debug use
	for(nr_pad = 0; nr_pad < TOTAL_PAD; nr_pad++){
		printk("PUPD(0x%lx, 0x%lx), DS(0x%lx, 0x%lx)\n", info->pad[nr_pad].pad_gpio_pin, info->pad[nr_pad].direction, info->pad[nr_pad].pad_ds_pin, info->pad[nr_pad].driving);
	}
	#endif

	return 0;
}

int pad_resume(struct nvt_pinctrl_info *info)
{

	pad_init(info, TOTAL_PAD);

	return 0;
}
#endif

ER pad_init(struct nvt_pinctrl_info *info, unsigned long nr_pad)
{
	unsigned long cnt;
	int ret = 0;
	#if 0 //debug use
	PAD_DRIVINGSINK driving[1]={0};
	PAD_PULL pull[1]={0};
	#endif

	for (cnt = 0; cnt < nr_pad; cnt++) {
		ret = pad_set_pull_updown(info->pad[cnt].pad_gpio_pin, info->pad[cnt].direction);
		if (ret) {
			pr_err("%s: pad pin 0x%lx pull failed!\n", __func__, info->pad[cnt].pad_gpio_pin);
			return ret;
		}

		ret = pad_set_drivingsink(info->pad[cnt].pad_ds_pin, info->pad[cnt].driving);
		if (ret) {
			pr_err("%s: pad pin 0x%lx driving failed!\n", __func__, info->pad[cnt].pad_ds_pin);
			return ret;
		}
	}

	#if 0 //debug use
	for(nr_pad = 0; nr_pad < TOTAL_PAD; nr_pad++){
		pad_get_drivingsink(info->pad[nr_pad].pad_ds_pin ,driving);
		pad_get_pull_updown(info->pad[nr_pad].pad_gpio_pin,pull);
		printk("PUPD(0x%lx, 0x%lx), DS(0x%lx, 0x%lx)\n", info->pad[nr_pad].pad_gpio_pin, *pull, info->pad[nr_pad].pad_ds_pin, *driving);
	}
	#endif

	return E_OK;
}

ER power_init(struct nvt_power_info *power, int nr_power, struct nvt_pinctrl_info *info)
{
#if !defined(_NVT_FPGA_)
	PAD_POWER_STRUCT pad_power;
	int cnt;
	int ret = 0;

	for (cnt = 0; cnt < nr_power; cnt++) {
		pad_power.pad_power_id = power[cnt].pad_power_id;
		pad_power.pad_power = power[cnt].pad_power;

		ret = pad_set_power(&pad_power);
		if (ret) {
			pr_err("%s: pad_power_id(%lx) set pad_power(%lx) failed!\n", __func__, power[cnt].pad_power_id, power[cnt].pad_power);
			return ret;
		}
	}
#endif
	return E_OK;
}
