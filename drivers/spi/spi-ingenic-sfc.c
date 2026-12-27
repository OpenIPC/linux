// SPDX-License-Identifier: GPL-2.0
/*
 * SPI flash controller of Ingenic SoCs with XBurst2 cores
 *
 * An operation is an entry of the controller's command table, run with the
 * address and length registers; data goes through the FIFO or a chain of DMA
 * descriptors.
 */

#include <linux/bitfield.h>
#include <linux/clk.h>
#include <linux/completion.h>
#include <linux/dma-mapping.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/scatterlist.h>
#include <linux/spi/spi.h>
#include <linux/spi/spi-mem.h>
#include <linux/unaligned.h>
#include <linux/units.h>

#define SFC_GLB0		0x0000
#define  GLB0_DES_EN		BIT(15)
#define  GLB0_CDT_EN		BIT(14)
#define  GLB0_THRESHOLD		GENMASK(12, 7)
#define  GLB0_OP_DMA		BIT(6)
#define  GLB0_BURST_INCR8	FIELD_PREP(GENMASK(1, 0), 1)
#define SFC_DEV_CONF		0x0004
#define  DEV_CONF_SMP_DELAY	GENMASK(20, 16)
#define  DEV_CONF_SMP_180	4
#define  DEV_CONF_THOLD		GENMASK(12, 11)
#define  DEV_CONF_TSETUP	GENMASK(10, 9)
#define  DEV_CONF_TSH		GENMASK(8, 5)
#define  DEV_CONF_IDLE_HIGH	GENMASK(2, 0)	/* CE, HOLD and WP */
#define SFC_TRAN_LEN		0x002c
#define SFC_MEM_ADDR		0x0060
#define SFC_TRIG		0x0064
#define  TRIG_FLUSH		BIT(2)
#define  TRIG_STOP		BIT(1)
#define  TRIG_START		BIT(0)
#define SFC_SR			0x0068
#define  SR_BUSY		GENMASK(6, 5)
#define SFC_SCR			0x006c
#define SFC_INTC		0x0070
#define  INT_END		BIT(4)
#define  INT_TREQ		BIT(3)
#define  INT_RREQ		BIT(2)
#define  INT_OVER		BIT(1)
#define  INT_UNDER		BIT(0)
#define  INT_ALL		GENMASK(4, 0)
#define  INT_DONE		(INT_END | INT_OVER | INT_UNDER)
#define SFC_CGE			0x0078
#define SFC_CMD_IDX		0x007c
#define  CMD_IDX_DATA_EN	BIT(31)
#define  CMD_IDX_WRITE		BIT(30)
#define SFC_COL_ADDR		0x0080
#define SFC_ROW_ADDR		0x0084
#define SFC_STA_ADDR0		0x0088
#define SFC_STA_ADDR1		0x008c
#define SFC_DES_ADDR		0x0090
#define SFC_CDT			0x0800
#define SFC_DR			0x1000

/* Command table entry */
#define CDT_LINK		0x0
#define  LINK_TRAN_MODE		GENMASK(7, 4)
#define CDT_XFER		0x4
#define  XFER_ADDR_WIDTH	GENMASK(28, 26)
#define  XFER_CMD_EN		BIT(24)
#define  XFER_DUMMY_BITS	GENMASK(22, 17)
#define  XFER_DATA_EN		BIT(16)
#define  XFER_CMD		GENMASK(15, 0)
#define CDT_STA_EXP		0x8
#define CDT_STA_MSK		0xc

#define TRAN_MODE_1_1_1		0
#define TRAN_MODE_1_1_2		1
#define TRAN_MODE_1_2_2		2
#define TRAN_MODE_1_1_4		5
#define TRAN_MODE_1_4_4		6

#define SFC_FIFO_WORDS		32
#define SFC_CLK_DIV		4
#define SFC_MAX_OP		SZ_64K
#define SFC_MAX_DESCS		(SFC_MAX_OP / PAGE_SIZE + 1)
#define SFC_TIMEOUT_MS		3000

struct ingenic_sfc_desc {
	__le32 next;
	__le32 addr;
	__le32 len;
	__le32 link;
};

struct ingenic_sfc {
	struct device *dev;
	void __iomem *base;
	struct clk *clk;
	struct completion done;
	u32 status;
	u32 glb0;
	unsigned int freq;
	struct ingenic_sfc_desc *descs;
	dma_addr_t descs_dma;
};

