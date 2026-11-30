#ifndef _NT72_NAND_CONFIG_H_
#define _NT72_NAND_CONFIG_H_

#if defined(__UBOOT__)
#define IS_UBOOT
#elif defined(__XBOOT__)
#define IS_XBOOT
#elif defined(__NAND_CVT__)
#define IS_CVT
#elif defined(__SECOS__)
#define IS_SECOS
#else
#define IS_KERNEL
#endif

#ifdef IS_CVT
#include <string.h>
#include "arch_time.h"
#include "common.h"
#include "mmu.h"
#include "ntreg.h"
#include "ntirq.h"
#include "nt72668_acp.h"
#include "nt72668_inc.h"
#include "irq_test.h"
#endif

#ifdef IS_SECOS
typedef unsigned long long u64;
#include <string.h>
#include "mmu.h"
#include "os_compat.h"
#include "nt72_nand_secos.h"
#endif

#if defined(IS_CVT) || defined(IS_XBOOT)
#include "nt72_nand_osless.h"
#endif

#ifdef IS_UBOOT
#include "nt72_nand_uboot.h"
#endif

#ifdef IS_XBOOT
#include <cache.h>
#include <common.h>
#include <boot1/disk.h>
#endif

#ifdef IS_KERNEL
/* function name are different in linux 3.10 and linux 4.x */
/* Turn on the definition if linux 3.10 for old function name or variable */
//#define KAPI_LINUX3	// For linux 3.10
#endif

#if defined(IS_UBOOT)
#define nfc_info printf
#define nfc_warn printf
#define nfc_err printf
#define nfc_noticep printf
#define nfc_infop printf
#define nfc_dbg printf
#elif defined(CONFIG_NVT_PRINTK)
#define nfc_info nvt_info
#define nfc_warn nvt_warn
#define nfc_err nvt_err
#define nfc_noticep nvt_notice_probe
#define nfc_infop nvt_info_probe
#define nfc_dbg nvt_dbg
#else
#define nfc_info pr_info
#define nfc_warn pr_warning
#define nfc_err pr_err
#define nfc_noticep pr_notice
#define nfc_infop pr_info
#define nfc_dbg pr_debug
#endif

#if defined(IS_CVT)
#define nfc_ui printf
#endif

#ifdef CONFIG_NVT_NAND_FLASH_CONTROLLER_BBT
#define USE_BBT
/* #define USE_BBT_CHECKSUM */
#endif

#if defined(CONFIG_NVT_NAND_FLASH_CONTROLLER_SHARE_CI) || !defined(IS_KERNEL)
#define SHARE_GPIO_WITH_CI
#endif

#if defined(CONFIG_NVT_NAND_FLASH_CONTROLLER_QUIET_DUMP)
#define nfc_dump nfc_dbg
#define _KERN_DUMP KERN_DEBUG
#else
#define nfc_dump nfc_err
#define _KERN_DUMP KERN_ERR
#endif

#ifdef CONFIG_NVT_NAND_FLASH_CONTROLLER_STBC_ECC_SWITCH
#define STBC_ECC_SWITCH
#endif

#ifdef CONFIG_NVT_NAND_FLASH_CONTROLLER_DEBUGFS
#define HAS_DEBUGFS
#endif

#ifdef CONFIG_NVT_NAND_FLASH_CONTROLLER_BY_PART_ECC_INV
#define USE_ECC_INV
#define USE_ECC_INV_TABLE
#define MAX_NR_BLOCKS 8192
#endif

#if defined(CONFIG_NVT_NAND_FLASH_CONTROLLER_NPT)
#define HAS_NPT
#define NPT_BASE_BLOCK		(16)
#define NPT_MAX_NR_PART		(32)
#define NPT_RESERVED_BLOCKS	(3)
#endif

#ifdef CONFIG_NVT_NAND_FLASH_CONTROLLER_MTD_DIRECT_DMA
#define MTD_COPY_FREE
/* #define MTD_COPY_FREE_READ_A */
/* #define MTD_COPY_FREE_WRITE_UA */
#endif

