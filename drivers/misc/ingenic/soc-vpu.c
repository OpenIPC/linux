// SPDX-License-Identifier: GPL-2.0-only
/*
 * /dev/soc_vpu: the video units of the Ingenic T10 to T30 and the JPEG unit
 * of the T41 for the media libraries.
 *
 * The libraries write a list of register values for a picture into the memory
 * of rmem= and have it run here. A program asks for a channel first, then has
 * lists run; whichever unit is free and of the wanted kind takes them.
 *
 * Copyright (C) 2014-2022 Ingenic Semiconductor Co., Ltd.
 */

#include <linux/bitfield.h>
#include <linux/capability.h>
#include <linux/clk.h>
#include <linux/completion.h>
#include <linux/delay.h>
#include <linux/fs.h>
#include <linux/ingenic-camera.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/mfd/syscon.h>
#include <linux/miscdevice.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/sched.h>
#include <linux/uaccess.h>
#include <linux/wait.h>

#include <asm/mipsregs.h>

/* The user interface, as the vendor kernels have it */
struct vpu_node {
	__u32 clist;		/* the channel, from CHANNEL_REQ */
	__u32 vlist;		/* the unit, from CHANNEL_START */
	__u32 mdelay;		/* how long to wait, in ms */
	__u32 channel_id;
	__s32 vpu_id;		/* the kind of unit */
	__u32 codecdir;
	__u32 workphase;
	__u32 status;
	__u32 output_len;
	__u32 dma_addr;		/* of the register list */
	__s32 thread_id;
	__u32 cmpx;
	union {
		struct {
			__u32 n_flag;	/* start the NCU too */
			__u32 ncu_addr;
		} v1;
		struct {		/* T23, T41 */
			__u32 frame_type;
			__u32 n_flag;
			__u32 ncu_addr;
		} v2;
	};
};

#define VPU_NODE_V1_SIZE	offsetofend(struct vpu_node, v1)
#define VPU_NODE_V2_SIZE	offsetofend(struct vpu_node, v2)
static_assert(VPU_NODE_V1_SIZE == 56 && VPU_NODE_V2_SIZE == 60);

struct vpu_flush_cache_info {
	__u32 addr;
	__u32 len;
	__u32 dir;
};

struct vpu_init_buf_info {
	__u32 clist;
	__u32 alloc_vaddr;
	__u32 alloc_paddr;
	__u32 alloc_size;
	__u32 align_value;
	__u32 align_vaddr;
	__u32 align_paddr;
	__u32 align_size;
	__u8 tlb_needed;
	__u8 tlb_maped;
};

struct vpu_reg_info {
	__u32 paddr;
	__u32 value;
	__u32 dir;		/* 1: write */
};

/* All commands carry the size of struct vpu_node. */
enum {
	CHANNEL_REQ,
	CHANNEL_REL,
	CHANNEL_RUN,
	CHANNEL_START,
	CHANNEL_WAIT_COMPLETE,
	CHANNEL_FLUSH_CACHE,
	CHANNEL_BUF_INIT,
	CHANNEL_WOR_VPU_REG,
	CHANNEL_VPU_SUSPEND,
	CHANNEL_VPU_RESUME,
	CHANNEL_PRIVATE_TLB,
};

#define CODEC_JPEG_ENC		BIT(16)
#define CODEC_JPEG_DEC		(BIT(16) + 1)

#define VPU_ID_ANY		(-1)
#define VPU_ID_NVPU		BIT(24)
#define VPU_ID_HELIX		BIT(25)
#define VPU_ID_RADIX		BIT(26)

#define FRAME_TYPE_IVDC		3

#define VPU_CHANNELS		8
#define VPU_UNITS		2

/* Clock and power controller: bit 31, 30, 29 or 28, 27, 26 of a unit */
#define CPM_SRBC		0xc4

