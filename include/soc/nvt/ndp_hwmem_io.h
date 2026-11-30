
#ifndef __NDP_HWMEM_IO_H__
#define __NDP_HWMEM_IO_H__

#include <linux/interrupt.h>

#define CMD_HWMEM_FLUSH		(0x23)
#define CMD_HWMEM_INV_RANGE	(0x28)
#define CMD_HWMEM_CLEAN_RANGE	(0x29)
#define CMD_HWMEM_FLUSH_RANGE	(0x2A)

struct ndp_rel_hwmem_t {
	unsigned long	phy_addr;
	unsigned long	vir_addr;
	size_t		size;
};

#ifdef CONFIG_COMPAT
struct ndp_rel_hwmem_compat_t {
	unsigned int phy_addr;
	unsigned int vir_addr;
	unsigned int size;
};
#endif

#ifndef CONFIG_64BIT
void ndp_hwmem_flush_all(void);
#endif

void
ndp_hwmem_flush_range(const void *vir_addr, const unsigned long phy_addr,
						const size_t size);

#endif /* __NDP_HWMEM_IO_H__ */
