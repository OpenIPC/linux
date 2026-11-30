/*
 *  nvt_stbc.c
 *
 *  Author:	Z Y Chai
 *  Created:	Oct 10, 2013
 *  Copyright:	Novatek Inc.
 *
 *  Refine:
 *  Alvin Lin, modify for dts driver style
 *  Nov 16, 2016
 *
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/sysctl.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/of_device.h>
#include <linux/atomic.h>
#include <nvt_stbc_regs.h>
#include <nvt_stbc_ipc_drv.h>
#include <nvt_ipc_cmd.h>
#include <nvt_stbc.h>
#include <nvt_stbc_rtc_drv.h>


static struct ctl_table_header *sysctls_root_table;
static atomic_t nvt_stbc_lock_spi = ATOMIC_INIT(0);

static int nvt_soc_stbc_in_eburn_mode(void);
static int (*symb_ipc_send_and_wait_reply) (
		EN_DRV_STBC_CMD_TYPE only_ack_or_data,
		unsigned char send_cmdID,
		unsigned char send_data0,
		unsigned char send_data1,
		unsigned char send_data2,
		unsigned char expect_receive_cmdID,
		unsigned int *receive_data_result)=NULL;

static int stbc_find_symbol(char *name, unsigned long *sym_val)
{
	struct kernel_symbol *sym = NULL;

	sym = (void *)find_symbol(name, NULL, NULL, 1, true);
	if(sym) {
		*sym_val = sym->value;
		return 0;
	} else {
		pr_err("[%s] can not find a symbol [%s]\n", __func__, name);
		return -ENOENT;
	}
}

static int _find_symbol_check(char *func_symb)
{
	unsigned long ret_val=0;
	pr_debug("[%s] func_symb : %s \n",__func__ ,func_symb);

	if(strcmp(func_symb, "ipc_send_and_wait_reply") == 0) {
		if(symb_ipc_send_and_wait_reply == NULL) {
			if(stbc_find_symbol("ipc_send_and_wait_reply", &ret_val) == 0) {
				symb_ipc_send_and_wait_reply=(void *)ret_val;
				pr_crit("register : ipc_send_and_wait_reply");
			} else {
				pr_err("error in find_symbol : ipc_send_and_wait_reply");
				return -ENOENT;
			}
		}

	} else 
		pr_err("[%s] name mismatch\n", __func__);

	return 0;
}

static int nvt_soc_stbc_in_eburn_mode(void)
{
	int ret = 0;
	u32 reg_val;
	unsigned long *mailbox_addr;

	mailbox_addr = ioremap( REG_STBC_BASE+STBCREG_MAILBOX, 0x4);
	if(mailbox_addr == NULL) {
		pr_err("[%s]stbc mailbox reg ioremap fail\n", __func__);
		ret = -EIO;
	}

	reg_val = readl(mailbox_addr);
	if (reg_val == 0xA0 || reg_val == 0xB0 || reg_val == 0xC0)
		ret = 1;

	iounmap(mailbox_addr);
	return ret;
}

int nvt_stbc_stay_in_sram(void)
{
	int ret;
	int resp_val = (KER_STBC_IPC_CMD_ACK_CMD << STBC_CMD_SHIFT) |
		(KER_STBC_IPC_CMD_SYS_STBC_IDLE_IN_SRAM << STBC_DATA_SHIFT);
	unsigned int _ipc_result=0;

	if(_find_symbol_check("ipc_send_and_wait_reply") <0 )
		return -ENOENT;

	if (nvt_soc_stbc_in_eburn_mode())
		return 0;

	if (atomic_read(&nvt_stbc_lock_spi))
		return 0;

	do {
		ret = symb_ipc_send_and_wait_reply(
				IPC_CMD_REPLY_ACK, 
				KER_STBC_IPC_CMD_SYS_STBC_IDLE_IN_SRAM,
				0x0,
				0x0,
				0x0,
				KER_STBC_IPC_CMD_SYS_STBC_IDLE_IN_SRAM,
				&_ipc_result);

		if(ret < 0) 
			pr_err("[%s]ipc ret error(%d)\n", __func__,  ret);

		pr_debug("[%s][result: %08X]\n", __func__,  _ipc_result);
	} while (_ipc_result != resp_val);

	return ret;
}

void nvt_stbc_exit_idle(void)
{
	int ret;
	unsigned int _ipc_result=0;

	if(_find_symbol_check("ipc_send_and_wait_reply") <0 )
		return; /*-ENOENT;*/

	if (atomic_read(&nvt_stbc_lock_spi))
		return;

	ret = symb_ipc_send_and_wait_reply(
			IPC_CMD_REPLY_ACK, 
			KER_STBC_IPC_CMD_SYS_STBC_EXIT_IDLE,
			0x0,
			0x0,
			0x0,
			KER_STBC_IPC_CMD_SYS_STBC_EXIT_IDLE,
			&_ipc_result);

	if(ret < 0) 
		pr_err("[%s]ipc ret error(%d)\n", __func__,  ret);

	pr_debug("[%s][result: %08X]\n", __func__,  _ipc_result);
}