/* VPU and HELIX */
#define SCH_GLBC		0x00000
#define  SCH_GLBC_RESERR	BIT(29)
#define  SCH_GLBC_TLBE_ALL	GENMASK(26, 21)
#define  SCH_GLBC_TLBE_EFE	BIT(23)
#define  SCH_GLBC_ACFGERR	BIT(20)
#define  SCH_GLBC_TLBERR	BIT(18)
#define  SCH_GLBC_BSERR		BIT(17)
#define  SCH_GLBC_ENDF		BIT(16)
#define  SCH_GLBC_IRQS		GENMASK(20, 16)
#define  SCH_GLBC_HIAXI		BIT(9)
#define SCH_TLBA		0x00030
#define SCH_STAT		0x00034
#define  SCH_STAT_JPGEND	BIT(4)
#define  SCH_STAT_ENDF		BIT(0)
#define SCH_TLBC		0x00050
#define  SCH_TLBC_INVLD		BIT(1)
#define  SCH_TLBC_RETRY		BIT(0)
#define SCH_TLBV		0x00054
#define  SCH_TLBV_RCI_EFE	BIT(31)
#define  SCH_TLBV_RCI_MC	BIT(30)
#define SCH_TASKRG		0x00084	/* T21, T23, T41 */
#define VDMA_TASKRG		0x10008	/* the others */
#define  TASKRG_ADDR		GENMASK(31, 7)
#define  TASKRG_RUN		BIT(0)
#define EFE_NCU			0x40070
#define EFE_DCS			0x4010c
#define DBLK_GSTA		0x70070
#define  DBLK_GSTA_DOEND	BIT(0)
#define SDE_STAT		0x90000
#define  SDE_STAT_BSEND		BIT(1)
#define SDE_CFG9		0x90038
#define JPGC_STAT		0x00008	/* from the JPEG coder's base */
#define  JPGC_STAT_ENDF		BIT(31)
#define  JPGC_STAT_LEN		GENMASK(23, 0)
#define JPGC_MCUS		0x00064

/* RADIX */
#define RADIX_GLB_CTRL		0x00000
#define  RADIX_GLB_TLBERR	BIT(27)
#define  RADIX_GLB_AMCERR	BIT(26)
#define  RADIX_GLB_BSERR	BIT(25)
#define  RADIX_GLB_ENDF		BIT(24)
#define  RADIX_GLB_IRQS		GENMASK(29, 24)
#define  RADIX_GLB_UNITS	GENMASK(15, 0)
#define RADIX_ACM_CTRL		0x00008
#define  RADIX_ACM_ADDR		GENMASK(31, 8)
#define RADIX_STAT		0x00040
#define  RADIX_STAT_END		BIT(8)
#define  RADIX_STAT_GLB_END	BIT(2)
#define RADIX_SDE_SLBL		0x68024

/* NCU, the noise filter before the unit of T10 and T20 */
#define NCU_START		0x0
#define  NCU_START_RST		BIT(1)
#define  NCU_START_RUN		BIT(0)
#define NCU_STATUS		0x4
#define NCU_REG_MAX		0x200
#define NCU_PAIRS		50

struct vpu_unit;

struct vpu_type {
	u32 id;
	unsigned int node_size;
	unsigned int reset_bit;		/* reset; stop and ack are below */
	unsigned long rate;		/* of the first clock */
	u32 irqs;			/* errors besides the common ones */
	u32 taskrg;
	u32 jpgc;
	u32 cost;			/* register with the picture's cost */
	u16 ivdc_start[2];		/* start straight from the ISP */
	bool jpeg_only;
	bool always_on;
	bool config7;
	int (*start)(struct vpu_unit *u, const struct vpu_node *n);
	void (*finish)(struct vpu_unit *u, struct vpu_node *n);
	bool (*irq)(struct vpu_unit *u);
};

struct vpu_unit {
	const struct vpu_type *type;
	struct device *dev;
	void __iomem *base;
	void __iomem *aux;		/* NCU or IVDC */
	struct resource *res, *aux_res;
	struct regmap *cpm;
	struct clk_bulk_data *clks;
	int num_clks;
	int irq;
	struct completion done;
	u32 status;
	u32 length;
	u32 cmpx;

	/* under vpu.lock */
	struct file *owner;		/* runs a list */
	u32 tlb_base;			/* of the channel it runs for */
	bool powered;
};

struct vpu_channel {
	struct file *owner;
	u32 tlb_base;
};

static struct {
	struct mutex lock;
	wait_queue_head_t wait;
	struct vpu_unit *units[VPU_UNITS];
	struct vpu_channel channels[VPU_CHANNELS];
	unsigned int node_size;
	unsigned int users;
} vpu = {
	.lock = __MUTEX_INITIALIZER(vpu.lock),
	.wait = __WAIT_QUEUE_HEAD_INITIALIZER(vpu.wait),
};