#ifdef CONFIG_MTD_NAND_TEST_SUITE
#define HAS_NTS
#endif

#if defined(IS_KERNEL)
#define USE_DT
#define USE_IO_REMAP
#endif

#if defined(IS_SECOS)
#define USE_DEVFS
#define USE_VA_MAP
#endif

#ifndef CONFIG_NVT_NAND_FLASH_CONTROLLER_BITFLIP_THRESHOLD
#define MTD_BITFLIP_THRESHOLD 0
#else
#define MTD_BITFLIP_THRESHOLD \
	(CONFIG_NVT_NAND_FLASH_CONTROLLER_BITFLIP_THRESHOLD)
#endif


/* global configurations */
#if defined(IS_KERNEL)
#define USE_INTERRUPT
#define MAX_NR_SUBPAGE 8
#define READ_RETRY_COUNT 10
#define INTERRUPT_TIMEOUT (20 * HZ)     /* 20 seconds */
#define REG_POLLING_TIMEOUT (20 * HZ)   /* 20 seconds */
#elif defined(IS_UBOOT) || defined(IS_XBOOT)
#define MAX_NR_SUBPAGE 8
#define READ_RETRY_COUNT 10
#define INTERRUPT_TIMEOUT (5 * HZ)
#define REG_POLLING_TIMEOUT (5 * HZ)
#elif defined(IS_SECOS)
#define MAX_NR_SUBPAGE 8
#define READ_RETRY_COUNT 10
#define INTERRUPT_TIMEOUT (5 * HZ)
#define REG_POLLING_TIMEOUT (5 * HZ)
#else
#define USE_INTERRUPT
#define MAX_NR_SUBPAGE 16
#define READ_RETRY_COUNT 0
#define INTERRUPT_TIMEOUT (50 * HZ)
#define REG_POLLING_TIMEOUT (50 * HZ)
#endif

/* TPS configurations */
#define HOLD_RETRY_COUNT    (10)
#define HOLD_DELAY_MS       (10)// delay time when REE request but cannot get grant
#define TEE_HOLD_TIMEOUT_MS (50)// timeout of TEE try to hold TPS bus
#define REE_HOLD_TIMEOUT_MS (50)// timeout of REE try to hold TPS bus

/* extra checks */
#ifndef IS_XBOOT
#define EXTRA_WAIT_NFC_READY
#ifndef IS_KERNEL
#define EXTRA_CHECK_CACHE_ALIGNMENT
#endif
#endif

/* dump */
#ifndef IS_CVT
#define DUMP_REG_ON_ERROR
#ifndef IS_XBOOT
#define DUMP_ECC_ON_BITFLIP
/* #define DUMP_ECC_ON_BLANK */
#define DUMP_DATA_ON_ERROR
/* #define DUMP_CONTROL_REGS */
#endif
#endif

/* debug features */
#if !defined(IS_XBOOT) && !defined(IS_CVT)
#define ENABLE_CMD_HIST
#define CMD_HIST_SIZE 10
/*
#define ENABLE_BUS_SNIFFER
#define BUS_SNIFFER_SIZE 512
*/
#endif

#ifdef IS_CVT
/* #define ENABLE_BLANK_CHECK */
#endif

#ifdef IS_SECOS
#define HAS_TPS
#endif

#ifdef IS_KERNEL
#if defined(CONFIG_NVT_NAND_FLASH_CONTROLLER_TPS)
#define HAS_TPS
#endif
#endif

/* selftests */
#ifndef IS_XBOOT
#define SELFTEST_NAND_PARAMS
#endif

#if defined(IS_CVT) || defined(IS_UBOOT)
#define MAX_PAGE_SIZE 8192
#define MAX_OOB_SIZE 512
#define MAX_PAGE_PER_BLOCK 128
#define MAX_BLOCK_SIZE ((MAX_PAGE_SIZE + MAX_OOB_SIZE) * MAX_PAGE_PER_BLOCK)
#endif

#endif /* _NT72_NAND_CONFIG_H_ */
