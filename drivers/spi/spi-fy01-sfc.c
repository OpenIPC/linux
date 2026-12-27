// SPDX-License-Identifier: GPL-2.0-only
/*
 * SPI flash controller of the Molchip FY01 (MC6630, MC6830)
 *
 * A DesignWare SSI with a command engine in front of it. The engine takes an
 * operation whole: the opcode, up to five bytes of address and dummies, and up
 * to 4 KiB of data in a buffer.
 *
 * For SPI NAND it also has a BCH engine, which corrects 8 bits in each KiB of a
 * page. The mask ROM reads the flash with it, so the pages of the boot loader
 * have to be written with it, and the boot loader uses it for the rest. Each
 * KiB has 32 bytes of the spare area: 18 are free, the first two of the page
 * being the bad block marker, and 14 are the code. The engine moves the spare
 * bytes through a buffer of their own.
 */

#include <linux/bitfield.h>
#include <linux/bitmap.h>
#include <linux/bits.h>
#include <linux/clk.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/mfd/syscon.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/mtd/nand.h>
#include <linux/mtd/spinand.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/reset.h>
#include <linux/sizes.h>
#include <linux/spi/spi.h>
#include <linux/spi/spi-mem.h>
#include <linux/unaligned.h>

#define SFC_CTRLR0		0x00
#define  SFC_CTRLR0_MODE3_8BIT	0xc7
#define SFC_SSIENR		0x08
#define SFC_SER			0x10
#define SFC_BAUDR		0x14		/* even divider */
#define  SFC_BAUDR_MAX		0xfffe
#define SFC_IMR			0x2c
#define SFC_ISR			0x30
#define  SFC_INT_DONE		BIT(5)
#define SFC_ICR			0x48		/* reading it clears ISR */
#define SFC_RX_SAMPLE_DLY	0xf0
#define SFC_CCFGR		0xf4
#define SFC_TIMCR		0xfc
#define SFC_CMD_MODE		0x100
#define  SFC_MODE_WRITE		BIT(0)
#define  SFC_MODE_READ		BIT(1)
#define  SFC_MODE_ECC		BIT(2)
#define  SFC_MODE_DATA		(1 << 3)
#define  SFC_MODE_DATA_SPARE	(2 << 3)
#define  SFC_MODE_WIDTH_DUAL	BIT(8)
#define SFC_START		0x104
#define SFC_CMD_SET0		0x108
#define  SFC_SET0_ADDR_BYTES	GENMASK(2, 0)	/* with the dummy ones */
#define  SFC_SET0_SPARE_LEN	GENMASK(13, 8)	/* of each KiB, less one */
#define  SFC_SET0_DATA_LEN	GENMASK(27, 16)	/* less one */
#define SFC_CMD_SET1		0x10c		/* opcode, address bytes 1-3 */
#define SFC_CMD_SET2		0x110
#define  SFC_SET2_ADDR		GENMASK(15, 0)	/* address bytes 4-5 */
#define  SFC_SET2_ECC_POS	GENMASK(23, 16)
#define  SFC_SET2_ECC_INFO	GENMASK(31, 24)	/* spare bytes it covers */
#define SFC_ECC_INFO		0x114
#define  SFC_ECC_STATUS(n)	(GENMASK(1, 0) << (2 * (n)))
#define   SFC_ECC_FAILED	2
#define  SFC_ECC_FLIPS_SHIFT(n)	(8 + 5 * (n))
#define  SFC_ECC_FLIPS_MASK	GENMASK(4, 0)
#define SFC_SPARE(n)		(0xf00 + 0x40 * (n))
#define SFC_BUF			0x1000

#define SFC_BUF_SIZE		SZ_4K
#define SFC_ADDR_MAX		5

/* The only page format with ECC: what the mask ROM reads */
#define SFC_PAGE_SIZE		SZ_2K
#define SFC_STEP_SIZE		SZ_1K
#define SFC_STEPS		(SFC_PAGE_SIZE / SFC_STEP_SIZE)
#define SFC_STEP_SPARE		32
#define SFC_STEP_ECC		14
#define SFC_STEP_FREE		(SFC_STEP_SPARE - SFC_STEP_ECC)
#define SFC_PAGE_SPARE		(SFC_STEPS * SFC_STEP_SPARE)
#define SFC_STRENGTH		8