static int ingenic_sfc_mode(const struct spi_mem_op *op)
{
	unsigned int addr = op->addr.nbytes ? op->addr.buswidth : 1;
	unsigned int data = op->data.nbytes ? op->data.buswidth : addr;

	if (op->cmd.buswidth != 1)
		return -EOPNOTSUPP;
	if (op->dummy.nbytes && op->dummy.buswidth != addr)
		return -EOPNOTSUPP;

	switch (data) {
	case 1:
		return addr == 1 ? TRAN_MODE_1_1_1 : -EOPNOTSUPP;
	case 2:
		return addr == 1 ? TRAN_MODE_1_1_2 :
		       addr == 2 ? TRAN_MODE_1_2_2 : -EOPNOTSUPP;
	case 4:
		return addr == 1 ? TRAN_MODE_1_1_4 :
		       addr == 4 ? TRAN_MODE_1_4_4 : -EOPNOTSUPP;
	default:
		return -EOPNOTSUPP;
	}
}

static unsigned int ingenic_sfc_dummy_bits(const struct spi_mem_op *op)
{
	return op->dummy.nbytes ? op->dummy.nbytes * 8 / op->dummy.buswidth : 0;
}

static bool ingenic_sfc_supports_op(struct spi_mem *mem,
				    const struct spi_mem_op *op)
{
	if (!spi_mem_default_supports_op(mem, op))
		return false;

	return ingenic_sfc_mode(op) >= 0 && op->cmd.nbytes == 1 &&
	       op->addr.nbytes <= 4 &&
	       ingenic_sfc_dummy_bits(op) <= FIELD_MAX(XFER_DUMMY_BITS);
}

static bool ingenic_sfc_can_dma(const struct spi_mem_op *op)
{
	unsigned int align = dma_get_cache_alignment();

	if (op->data.nbytes < align ||
	    !IS_ALIGNED((uintptr_t)op->data.buf.in, align))
		return false;

	/* Only a read must not share its last cache line */
	return IS_ALIGNED(op->data.nbytes,
			  op->data.dir == SPI_MEM_DATA_IN ? align : 4);
}

static int ingenic_sfc_adjust_op_size(struct spi_mem *mem,
				      struct spi_mem_op *op)
{
	unsigned int align = dma_get_cache_alignment();

	op->data.nbytes = min(op->data.nbytes, SFC_MAX_OP);

	/* Leave an odd tail to an operation of its own, through the FIFO */
	if (op->data.dir == SPI_MEM_DATA_IN && op->data.nbytes > align)
		op->data.nbytes = ALIGN_DOWN(op->data.nbytes, align);

	return 0;
}

static irqreturn_t ingenic_sfc_irq(int irq, void *dev_id)
{
	struct ingenic_sfc *sfc = dev_id;
	u32 status = readl(sfc->base + SFC_SR) & INT_DONE;

	if (!status)
		return IRQ_NONE;

	writel(INT_ALL, sfc->base + SFC_INTC);
	writel(status, sfc->base + SFC_SCR);
	sfc->status = status;
	complete(&sfc->done);

	return IRQ_HANDLED;
}

static void ingenic_sfc_stop(struct ingenic_sfc *sfc)
{
	u32 val;

	writel(INT_ALL, sfc->base + SFC_INTC);
	writel(INT_ALL, sfc->base + SFC_SCR);
	writel(TRIG_STOP, sfc->base + SFC_TRIG);
	readl_poll_timeout(sfc->base + SFC_SR, val, !(val & SR_BUSY), 1, 10000);
	writel(TRIG_FLUSH, sfc->base + SFC_TRIG);
}

static int ingenic_sfc_result(struct ingenic_sfc *sfc, u32 status)
{
	if (!(status & (INT_OVER | INT_UNDER)))
		return 0;

	dev_err(sfc->dev, "FIFO %s\n",
		status & INT_OVER ? "overrun" : "underrun");
	ingenic_sfc_stop(sfc);

	return -EIO;
}

static int ingenic_sfc_wait(struct ingenic_sfc *sfc, u32 bits, u32 *status)
{
	int err;

	err = readl_poll_timeout(sfc->base + SFC_SR, *status,
				 *status & (bits | INT_OVER | INT_UNDER),
				 0, SFC_TIMEOUT_MS * USEC_PER_MSEC);
	if (err) {
		dev_err(sfc->dev, "timed out, status 0x%x\n", *status);
		ingenic_sfc_stop(sfc);
		return err;
	}

	return ingenic_sfc_result(sfc, *status);
}

