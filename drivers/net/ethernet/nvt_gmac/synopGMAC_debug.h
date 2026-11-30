#ifndef SYNOPGMAC_DEBUG_H
#define SYNOPGMAC_DEBUG_H

#if defined(CONFIG_NVT_PRINTK)
#include <linux/nvt_printk.h>
#define mac_info nvt_info
#define mac_warn nvt_warn
#define mac_err nvt_err
#define mac_noticep nvt_notice_probe
#define mac_noticef nvt_notice_free
#define mac_infop nvt_info_probe
#define mac_dbg nvt_dbg
#else
#define mac_info pr_info
#define mac_warn pr_crit
#define mac_err pr_err
#define mac_noticep pr_crit
#define mac_noticef pr_crit
#define mac_infop pr_info
#define mac_dbg pr_debug
#endif

#endif