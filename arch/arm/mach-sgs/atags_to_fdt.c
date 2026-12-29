/*
* atags_to_fdt.c- Sgs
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
#include <linux/kernel.h>
#include <linux/ctype.h>
#include <asm/setup.h>
#include "libfdt.h"

#if defined(CONFIG_ARM_ATAG_DTB_COMPAT_CMDLINE_EXTEND)
#define do_extend_cmdline 1
#else
#define do_extend_cmdline 0
#endif

#define CONFIG_COMMAND_FIXED_CNT 16
#ifdef CONFIG_SOME_FIXED_BOOT_ARGS
static const char *config_cmdline_fixed = CONFIG_SOME_FIXED_BOOT_ARGS;
#endif

#define NR_BANKS 16

static int node_offset(void *fdt, const char *node_path)
{
    int offset = fdt_path_offset(fdt, node_path);
    if (offset == -FDT_ERR_NOTFOUND)
        /* Add the node to root if not found, dropping the leading '/' */
        offset = fdt_add_subnode(fdt, 0, node_path + 1);
    return offset;
}
#if 0
static int setprop(void *fdt, const char *node_path, const char *property,
           uint32_t *val_array, int size)
{
    int offset = node_offset(fdt, node_path);
    if (offset < 0)
        return offset;
    return fdt_setprop(fdt, offset, property, val_array, size);
}
#endif

static int setprop_string(void *fdt, const char *node_path,
              const char *property, const char *string)
{
    int offset = node_offset(fdt, node_path);
    if (offset < 0)
        return offset;
    return fdt_setprop_string(fdt, offset, property, string);
}

static int setprop_cell(void *fdt, const char *node_path,
            const char *property, uint32_t val)
{
    int offset = node_offset(fdt, node_path);
    if (offset < 0)
        return offset;
    return fdt_setprop_cell(fdt, offset, property, val);
}

static const void *getprop(const void *fdt, const char *node_path,
               const char *property, int *len)
{
    int offset = fdt_path_offset(fdt, node_path);

    if (offset == -FDT_ERR_NOTFOUND)
        return NULL;

    return fdt_getprop(fdt, offset, property, len);
}
#if 0
static uint32_t get_cell_size(const void *fdt)
{
    int len;
    uint32_t cell_size = 1;
    const uint32_t *size_len =  getprop(fdt, "/", "#size-cells", &len);

    if (size_len)
        cell_size = fdt32_to_cpu(*size_len);
    return cell_size;
}
#endif
static void merge_fdt_bootargs(void *fdt, const char *fdt_cmdline)
{
    char cmdline[COMMAND_LINE_SIZE];
    const char *fdt_bootargs;
    char *ptr = cmdline;
    int len = 0;

    /* copy the fdt command line into the buffer */
    fdt_bootargs = getprop(fdt, "/chosen", "bootargs", &len);
    if (fdt_bootargs)
        if (len < COMMAND_LINE_SIZE) {
            memcpy(ptr, fdt_bootargs, len);
            /* len is the length of the string
             * including the NULL terminator */
            ptr += len - 1;
        }

    /* and append the ATAG_CMDLINE */
    if (fdt_cmdline) {
        len = strlen(fdt_cmdline);
        if (ptr - cmdline + len + 2 < COMMAND_LINE_SIZE) {
            *ptr++ = ' ';
            memcpy(ptr, fdt_cmdline, len);
            ptr += len;
        }
    }
    *ptr = '\0';

    setprop_string(fdt, "/chosen", "bootargs", cmdline);
}

#ifdef CONFIG_SOME_FIXED_BOOT_ARGS
static char *next_arg(char *args, char **param, char **val)
{
    unsigned int i, equals = 0;
    int in_quote = 0, quoted = 0;
    char *next;

    if (*args == '"') {
        args++;
        in_quote = 1;
        quoted = 1;
    }

    for (i = 0; args[i]; i++) {
        if (isspace(args[i]) && !in_quote)
            break;
        if (equals == 0) {
            if (args[i] == '=')
                equals = i;
        }
        if (args[i] == '"')
            in_quote = !in_quote;
    }

    *param = args;
    if (!equals)
        *val = NULL;
    else {
        args[equals] = '\0';
        *val = args + equals + 1;

        /* Don't include quotes in value. */
        if (**val == '"') {
            (*val)++;
            if (args[i-1] == '"')
                args[i-1] = '\0';
        }
    }
    if (quoted && args[i-1] == '"')
        args[i-1] = '\0';

    if (args[i]) {
        args[i] = '\0';
        next = args + i + 1;
    } else
        next = args + i;

    /* Chew up trailing spaces. */
    return skip_spaces(next);
}