void nvt_stbc_reset(void)
{
	int ret;
	unsigned int _ipc_result=0;

	if(_find_symbol_check("ipc_send_and_wait_reply") <0 )
		return; /*-ENOENT;*/

	ret = symb_ipc_send_and_wait_reply(
			IPC_CMD_REPLY_ACK, 
			KER_STBC_IPC_CMD_SYS_RESET_STBC,
			0x0,
			0x0,
			0x0,
			KER_STBC_IPC_CMD_SYS_RESET_STBC,
			&_ipc_result);

	if(ret < 0) 
		pr_err("[%s]ipc ret error(%d)\n", __func__,  ret);

	pr_debug("[%s][result: %08X]\n", __func__,  _ipc_result);
}

void nvt_stbc_power_off(void)
{
	int ret;
	unsigned int _ipc_result=0;

	if(_find_symbol_check("ipc_send_and_wait_reply") <0 )
		return; /*-ENOENT;*/

	ret = symb_ipc_send_and_wait_reply(
			IPC_CMD_REPLY_ACK, 
			KER_STBC_IPC_CMD_POWER_OFF,
			0x0,
			0x0,
			0x0,
			KER_STBC_IPC_CMD_POWER_OFF,
			&_ipc_result);

	if(ret < 0) 
		pr_err("[%s]ipc ret error(%d)\n", __func__,  ret);

	pr_debug("[%s][result: %08X]\n", __func__,  _ipc_result);
}

u8 nvt_stbc_read_reg(unsigned short reg)
{
	u8 reg_val = 0;
	int ret;
	unsigned int _ipc_result=0;

	if(_find_symbol_check("ipc_send_and_wait_reply") <0 )
		return reg_val; /*-ENOENT;*/

	ret = symb_ipc_send_and_wait_reply(
			IPC_CMD_REPLY_DATA, 
			KER_STBC_IPC_CMD_READ_REGISTER,
			(u8)(reg>>8),
			(u8)(reg&0xFF),
			0x0,
			KER_STBC_IPC_CMD_READ_REGISTER,
			&_ipc_result);

	if(ret < 0) 
		pr_err("[%s]ipc ret error(%d)\n", __func__,  ret);
	else
		reg_val = (u8)(_ipc_result >> STBC_DATA_SHIFT);

	pr_debug("[%s][result: %08X]\n", __func__,  _ipc_result);
	return reg_val;
}

int nvt_stbc_write_reg(u8 reg_val, unsigned short reg)
{
	int ret;
	unsigned int _ipc_result=0;

	if(_find_symbol_check("ipc_send_and_wait_reply") <0 )
		return -ENOENT;

	ret = symb_ipc_send_and_wait_reply(
			IPC_CMD_REPLY_ACK, 
			KER_STBC_IPC_CMD_WRITE_REGISTER,
			(u8)(reg>>8),
			(u8)(reg&0xFF),
			reg_val,
			KER_STBC_IPC_CMD_WRITE_REGISTER,
			&_ipc_result);

	pr_debug("[%s][result: %08X]\n", __func__,  _ipc_result);

	if(ret < 0) {
		pr_err("[%s]ipc ret error(%d)\n", __func__,  ret);
		return ret;
	}

	return 0;
}