/* Column address: the bits above are for the plane */
#define SFC_COLUMN_MASK		(2 * SFC_PAGE_SIZE - 1)

#define SFC_TIMEOUT_US		1000000

/* In the chip's system registers: which flash it has booted from */
#define GLB_STRAP		0x74
#define  GLB_STRAP_NAND		BIT(1)

struct fy01_sfc {
	struct device *dev;
	void __iomem *base;
	unsigned long clk_rate;
	u32 speed_hz;
	struct nand_ecc_engine ecc_engine;

	/* Of the last page read with ECC */
	unsigned int ecc_failed;
	unsigned int ecc_corrected;
	unsigned int ecc_max_flips;

	u8 page[SFC_PAGE_SIZE + SFC_PAGE_SPARE] __aligned(4);
};

/* The buffers take and give whole words */
static void fy01_sfc_read_buf(struct fy01_sfc *sfc, u8 *to, unsigned int offset,
			      unsigned int len)
{
	unsigned int i;
	u32 val;

	for (i = 0; i + 4 <= len; i += 4)
		put_unaligned_le32(readl(sfc->base + offset + i), to + i);

	if (i < len) {
		val = cpu_to_le32(readl(sfc->base + offset + i));
		memcpy(to + i, &val, len - i);
	}
}

static void fy01_sfc_write_buf(struct fy01_sfc *sfc, unsigned int offset,
			       const u8 *from, unsigned int len)
{
	unsigned int i;
	u8 last[4];

	for (i = 0; i + 4 <= len; i += 4)
		writel(get_unaligned_le32(from + i), sfc->base + offset + i);

	if (i < len) {
		memset(last, 0xff, sizeof(last));
		memcpy(last, from + i, len - i);
		writel(get_unaligned_le32(last), sfc->base + offset + i);
	}
}

static void fy01_sfc_set_speed(struct fy01_sfc *sfc, u32 hz)
{
	unsigned long div;

	if (hz == sfc->speed_hz)
		return;

	div = DIV_ROUND_UP(sfc->clk_rate, max(hz, 1U));
	div = min(round_up(div, 2), SFC_BAUDR_MAX);

	writel(0, sfc->base + SFC_SSIENR);
	writel(div, sfc->base + SFC_BAUDR);
	writel(1, sfc->base + SFC_SSIENR);
	sfc->speed_hz = hz;
}

/* Send a command. Its data is in the buffers, before or after */
static int fy01_sfc_run(struct fy01_sfc *sfc, const struct spi_mem_op *op,
			u8 opcode, u64 addr_val, u32 mode, unsigned int len)
{
	unsigned int naddr = op->addr.nbytes, i;
	u8 addr[SFC_ADDR_MAX + 1] = { };
	u32 set0, set2, val;
	int ret;

	for (i = 0; i < naddr; i++)
		addr[i] = addr_val >> (8 * (naddr - 1 - i));

	set0 = FIELD_PREP(SFC_SET0_ADDR_BYTES, naddr + op->dummy.nbytes);
	if (len)
		set0 |= FIELD_PREP(SFC_SET0_DATA_LEN, len - 1);
	if (mode & SFC_MODE_DATA_SPARE)
		set0 |= FIELD_PREP(SFC_SET0_SPARE_LEN, SFC_STEP_SPARE - 1);

	set2 = FIELD_PREP(SFC_SET2_ADDR, get_unaligned_le16(addr + 3));
	if (mode & SFC_MODE_ECC)
		set2 |= FIELD_PREP(SFC_SET2_ECC_POS, SFC_STEP_FREE) |
			FIELD_PREP(SFC_SET2_ECC_INFO, SFC_STEP_FREE);

	if (len && op->data.dir == SPI_MEM_DATA_IN)
		mode |= SFC_MODE_READ;
	else
		mode |= SFC_MODE_WRITE;
	if (op->data.buswidth == 2)
		mode |= SFC_MODE_WIDTH_DUAL;

	writel(mode, sfc->base + SFC_CMD_MODE);
	writel(set0, sfc->base + SFC_CMD_SET0);
	writel(opcode | get_unaligned_le24(addr) << 8, sfc->base + SFC_CMD_SET1);
	writel(set2, sfc->base + SFC_CMD_SET2);
	writel(1, sfc->base + SFC_START);

	ret = readl_poll_timeout(sfc->base + SFC_ISR, val, val & SFC_INT_DONE,
				 10, SFC_TIMEOUT_US);
	readl(sfc->base + SFC_ICR);
	if (ret)
		dev_err(sfc->dev, "command %02x timed out\n", opcode);

	return ret;
}