/* --- the units ----------------------------------------------------------- */

static void vpu_clear(struct vpu_unit *u, u32 reg, u32 bits)
{
	writel(readl(u->base + reg) & ~bits, u->base + reg);
}

static int vpu_reset(struct vpu_unit *u)
{
	u32 reset = BIT(u->type->reset_bit), stop = reset >> 1, ack = reset >> 2;
	u32 v;
	int ret;

	regmap_set_bits(u->cpm, CPM_SRBC, stop);
	ret = regmap_read_poll_timeout(u->cpm, CPM_SRBC, v, v & ack, 20, 655340);
	if (ret) {
		dev_warn(u->dev, "does not stop\n");
		regmap_clear_bits(u->cpm, CPM_SRBC, stop);
		return ret;
	}
	regmap_update_bits(u->cpm, CPM_SRBC, stop | reset, reset);
	regmap_clear_bits(u->cpm, CPM_SRBC, reset);

	return 0;
}

static void vpu_ncu_start(struct vpu_unit *u, const struct vpu_node *n)
{
	u32 regs[NCU_PAIRS][2];
	unsigned int i;

	if (copy_from_user(regs, (void __user *)(unsigned long)n->v1.ncu_addr, sizeof(regs)))
		return;

	for (i = 0; i < NCU_PAIRS; i++) {
		if (!regs[i][0] || regs[i][0] > NCU_REG_MAX || regs[i][0] & 3)
			break;
		writel(regs[i][1], u->aux + regs[i][0]);
	}
	writel(NCU_START_RUN, u->aux + NCU_START);
	writel(1, u->base + EFE_NCU);
}

static int nvpu_start(struct vpu_unit *u, const struct vpu_node *n)
{
	u32 tlb = u->tlb_base;
	u32 glbc = SCH_GLBC_HIAXI | SCH_GLBC_ACFGERR | SCH_GLBC_BSERR |
		   SCH_GLBC_ENDF;

	if (n->v1.n_flag == 1 && u->aux)
		vpu_ncu_start(u, n);

	if (tlb) {
		writel(glbc | SCH_GLBC_TLBE_EFE | SCH_GLBC_TLBERR,
		       u->base + SCH_GLBC);
		writel(SCH_TLBC_INVLD | SCH_TLBC_RETRY, u->base + SCH_TLBC);
		writel(SCH_TLBV_RCI_MC | SCH_TLBV_RCI_EFE, u->base + SCH_TLBV);
		writel(tlb, u->base + SCH_TLBA);
	} else {
		writel(glbc, u->base + SCH_GLBC);
	}

	if (n->thread_id >= 0)
		writel(readl(u->base + EFE_DCS) | BIT(n->thread_id & 0xf),
		       u->base + EFE_DCS);

	writel((n->dma_addr & TASKRG_ADDR) | TASKRG_RUN,
	       u->base + u->type->taskrg);

	return 0;
}

static int helix_start(struct vpu_unit *u, const struct vpu_node *n)
{
	const struct vpu_type *t = u->type;

	writel(SCH_GLBC_HIAXI | SCH_GLBC_RESERR | SCH_GLBC_ACFGERR |
	       SCH_GLBC_BSERR | SCH_GLBC_ENDF, u->base + SCH_GLBC);

	if (t->ivdc_start[0] && n->v2.frame_type == FRAME_TYPE_IVDC) {
		if (!u->aux)
			return -ENODEV;
		writel(1, u->aux + t->ivdc_start[0]);
		writel(1, u->aux + t->ivdc_start[1]);
	}

	writel((n->dma_addr & TASKRG_ADDR) | TASKRG_RUN, u->base + t->taskrg);

	return 0;
}

static void helix_read_length(struct vpu_unit *u, u32 codecdir)
{
	void __iomem *jpgc = u->base + u->type->jpgc;

	if (codecdir == CODEC_JPEG_DEC) {
		u->length = readl(jpgc + JPGC_MCUS);
		u->cmpx = 0;
	} else if (codecdir == CODEC_JPEG_ENC) {
		u->length = readl(jpgc + JPGC_STAT) & JPGC_STAT_LEN;
		u->cmpx = 0;
	} else if (!u->type->jpeg_only) {
		u->length = readl(u->base + SDE_CFG9);
		u->cmpx = readl(u->base + u->type->cost);
	}
}