void fixed_bood_command_line(char *command_line)
{
    char cmdline[COMMAND_LINE_SIZE];
    char *ptr = cmdline;
    int len = 0;
    char *param, *val;
    char bootargs[COMMAND_LINE_SIZE];
    unsigned char i = 0;
    char cmdline_fixed[COMMAND_LINE_SIZE];
    char *param_fixed[CONFIG_COMMAND_FIXED_CNT], *val_fixed[CONFIG_COMMAND_FIXED_CNT];
    char *args = NULL;
    size_t max_size = COMMAND_LINE_SIZE;

    memset(param_fixed, 0, sizeof(param_fixed));
    memset(val_fixed, 0, sizeof(val_fixed));

    strlcpy(cmdline_fixed, config_cmdline_fixed, COMMAND_LINE_SIZE);

    args = skip_spaces(cmdline_fixed);

    while (*args && (i < CONFIG_COMMAND_FIXED_CNT)) {
        args = next_arg(args, &param_fixed[i], &val_fixed[i]);
        i++;
    }

    if (i == 0)
    {
        return;
    }

    strlcpy(bootargs, command_line, COMMAND_LINE_SIZE);

    args = skip_spaces(bootargs);

    while (*args) {
        args = next_arg(args, &param, &val);
        for (i = 0; i < CONFIG_COMMAND_FIXED_CNT; i++)
        {
            if (param_fixed[i] && !strcmp(param, param_fixed[i]))
            {
                val = val_fixed[i];
                param_fixed[i] = NULL;
            }
        }
        len = strlcpy(ptr, param, max_size);
        if (val)
        {
            len += strlcpy(ptr+len, "=", max_size);
            len += strlcpy(ptr+len, val, max_size);
        }

        len += strlcpy(ptr+len, " ", max_size);
        ptr += len;
        max_size -= len;
    }

    for (i = 0; i < CONFIG_COMMAND_FIXED_CNT; i++)
    {
        if (param_fixed[i])
        {
            len = strlcpy(ptr, param_fixed[i], max_size);
            if (val_fixed[i])
            {
                len += strlcpy(ptr+len, "=", max_size);
                len += strlcpy(ptr+len, val_fixed[i], max_size);
            }

            len += strlcpy(ptr+len, " ", max_size);
            ptr += len;
            max_size -= len;
            param_fixed[i] = NULL;
        }
    }

    strlcpy(command_line, cmdline, COMMAND_LINE_SIZE);
}

static void fixed_fdt_bootargs(void *fdt)
{
    char cmdline[COMMAND_LINE_SIZE];
    const char *fdt_bootargs;
    char *ptr = cmdline;
    int len = 0;
    char *param, *val;
    char bootargs[COMMAND_LINE_SIZE];
    unsigned char i = 0;
    char cmdline_fixed[COMMAND_LINE_SIZE];
    char *param_fixed[CONFIG_COMMAND_FIXED_CNT], *val_fixed[CONFIG_COMMAND_FIXED_CNT];
    char *args = NULL;
    size_t max_size = COMMAND_LINE_SIZE;

    memset(param_fixed, 0, sizeof(param_fixed));
    memset(val_fixed, 0, sizeof(val_fixed));

    strlcpy(cmdline_fixed, config_cmdline_fixed, COMMAND_LINE_SIZE);

    args = skip_spaces(cmdline_fixed);

    while (*args && (i < CONFIG_COMMAND_FIXED_CNT)) {
        args = next_arg(args, &param_fixed[i], &val_fixed[i]);
        i++;
    }

    if (i == 0)
    {
        return;
    }

    fdt_bootargs = getprop(fdt, "/chosen", "bootargs", &len);
    if (!fdt_bootargs)
        return;

    if (len < COMMAND_LINE_SIZE) {
        memcpy(bootargs, fdt_bootargs, len);
    }
    else
        return;

    args = skip_spaces(bootargs);

    while (*args) {
        args = next_arg(args, &param, &val);
        for (i = 0; i < CONFIG_COMMAND_FIXED_CNT; i++)
        {
            if (param_fixed[i] && !strcmp(param, param_fixed[i]))
            {
                val = val_fixed[i];
                param_fixed[i] = NULL;
            }
        }
        len = strlcpy(ptr, param, max_size);
        if (val)
        {
            len += strlcpy(ptr+len, "=", max_size);
            len += strlcpy(ptr+len, val, max_size);
        }

        len += strlcpy(ptr+len, " ", max_size);
        ptr += len;
        max_size -= len;
    }

    for (i = 0; i < CONFIG_COMMAND_FIXED_CNT; i++)
    {
        if (param_fixed[i])
        {
            len = strlcpy(ptr, param_fixed[i], max_size);
            if (val_fixed[i])
            {
                len += strlcpy(ptr+len, "=", max_size);
                len += strlcpy(ptr+len, val_fixed[i], max_size);
            }

            len += strlcpy(ptr+len, " ", max_size);
            ptr += len;
            max_size -= len;
            param_fixed[i] = NULL;
        }
    }

    setprop_string(fdt, "/chosen", "bootargs", cmdline);
}
#endif