/*
 * The ECC of an erased page is not valid. Take a step for an erased one if it
 * has no more zero bits than could have been corrected.
 */
static int fy01_sfc_check_erased(u8 *data, u8 *spare)
{
	unsigned int zeros;

	zeros = SFC_STEP_SIZE * BITS_PER_BYTE -
		memweight(data, SFC_STEP_SIZE);
	zeros += SFC_STEP_SPARE * BITS_PER_BYTE -
		 memweight(spare, SFC_STEP_SPARE);
	if (zeros > SFC_STRENGTH)
		return -EBADMSG;

	memset(data, 0xff, SFC_STEP_SIZE);
	memset(spare, 0xff, SFC_STEP_SPARE);

	return zeros;
}

/* Part of a page, or all of it, from the chip's cache through the ECC engine */
static int fy01_sfc_read_page(struct fy01_sfc *sfc, const struct spi_mem_op *op)
{
	unsigned int column = op->addr.val & SFC_COLUMN_MASK, i, n;
	u32 info;
	int ret;

	ret = fy01_sfc_run(sfc, op, op->cmd.opcode,
			   op->addr.val & ~(u64)SFC_COLUMN_MASK,
			   SFC_MODE_DATA_SPARE | SFC_MODE_ECC, SFC_PAGE_SIZE);
	if (ret)
		return ret;

	info = readl(sfc->base + SFC_ECC_INFO);
	fy01_sfc_read_buf(sfc, sfc->page, SFC_BUF, SFC_PAGE_SIZE);

	sfc->ecc_failed = 0;
	sfc->ecc_corrected = 0;
	sfc->ecc_max_flips = 0;

	for (i = 0; i < SFC_STEPS; i++) {
		u8 *spare = sfc->page + SFC_PAGE_SIZE + i * SFC_STEP_SPARE;

		fy01_sfc_read_buf(sfc, spare, SFC_SPARE(i), SFC_STEP_SPARE);

		if (((info >> (2 * i)) & 3) == SFC_ECC_FAILED) {
			ret = fy01_sfc_check_erased(sfc->page + i * SFC_STEP_SIZE,
						    spare);
			if (ret < 0) {
				sfc->ecc_failed++;
				continue;
			}
			n = ret;
		} else {
			n = (info >> SFC_ECC_FLIPS_SHIFT(i)) & SFC_ECC_FLIPS_MASK;
		}

		sfc->ecc_corrected += n;
		sfc->ecc_max_flips = max(sfc->ecc_max_flips, n);
	}

	/* Chips may have more spare bytes than the engine uses */
	n = 0;
	if (column < sizeof(sfc->page))
		n = min_t(unsigned int, op->data.nbytes,
			  sizeof(sfc->page) - column);
	memcpy(op->data.buf.in, sfc->page + column, n);
	memset(op->data.buf.in + n, 0xff, op->data.nbytes - n);

	return 0;
}