#define LEAPYEAR(year) (!((year) % 4) && (((year) % 100) || !((year) % 400)))

static int nvt_soc_os_gmtime(u32 total_sec, struct rtc_time *tm)
{
	int ret = 0;
	u32 daysecond;
	u32 daycount;
	u32 year = 1970;
	u32 DayOfMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
	u32 SECS_DAY = 24 * 60 * 60;

	if (tm == NULL) {
		ret = -EINVAL;
		pr_info("%s tm is NULL !\n", __func__);
		goto out;
	}

	daysecond = total_sec % SECS_DAY;
	daycount = total_sec / SECS_DAY;

	tm->tm_sec = daysecond % 60;
	daysecond /= 60;
	tm->tm_min = daysecond % 60;
	tm->tm_hour = daysecond / 60;
	tm->tm_wday = (daycount + 4) % 7;/*day count 0 is Thursday*/

	while (daycount >= (LEAPYEAR(year) ? 366 : 365)) {
		daycount -= (LEAPYEAR(year) ? 366 : 365);
		year++;
	}

	tm->tm_year = year - 1900;
	tm->tm_yday = daycount;
	tm->tm_mon = 0;
	DayOfMonth[1] += LEAPYEAR(year) ? 1 : 0;

	while (daycount >= DayOfMonth[tm->tm_mon]) {
		daycount -= DayOfMonth[tm->tm_mon];
		tm->tm_mon++;
	}

	tm->tm_mday = daycount + 1;
	tm->tm_isdst = 0;

out:
	return ret;
}

static int nvt_soc_os_tm_OutOfRange(struct rtc_time *tm)
{
	if (tm->tm_year < 70 || tm->tm_year > 206)
		return 1;

	if (tm->tm_year == 206) {
		if (tm->tm_mon > 1)
			return 1;
		else if (tm->tm_mon == 1) {
			if (tm->tm_mday > 7) {
				return 1;
			} else if (tm->tm_mday == 7) {
				if (tm->tm_hour > 6)
					return 1;
				else if (tm->tm_hour == 6) {
					if (tm->tm_min > 28
					||
					(tm->tm_min == 28 && tm->tm_sec > 15))
						return 1;
				}
			}
		}
	}

	return 0;
}

static int nvt_soc_os_timegm(u32 *total_sec, struct rtc_time *tm)
{
	int ret = 0;
	u32 year, yeardiff;
	u32 month = 0;
	u32 daycount = 0;
	u32 DayOfMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

	if (total_sec == NULL || tm == NULL) {
		pr_info("%s invaild parameters !\n", __func__);
		ret = -EINVAL;
		goto out;
	}

	if (nvt_soc_os_tm_OutOfRange(tm)) {
		pr_err("%s tm struct out of range !\n", __func__);
		ret = -EINVAL;
		goto out;
	}

	year = tm->tm_year + 1900;
	yeardiff = year - 1970;
	daycount = yeardiff * 365;
	/*1972 is the first leap year since 1970*/
	daycount += ((yeardiff + 1)/4);	daycount -= ((yeardiff + 69)/100);
	daycount += ((yeardiff + 369)/400);

	DayOfMonth[1] += LEAPYEAR(year) ? 1 : 0;
	while (month < tm->tm_mon) {
		daycount += DayOfMonth[month];
		++month;
	}

	daycount += (tm->tm_mday - 1);

	*total_sec = (((daycount * 24 + tm->tm_hour) * 60) + tm->tm_min) * 60
		+ tm->tm_sec;

out:
	return ret;
}

int nvt_soc_stbc_get_time(struct rtc_time *tm)
{
	u32 total_seconds;
	int ret = 0;

	if (tm == NULL) {
		ret = -EINVAL;
		pr_err("%s tm is NULL !\n", __func__);
		goto out;
	}

	total_seconds = nvt_stbc_drv_get_time();
	if (nvt_soc_os_gmtime(total_seconds, tm)) {
		pr_err("%s second to date convert fail !\n", __func__);
		ret = -EINVAL;
		goto out;
	}


	/*kwinyee debug*/
#if 0
	pr_info("year = %d, mon = %d, yday = %d, hour = %d,"
	"min = %d, sec = %d\n",
	tm->tm_year, tm->tm_mon, tm->tm_yday, tm->tm_hour, tm->tm_min,
			tm->tm_sec);
#endif

out:
	return ret;
}
EXPORT_SYMBOL(nvt_soc_stbc_get_time);