static void nvpu_finish(struct vpu_unit *u, struct vpu_node *n)
{
	if (n->codecdir == CODEC_JPEG_DEC)
		helix_read_length(u, n->codecdir);

	if (n->v1.n_flag == 1 && u->aux) {
		writel(readl(u->aux + NCU_STATUS) & ~BIT(0),
		       u->aux + NCU_STATUS);
		writel(readl(u->aux + NCU_START) | NCU_START_RST,
		       u->aux + NCU_START);
		writel(0, u->base + EFE_NCU);
	}
}

/* The length can come later than the interrupt. */
static void helix_finish(struct vpu_unit *u, struct vpu_node *n)
{
	unsigned int i;

	if (n->codecdir == CODEC_JPEG_DEC)
		helix_read_length(u, n->codecdir);
	for (i = 0; i < 3 && !u->length; i++) {
		if (i)
			usleep_range(2000, 3000);
		helix_read_length(u, n->codecdir);
	}
}

static bool helix_irq(struct vpu_unit *u)
{
	u32 stat = readl(u->base + SCH_STAT);

	vpu_clear(u, SCH_GLBC, SCH_GLBC_IRQS |
		  (u->type->irqs & SCH_GLBC_RESERR));
	if (!stat)
		return false;

	u->status = stat;
	u->length = 0;
	u->cmpx = 0;
	if (!(stat & SCH_STAT_ENDF))
		return true;

	if (stat & SCH_STAT_JPGEND) {
		helix_read_length(u, CODEC_JPEG_ENC);
		vpu_clear(u, u->type->jpgc + JPGC_STAT, JPGC_STAT_ENDF);
	} else if (!u->type->jpeg_only) {
		helix_read_length(u, 0);
		vpu_clear(u, SDE_STAT, SDE_STAT_BSEND);
		vpu_clear(u, DBLK_GSTA, DBLK_GSTA_DOEND);
	}

	return true;
}

static int radix_start(struct vpu_unit *u, const struct vpu_node *n)
{
	writel(RADIX_GLB_UNITS | RADIX_GLB_TLBERR | RADIX_GLB_AMCERR |
	       RADIX_GLB_BSERR | RADIX_GLB_ENDF, u->base + RADIX_GLB_CTRL);
	writel((n->dma_addr & RADIX_ACM_ADDR) | TASKRG_RUN,
	       u->base + RADIX_ACM_CTRL);

	return 0;
}

static bool radix_irq(struct vpu_unit *u)
{
	u32 stat = readl(u->base + RADIX_STAT);

	vpu_clear(u, RADIX_GLB_CTRL, RADIX_GLB_IRQS);
	if (!stat)
		return false;

	u->status = stat;
	u->length = 0;
	if (stat & RADIX_STAT_END) {
		u->length = readl(u->base + RADIX_SDE_SLBL);
		vpu_clear(u, RADIX_STAT, RADIX_STAT_GLB_END | RADIX_STAT_END);
	}

	return true;
}

static irqreturn_t vpu_interrupt(int irq, void *data)
{
	struct vpu_unit *u = data;

	if (u->type->irq(u))
		complete(&u->done);

	return IRQ_HANDLED;
}

static bool vpu_ended(const struct vpu_unit *u)
{
	return u->status & (u->type->id == VPU_ID_RADIX ? RADIX_STAT_END :
						     SCH_STAT_ENDF);
}

/*
 * The vendor sets these bits of the CPU while a unit is in use; its manuals
 * do not name them.
 */
static void vpu_config7(bool on)
{
	if (on)
		write_c0_config7((read_c0_config7() | 0x340) & 0x3ff);
	else
		write_c0_config7(read_c0_config7() & 0xbf);
}

static int vpu_power_on(struct vpu_unit *u)
{
	int ret;

	if (u->powered)
		return 0;

	ret = clk_bulk_prepare_enable(u->num_clks, u->clks);
	if (ret)
		return ret;
	ret = vpu_reset(u);
	if (ret) {
		clk_bulk_disable_unprepare(u->num_clks, u->clks);
		return ret;
	}
	if (u->type->config7)
		vpu_config7(true);
	enable_irq(u->irq);
	u->powered = true;

	return 0;
}