/*
 * Convert and fold provided ATAGs into the provided FDT.
 *
 * REturn values:
 *    = 0 -> pretend success
 *    = 1 -> bad ATAG (may retry with another possible ATAG pointer)
 *    < 0 -> error from libfdt
 */
int early_atags_to_fdt(void *atag_list, void *fdt, int total_space)
{
    struct tag *atag = atag_list;
    /* In the case of 64 bits memory size, need to reserve 2 cells for
     * address and size for each bank */
#if 0 /* Ignore memory atag, always use dtb */
    uint32_t mem_reg_property[2 * 2 * NR_BANKS];
    int memcount = 0, memsize;
#endif
    int ret;

    /* make sure we've got an aligned pointer */
    if ((u32)atag_list & 0x3)
        return 1;

    /* if we get a DTB here we're done already */
    if (*(u32 *)atag_list == fdt32_to_cpu(FDT_MAGIC))
           return 0;

    /* validate the ATAG */
    if (atag->hdr.tag != ATAG_CORE ||
        (atag->hdr.size != tag_size(tag_core) &&
         atag->hdr.size != 2))
        return 1;

    /* let's give it all the room it could need */
    ret = fdt_open_into(fdt, fdt, total_space);
    if (ret < 0)
        return ret;

    for_each_tag(atag, atag_list) {
        if (atag->hdr.tag == ATAG_CMDLINE) {
            /* Append the ATAGS command line to the device tree
             * command line.
             * NB: This means that if the same parameter is set in
             * the device tree and in the tags, the one from the
             * tags will be chosen.
             */
            if (do_extend_cmdline)
                merge_fdt_bootargs(fdt,
                           atag->u.cmdline.cmdline);
            else
                setprop_string(fdt, "/chosen", "bootargs",
                           atag->u.cmdline.cmdline);
#ifdef CONFIG_SOME_FIXED_BOOT_ARGS
            fixed_fdt_bootargs(fdt);
#endif
        }
#if 0 /* Ignore memory atag, always use dtb */
        else if (atag->hdr.tag == ATAG_MEM) {
            if (memcount >= sizeof(mem_reg_property)/4)
                continue;
            if (!atag->u.mem.size)
                continue;
            memsize = get_cell_size(fdt);

            if (memsize == 2) {
                /* if memsize is 2, that means that
                 * each data needs 2 cells of 32 bits,
                 * so the data are 64 bits */
                uint64_t *mem_reg_prop64 =
                    (uint64_t *)mem_reg_property;
                if (memcount >= (sizeof(mem_reg_property)/4)*2*2)
                    continue;
                mem_reg_prop64[memcount++] =
                    cpu_to_fdt64(atag->u.mem.start);
                mem_reg_prop64[memcount++] =
                    cpu_to_fdt64(atag->u.mem.size);
            } else {
                mem_reg_property[memcount++] =
                    cpu_to_fdt32(atag->u.mem.start);
                mem_reg_property[memcount++] =
                    cpu_to_fdt32(atag->u.mem.size);
            }

        }
#endif
        else if (atag->hdr.tag == ATAG_INITRD2) {
            uint32_t initrd_start, initrd_size;
            initrd_start = atag->u.initrd.start;
            initrd_size = atag->u.initrd.size;
            setprop_cell(fdt, "/chosen", "linux,initrd-start",
                    initrd_start);
            setprop_cell(fdt, "/chosen", "linux,initrd-end",
                    initrd_start + initrd_size);
        }
    }
#if 0
    if (memcount) {
        setprop(fdt, "/memory", "reg", mem_reg_property,
            4 * memcount * memsize);
    }
#endif

    return fdt_pack(fdt);
}
