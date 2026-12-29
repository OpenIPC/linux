#include <linux/kstrtox.h>
#include <linux/libfdt_env.h>

#define strtoul simple_strtoul
#include "../scripts/dtc/libfdt/fdt_overlay.c"
