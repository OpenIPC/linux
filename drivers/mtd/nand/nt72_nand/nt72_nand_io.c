#include "include/nt72_nand.h"

#ifdef USE_IO_REMAP
static void __iomem *nfc_base;
static void __iomem *stbc_base;
static void __iomem *clkgen_base;
static void __iomem *gp_base;
static void __iomem *ahb_base;
#elif defined(USE_VA_MAP)
// For SECOS
static void *nfc_base;
static void *stbc_base;
static void *clkgen_base;
static void *gp_base;
static void *ahb_base;
#endif

#ifdef USE_IO_REMAP
int nt72_nand_ioremap(struct nt72_nand_info *info, struct resource *resource)
{
	/*
	 * We would either get STBC-side NFC or ARM-side NFC from device tree,
	 * but we use offset to access the MMIO, so it does not matter.
	 */
	nfc_base = devm_ioremap_nocache(info->dev, resource->start,
					resource_size(resource));

	if (nfc_base == NULL) {
		nfc_err(info->dev, "ioremap NFC failed\n");
		return -ENOMEM;
	}

	return 0;
}

int nt72_nand_ioremap_peripherals(struct nt72_nand_info *info)
{
	int ret = 0;
	struct device *dev = info->dev;

	stbc_base = devm_ioremap_nocache(dev, REG_STBC_BASE, 0x1000);
	gp_base = devm_ioremap_nocache(dev, REG_GP_BASE, 0x1000);
	clkgen_base = devm_ioremap_nocache(dev, REG_CLK_GEN_BASE, 0x1000);
	ahb_base = devm_ioremap_nocache(dev, REG_AHB_BASE, 0x1000);

	if (stbc_base == NULL) {
		nfc_err(info->dev, "ioremap STBC failed\n");
		ret = -ENOMEM;
	}
	if (gp_base == NULL) {
		nfc_err(info->dev, "ioremap GBP failed\n");
		ret = -ENOMEM;
	}
	if (clkgen_base == NULL) {
		nfc_err(info->dev, "ioremap CLKGEN failed\n");
		ret = -ENOMEM;
	}
	if (ahb_base == NULL) {
		nfc_err(info->dev, "ioremap AHB failed\n");
		ret = -ENOMEM;
	}

	return ret;
}
#elif defined(USE_VA_MAP)
int nt72_nand_va_init_nfc(int arm_side)
{
	int result = 0;

	if (arm_side)
		nfc_base = kva_map_pages(REG_NFC_BASE_ARM, VA_MAP_SIZE, PROT_KERN_IO);
	else
		nfc_base = kva_map_pages(REG_NFC_BASE, VA_MAP_SIZE, PROT_KERN_IO);
	//nfc_dbg("nfc_base = %p (%08x)\n", nfc_base, _virt_to_phys(nfc_base));

	if (nfc_base == NULL)
		result = -1;

	return result;
}

int nt72_nand_va_init_peripherals(void)
{
	int result = 0;

	clkgen_base = kva_map_pages(REG_CLK_GEN_BASE, VA_MAP_SIZE, PROT_KERN_IO);
	//nfc_dbg("clkgen_base = %p (%08x)\n", clkgen_base, _virt_to_phys(clkgen_base));
	stbc_base = kva_map_pages(REG_STBC_BASE, VA_MAP_SIZE, PROT_KERN_IO);
	//nfc_dbg("stbc_base = %p (%08x)\n", stbc_base, _virt_to_phys(stbc_base));
	gp_base = kva_map_pages(REG_GP_BASE, VA_MAP_SIZE, PROT_KERN_IO);
	//nfc_dbg("gp_base = %p (%08x)\n", gp_base, _virt_to_phys(gp_base));
	ahb_base = kva_map_pages(REG_AHB_BASE, VA_MAP_SIZE, PROT_KERN_IO);
	//nfc_dbg("ahb_base = %p (%08x)\n", ahb_base, _virt_to_phys(ahb_base));

	if (clkgen_base == NULL)
		result = -1;
	if (stbc_base == NULL)
		result = -2;
	if (gp_base == NULL)
		result = -3;
	if (ahb_base == NULL)
		result = -4;

	return result;
}
int nt72_nand_va_init(void)
{
	nfc_base = kva_map_pages(REG_NFC_BASE, 0x1000, PROT_KERN_IO);
	if (nfc_base == NULL)
		return -1;
	return 0;
}

void nt72_nand_va_unmap(void)
{
	kva_unmap_pages((u32)nfc_base, VA_MAP_SIZE);
	kva_unmap_pages((u32)ahb_base, VA_MAP_SIZE);
	kva_unmap_pages((u32)gp_base, VA_MAP_SIZE);
	kva_unmap_pages((u32)stbc_base, VA_MAP_SIZE);
	kva_unmap_pages((u32)clkgen_base, VA_MAP_SIZE);
}
#endif

#ifndef USE_IO_REMAP
static inline u32 nt72_nand_io_read32(const u32 addr32)
{
	/*
	const uintptr_t addr_var =  (const uintptr_t)addr32;
	const u32 *addr_ptr = (u32*)addr_var;

	return *addr_ptr;
	*/
}

