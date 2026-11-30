#include <linux/types.h>
#include <linux/io.h>
#include <soc/nvt/nvt_soc.h>

extern void __iomem *clk_reg_base;
static unsigned long soc_id;

/**
 * @brief Get SOC ID then assign to soc_id
 *
 */
static unsigned long nvt_soc_id(void)
{
	unsigned long sid;

	sid = readl_relaxed(clk_reg_base+0x100)&0xffff;

	switch(sid) {
	case 0x2563:
		soc_id = NVT72563_CHIPID;
	break;
	case 0x2171:
		soc_id = NVT72171_CHIPID;
	break;
	case 0x2172:
		soc_id = NVT72172_CHIPID;
	break;
	case 0x2673:
		soc_id = NVT72673_CHIPID;
	break;
	case 0x2671:
		soc_id = NVT72671_CHIPID;
	break;
	case 0x2675:
		soc_id = NVT72675_CHIPID;
	break;
	default:
		pr_err("Error: unrecognized SOC ID");
	break;
	}
	pr_info("%s: Sid:%lx soc_id=0x%lx\n", __func__, sid, soc_id);

	return sid;
}

unsigned long get_soc_id(void)
{
	return soc_id;
}
EXPORT_SYMBOL_GPL(get_soc_id);

static int __init nvt_soc_id_init(void)
{
	nvt_soc_id();

	return 0;
}
core_initcall(nvt_soc_id_init);