static int ingenic_sfc_pio(struct ingenic_sfc *sfc, const struct spi_mem_op *op)
{
	bool in = op->data.dir == SPI_MEM_DATA_IN;
	unsigned int left = op->data.nbytes;
	const u8 *out = op->data.buf.out;
	u8 *buf = op->data.buf.in;
	u32 status, word;
	int err;

	writel(TRIG_START, sfc->base + SFC_TRIG);

	while (left) {
		unsigned int words = min(DIV_ROUND_UP(left, 4), SFC_FIFO_WORDS);

		err = ingenic_sfc_wait(sfc, in ? INT_RREQ : INT_TREQ, &status);
		if (err)
			return err;
		writel(in ? INT_RREQ : INT_TREQ, sfc->base + SFC_SCR);

		while (words--) {
			unsigned int n = min(left, 4);

			if (in) {
				word = readl(sfc->base + SFC_DR);
				if (n == 4)
					put_unaligned_le32(word, buf);
				else
					memcpy(buf, &word, n);
				buf += n;
			} else {
				word = 0;
				if (n == 4)
					word = get_unaligned_le32(out);
				else
					memcpy(&word, out, n);
				writel(word, sfc->base + SFC_DR);
				out += n;
			}
			left -= n;
		}
	}

	err = ingenic_sfc_wait(sfc, INT_END, &status);
	if (err)
		return err;
	writel(INT_ALL, sfc->base + SFC_SCR);

	return 0;
}

static int ingenic_sfc_dma(struct spi_controller *ctlr, struct ingenic_sfc *sfc,
			   const struct spi_mem_op *op)
{
	struct scatterlist *sg;
	struct sg_table sgt;
	unsigned int i;
	int err;

	err = spi_controller_dma_map_mem_op_data(ctlr, op, &sgt);
	if (err)
		return err;

	if (sgt.nents > SFC_MAX_DESCS) {
		err = -EINVAL;
		goto out_unmap;
	}

	for_each_sgtable_dma_sg(&sgt, sg, i) {
		bool last = i == sgt.nents - 1;

		sfc->descs[i].next = last ? 0 :
			cpu_to_le32(sfc->descs_dma + (i + 1) * sizeof(*sfc->descs));
		sfc->descs[i].addr = cpu_to_le32(sg_dma_address(sg));
		sfc->descs[i].len = cpu_to_le32(sg_dma_len(sg));
		sfc->descs[i].link = cpu_to_le32(!last);
	}

	writel(sfc->descs_dma, sfc->base + SFC_DES_ADDR);
	reinit_completion(&sfc->done);
	writel(INT_ALL & ~INT_DONE, sfc->base + SFC_INTC);
	writel(TRIG_START, sfc->base + SFC_TRIG);

	if (!wait_for_completion_timeout(&sfc->done,
					 msecs_to_jiffies(SFC_TIMEOUT_MS))) {
		dev_err(sfc->dev, "DMA timed out\n");
		ingenic_sfc_stop(sfc);
		err = -ETIMEDOUT;
	} else {
		err = ingenic_sfc_result(sfc, sfc->status);
	}

out_unmap:
	spi_controller_dma_unmap_mem_op_data(ctlr, op, &sgt);

	return err;
}

static int ingenic_sfc_set_freq(struct ingenic_sfc *sfc, unsigned int freq)
{
	unsigned long rate;
	u32 conf;
	int err;

	if (freq == sfc->freq)
		return 0;

	err = clk_set_rate(sfc->clk, (unsigned long)freq * SFC_CLK_DIV);
	if (err)
		return err;
	rate = clk_get_rate(sfc->clk);

	/* 6 ns of setup and hold, 50 ns between operations */
	conf = DEV_CONF_IDLE_HIGH;
	conf |= FIELD_PREP(DEV_CONF_THOLD,
			   min(rate * 6 / NSEC_PER_SEC, FIELD_MAX(DEV_CONF_THOLD)));
	conf |= FIELD_PREP(DEV_CONF_TSETUP,
			   min(rate * 6 / NSEC_PER_SEC, FIELD_MAX(DEV_CONF_TSETUP)));
	conf |= FIELD_PREP(DEV_CONF_TSH,
			   min(rate / 1000 * 50 / USEC_PER_SEC,
			       FIELD_MAX(DEV_CONF_TSH)));
	if (rate >= 100 * HZ_PER_MHZ)
		conf |= FIELD_PREP(DEV_CONF_SMP_DELAY, DEV_CONF_SMP_180);
	writel(conf, sfc->base + SFC_DEV_CONF);
	sfc->freq = freq;

	return 0;
}