static void vpu_power_off(struct vpu_unit *u)
{
	if (!u->powered)
		return;

	disable_irq(u->irq);
	if (u->type->config7)
		vpu_config7(false);
	clk_bulk_disable_unprepare(u->num_clks, u->clks);
	u->powered = false;
}

/* --- channels and the choice of a unit ----------------------------------- */

static long vpu_timeout(const struct vpu_node *n)
{
	return max(msecs_to_jiffies(n->mdelay), 1UL);
}

static bool vpu_take_channel(struct file *file, struct vpu_node *n)
{
	unsigned int i;

	guard(mutex)(&vpu.lock);

	for (i = 0; i < VPU_CHANNELS; i++) {
		if (vpu.channels[i].owner)
			continue;
		vpu.channels[i].owner = file;
		vpu.channels[i].tlb_base = 0;
		n->clist = i + 1;
		n->channel_id = i;
		return true;
	}

	return false;
}

/* The channel, if it belongs to this file; under vpu.lock */
static struct vpu_channel *vpu_channel(struct file *file, u32 clist)
{
	if (!clist || clist > VPU_CHANNELS ||
	    vpu.channels[clist - 1].owner != file)
		return NULL;

	return &vpu.channels[clist - 1];
}

static struct vpu_unit *vpu_unit(u32 vlist)
{
	return vlist && vlist <= VPU_UNITS ? vpu.units[vlist - 1] : NULL;
}

/* 0: all are busy */
static int vpu_take_unit(struct file *file, struct vpu_node *n)
{
	struct vpu_channel *c;
	bool found = false;
	unsigned int i;
	int ret;

	guard(mutex)(&vpu.lock);

	c = vpu_channel(file, n->clist);
	if (!c)
		return -EINVAL;

	for (i = 0; i < VPU_UNITS; i++) {
		struct vpu_unit *u = vpu.units[i];

		if (!u || (n->vpu_id != VPU_ID_ANY &&
			   ((u->type->id | 1) & n->vpu_id) != n->vpu_id))
			continue;
		found = true;
		if (u->owner)
			continue;
		ret = vpu_power_on(u);
		if (ret)
			return ret;
		u->owner = file;
		u->tlb_base = c->tlb_base;
		n->vlist = i + 1;
		return 1;
	}

	return found ? 0 : -ENODEV;
}

/* A list was started and nobody waited for its end. */
static void vpu_abort(struct vpu_unit *u)
{
	vpu_reset(u);
	synchronize_irq(u->irq);
}

/* Another thread can have given the unit back, and a third have taken it. */
static void vpu_put_unit(struct file *file, struct vpu_unit *u, bool abort)
{
	scoped_guard(mutex, &vpu.lock) {
		if (u->owner != file)
			return;
		if (abort)
			vpu_abort(u);
		u->owner = NULL;
	}
	wake_up_all(&vpu.wait);
}

static int vpu_start(struct file *file, struct vpu_node *n)
{
	struct vpu_unit *u;
	long left;
	int ret = 0;

	left = wait_event_killable_timeout(vpu.wait,
			(ret = vpu_take_unit(file, n)) != 0, vpu_timeout(n));
	if (left < 0)
		return left;
	if (ret < 0)
		return ret;
	if (!ret)
		return -EBUSY;

	u = vpu_unit(n->vlist);
	ret = vpu_reset(u);
	if (ret)
		goto put;

	/* More than the caches hold: whatever the list points to goes too. */
	ingenic_phys_cache_sync(n->dma_addr & ~31, SZ_1M, DMA_BIDIRECTIONAL);

	reinit_completion(&u->done);
	u->status = 0;
	u->length = 0;
	u->cmpx = 0;
	ret = u->type->start(u, n);
	if (ret)
		goto put;
	n->workphase = 1;

	return 0;

put:
	vpu_put_unit(file, u, false);
	n->vlist = 0;
	return ret;
}

static int vpu_wait(struct file *file, struct vpu_node *n)
{
	struct vpu_unit *u = vpu_unit(n->vlist);
	long left;
	int ret = 0;

	if (!u || u->owner != file)
		return -EINVAL;

	left = wait_for_completion_killable_timeout(&u->done, vpu_timeout(n));
	if (left > 0 && vpu_ended(u)) {
		if (u->type->finish)
			u->type->finish(u, n);
		if (!u->length && u->type->finish == helix_finish)
			ret = -EIO;
	} else {
		ret = left < 0 ? left : -EIO;
	}
	if (ret)
		dev_warn(u->dev, "%s, status %x\n",
			 left > 0 ? "error" : left ? "stopped" : "timeout",
			 u->status);

	n->output_len = u->length;
	n->status = u->status;
	n->cmpx = u->cmpx;
	n->vlist = 0;
	vpu_put_unit(file, u, ret);

	return ret;
}