/* A whole page into the chip's cache through the ECC engine */
static int fy01_sfc_write_page(struct fy01_sfc *sfc,
			       const struct spi_mem_op *op)
{
	const u8 *buf = op->data.buf.out;
	unsigned int i;

	fy01_sfc_write_buf(sfc, SFC_BUF, buf, SFC_PAGE_SIZE);
	for (i = 0; i < SFC_STEPS; i++)
		fy01_sfc_write_buf(sfc, SFC_SPARE(i),
				   buf + SFC_PAGE_SIZE + i * SFC_STEP_SPARE,
				   SFC_STEP_SPARE);

	/*
	 * This fills the cache, so the opcode that clears it first does the
	 * same as the one that keeps the rest. The mask ROM's images are only
	 * known to be written with the former.
	 */
	return fy01_sfc_run(sfc, op,
			    op->cmd.opcode == 0x84 ? 0x02 : op->cmd.opcode,
			    op->addr.val, SFC_MODE_DATA_SPARE | SFC_MODE_ECC,
			    SFC_PAGE_SIZE);
}

static int fy01_sfc_exec_op(struct spi_mem *mem, const struct spi_mem_op *op)
{
	struct fy01_sfc *sfc = spi_controller_get_devdata(mem->spi->controller);
	unsigned int len = op->data.nbytes;
	int ret;

	fy01_sfc_set_speed(sfc, op->max_freq);

	if (op->data.ecc && len) {
		if (op->data.dir == SPI_MEM_DATA_IN)
			return fy01_sfc_read_page(sfc, op);
		return fy01_sfc_write_page(sfc, op);
	}

	if (len && op->data.dir == SPI_MEM_DATA_OUT)
		fy01_sfc_write_buf(sfc, SFC_BUF, op->data.buf.out, len);

	ret = fy01_sfc_run(sfc, op, op->cmd.opcode, op->addr.val,
			   len ? SFC_MODE_DATA : 0, len);
	if (ret)
		return ret;

	if (len && op->data.dir == SPI_MEM_DATA_IN)
		fy01_sfc_read_buf(sfc, op->data.buf.in, SFC_BUF, len);

	return 0;
}

static bool fy01_sfc_supports_op(struct spi_mem *mem,
				 const struct spi_mem_op *op)
{
	if (!spi_mem_default_supports_op(mem, op))
		return false;

	/* Only the data can go over two lines */
	if (op->cmd.buswidth != 1 || op->addr.buswidth > 1 ||
	    op->dummy.buswidth > 1 || op->data.buswidth > 2)
		return false;

	if (op->addr.nbytes + op->dummy.nbytes > SFC_ADDR_MAX)
		return false;

	/* A page goes through the ECC engine whole */
	if (op->data.ecc && op->data.dir == SPI_MEM_DATA_OUT &&
	    op->data.nbytes &&
	    ((op->addr.val & SFC_COLUMN_MASK) ||
	     op->data.nbytes < SFC_PAGE_SIZE + SFC_PAGE_SPARE))
		return false;

	return true;
}

static int fy01_sfc_adjust_op_size(struct spi_mem *mem, struct spi_mem_op *op)
{
	op->data.nbytes = min_t(unsigned int, op->data.nbytes, SFC_BUF_SIZE);

	return 0;
}

static const struct spi_controller_mem_ops fy01_sfc_mem_ops = {
	.adjust_op_size = fy01_sfc_adjust_op_size,
	.supports_op = fy01_sfc_supports_op,
	.exec_op = fy01_sfc_exec_op,
};

static const struct spi_controller_mem_caps fy01_sfc_mem_caps = {
	.ecc = true,
	.per_op_freq = true,
};

static int fy01_sfc_ooblayout_ecc(struct mtd_info *mtd, int section,
				  struct mtd_oob_region *region)
{
	if (section >= SFC_STEPS)
		return -ERANGE;

	region->offset = section * SFC_STEP_SPARE + SFC_STEP_FREE;
	region->length = SFC_STEP_ECC;

	return 0;
}

static int fy01_sfc_ooblayout_free(struct mtd_info *mtd, int section,
				   struct mtd_oob_region *region)
{
	if (section >= SFC_STEPS)
		return -ERANGE;

	region->offset = section * SFC_STEP_SPARE;
	region->length = SFC_STEP_FREE;

	/* The bad block marker */
	if (!section) {
		region->offset += 2;
		region->length -= 2;
	}

	return 0;
}

