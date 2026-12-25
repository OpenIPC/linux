/* SPDX-License-Identifier: (GPL-2.0-or-later OR BSD-2-Clause) */
#ifndef LIBFDT_ENV_H
#define LIBFDT_ENV_H

#include <linux/kernel.h>
#include <linux/types.h>
#include <linux/string.h>
#include <asm/byteorder.h>

#include "rename.h"

#ifndef INT32_MAX
#define INT32_MAX INT_MAX
#endif

typedef u16 fdt16_t;
typedef u32 fdt32_t;
typedef u64 fdt64_t;

#define fdt16_to_cpu(x) be16_to_cpu((__force __be16)(x))
#define cpu_to_fdt16(x) ((__force fdt16_t)cpu_to_be16(x))
#define fdt32_to_cpu(x) be32_to_cpu((__force __be32)(x))
#define cpu_to_fdt32(x) ((__force fdt32_t)cpu_to_be32(x))
#define fdt64_to_cpu(x) be64_to_cpu((__force __be64)(x))
#define cpu_to_fdt64(x) ((__force fdt64_t)cpu_to_be64(x))

#define strtoul(s, e, b) simple_strtoul(s, e, b)

#endif