static void vpu_release_channel(struct file *file, u32 clist)
{
	scoped_guard(mutex, &vpu.lock) {
		struct vpu_channel *c = vpu_channel(file, clist);

		if (!c)
			return;
		c->owner = NULL;
	}
	wake_up_all(&vpu.wait);
}

static int vpu_set_tlb(struct file *file, const struct vpu_init_buf_info *b)
{
	struct vpu_channel *c;

	guard(mutex)(&vpu.lock);

	c = vpu_channel(file, b->clist);
	if (!c)
		return -EINVAL;
	c->tlb_base = b->tlb_needed ? b->alloc_paddr : 0;

	return 0;
}

static int vpu_reg(struct vpu_reg_info *r)
{
	unsigned int i;

	if (r->paddr & 3 || r->dir > 1)
		return -EINVAL;

	guard(mutex)(&vpu.lock);

	for (i = 0; i < VPU_UNITS; i++) {
		struct vpu_unit *u = vpu.units[i];
		void __iomem *p;

		if (!u)
			continue;
		if (r->paddr >= u->res->start && r->paddr < u->res->end)
			p = u->base + (r->paddr - u->res->start);
		else if (u->aux && r->paddr >= u->aux_res->start &&
			 r->paddr < u->aux_res->end)
			p = u->aux + (r->paddr - u->aux_res->start);
		else
			continue;
		if (!u->powered)
			return -EBUSY;
		if (r->dir)
			writel(r->value, p);
		else
			r->value = readl(p);
		return 0;
	}

	return -EINVAL;
}

/* --- the device ---------------------------------------------------------- */

static long vpu_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	void __user *user = (void __user *)arg;
	union {
		struct vpu_node node;
		struct vpu_flush_cache_info flush;
		struct vpu_init_buf_info buf;
		struct vpu_reg_info reg;
		__u32 vlist;
	} a = {};
	struct vpu_node *n = &a.node;
	size_t size;
	long ret;

	if (_IOC_TYPE(cmd) != 'c' || _IOC_SIZE(cmd) != vpu.node_size)
		return -ENOTTY;

	switch (_IOC_NR(cmd)) {
	case CHANNEL_REQ ... CHANNEL_WAIT_COMPLETE:
		size = vpu.node_size;
		break;
	case CHANNEL_FLUSH_CACHE:
		size = sizeof(a.flush);
		break;
	case CHANNEL_BUF_INIT:
	case CHANNEL_PRIVATE_TLB:
		size = sizeof(a.buf);
		break;
	case CHANNEL_WOR_VPU_REG:
		size = sizeof(a.reg);
		break;
	case CHANNEL_VPU_SUSPEND:
	case CHANNEL_VPU_RESUME:
		size = sizeof(a.vlist);
		break;
	default:
		return -ENOTTY;
	}
	if (copy_from_user(&a, user, size))
		return -EFAULT;

	switch (_IOC_NR(cmd)) {
	case CHANNEL_REQ:
		ret = wait_event_killable_timeout(vpu.wait,
				vpu_take_channel(file, n), vpu_timeout(n));
		if (ret <= 0)
			return ret ? ret : -EBUSY;
		if (copy_to_user(user, n, size)) {
			vpu_release_channel(file, n->clist);
			return -EFAULT;
		}
		return 0;

	case CHANNEL_REL:
		if (vpu_unit(n->vlist))
			vpu_put_unit(file, vpu_unit(n->vlist), true);
		vpu_release_channel(file, n->clist);
		n->clist = 0;
		n->vlist = 0;
		ret = 0;
		break;

	case CHANNEL_RUN:
		ret = vpu_start(file, n);
		if (!ret)
			ret = vpu_wait(file, n);
		if (ret)
			return ret;
		break;

	case CHANNEL_START:
		ret = vpu_start(file, n);
		if (ret)
			return ret;
		break;

	case CHANNEL_WAIT_COMPLETE:
		ret = vpu_wait(file, n);
		if (ret)
			return ret;
		break;

	case CHANNEL_FLUSH_CACHE:
		return ingenic_user_cache_sync(a.flush.addr, a.flush.len,
					       a.flush.dir);

	case CHANNEL_BUF_INIT:
		/* would map memory of the program for the unit */
		return a.buf.tlb_needed ? -EOPNOTSUPP : 0;

	case CHANNEL_PRIVATE_TLB:
		return vpu_set_tlb(file, &a.buf);

	case CHANNEL_WOR_VPU_REG:
		ret = vpu_reg(&a.reg);
		if (ret)
			return ret;
		break;

	default:	/* suspend and resume: clocks are off when unused */
		return vpu_unit(a.vlist) ? 0 : -EINVAL;
	}

	return copy_to_user(user, &a, size) ? -EFAULT : 0;
}