static const struct mtd_ooblayout_ops fy01_sfc_ooblayout = {
	.ecc = fy01_sfc_ooblayout_ecc,
	.free = fy01_sfc_ooblayout_free,
};

static int fy01_sfc_ecc_init_ctx(struct nand_device *nand)
{
	struct nand_ecc_props *conf = &nand->ecc.ctx.conf;
	struct fy01_sfc *sfc = nand->ecc.engine->priv;

	if (nanddev_page_size(nand) != SFC_PAGE_SIZE ||
	    nanddev_per_page_oobsize(nand) < SFC_PAGE_SPARE) {
		dev_err(sfc->dev, "no ECC for pages of %zu+%u bytes\n",
			nanddev_page_size(nand),
			nanddev_per_page_oobsize(nand));
		return -EOPNOTSUPP;
	}

	conf->step_size = SFC_STEP_SIZE;
	conf->strength = SFC_STRENGTH;
	mtd_set_ooblayout(nanddev_to_mtd(nand), &fy01_sfc_ooblayout);

	return 0;
}

static void fy01_sfc_ecc_cleanup_ctx(struct nand_device *nand)
{
}

static int fy01_sfc_ecc_prepare_io_req(struct nand_device *nand,
				       struct nand_page_io_req *req)
{
	struct spinand_device *spinand = nand_to_spinand(nand);

	memset(spinand->oobbuf, 0xff, nanddev_per_page_oobsize(nand));

	return 0;
}

static int fy01_sfc_ecc_finish_io_req(struct nand_device *nand,
				      struct nand_page_io_req *req)
{
	struct mtd_ecc_stats *stats = &nanddev_to_mtd(nand)->ecc_stats;
	struct fy01_sfc *sfc = nand->ecc.engine->priv;

	if (req->mode == MTD_OPS_RAW || req->type != NAND_PAGE_READ)
		return 0;

	stats->corrected += sfc->ecc_corrected;
	stats->failed += sfc->ecc_failed;

	return sfc->ecc_failed ? -EBADMSG : sfc->ecc_max_flips;
}

static const struct nand_ecc_engine_ops fy01_sfc_ecc_ops = {
	.init_ctx = fy01_sfc_ecc_init_ctx,
	.cleanup_ctx = fy01_sfc_ecc_cleanup_ctx,
	.prepare_io_req = fy01_sfc_ecc_prepare_io_req,
	.finish_io_req = fy01_sfc_ecc_finish_io_req,
};

static void fy01_sfc_unregister_ecc(void *engine)
{
	nand_ecc_unregister_on_host_hw_engine(engine);
}

/*
 * The same board comes with a NOR or a NAND. Its device tree describes both,
 * with the status "fail-needs-probe", and the strap says which one is there.
 */
static int fy01_sfc_enable_flash(struct device *dev)
{
	struct regmap *glb;
	const char *compatible;
	const char *status;
	u32 strap;
	int ret;

	glb = syscon_regmap_lookup_by_phandle_optional(dev->of_node,
						       "molchip,syscon-glb");
	if (IS_ERR(glb))
		return PTR_ERR(glb);
	if (!glb)
		return 0;

	ret = regmap_read(glb, GLB_STRAP, &strap);
	if (ret)
		return ret;

	compatible = strap & GLB_STRAP_NAND ? "spi-nand" : "jedec,spi-nor";

	for_each_child_of_node_scoped(dev->of_node, np) {
		struct of_changeset *ocs;

		if (!of_device_is_compatible(np, compatible) ||
		    of_property_read_string(np, "status", &status) ||
		    strcmp(status, "fail-needs-probe"))
			continue;

		/* It has to outlive the driver, like the change itself */
		ocs = kzalloc_obj(*ocs);
		if (!ocs)
			return -ENOMEM;

		of_changeset_init(ocs);
		ret = of_changeset_update_prop_string(ocs, np, "status", "okay");
		if (!ret)
			ret = of_changeset_apply(ocs);
		if (ret) {
			of_changeset_destroy(ocs);
			kfree(ocs);
		}

		return ret;
	}

	return 0;
}