static int ingenic_sfc_exec_op(struct spi_mem *mem, const struct spi_mem_op *op)
{
	struct spi_controller *ctlr = mem->spi->controller;
	struct ingenic_sfc *sfc = spi_controller_get_devdata(ctlr);
	bool dma = ingenic_sfc_can_dma(op);
	u32 xfer, idx = 0;
	int err;

	err = ingenic_sfc_set_freq(sfc, op->max_freq);
	if (err)
		return err;

	xfer = XFER_CMD_EN | FIELD_PREP(XFER_CMD, op->cmd.opcode) |
	       FIELD_PREP(XFER_ADDR_WIDTH, op->addr.nbytes) |
	       FIELD_PREP(XFER_DUMMY_BITS, ingenic_sfc_dummy_bits(op));
	if (op->data.nbytes) {
		xfer |= XFER_DATA_EN;
		idx |= CMD_IDX_DATA_EN;
		if (op->data.dir == SPI_MEM_DATA_OUT)
			idx |= CMD_IDX_WRITE;
	}

	writel(FIELD_PREP(LINK_TRAN_MODE, ingenic_sfc_mode(op)),
	       sfc->base + SFC_CDT + CDT_LINK);
	writel(xfer, sfc->base + SFC_CDT + CDT_XFER);
	writel(0, sfc->base + SFC_CDT + CDT_STA_EXP);
	writel(0, sfc->base + SFC_CDT + CDT_STA_MSK);

	writel(op->data.nbytes, sfc->base + SFC_TRAN_LEN);
	writel(idx, sfc->base + SFC_CMD_IDX);
	writel(op->addr.val, sfc->base + SFC_COL_ADDR);
	writel(0, sfc->base + SFC_ROW_ADDR);
	writel(0, sfc->base + SFC_STA_ADDR0);
	writel(0, sfc->base + SFC_STA_ADDR1);
	writel(0, sfc->base + SFC_MEM_ADDR);
	writel(sfc->glb0 | (dma ? GLB0_OP_DMA : 0), sfc->base + SFC_GLB0);
	writel(INT_ALL, sfc->base + SFC_SCR);

	return dma ? ingenic_sfc_dma(ctlr, sfc, op) : ingenic_sfc_pio(sfc, op);
}

static const struct spi_controller_mem_ops ingenic_sfc_mem_ops = {
	.adjust_op_size	= ingenic_sfc_adjust_op_size,
	.supports_op	= ingenic_sfc_supports_op,
	.exec_op	= ingenic_sfc_exec_op,
};

static const struct spi_controller_mem_caps ingenic_sfc_mem_caps = {
	.per_op_freq = true,
};

static int ingenic_sfc_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct spi_controller *ctlr;
	struct ingenic_sfc *sfc;
	int irq, err;

	ctlr = devm_spi_alloc_host(dev, sizeof(*sfc));
	if (!ctlr)
		return -ENOMEM;

	sfc = spi_controller_get_devdata(ctlr);
	sfc->dev = dev;
	init_completion(&sfc->done);

	sfc->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(sfc->base))
		return PTR_ERR(sfc->base);

	sfc->clk = devm_clk_get_enabled(dev, NULL);
	if (IS_ERR(sfc->clk))
		return dev_err_probe(dev, PTR_ERR(sfc->clk), "no clock\n");

	err = dma_set_mask_and_coherent(dev, DMA_BIT_MASK(32));
	if (err)
		return err;

	sfc->descs = dmam_alloc_coherent(dev, SFC_MAX_DESCS * sizeof(*sfc->descs),
					 &sfc->descs_dma, GFP_KERNEL);
	if (!sfc->descs)
		return -ENOMEM;

	ingenic_sfc_stop(sfc);
	writel(0, sfc->base + SFC_CGE);
	sfc->glb0 = GLB0_CDT_EN | GLB0_DES_EN | GLB0_BURST_INCR8 |
		    FIELD_PREP(GLB0_THRESHOLD, SFC_FIFO_WORDS);

	irq = platform_get_irq(pdev, 0);
	if (irq < 0)
		return irq;
	err = devm_request_irq(dev, irq, ingenic_sfc_irq, 0, dev_name(dev), sfc);
	if (err)
		return err;

	ctlr->dev.of_node = dev->of_node;
	ctlr->bus_num = -1;
	ctlr->num_chipselect = 1;
	ctlr->mode_bits = SPI_RX_DUAL | SPI_RX_QUAD | SPI_TX_DUAL | SPI_TX_QUAD;
	ctlr->mem_ops = &ingenic_sfc_mem_ops;
	ctlr->mem_caps = &ingenic_sfc_mem_caps;

	return devm_spi_register_controller(dev, ctlr);
}

static const struct of_device_id ingenic_sfc_of_match[] = {
	{ .compatible = "ingenic,a1-sfc" },
	{ }
};
MODULE_DEVICE_TABLE(of, ingenic_sfc_of_match);

static struct platform_driver ingenic_sfc_driver = {
	.probe	= ingenic_sfc_probe,
	.driver	= {
		.name		= "ingenic-sfc",
		.of_match_table	= ingenic_sfc_of_match,
	},
};
module_platform_driver(ingenic_sfc_driver);

MODULE_DESCRIPTION("Ingenic XBurst2 SPI flash controller driver");
MODULE_LICENSE("GPL");