static int vpu_mmap(struct file *file, struct vm_area_struct *vma)
{
	size_t size = vma->vm_end - vma->vm_start;
	phys_addr_t base = PFN_PHYS((phys_addr_t)vma->vm_pgoff);
	unsigned int i;

	if (ingenic_mem_contains(&ingenic_rmem, base, size))
		goto map;
	for (i = 0; i < VPU_UNITS; i++) {
		struct vpu_unit *u = vpu.units[i];

		if (u && base >= u->res->start &&
		    size <= resource_size(u->res) &&
		    base - u->res->start <= resource_size(u->res) - size)
			goto map;
	}
	return -EINVAL;
map:
	vma->vm_page_prot = pgprot_noncached(vma->vm_page_prot);
	return io_remap_pfn_range(vma, vma->vm_start, vma->vm_pgoff, size,
				  vma->vm_page_prot);
}

/* Like /dev/mem: the unit reads and writes any address a program gives it. */
static int vpu_open(struct inode *inode, struct file *file)
{
	if (!capable(CAP_SYS_RAWIO))
		return -EPERM;

	guard(mutex)(&vpu.lock);
	vpu.users++;

	return 0;
}

static int vpu_release(struct inode *inode, struct file *file)
{
	unsigned int i;

	scoped_guard(mutex, &vpu.lock) {
		vpu.users--;
		for (i = 0; i < VPU_UNITS; i++) {
			struct vpu_unit *u = vpu.units[i];

			if (!u)
				continue;
			if (u->owner == file) {
				vpu_abort(u);
				u->owner = NULL;
			}
			if (!vpu.users)
				vpu_power_off(u);
		}
		for (i = 0; i < VPU_CHANNELS; i++)
			if (vpu.channels[i].owner == file)
				vpu.channels[i].owner = NULL;
	}
	wake_up_all(&vpu.wait);

	return 0;
}

static const struct file_operations vpu_fops = {
	.owner = THIS_MODULE,
	.open = vpu_open,
	.release = vpu_release,
	.unlocked_ioctl = vpu_ioctl,
	.mmap = vpu_mmap,
};

static struct miscdevice vpu_misc = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "soc_vpu",
	.fops = &vpu_fops,
};

static int vpu_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct vpu_unit *u;
	unsigned int i;
	int ret;

	u = devm_kzalloc(dev, sizeof(*u), GFP_KERNEL);
	if (!u)
		return -ENOMEM;

	u->dev = dev;
	u->type = device_get_match_data(dev);
	init_completion(&u->done);

	u->base = devm_platform_get_and_ioremap_resource(pdev, 0, &u->res);
	if (IS_ERR(u->base))
		return PTR_ERR(u->base);

	/* The IVDC belongs to the ISP's driver, so without a reservation. */
	u->aux_res = platform_get_resource(pdev, IORESOURCE_MEM, 1);
	if (u->aux_res) {
		u->aux = devm_ioremap(dev, u->aux_res->start,
				      resource_size(u->aux_res));
		if (!u->aux)
			return -ENOMEM;
	}

	u->cpm = syscon_regmap_lookup_by_phandle(dev->of_node, "ingenic,cpm");
	if (IS_ERR(u->cpm))
		return dev_err_probe(dev, PTR_ERR(u->cpm), "no ingenic,cpm\n");

	u->num_clks = devm_clk_bulk_get_all(dev, &u->clks);
	if (u->num_clks <= 0)
		return dev_err_probe(dev, u->num_clks ?: -ENOENT, "clocks\n");
	ret = clk_set_rate(u->clks[0].clk, u->type->rate);
	if (ret)
		return dev_err_probe(dev, ret, "clock rate\n");

	u->irq = platform_get_irq(pdev, 0);
	if (u->irq < 0)
		return u->irq;
	ret = devm_request_irq(dev, u->irq, vpu_interrupt, IRQF_NO_AUTOEN,
			       dev_name(dev), u);
	if (ret)
		return ret;

	if (u->type->always_on) {
		ret = clk_bulk_prepare_enable(u->num_clks, u->clks);
		if (ret)
			return ret;
	}

	guard(mutex)(&vpu.lock);

	for (i = 0; i < VPU_UNITS && vpu.units[i]; i++)
		;
	if (i == VPU_UNITS)
		return -ENOSPC;
	if (!i) {
		vpu.node_size = u->type->node_size;
		ret = misc_register(&vpu_misc);
		if (ret)
			return ret;
	}
	vpu.units[i] = u;

	return 0;
}