static int fy01_sfc_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct spi_controller *ctlr;
	struct reset_control *rst;
	struct fy01_sfc *sfc;
	struct clk *clk;
	int ret;

	ctlr = devm_spi_alloc_host(dev, sizeof(*sfc));
	if (!ctlr)
		return -ENOMEM;

	sfc = spi_controller_get_devdata(ctlr);
	sfc->dev = dev;

	sfc->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(sfc->base))
		return PTR_ERR(sfc->base);

	clk = devm_clk_get_enabled(dev, "apb");
	if (IS_ERR(clk))
		return dev_err_probe(dev, PTR_ERR(clk), "no APB clock\n");

	clk = devm_clk_get_enabled(dev, "ahb");
	if (IS_ERR(clk))
		return dev_err_probe(dev, PTR_ERR(clk), "no AHB clock\n");

	clk = devm_clk_get_enabled(dev, "ssi");
	if (IS_ERR(clk))
		return dev_err_probe(dev, PTR_ERR(clk), "no SPI clock\n");

	sfc->clk_rate = clk_get_rate(clk);
	if (!sfc->clk_rate)
		return dev_err_probe(dev, -EINVAL, "no SPI clock rate\n");

	rst = devm_reset_control_get_optional_exclusive_deasserted(dev, NULL);
	if (IS_ERR(rst))
		return dev_err_probe(dev, PTR_ERR(rst), "no reset\n");

	/* Completion is polled: IMR lets it through to ISR, nobody takes it */
	writel(0, sfc->base + SFC_SSIENR);
	writel(SFC_CTRLR0_MODE3_8BIT, sfc->base + SFC_CTRLR0);
	writel(SFC_INT_DONE, sfc->base + SFC_IMR);
	writel(0, sfc->base + SFC_RX_SAMPLE_DLY);
	writel(0, sfc->base + SFC_TIMCR);
	writel(0, sfc->base + SFC_CCFGR);
	writel(1, sfc->base + SFC_SER);

	sfc->ecc_engine.dev = dev;
	sfc->ecc_engine.ops = &fy01_sfc_ecc_ops;
	sfc->ecc_engine.integration = NAND_ECC_ENGINE_INTEGRATION_PIPELINED;
	sfc->ecc_engine.priv = sfc;

	ret = nand_ecc_register_on_host_hw_engine(&sfc->ecc_engine);
	if (ret)
		return dev_err_probe(dev, ret, "failed to register the ECC engine\n");

	ret = devm_add_action_or_reset(dev, fy01_sfc_unregister_ecc,
				       &sfc->ecc_engine);
	if (ret)
		return ret;

	ret = fy01_sfc_enable_flash(dev);
	if (ret)
		return dev_err_probe(dev, ret, "failed to select the flash\n");

	ctlr->dev.of_node = dev->of_node;
	ctlr->num_chipselect = 1;
	ctlr->bits_per_word_mask = SPI_BPW_MASK(8);
	ctlr->mode_bits = SPI_CPOL | SPI_CPHA | SPI_RX_DUAL | SPI_TX_DUAL;
	ctlr->max_speed_hz = sfc->clk_rate / 2;
	ctlr->min_speed_hz = DIV_ROUND_UP(sfc->clk_rate, SFC_BAUDR_MAX);
	ctlr->mem_ops = &fy01_sfc_mem_ops;
	ctlr->mem_caps = &fy01_sfc_mem_caps;

	return devm_spi_register_controller(dev, ctlr);
}

static const struct of_device_id fy01_sfc_of_match[] = {
	{ .compatible = "molchip,fy01-sfc" },
	{ }
};
MODULE_DEVICE_TABLE(of, fy01_sfc_of_match);

static struct platform_driver fy01_sfc_driver = {
	.probe = fy01_sfc_probe,
	.driver = {
		.name = "fy01-sfc",
		.of_match_table = fy01_sfc_of_match,
	},
};
module_platform_driver(fy01_sfc_driver);

MODULE_DESCRIPTION("Molchip FY01 SPI flash controller driver");
MODULE_LICENSE("GPL");
