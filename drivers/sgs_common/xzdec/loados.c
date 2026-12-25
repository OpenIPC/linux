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

#include <string.h>
#include <stdio.h>
#include <drv_part.h>
#include <drv_xzdec.h>
#include <hal_xzdec.h>
#include <sys_sys_uimage.h>
#include "vm_types.ht"
#include "drv_part.h"
#include "sys_sys_isw_cli.h"
#include "cam_os_wrapper.h"
#include "sys_sys_core.h"

#define ALIGN(x, a) (((x) + (a)-1) & ~((a)-1))

static int do_loados(CLI_t *pCli, char *p)
{
    u8 *                  head_buf = NULL;
    u8 *                  comp_buf = NULL;
    char *                part_name;
    char *                header_mode;
    char *                dst_mode;
    char *                size_mode;
    char *                xz_mode;
    char *                load_offset_mode;
    u8                    xz_select;
    u32                   comp_buf_addr;
    u32                   header_buf_addr;
    u32                   load_buf;
    u32                   part_offset;
    u32                   image_head_size = 0x40;
    u32                   image_size      = 0;
    xzdec_handle          handle          = NULL;
    xzdec_buf             buf;
    const image_header_t *os_hdr = NULL;
    struct sgs_part     part   = {0};

    if (CliTokenCount(pCli) < 4)
        return eCLI_PARSE_ERROR;

    buf.out_size = 0;
    part_name    = CliTokenPop(pCli);
    header_mode  = CliTokenPop(pCli);
    dst_mode     = CliTokenPop(pCli);
    size_mode    = CliTokenPop(pCli);
    xz_mode      = CliTokenPop(pCli);

    if (CliTokenCount(pCli) > 4)
    {
        load_offset_mode = CliTokenPop(pCli);
        part_offset      = CamOsStrtoul(load_offset_mode, NULL, 16);
    }
    else
    {
        part_offset = 0;
    }

    if (!strcmp(xz_mode, "MIU"))
    {
        xz_select = XZDEC_BDMA_MIU_TO_DEC;
        head_buf  = (u8 *)CamOsStrtoul(header_mode, NULL, 16);
    }
    else if (!strcmp(xz_mode, "SPI"))
    {
        xz_select = XZDEC_BDMA_SPI_TO_DEC;
        if (!sgs_part_get_active((u8 *)part_name, &part))
        {
            CamOsPrintf("get active part fail!\r\n");
            return eCLI_PARSE_ERROR;
        }

        head_buf        = (u8 *)CamOsMemCalloc(1, image_head_size);
        header_buf_addr = (u32)head_buf;
        memset(head_buf, 0, image_head_size);
        if (!head_buf)
        {
            CamOsPrintf("hdr alloc memory fail!\n");
            return eCLI_PARSE_ERROR;
        }

        if (image_head_size != sgs_part_load(&part, part_offset, head_buf, image_head_size))
        {
            CamOsMemRelease((void *)header_buf_addr);
            CamOsPrintf("Error load header data!!!\n");
            return eCLI_PARSE_ERROR;
        }
    }
    else
    {
        return eCLI_PARSE_ERROR;
    }

    os_hdr = (const image_header_t *)head_buf;

    if (!strcmp(dst_mode, "by_header"))
    {
        load_buf = UIMAGE_GET_IMG_LOAD_ADDR(os_hdr);
    }
    else
    {
        load_buf = CamOsStrtoul(dst_mode, NULL, 16);
    }

    if (!strcmp(size_mode, "by_header"))
    {
        image_size = UIMAGE_GET_IMG_SIZE(os_hdr);
    }
    else
    {
        image_size = CamOsStrtoul(size_mode, NULL, 16);
    }

    if (UIMAGE_CHECK_MAGIC(os_hdr) && UIMAGE_COMP_LZMA2 == UIMAGE_GET_IMG_COMP(os_hdr))
    {
        buf.select = xz_select;

        if (buf.select == XZDEC_BDMA_SPI_TO_DEC)
        {
            buf.in_part = &part;
            buf.in      = image_head_size + part_offset;
            buf.in_size = image_size;
            buf.out     = (u8 *)load_buf;
            buf.head    = 0;
        }
        else
        {
            buf.in_part = NULL;
            buf.in      = (u64)load_buf + image_head_size;
            buf.in_size = image_size;
            buf.out     = (u8 *)ALIGN(load_buf + image_head_size + image_size, 64);
            buf.head    = (u8 *)(unsigned long)(buf.in);
        }

        comp_buf      = (u8 *)CamOsMemCalloc(2, image_size);
        comp_buf_addr = (u32)comp_buf;

        if (XZDEC_SUCCESS != drv_xzdec_init(0, comp_buf))
        {
            if (xz_select == XZDEC_BDMA_SPI_TO_DEC)
            {
                CamOsMemRelease((void *)header_buf_addr);
            }
            CamOsMemRelease((void *)comp_buf_addr);
            CamOsPrintf("xzdec init port0 fail!\n");
            return eCLI_PARSE_ERROR;
        }

        handle = drv_xzdec_get(0);

        if (XZDEC_SUCCESS != drv_xzdec_decode(handle, &buf))
        {
            if (xz_select == XZDEC_BDMA_SPI_TO_DEC)
            {
                CamOsMemRelease((void *)header_buf_addr);
            }
            CamOsMemRelease((void *)comp_buf_addr);
            CamOsPrintf("sz decompression fail!!!\n");
            return eCLI_PARSE_ERROR;
        }
    }

    if (comp_buf)
        CamOsMemRelease((void *)comp_buf_addr);

    if (xz_select == XZDEC_BDMA_SPI_TO_DEC)
        CamOsMemRelease((void *)header_buf_addr);

    return eCLI_PARSE_OK;
}

SGS_RTOS_CLI_CMD(loados, "xzdec cmd", "loados part_name header_mode dst_mode size_mode xz_mode\n", do_loados);