#define HELIX_COMMON							\
	.id = VPU_ID_HELIX, .reset_bit = 31,				\
	.irqs = SCH_GLBC_RESERR, .jpgc = 0xe0000, .cost = 0x40108,	\
	.config7 = true,						\
	.start = helix_start, .finish = helix_finish, .irq = helix_irq

#define NVPU_COMMON							\
	.id = VPU_ID_NVPU, .node_size = VPU_NODE_V1_SIZE,		\
	.reset_bit = 31, .rate = 350000000, .taskrg = VDMA_TASKRG,	\
	.jpgc = 0xe0000, .config7 = true,				\
	.start = nvpu_start, .finish = nvpu_finish, .irq = helix_irq

static const struct vpu_type t10_vpu = {
	NVPU_COMMON, .cost = 0x40108,
};

static const struct vpu_type t20_vpu = {
	NVPU_COMMON, .cost = 0x80080,
};

static const struct vpu_type t21_helix = {
	HELIX_COMMON, .node_size = VPU_NODE_V1_SIZE, .rate = 350000000,
	.taskrg = SCH_TASKRG,
};

static const struct vpu_type t23_helix = {
	HELIX_COMMON, .node_size = VPU_NODE_V2_SIZE, .rate = 450000000,
	.taskrg = SCH_TASKRG, .ivdc_start = { 0x78, 0x70 },
	.always_on = true,	/* the ISP writes through the IVDC */
};

static const struct vpu_type t30_helix = {
	HELIX_COMMON, .node_size = VPU_NODE_V1_SIZE, .rate = 350000000,
	.taskrg = VDMA_TASKRG,
};

static const struct vpu_type t30_radix = {
	.id = VPU_ID_RADIX, .node_size = VPU_NODE_V1_SIZE, .reset_bit = 28,
	.rate = 350000000, .config7 = true,
	.start = radix_start, .irq = radix_irq,
};

static const struct vpu_type t41_jpeg = {
	.id = VPU_ID_HELIX, .node_size = VPU_NODE_V2_SIZE, .reset_bit = 28,
	.rate = 500000000, .irqs = SCH_GLBC_RESERR, .taskrg = SCH_TASKRG,
	.jpgc = 0x30000, .ivdc_start = { 0x90, 0x88 }, .jpeg_only = true,
	.start = helix_start, .finish = helix_finish, .irq = helix_irq,
};

static const struct of_device_id vpu_of_match[] = {
	{ .compatible = "ingenic,t10-vpu", .data = &t10_vpu },
	{ .compatible = "ingenic,t20-vpu", .data = &t20_vpu },
	{ .compatible = "ingenic,t21-helix", .data = &t21_helix },
	{ .compatible = "ingenic,t23-helix-vpu", .data = &t23_helix },
	{ .compatible = "ingenic,t30-helix", .data = &t30_helix },
	{ .compatible = "ingenic,t30-radix", .data = &t30_radix },
	{ .compatible = "ingenic,t41-jpeg", .data = &t41_jpeg },
	{ }
};

static struct platform_driver vpu_driver = {
	.probe = vpu_probe,
	.driver = {
		.name = "ingenic-soc-vpu",
		.of_match_table = vpu_of_match,
		.suppress_bind_attrs = true,
	},
};
builtin_platform_driver(vpu_driver);