int nvt_soc_stbc_set_time(struct rtc_time *tm)
{
	int ret = 0;
	u32 total_sec;

	if (tm == NULL) {
		pr_err("%s invalid tm strunct !\n", __func__);
		ret = -EINVAL;
		goto out;
	}

	if (nvt_soc_os_timegm(&total_sec, tm)) {
		pr_err("%s convert second fail !\n", __func__);
		ret = -EINVAL;
		goto out;
	}

	nvt_stbc_drv_set_time(total_sec);

out:
	return ret;
}
EXPORT_SYMBOL(nvt_soc_stbc_set_time);


void nvt_soc_stbc_enable_wdog(unsigned short sec)
{
	unsigned short msec = sec * 1000;
	int ret;
	u32 reg_val;

	if(_find_symbol_check("ipc_send_and_wait_reply") <0 )
		return; /*-ENOENT;*/

	ret = symb_ipc_send_and_wait_reply(
			IPC_CMD_REPLY_ACK, 
			KER_STBC_IPC_CMD_ENABLE_WATCHDOG_TIMER,
			(u8)(msec >> 8),
			(u8)(msec & 0xFF),
			0x0,
			KER_STBC_IPC_CMD_ENABLE_WATCHDOG_TIMER,
			&reg_val);

	pr_debug("[%s][result: %08X]\n", __func__,  reg_val);

	if(ret < 0)
		pr_err("[%s]ipc ret error(%d)\n", __func__,  ret);
}

void nvt_soc_stbc_kick_wdog(void)
{
	int ret;
	u32 reg_val;

	if(_find_symbol_check("ipc_send_and_wait_reply") <0 )
		return; /*-ENOENT;*/

	ret = symb_ipc_send_and_wait_reply(
			IPC_CMD_REPLY_ACK, 
			KER_STBC_IPC_CMD_RESET_WATCHDOG,
			0x0,
			0x0,
			0x0,
			KER_STBC_IPC_CMD_RESET_WATCHDOG,
			&reg_val);

	pr_debug("[%s][result: %08X]\n", __func__,  reg_val);

	if(ret < 0)
		pr_err("[%s]ipc ret error(%d)\n", __func__,  ret);
}

int nvt_soc_stbc_set_alarm(struct nvt_stbc_alarm *palarm)
{
	int ret = 0;
	u32 reg_val;

	if(_find_symbol_check("ipc_send_and_wait_reply") <0 )
		return -ENOENT; 

	reg_val = nvt_stbc_drv_get_rtc_base_reg();
	//kwinyee debug
	//pr_info("base_reg:0x%x\n", reg_val);

	//calculate days
	reg_val /=86400;
	palarm->u16Day += (u16)reg_val;

	//kwinyee debug
	//pr_info("alarm day:%d hour:%d min:%d sec:%d\n", palarm->u16Day, palarm->u8Hour, palarm->u8Min, palarm->u8Sec);
	
	ret = symb_ipc_send_and_wait_reply(
			IPC_CMD_REPLY_ACK,
			KER_STBC_IPC_CMD_SET_WAKE_UP_TIME,
			palarm->u8Hour,
			palarm->u8Min,
			palarm->u8Sec,
			KER_STBC_IPC_CMD_SET_WAKE_UP_TIME,
			&reg_val);

	if(ret < 0)
		pr_info("%s wait stbc alarm time response fail 1 !\n", __func__);


	ret = symb_ipc_send_and_wait_reply(
			IPC_CMD_REPLY_ACK,
			KER_STBC_IPC_CMD_SET_WAKE_UP_DAY,
			((palarm->u16Day >> 8) & 0xFF),
			(palarm->u16Day & 0xFF),
			0x1,
			KER_STBC_IPC_CMD_SET_WAKE_UP_DAY,
			&reg_val);

	if (ret < 0)
		pr_info("%s wait stbc alarm time response fail 2 !\n", __func__);


	return reg_val;
}

