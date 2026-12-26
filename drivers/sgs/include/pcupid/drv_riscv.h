/*
 * drv_riscv.h - Sgs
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

#ifndef _DRV_RISCV_H_
#define _DRV_RISCV_H_

#include <linux/platform_device.h>

#define IH_MAGIC 0x27051956 /* Image Magic Number       */
#define IH_NMLEN 32         /* Image Name Length        */

#define uimage_to_cpu(x) be32_to_cpu(x)
#define cpu_to_uimage(x) cpu_to_be32(x)

struct riscv_image
{
    void *        image;
    unsigned long header_size;
    unsigned long image_size;
    unsigned long data_size;
    unsigned long data_offset;
    int           data_comp_type;
    unsigned long ld_addr;
    unsigned long ep_addr;
    unsigned long dcrc;
};

/* Legacy uImage header */
typedef struct uimage_header
{
    __be32  ih_magic;          /* Image Header Magic Number    */
    __be32  ih_hcrc;           /* Image Header CRC Checksum    */
    __be32  ih_time;           /* Image Creation Timestamp     */
    __be32  ih_size;           /* Image Data Size              */
    __be32  ih_load;           /* Data Load Address            */
    __be32  ih_ep;             /* Entry Point Address          */
    __be32  ih_dcrc;           /* Image Data CRC Checksum      */
    uint8_t ih_os;             /* Operating System             */
    uint8_t ih_arch;           /* CPU architecture             */
    uint8_t ih_type;           /* Image Type                   */
    uint8_t ih_comp;           /* Compression Type             */
    uint8_t ih_name[IH_NMLEN]; /* Image Name                   */
} uimage_header_t;

static inline uint32_t uimage_get_header_size(void)
{
    return sizeof(uimage_header_t);
}

#define uimage_get_hdr_l(f)                                           \
    static inline uint32_t uimage_get_##f(const uimage_header_t *hdr) \
    {                                                                 \
        return uimage_to_cpu(hdr->ih_##f);                            \
    }
uimage_get_hdr_l(magic)    /* uimage_get_magic */
    uimage_get_hdr_l(hcrc) /* uimage_get_hcrc */
    uimage_get_hdr_l(time) /* uimage_get_time */
    uimage_get_hdr_l(size) /* uimage_get_size */
    uimage_get_hdr_l(load) /* uimage_get_load */
    uimage_get_hdr_l(ep)   /* uimage_get_ep */
    uimage_get_hdr_l(dcrc) /* uimage_get_dcrc */

#define uimage_get_hdr_b(f)                                    \
    static inline uint8_t uimage_get_##f(uimage_header_t *hdr) \
    {                                                          \
        return hdr->ih_##f;                                    \
    }
    uimage_get_hdr_b(os)   /* uimage_get_os */
    uimage_get_hdr_b(arch) /* uimage_get_arch */
    uimage_get_hdr_b(type) /* uimage_get_type */
    uimage_get_hdr_b(comp) /* uimage_get_comp */

    static inline int uimage_check_magic(const uimage_header_t *hdr)
{
    return (uimage_get_magic(hdr) == IH_MAGIC);
}

static inline char *uimage_get_name(const uimage_header_t *hdr)
{
    return (char *)hdr->ih_name;
}

#define RISCV_POWERSAVE_MAGIC 0x5F534F4E

typedef struct riscv_powersave_header
{
    __le32 unused;
    __le32 magic;
    __le32 text_size;
    __le32 data_size;
} riscv_powersave_header_t;

u64  drv_riscv_reset_riscv(u64 arg0, u64 arg1, u64 arg2, u64 arg3);
u64  drv_riscv_get_ram_base(void);
bool drv_riscv_is_running(void);
u64  drv_riscv_get_arch_time_us(void);

#endif /* _DRV_RISCV_H_ */
