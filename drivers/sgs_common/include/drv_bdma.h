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

#ifndef __DRV_BDMA_H__
#define __DRV_BDMA_H__

typedef enum
{
    BDMA_PROC_DONE       = 0,
    BDMA_ERROR           = -1,
    BDMA_POLLING_TIMEOUT = -2,
    BDMA_NO_INIT         = -3,
    BDMA_NO_SUPPORT      = -4
} bdma_err;

typedef enum
{
    /* MEMORY */
    BDMA_SRC_MIU0 = 0,
    BDMA_SRC_MIU1,
    BDMA_SRC_IMI,
    BDMA_SRC_PMIMI,
    BDMA_SRC_PSRAM,

    /* PATTERN FILL */
    BDMA_SRC_MEM,

    /* FSP-QSPI */
    BDMA_SRC_SPI,
    BDMA_SRC_PMSPI,

    /* MSPI */
    BDMA_SRC_MSPI0,
    BDMA_SRC_MSPI1,
    BDMA_SRC_MSPI2,
    BDMA_SRC_MSPI3,

    /* PSPI */
    BDMA_SRC_PSPI0,
    BDMA_SRC_PSPI1
} bdma_src_select;

typedef enum
{
    /* MEMORY */
    BDMA_DST_MIU0 = 0,
    BDMA_DST_MIU1,
    BDMA_DST_IMI,
    BDMA_DST_PMIMI,
    BDMA_DST_PSRAM,

    /* PATTERN SEARCH */
    BDMA_DST_SEARCH,

    /* CRC */
    BDMA_DST_CRC,

    /* FSP-QSPI */
    BDMA_DST_SPI,
    BDMA_DST_PMSPI,

    /* MSPI */
    BDMA_DST_MSPI0,
    BDMA_DST_MSPI1,
    BDMA_DST_MSPI2,
    BDMA_DST_MSPI3,

    /* PSPI */
    BDMA_DST_PSPI0,
    BDMA_DST_PSPI1,

    /* XZDEC */
    BDMA_DST_XZDEC,
} bdma_dst_select;

typedef enum
{
    BDMA_DATA_BYTE_1  = 0x0,
    BDMA_DATA_BYTE_2  = 0x1,
    BDMA_DATA_BYTE_4  = 0x2,
    BDMA_DATA_BYTE_8  = 0x3,
    BDMA_DATA_BYTE_16 = 0x4
} bdma_data_width;

typedef enum
{
    BDMA_ADDR_INC = 0x0,
    BDMA_ADDR_DEC = 0x1
} bdma_addr_mode;

typedef void (*bdma_callback)(void *);

typedef struct
{
    u32 u32SrcWidth;  ///< Width of source
    u32 u32SrcOffset; ///< Line-to-line offset of source
    u32 u32DstWidth;  ///< Width of destination
    u32 u32DstOffset; ///< Line-to-line offset of destination
} bdma_line_offset;

typedef struct
{
    u8  reflection; // byte reflection
    u32 polynomial; // the polynomial to generate CRC
    u32 seedvalue;  // the seed value for CRC
} bdma_crc;

typedef struct
{
    u8  antimatch;   // enable anti match
    u8  mobf;        // enable MOBF mode
    u32 patternmask; // the seed value for CRC
    u32 mobfkey;
    u32 patternaddr; // pattern found addr
} bdma_search;

typedef struct
{
    u8                bIntMode;
    u8                bEnLineOfst;
    bdma_src_select   eSrcSel;
    bdma_dst_select   eDstSel;
    bdma_data_width   eSrcDataWidth;
    bdma_data_width   eDstDataWidth;
    bdma_addr_mode    eDstAddrMode;
    ss_miu_addr_t     pSrcAddr;
    ss_miu_addr_t     pDstAddr;
    u32               u32TxCount;
    u32               u32Pattern;
    bdma_line_offset *pstLineOfst;
    bdma_crc *        pstCrcst;
    bdma_search *     pstSearchst;
    bdma_callback     pfTxCbFunc;
    void *            pTxCbParm;
} bdma_param;

typedef enum
{
    // BDMA0
    BDMA_CH0 = 0,
    BDMA_CH1,
    BDMA_CH2,
    BDMA_CH3,

    // BDMA2
    BDMA2_CH0,
    BDMA2_CH1,
    BDMA2_CH2,
    BDMA2_CH3,

    // BDMA3
    BDMA3_CH0,
    BDMA3_CH1,
    BDMA3_CH2,
    BDMA3_CH3,

    BDMA_CH_NUM
} bdma_channel;

bdma_err drv_bdma_initialize(u8 channel);
bdma_err drv_bdma_uninitialize(u8 channel);
bdma_err drv_bdma_transfer(u8 channel, bdma_param *param);
bdma_err drv_bdma_hw_direct_run(u8 channel, bdma_param *param);
void     drv_bdma_abort(u8 channel, bdma_param *param);
void     drv_bdma_reset(void);

#endif /* __DRV_BDMA_H__ */