int nvt_soc_stbc_get_alarm(struct rtc_time *tm)
{
	u32 reg_val;
	u32 total_sec = 0;
	int ret = 0;

	if(_find_symbol_check("ipc_send_and_wait_reply") <0 )
		return -ENOENT; 

	//get hour, min, sec
	ret = symb_ipc_send_and_wait_reply(
			IPC_CMD_REPLY_DATA,
			KER_STBC_IPC_CMD_GET_WAKE_UP_TIME,
			0x0,
			0x0,
			0x0,
			KER_STBC_IPC_CMD_GET_WAKE_UP_TIME,
			&reg_val);

	if(ret < 0)
		pr_info("%s wait stbc alarm time response fail !\n", __func__);

	total_sec = reg_val & 0xFF;
	total_sec += ((reg_val >> 8) & 0xFF) * 60;
	total_sec += ((reg_val >> 16) & 0xFF) * 3600;

	//get day
	ret = symb_ipc_send_and_wait_reply(
			IPC_CMD_REPLY_DATA,
			KER_STBC_IPC_CMD_GET_WAKE_UP_DAY,
			0x0,
			0x0,
			0x0,
			KER_STBC_IPC_CMD_GET_WAKE_UP_DAY,
			&reg_val);

	if (ret < 0)
		pr_info("%s wait stbc alarm time response fail !\n", __func__);


	total_sec += (reg_val & 0xFFFF) * 86400;

	nvt_soc_os_gmtime(total_sec, tm);

	return 0;

}


/* stbc spi_lock/ update related */
static int user_atoi(char __user *ubuf, size_t len)
{
	char buf[16];
	unsigned long res;
	int ret;

	if (len > 15)
		return -EINVAL;

	if (copy_from_user(buf, ubuf, len))
		return -EFAULT;

	buf[len] = 0;
	ret = kstrtoul(buf, 10, &res);
	if (res > INT_MAX || ret != 0)
		return -ERANGE;
	return res;
}

static int nvt_stbc_lock_spi_procctl(struct ctl_table *ctl, int write,
			 void __user *buffer, size_t *lenp, loff_t *fpos)
{
	int lock_stat;

	if (!write)
		return proc_dointvec(ctl, write, buffer, lenp, fpos);

	lock_stat = user_atoi(buffer, *lenp);

	if (lock_stat != 0) {
		nvt_stbc_stay_in_sram();
		atomic_set(&nvt_stbc_lock_spi, 1);
	} else {
		atomic_set(&nvt_stbc_lock_spi, 0);
		nvt_stbc_exit_idle();
	}

	return *lenp;

}

static struct ctl_table nvt_stbc_sysctls[] = {
	{
		.procname	= "nvt_stbc_lock_spi",
		/* Data pointer and size. */
		.data		= &nvt_stbc_lock_spi,
		.maxlen		= sizeof(nvt_stbc_lock_spi),
		.mode		= 0644,	/* Mode, proc handler. */
		.proc_handler	= nvt_stbc_lock_spi_procctl
	},
	{}
};

static struct ctl_table sysctls_root[] = {
	{
		.procname	= "nvt",
		.mode		= 0555,
		.child		= nvt_stbc_sysctls
	},
	{}
};

int __init nvt_stbc_init(void)
{
	sysctls_root_table = register_sysctl_table(sysctls_root);
	return 0;
}

void nvt_stbc_remove(void)
{
	if (sysctls_root_table)
		unregister_sysctl_table(sysctls_root_table);
}

EXPORT_SYMBOL(nvt_stbc_stay_in_sram);
EXPORT_SYMBOL(nvt_stbc_exit_idle);
EXPORT_SYMBOL(nvt_stbc_reset);
EXPORT_SYMBOL(nvt_stbc_power_off);
EXPORT_SYMBOL(nvt_stbc_read_reg);
EXPORT_SYMBOL(nvt_stbc_write_reg);
EXPORT_SYMBOL(nvt_soc_stbc_enable_wdog);
EXPORT_SYMBOL(nvt_soc_stbc_kick_wdog);

postcore_initcall(nvt_stbc_init);
module_exit(nvt_stbc_remove);