static inline void nt72_nand_io_write32(const u32 addr32, u32 val32)
{
	/*
	const uintptr_t addr_var =  (const uintptr_t)addr32;
	u32 *addr_ptr = (u32*)addr_var;

	*addr_ptr = val32;
	*/
}
#endif

inline u32 clkgen_read32(const u32 addr)
{
	u32 val;

#ifdef USE_IO_REMAP
	val = ioread32(clkgen_base + ((addr) - (REG_CLK_GEN_BASE)));
#elif defined(USE_VA_MAP)
	val = nt72_nand_io_read32((u32)clkgen_base + ((addr) - (REG_CLK_GEN_BASE)));
#else
	val = nt72_nand_io_read32(addr);
#endif

	nt72_nand_bus_sniffer_add("CLKR", addr, val);

	return val;
}

inline void clkgen_write32(const u32 addr, u32 val)
{
#ifdef USE_IO_REMAP
	iowrite32(val, clkgen_base + ((addr) - (REG_CLK_GEN_BASE)));
#elif defined(USE_VA_MAP)
	nt72_nand_io_write32((u32)clkgen_base + ((addr) - (REG_CLK_GEN_BASE)), val);
#else
	nt72_nand_io_write32(addr, val);
#endif

	nt72_nand_bus_sniffer_add("CLKW", addr, val);
}

inline u32 nfc_read32(const u32 addr)
{
	u32 val;

#ifdef USE_IO_REMAP
	val = ioread32(nfc_base + ((addr) - (REG_NFC_BASE)));
#elif defined(USE_VA_MAP)
	val = nt72_nand_io_read32((u32)nfc_base + ((addr) - (REG_NFC_BASE)));
#else
	if (g_info->io_param.type == ARM_CI_IO)
		val = nt72_nand_io_read32(addr + REG_NFC_BASE_ARM_OFFSET);
	else
		val = nt72_nand_io_read32(addr);
#endif

	nt72_nand_bus_sniffer_add("NFCR", addr, val);

	return val;
}

inline void nfc_write32(const u32 addr, u32 val)
{
#ifdef USE_IO_REMAP
	iowrite32(val, nfc_base + ((addr) - (REG_NFC_BASE)));
#elif defined(USE_VA_MAP)
	nt72_nand_io_write32((u32)nfc_base + ((addr) - (REG_NFC_BASE)), val);
#else
	if (g_info->io_param.type == ARM_CI_IO)
		nt72_nand_io_write32(addr + REG_NFC_BASE_ARM_OFFSET, val);
	else
		nt72_nand_io_write32(addr, val);
#endif

	nt72_nand_bus_sniffer_add("NFCW", addr, val);
}

inline u32 stbc_read32(const u32 addr)
{
	u32 val;

#ifdef USE_IO_REMAP
	val = ioread32(stbc_base + ((addr) - (REG_STBC_BASE)));
#elif defined(USE_VA_MAP)
	val = nt72_nand_io_read32((u32)stbc_base + ((addr) - (REG_STBC_BASE)));
#else
	val = nt72_nand_io_read32(addr);
#endif

	nt72_nand_bus_sniffer_add("STBCR", addr, val);

	return val;
}

inline void stbc_write32(const u32 addr, u32 val)
{
#ifdef USE_IO_REMAP
	iowrite32(val, stbc_base + ((addr) - (REG_STBC_BASE)));
#elif defined(USE_VA_MAP)
	nt72_nand_io_write32((u32)stbc_base + ((addr) - (REG_STBC_BASE)), val);
#else
	nt72_nand_io_write32(addr, val);
#endif

	nt72_nand_bus_sniffer_add("STBCW", addr, val);
}

inline u32 gp_read32(const u32 addr)
{
	u32 val;

#ifdef USE_IO_REMAP
	val = ioread32(gp_base + ((addr) - (REG_GP_BASE)));
#elif defined(USE_VA_MAP)
	val = nt72_nand_io_read32((u32)gp_base + ((addr) - (REG_GP_BASE)));
#else
	val = nt72_nand_io_read32(addr);
#endif

	nt72_nand_bus_sniffer_add("GPBR", addr, val);

	return val;
}

inline void gp_write32(const u32 addr, u32 val)
{
#ifdef USE_IO_REMAP
	iowrite32(val, gp_base + ((addr) - (REG_GP_BASE)));
#elif defined(USE_VA_MAP)
	nt72_nand_io_write32((u32)gp_base + ((addr) - (REG_GP_BASE)), val);
#else
	nt72_nand_io_write32(addr, val);
#endif

	nt72_nand_bus_sniffer_add("GPBW", addr, val);
}

inline u32 ahb_read32(const u32 addr)
{
	u32 val;

#ifdef USE_IO_REMAP
	val = ioread32(ahb_base + ((addr) - (REG_AHB_BASE)));
#elif defined(USE_VA_MAP)
	val = nt72_nand_io_read32((u32)ahb_base + ((addr) - (REG_AHB_BASE)));
#else
	val = nt72_nand_io_read32(addr);
#endif

	nt72_nand_bus_sniffer_add("AHBR", addr, val);

	return val;
}
