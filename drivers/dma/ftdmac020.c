/*
 * Faraday FTDMAC020 DMA engine driver
 *
 * (C) Copyright 2010 Faraday Technology
 * Po-Yu Chuang <ratbert@faraday-tech.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 */

#include <linux/dma-mapping.h>
#include <linux/dmaengine.h>
#include <linux/dmapool.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/slab.h>

#include "dmaengine.h"

#include <asm/io.h>

#include "ftdmac020.h"

#define DRV_NAME	"ftdmac020"
#define CHANNEL_NR	8

/*
 * Initial number of descriptors to allocate for each channel. This could
 * be increased during dma usage.
 */
static unsigned int init_nr_desc_per_channel = 64;
module_param(init_nr_desc_per_channel, uint, 0644);
MODULE_PARM_DESC(init_nr_desc_per_channel,
		 "initial descriptors per channel (default: 64)");

/**
 * struct ftdmac020_desc - async transaction descriptor.
 * @lld: hardware descriptor, MUST be the first member
 * @ccr: value for channel control register
 * @cfg: value for channel configuration register
 * @src: source physical address
 * @dst: destination physical addr
 * @next: phsical address to the first link list descriptor (2nd block)
 * @cycle: transfer size
 * @txd: support for the async_tx api
 * @child_list: list for transfer chain
 * @cyclic_list: list for cyclic transfer
 * @ftchan: the channel which this descriptor belongs to
 * @node: node on the descriptors list
 * @len: length in bytes
 *
 * For a chained transfer, software has to set channel-specific hardware
 * registers to describe the first block and link list descriptors to describe
 * other blocks. Because of this unbelievable brain-damaged design, the
 * software descriptor and driver became unnecessarily complex.
 *
 * Sure, we can reuse src, dst, next and cycle in lld to save some space.
 * The reason I do not do that is not to make you confused.
 */
struct ftdmac020_desc {
	/* not used by the first block */
	struct ftdmac020_lld lld;

	/* used only by the first block */
	unsigned int ccr;
	unsigned int cfg;
	dma_addr_t src;
	dma_addr_t dst;
	dma_addr_t next;
	unsigned int cycle;

	struct dma_async_tx_descriptor txd;
	struct list_head child_list;
	struct list_head cyclic_list;

	/* used by all blocks */
	struct ftdmac020_chan *ftchan;
	struct list_head node;
	size_t len;
};

/**
 * struct ftdmac020_chan - internal representation of an ftdmac020 channel.
 * @common: common dmaengine channel object
 * @active_list: list of descriptors dmaengine is being running on
 * @free_list: list of descriptors usable by the channel
 * @tasklet: bottom half to finish transaction work
 * @lock: serializes enqueue/dequeue operations to descriptors lists
 * @ftdmac020: parent device
 * @descs_allocated: number of allocated descriptors
 * @cyclic: cyclic transfer
 * @cyclic_happened: count for the number of completed cyclic transfers
 * @cyclic_callback: cyclic callback function (only used for cyclic transfer)
 * @cyclic_callback_param: parameters for cyclic callback function
 */
struct ftdmac020_chan {
	struct dma_chan common;
	struct list_head active_list;
	struct list_head free_list;
	struct tasklet_struct tasklet;
	spinlock_t lock;
	struct ftdmac020 *ftdmac020;
	int descs_allocated;
	bool cyclic;
	int cyclic_happened;
	dma_async_tx_callback cyclic_callback;
	void *cyclic_callback_param;
};

/**
 * struct ftdmac020 - internal representation of an ftdmac020 device
 * @dma: common dmaengine dma_device object
 * @res: io memory resource of hardware registers
 * @base: virtual address of hardware register base
 * @id: id for each device
 * @channel_nr: available number of channels
 * @tc_irq: terminal count irq number
 * @ea_irq: error and abort irq number
 * @flags: supported features
 * @max_cycle_bits: the max number of bits in cycle field
 * @max_cycle_per_block: the max number of cycles per block
 * @cycle_mask: mask of cycle
 * @channel: channel table
 */
struct ftdmac020 {
	struct dma_device dma;
	struct resource *res;
	void __iomem *base;
	int id;
	int channel_nr;
	unsigned int tc_irq;
	unsigned int ea_irq;
	unsigned int flags;

	int max_cycle_bits;
	unsigned int max_cycle_per_block;
	unsigned int cycle_mask;

	struct dma_pool *dma_desc_pool;
	struct ftdmac020_chan channel[CHANNEL_NR];
};

/* Features */
#define	FEAT_INDIVID_EA_IRQ	0x1	/* individual error/abort IRQ */
#define	FEAT_HANDSHAKE_SELECT	0x2	/* source/destination hardware handshake select */

static inline int has_individ_ea_irq(struct ftdmac020 *ftdmac020)
{
	return ftdmac020->flags & FEAT_INDIVID_EA_IRQ;
}

static inline int has_handshake_select(struct ftdmac020 *ftdmac020)
{
	return ftdmac020->flags & FEAT_HANDSHAKE_SELECT;
}

static inline int has_large_transfer_cycle(struct ftdmac020 *ftdmac020)
{
	return ftdmac020->max_cycle_bits > 12;
}

static dma_cookie_t ftdmac020_tx_submit(struct dma_async_tx_descriptor *);

/******************************************************************************
 * internal functions
 *****************************************************************************/
static inline struct device *chan2dev(struct dma_chan *chan)
{
	return &chan->dev->device;
}
#if 0
static void ftdmac020_stop_channel(struct ftdmac020_chan *ftchan)
{
	int chan_id = ftchan->common.chan_id;
	void __iomem *base = ftchan->ftdmac020->base;

	iowrite32(0, base + FTDMAC020_OFFSET_CCR_CH(chan_id));
}
#endif
static void ftdmac020_enable(struct ftdmac020 *ftdmac020)
{
	void __iomem *base = ftdmac020->base;

	iowrite32(FTDMAC020_CR_ENABLE, base + FTDMAC020_OFFSET_CR);
}

static void ftdmac020_disable(struct ftdmac020 *ftdmac020)
{
	void __iomem *base = ftdmac020->base;

	iowrite32(0, base + FTDMAC020_OFFSET_CR);
}


static int ftdmac020_chan_is_enabled(struct ftdmac020_chan *ftchan)
{
	int chan_id = ftchan->common.chan_id;
	void __iomem *base = ftchan->ftdmac020->base;
	unsigned int enabled;

	enabled = ioread32(base + FTDMAC020_OFFSET_CH_ENABLED);
	return enabled & (1 << chan_id);
}

/**
 * ftdmac020_alloc_desc - allocate and initialize descriptor
 * @ftchan: the channel to allocate descriptor for
 * @gfp_flags: GFP allocation flags
 */
static struct ftdmac020_desc *ftdmac020_alloc_desc(
		struct ftdmac020_chan *ftchan, gfp_t gfp_flags)
{
	struct dma_chan *chan = &ftchan->common;
	struct ftdmac020 *ftdmac020 = ftchan->ftdmac020;
	struct ftdmac020_desc *desc;
	dma_addr_t phys;

	dev_dbg(chan2dev(chan), "%s\n", __func__);
	desc = dma_pool_alloc(ftdmac020->dma_desc_pool, gfp_flags, &phys);
	if (desc) {
		memset(desc, 0, sizeof(*desc));

		/* initialize dma_async_tx_descriptor fields */
		dma_async_tx_descriptor_init(&desc->txd, &ftchan->common);
		desc->txd.tx_submit = ftdmac020_tx_submit;
		desc->txd.phys = phys;

		INIT_LIST_HEAD(&desc->child_list);
		INIT_LIST_HEAD(&desc->cyclic_list);
		desc->ftchan = ftchan;
	}

	return desc;
}

static void ftdmac020_free_desc(struct ftdmac020_desc *desc)
{
	struct ftdmac020_chan *ftchan = desc->ftchan;
	struct dma_chan *chan = &desc->ftchan->common;
	struct ftdmac020 *ftdmac020 = ftchan->ftdmac020;

	dev_dbg(chan2dev(chan), "%s(%p)\n", __func__, desc);
	dma_pool_free(ftdmac020->dma_desc_pool, desc, desc->txd.phys);
}

/**
 * ftdmac020_desc_get - get an unused descriptor from free list
 * @ftchan: channel we want a new descriptor for
 */
static struct ftdmac020_desc *ftdmac020_desc_get(struct ftdmac020_chan *ftchan)
{
	struct dma_chan *chan = &ftchan->common;
	struct ftdmac020_desc *desc = NULL;
	unsigned long flags;

	spin_lock_irqsave(&ftchan->lock, flags);
	if (!list_empty(&ftchan->free_list)) {
		desc = list_first_entry(&ftchan->free_list,
			struct ftdmac020_desc, node);

		list_del(&desc->node);
	}
	spin_unlock_irqrestore(&ftchan->lock, flags);

	/* no more descriptor available in initial pool: create one more */
	if (!desc) {
		desc = ftdmac020_alloc_desc(ftchan, GFP_ATOMIC);
		if (desc) {
			spin_lock_irqsave(&ftchan->lock, flags);
			ftchan->descs_allocated++;
			spin_unlock_irqrestore(&ftchan->lock, flags);
		} else {
			dev_err(chan2dev(chan),
				"not enough descriptors available\n");
		}
	} else {
		dev_dbg(chan2dev(chan), "%s got desc %p\n", __func__, desc);
	}

	return desc;
}

/**
 * ftdmac020_desc_put - move a descriptor, including any children, to the free list
 * @ftchan: channel we work on
 * @desc: descriptor, at the head of a chain, to move to free list
 */
static void ftdmac020_desc_put(struct ftdmac020_desc *desc)
{
	struct ftdmac020_chan *ftchan = desc->ftchan;
	struct dma_chan *chan = &ftchan->common;
	struct ftdmac020_desc *child;
	unsigned long flags;

	spin_lock_irqsave(&ftchan->lock, flags);

	if (!list_empty(&desc->child_list)) {
		list_for_each_entry(child, &desc->child_list, node) {
			dev_dbg(chan2dev(chan),
				"moving child desc %p to freelist\n", child);
		}

		list_splice_init(&desc->child_list, &ftchan->free_list);
	}

	dev_dbg(chan2dev(chan), "moving desc %p to freelist\n", desc);
	list_add(&desc->node, &ftchan->free_list);
	spin_unlock_irqrestore(&ftchan->lock, flags);
}

static void ftdmac020_remove_chain(struct ftdmac020_desc *desc)
{
	struct ftdmac020_chan *ftchan = desc->ftchan;
	struct dma_chan *chan = &ftchan->common;
	struct ftdmac020_desc *child;
	struct ftdmac020_desc *tmp;

	dev_dbg(chan2dev(chan), "%s(%p)\n", __func__, desc);
	list_for_each_entry_safe(child, tmp, &desc->child_list, node) {
		dev_dbg(chan2dev(chan), "removing child desc %p\n", child);
		list_del(&child->node);
		dma_descriptor_unmap(&child->txd);
		ftdmac020_desc_put(child);
	}

	dma_descriptor_unmap(&desc->txd);
	ftdmac020_desc_put(desc);
}

static void ftdmac020_remove_chain_cyclic(struct ftdmac020_desc *desc)
{
	struct ftdmac020_chan *ftchan = desc->ftchan;
	struct dma_chan *chan = &ftchan->common;
	struct ftdmac020_desc *d, *tmp;

	dev_dbg(chan2dev(chan), "%s(%p)\n", __func__, desc);
	list_for_each_entry_safe(d, tmp, &desc->cyclic_list, node) {
		list_del(&d->node);
		ftdmac020_remove_chain(d);
	}

	ftdmac020_remove_chain(desc);
}

/**
 * ftdmac020_create_chain - create a DMA transfer chain
 * @ftchan: the channel to allocate descriptor for
 * @first: first descriptor of a transfer chain if any
 * @src: physical source address
 * @dest: phyical destination address
 * @len: length in bytes
 * @src_shift: shift value for width (0: byte, 1: halfword, 2: word)
 * @dst_shift: shift value for width (0: byte, 1: halfword, 2: word)
 * @maxburst: the maximum number of words (note: words, as in units of the
 * data width, not bytes) that can be sent in one burst to the device.
 * @fixed_src: source address is fixed (device register)
 * @fixed_dest: destination address is fixed (device register)
 */
static struct ftdmac020_desc *ftdmac020_create_chain(
		struct ftdmac020_chan *ftchan,
		struct ftdmac020_desc *first,
		dma_addr_t src, dma_addr_t dest, size_t len,
		unsigned int src_shift, unsigned int dst_shift, int maxburst, int fixed_src, int fixed_dest)
{
	struct ftdmac020 *ftdmac020 = ftchan->ftdmac020;
	struct dma_chan *chan = &ftchan->common;
	struct ftdmac020_dma_slave *slave = chan->private;
	struct ftdmac020_desc *prev = NULL;
	unsigned int ccr;
	unsigned int lld_ctrl;
	size_t offset;
	unsigned int cycle;

	dev_dbg(chan2dev(chan),
		"%s(src %x, dest %x, len %x, src_shift %d, dst_shift %d, maxburst %d)\n",
		__func__, src, dest, len, src_shift, dst_shift, maxburst);

	if ((src_shift == 2 && ((src | dest | len) & 3)) ||
	    (src_shift == 1 && ((src | dest | len) & 1)) ||
		(dst_shift == 2 && ((src | dest | len) & 3)) ||
		(dst_shift == 1 && ((src | dest | len) & 1))) {
		dev_err(chan2dev(chan), "%s: register or data misaligned\n",
			__func__);
		return NULL;
	}

	if (first) {
		if (list_empty(&first->child_list))
			prev = first;
		else
			prev = list_entry(first->child_list.prev,
				struct ftdmac020_desc, node);
	}

	ccr = FTDMAC020_CCR_ENABLE
	    | FTDMAC020_CCR_PRIO_0
	    | FTDMAC020_CCR_FIFOTH_1;

	lld_ctrl = FTDMAC020_LLD_CTRL_FIFOTH_1;

	switch (maxburst) {
	case 1:
		ccr |= FTDMAC020_CCR_BURST_1;
		break;
	case 4:
		ccr |= FTDMAC020_CCR_BURST_4;
		break;
	case 8:
		ccr |= FTDMAC020_CCR_BURST_8;
		break;
	case 16:
		ccr |= FTDMAC020_CCR_BURST_16;
		break;
	case 32:
		ccr |= FTDMAC020_CCR_BURST_32;
		break;
	case 64:
		ccr |= FTDMAC020_CCR_BURST_64;
		break;
	case 128:
		ccr |= FTDMAC020_CCR_BURST_128;
		break;
	case 256:
		ccr |= FTDMAC020_CCR_BURST_256;
		break;
	default:
		dev_err(chan2dev(chan), "%s: incorrect burst size\n",
			__func__);
		BUG();
		break;
	}

	switch (src_shift) {
	case 2:
		ccr |= FTDMAC020_CCR_SRC_WIDTH_32;
		lld_ctrl |= FTDMAC020_LLD_CTRL_SRC_WIDTH_32;
		break;
	case 1:
		ccr |= FTDMAC020_CCR_SRC_WIDTH_16;
		lld_ctrl |= FTDMAC020_LLD_CTRL_SRC_WIDTH_16;
		break;
	case 0:
		ccr |= FTDMAC020_CCR_SRC_WIDTH_8;
		lld_ctrl |= FTDMAC020_LLD_CTRL_SRC_WIDTH_8;
		break;
	default:
		dev_err(chan2dev(chan), "%s: incorrect src data width\n",
			__func__);
		BUG();
		break;
	}

	switch (dst_shift) {
	case 2:
		ccr |= FTDMAC020_CCR_DST_WIDTH_32;
		lld_ctrl |= FTDMAC020_LLD_CTRL_DST_WIDTH_32;
		break;
	case 1:
		ccr |= FTDMAC020_CCR_DST_WIDTH_16;
		lld_ctrl |= FTDMAC020_LLD_CTRL_DST_WIDTH_16;
		break;
	case 0:
		ccr |= FTDMAC020_CCR_DST_WIDTH_8;
		lld_ctrl |= FTDMAC020_LLD_CTRL_DST_WIDTH_8;
		break;
	default:
		dev_err(chan2dev(chan), "%s: incorrect dst data width\n",
			__func__);
		BUG();
		break;
	}

	if (slave && slave->handshake >= 0)
		ccr |= FTDMAC020_CCR_HANDSHAKE;

	if (fixed_src) {
		ccr |= FTDMAC020_CCR_SRC_FIXED;
		lld_ctrl |= FTDMAC020_LLD_CTRL_SRC_FIXED;
	} else {
		ccr |= FTDMAC020_CCR_SRC_INC;
		lld_ctrl |= FTDMAC020_LLD_CTRL_SRC_INC;
	}

	if (fixed_dest) {
		ccr |= FTDMAC020_CCR_DST_FIXED;
		lld_ctrl |= FTDMAC020_LLD_CTRL_DST_FIXED;
	} else {
		ccr |= FTDMAC020_CCR_DST_INC;
		lld_ctrl |= FTDMAC020_LLD_CTRL_DST_INC;
	}

	for (offset = 0; offset < len; offset += cycle << src_shift) {
		struct ftdmac020_desc *desc;

		cycle = min_t(size_t, (len - offset) >> src_shift,
			      ftdmac020->max_cycle_per_block);

		desc = ftdmac020_desc_get(ftchan);
		if (!desc)
			goto err;

		if (fixed_src) {
			desc->src = desc->lld.src = src;
		} else {
			desc->src = desc->lld.src = src + offset;
		}

		if (fixed_dest) {
			desc->dst = desc->lld.dst = dest;
		} else {
			desc->dst = desc->lld.dst = dest + offset;
		}

		desc->next	= 0;
		desc->cycle	= cycle & ftdmac020->cycle_mask;
		desc->ccr	= ccr;
		desc->cfg	= 0;
		desc->len	= cycle << src_shift;

		desc->lld.next	= 0;

		if (has_large_transfer_cycle(ftdmac020)) {
			desc->lld.cycle	= cycle & ftdmac020->cycle_mask;
			desc->lld.ctrl	= lld_ctrl;
		} else
			desc->lld.ctrl	= lld_ctrl |
					  (cycle & ftdmac020->cycle_mask);

		if (!first) {
			first = desc;
		} else {
			/*
			 * Mask terminal count interrupt for this descriptor.
			 * What an inconvenient stupid design.
			 */
			prev->ccr	|= FTDMAC020_CCR_MASK_TC;
			prev->lld.ctrl	|= FTDMAC020_LLD_CTRL_MASK_TC;

			/* hardware link list pointer */
			prev->next	= FTDMAC020_LLP_ADDR(desc->txd.phys);
			prev->lld.next	= desc->txd.phys;

			/* insert the link descriptor to the transfer chain */
			list_add_tail(&desc->node, &first->child_list);
		}

		prev = desc;
	}

	return first;
err:
	if (first)
		ftdmac020_remove_chain(first);
	return NULL;
}

static void ftdmac020_start_chain(struct ftdmac020_desc *desc)
{
	struct ftdmac020_chan *ftchan = desc->ftchan;
	struct dma_chan *chan = &ftchan->common;
	void __iomem *base = ftchan->ftdmac020->base;
	int chan_id = ftchan->common.chan_id;

	dev_dbg(chan2dev(chan), "%s(%p)\n", __func__, desc);

	/*
	 * The first transfer block is not described by hardware lld.
	 * Instead, we should fill some hardware registers.
	 * What a stupid weird design.
	 */
	dev_dbg(chan2dev(chan), "\t[SRC %d] = %x\n", chan_id, desc->src);
	iowrite32(desc->src, base + FTDMAC020_OFFSET_SRC_CH(chan_id));
	dev_dbg(chan2dev(chan), "\t[DST %d] = %x\n", chan_id, desc->dst);
	iowrite32(desc->dst, base + FTDMAC020_OFFSET_DST_CH(chan_id));
	dev_dbg(chan2dev(chan), "\t[LLP %d] = %x\n", chan_id, desc->next);
	iowrite32(desc->next, base + FTDMAC020_OFFSET_LLP_CH(chan_id));
	dev_dbg(chan2dev(chan), "\t[CYC %d] = %x\n", chan_id, desc->cycle);
	iowrite32(desc->cycle, base + FTDMAC020_OFFSET_CYC_CH(chan_id));

	/* go */
	dev_dbg(chan2dev(chan), "\t[CFG %d] = %x\n", chan_id, desc->cfg);
	iowrite32(desc->cfg, base + FTDMAC020_OFFSET_CFG_CH(chan_id));
	dev_dbg(chan2dev(chan), "\t[CCR %d] = %x\n", chan_id, desc->ccr);
	iowrite32(desc->ccr, base + FTDMAC020_OFFSET_CCR_CH(chan_id));
}

static void ftdmac020_start_new_chain(struct ftdmac020_chan *ftchan)
{
	struct dma_chan *chan = &ftchan->common;
	struct ftdmac020_desc *desc;

	dev_dbg(chan2dev(chan), "%s\n", __func__);
	if (list_empty(&ftchan->active_list))
		return;

	desc = list_first_entry(&ftchan->active_list, struct ftdmac020_desc, node);
	ftdmac020_start_chain(desc);
}

static void ftdmac020_finish_chain(struct ftdmac020_desc *desc)
{
	struct ftdmac020_chan *ftchan = desc->ftchan;
	struct dma_chan *chan = &ftchan->common;
	unsigned long flags;

	dev_dbg(chan2dev(chan), "%s(%p)\n", __func__, desc);
	spin_lock_irqsave(&ftchan->lock, flags);
	dma_cookie_complete(&desc->txd);
	spin_unlock_irqrestore(&ftchan->lock, flags);

	if (desc->txd.callback)
		desc->txd.callback(desc->txd.callback_param);

	ftdmac020_remove_chain(desc);
}

/******************************************************************************
 * filter function for dma_request_channel()
 *****************************************************************************/
bool ftdmac020_chan_filter(struct dma_chan *chan, void *data)
{
	const char *drv_name = dev_driver_string(chan->device->dev);
	struct ftdmac020_dma_slave *slave = data;
	struct ftdmac020_chan *ftchan;
	struct ftdmac020 *ftdmac020;

	ftchan = container_of(chan, struct ftdmac020_chan, common);
	ftdmac020 = ftchan->ftdmac020;

	if (strncmp(DRV_NAME, drv_name, sizeof(DRV_NAME)))
		return false;

	if (slave->id >= 0 && slave->id != ftdmac020->id)
		return false;

	if ((slave->channels & (1 << chan->chan_id)) == 0)
		return false;

	chan->private = slave;
	return true;
}
EXPORT_SYMBOL_GPL(ftdmac020_chan_filter);

/******************************************************************************
 * tasklet - called after we finished one chain
 *****************************************************************************/
static void ftdmac020_tasklet(unsigned long data)
{
	struct ftdmac020_chan *ftchan = (struct ftdmac020_chan *)data;
	struct dma_chan *chan = &ftchan->common;
	struct ftdmac020_desc *desc;
	unsigned long flags;
	int happened;

	dev_dbg(chan2dev(chan), "%s\n", __func__);

	if (ftchan->cyclic) {
		spin_lock_irqsave(&ftchan->lock, flags);
		happened = ftchan->cyclic_happened;
		ftchan->cyclic_happened = 0;
		spin_unlock_irqrestore(&ftchan->lock, flags);

		while (happened) {
			if (ftchan->cyclic_callback)
				ftchan->cyclic_callback(ftchan->cyclic_callback_param);
			happened--;
		}
	} else {
		spin_lock_irqsave(&ftchan->lock, flags);

		/* It's possible that dma_terminate_all() is called before we get
		 * to run. In this case, the active list has become empty and there
		 * is nothing to do here.
		 */
		if (list_empty(&ftchan->active_list)) {
			dev_dbg(chan2dev(chan), "%s active_list empty\n", __func__);
			spin_unlock_irqrestore(&ftchan->lock, flags);
			return;
		}

		/* remove already finished descriptor */
		desc = list_first_entry(&ftchan->active_list, struct ftdmac020_desc,
					node);
		list_del(&desc->node);

		/* check if there were another transfer to do */
		ftdmac020_start_new_chain(ftchan);

		spin_unlock_irqrestore(&ftchan->lock, flags);
		ftdmac020_finish_chain(desc);
	}
}

/******************************************************************************
 * interrupt handler
 *****************************************************************************/
static unsigned int ftdmac020_handle_tc_interrupt(struct ftdmac020 *ftdmac020)
{
	unsigned int status;
	int i;

	status = ioread32(ftdmac020->base + FTDMAC020_OFFSET_TCISR);
	if (!status)
		goto out;

	/* clear status */
	iowrite32(status, ftdmac020->base + FTDMAC020_OFFSET_TCICR);

	for (i = 0; i < ftdmac020->channel_nr; i++) {
		struct ftdmac020_chan *ftchan = &ftdmac020->channel[i];
		struct dma_chan *chan = &ftchan->common;

		if (status & (1 << i)) {
			dev_dbg(chan2dev(chan), "terminal count\n");
			if (ftchan->cyclic) {
				struct ftdmac020_desc *desc;

				spin_lock(&ftchan->lock);
				if (!list_empty(&ftchan->active_list)) {
					desc = list_first_entry(&ftchan->active_list,
							struct ftdmac020_desc, node);
					list_move_tail(&desc->node, &ftchan->active_list);
					ftdmac020_start_new_chain(ftchan);
					ftchan->cyclic_happened++;
				}
				spin_unlock(&ftchan->lock);
			}
			tasklet_schedule(&ftchan->tasklet);
		}
	}
out:
	return status;
}

static unsigned int ftdmac020_handle_ea_interrupt(struct ftdmac020 *ftdmac020)
{
	unsigned int status;
	int i;

	status = ioread32(ftdmac020->base + FTDMAC020_OFFSET_EAISR);
	if (!status)
		goto out;

	/* clear status */
	iowrite32(status, ftdmac020->base + FTDMAC020_OFFSET_EAICR);

	for (i = 0; i < ftdmac020->channel_nr; i++) {
		struct ftdmac020_chan *ftchan = &ftdmac020->channel[i];
		struct dma_chan *chan = &ftchan->common;

		if (status & FTDMAC020_EA_ERR_CH(i))
			dev_info(chan2dev(chan), "error happened\n");

		if (status & FTDMAC020_EA_ABT_CH(i))
			dev_info(chan2dev(chan), "transfer aborted\n");
	}
out:
	return status;
}

static irqreturn_t ftdmac020_tc_interrupt(int irq, void *dev_id)
{
	struct ftdmac020 *ftdmac020 = dev_id;
	int tc, ea = 0;

	tc = !!ftdmac020_handle_tc_interrupt(ftdmac020);

	/*
	 * If there is no individual ea irq, we have to handle
	 * ea interrupts here as well.
	 */
	if (!has_individ_ea_irq(ftdmac020))
		ea = !!ftdmac020_handle_ea_interrupt(ftdmac020);

	return (tc || ea) ? IRQ_HANDLED : IRQ_NONE;
}

static irqreturn_t ftdmac020_ea_interrupt(int irq, void *dev_id)
{
	struct ftdmac020 *ftdmac020 = dev_id;
	return ftdmac020_handle_ea_interrupt(ftdmac020) ? IRQ_HANDLED : IRQ_NONE;
}
/******************************************************************************
 * struct dma_async_tx_descriptor function
 *****************************************************************************/

/**
 * ftdmac020_tx_submit - set the prepared descriptor(s) to be executed by the engine
 * @txd: async transaction descriptor
 */
static dma_cookie_t ftdmac020_tx_submit(struct dma_async_tx_descriptor *txd)
{
	struct ftdmac020_desc *desc;
	struct ftdmac020_desc *tmp, *d;
	struct ftdmac020_chan *ftchan;
	struct dma_chan *chan;
	dma_cookie_t cookie;
	unsigned long flags;
	bool busy;

	desc = container_of(txd, struct ftdmac020_desc, txd);
	ftchan = desc->ftchan;
	chan = &ftchan->common;

	dev_dbg(chan2dev(chan), "%s: submit desc %p\n", __func__, desc);
	/* we support simple situation only */
	BUG_ON(!async_tx_test_ack(txd) && !ftchan->cyclic);

	spin_lock_irqsave(&ftchan->lock, flags);

	cookie = dma_cookie_assign(txd);

	if (list_empty(&ftchan->active_list))
		busy = false;
	else
		busy = true;

	list_add_tail(&desc->node, &ftchan->active_list);

	if (ftchan->cyclic) {
		ftchan->cyclic_callback = desc->txd.callback;
		ftchan->cyclic_callback_param = desc->txd.callback_param;

		list_for_each_entry_safe(d, tmp, &desc->cyclic_list, node)
			list_move_tail(&d->node, &ftchan->active_list);
	}

	/* start ASAP */
	if (!busy)
		ftdmac020_start_chain(desc);

	spin_unlock_irqrestore(&ftchan->lock, flags);

	return cookie;
}

/******************************************************************************
 * struct dma_device functions
 *****************************************************************************/

/**
 * ftdmac020_alloc_chan_resources - allocate resources for DMA channel
 * @chan: DMA channel
 */
static int ftdmac020_alloc_chan_resources(struct dma_chan *chan)
{
	struct ftdmac020_chan *ftchan;
	unsigned long flags;
	LIST_HEAD(tmp_list);
	int i;

	ftchan = container_of(chan, struct ftdmac020_chan, common);

	/* have we already been set up?
	 * reconfigure channel but no need to reallocate descriptors */
	if (!list_empty(&ftchan->free_list))
		return ftchan->descs_allocated;

	/* Allocate initial pool of descriptors */
	for (i = 0; i < init_nr_desc_per_channel; i++) {
		struct ftdmac020_desc *desc;

		desc = ftdmac020_alloc_desc(ftchan, GFP_KERNEL);
		if (!desc) {
			dev_err(chan2dev(chan),
				"Only %d initial descriptors\n", i);
			break;
		}
		list_add_tail(&desc->node, &tmp_list);
	}

	spin_lock_irqsave(&ftchan->lock, flags);
	ftchan->descs_allocated = i;
	list_splice(&tmp_list, &ftchan->free_list);
	dma_cookie_init(chan);
	spin_unlock_irqrestore(&ftchan->lock, flags);

	dev_dbg(chan2dev(chan), "%s: allocated %d descriptors\n",
		__func__, ftchan->descs_allocated);

	return ftchan->descs_allocated;
}

/**
 * ftdmac020_free_chan_resources - free all channel resources
 * @chan: DMA channel
 */
static void ftdmac020_free_chan_resources(struct dma_chan *chan)
{
	struct ftdmac020_chan *ftchan;
	struct ftdmac020_desc *desc;
	struct ftdmac020_desc *tmp;
	struct ftdmac020 *ftdmac020;
	unsigned long flags;

	dev_dbg(chan2dev(chan), "%s\n", __func__);
	ftchan = container_of(chan, struct ftdmac020_chan, common);
	ftdmac020 = ftchan->ftdmac020;

	/* channel must be idle */
	BUG_ON(!list_empty(&ftchan->active_list));
	BUG_ON(ftdmac020_chan_is_enabled(ftchan));

	spin_lock_irqsave(&ftchan->lock, flags);
	list_for_each_entry_safe(desc, tmp, &ftchan->free_list, node) {
		dev_dbg(chan2dev(chan), "  freeing descriptor %p\n", desc);
		list_del(&desc->node);
		/* free link descriptor */
		ftdmac020_free_desc(desc);
	}

	ftchan->descs_allocated = 0;
	ftchan->cyclic_happened = 0;
	ftchan->cyclic_callback = NULL;
	ftchan->cyclic_callback_param = NULL;
	spin_unlock_irqrestore(&ftchan->lock, flags);
}

/**
 * ftdmac020_prep_dma_memcpy - prepare a memcpy operation
 * @chan: the channel to prepare operation on
 * @dest: operation virtual destination address
 * @src: operation virtual source address
 * @len: operation length
 * @flags: tx descriptor status flags
 */
static struct dma_async_tx_descriptor *
ftdmac020_prep_dma_memcpy(struct dma_chan *chan, dma_addr_t dest,
		dma_addr_t src, size_t len, unsigned long flags)
{
	struct ftdmac020_chan *ftchan;
	struct ftdmac020_desc *desc;
	unsigned int shift;

	dev_dbg(chan2dev(chan), "%s(src %x, dest %x, len %x)\n",
		__func__, src, dest, len);
	ftchan = container_of(chan, struct ftdmac020_chan, common);
	ftchan->cyclic = false;

	if (unlikely(!len)) {
		dev_info(chan2dev(chan), "%s: length is zero!\n", __func__);
		return NULL;
	}

	/*
	 * We can be a lot more clever here, but this should take care
	 * of the most common optimization.
	 */
	if (!((src | dest | len) & 3)) {
		shift = 2;
	} else if (!((src | dest | len) & 1)) {
		shift = 1;
	} else {
		shift = 0;
	}

	desc = ftdmac020_create_chain(ftchan, NULL, src, dest, len,
		shift, shift, 1, 0, 0);
	if (!desc)
		goto err;

	desc->txd.flags = flags;

	return &desc->txd;

err:
	return NULL;
}

/**
 * ftdmac020_prep_slave_sg - prepare descriptors for a DMA_SLAVE transaction
 * @chan: DMA channel
 * @sgl: scatterlist to transfer to/from
 * @sg_len: number of entries in @scatterlist
 * @direction: DMA direction
 * @flags: tx descriptor status flags
 * @context: transaction context (ignored)
 */
static struct dma_async_tx_descriptor *
ftdmac020_prep_slave_sg(struct dma_chan *chan, struct scatterlist *sgl,
		unsigned int sg_len, enum dma_transfer_direction direction,
		unsigned long flags, void *context)
{
	struct ftdmac020 *ftdmac020;
	struct ftdmac020_dma_slave *slave = chan->private;
	struct ftdmac020_chan *ftchan;
	struct ftdmac020_desc *desc = NULL;
	struct scatterlist *sg;
	unsigned int src_shift, dst_shift;
	unsigned int i;

	dev_dbg(chan2dev(chan), "%s\n", __func__);
	ftchan = container_of(chan, struct ftdmac020_chan, common);
	ftchan->cyclic = false;

	ftdmac020 = ftchan->ftdmac020;

	if (unlikely(!slave)) {
		dev_err(chan2dev(chan), "%s: no slave data\n", __func__);
		return NULL;
	}

	if (unlikely(!sg_len)) {
		dev_err(chan2dev(chan), "%s: scatter list length is 0\n",
			__func__);
		return NULL;
	}

	if (unlikely(slave->common.src_maxburst * slave->common.src_addr_width <
		     slave->common.dst_addr_width)) {
		dev_err(chan2dev(chan), "%s: src maxburst * src width must equal or large than dst width\n",
			__func__);
		return NULL;
	}

	switch (slave->common.src_addr_width) {
	case DMA_SLAVE_BUSWIDTH_1_BYTE:
		src_shift = 0;
		break;
	case DMA_SLAVE_BUSWIDTH_2_BYTES:
		src_shift = 1;
		break;
	case DMA_SLAVE_BUSWIDTH_4_BYTES:
		src_shift = 2;
		break;
	default:
		dev_err(chan2dev(chan), "%s: incorrect src data width\n",
			__func__);
		BUG();
	}

	switch (slave->common.dst_addr_width) {
	case DMA_SLAVE_BUSWIDTH_1_BYTE:
		dst_shift = 0;
		break;
	case DMA_SLAVE_BUSWIDTH_2_BYTES:
		dst_shift = 1;
		break;
	case DMA_SLAVE_BUSWIDTH_4_BYTES:
		dst_shift = 2;
		break;
	default:
		dev_err(chan2dev(chan), "%s: incorrect dst data width\n",
			__func__);
		BUG();
	}

	switch (direction) {
	case DMA_TO_DEVICE:
		for_each_sg(sgl, sg, sg_len, i) {
			struct ftdmac020_desc *tmp;
			unsigned int len;
			dma_addr_t mem;

			mem = sg_phys(sg);
			len = sg_dma_len(sg);

			tmp = ftdmac020_create_chain(ftchan, desc,
				mem, slave->common.dst_addr, len,
				src_shift, dst_shift, slave->common.src_maxburst, 0, 1);
			if (!tmp)
				goto err;

			if (!desc)
				desc = tmp;
		}

		if (has_handshake_select(ftdmac020) && slave->handshake >= 0)
			desc->cfg = FTDMAC020_CFG_DST_HANDSHAKE_EN
				| FTDMAC020_CFG_DST_HANDSHAKE(slave->handshake);
		break;
	case DMA_FROM_DEVICE:
		for_each_sg(sgl, sg, sg_len, i) {
			struct ftdmac020_desc *tmp;
			unsigned int len;
			dma_addr_t mem;

			mem = sg_phys(sg);
			len = sg_dma_len(sg);

			tmp = ftdmac020_create_chain(ftchan, desc,
				slave->common.src_addr, mem, len,
				src_shift, dst_shift, slave->common.src_maxburst, 1, 0);
			if (!tmp)
				goto err;

			if (!desc)
				desc = tmp;
		}

		if (has_handshake_select(ftdmac020) && slave->handshake >= 0)
			desc->cfg = FTDMAC020_CFG_SRC_HANDSHAKE_EN
				| FTDMAC020_CFG_SRC_HANDSHAKE(slave->handshake);
		break;
	default:
		dev_err(chan2dev(chan), "%s: incorrect direction\n",
			__func__);
		goto err;
	}

	desc->txd.flags = flags;

	return &desc->txd;

err:
	return NULL;
}

/**
 * ftdmac020_prep_dma_cyclic - prepare descriptors for a cyclic DMA transaction
 * @chan: DMA channel
 * @mem: DMA mapped address of the buffer
 * @buf_len: length of the buffer (in bytes)
 * @period_len: length of a single period
 * @direction: DMA direction
 * @flags: tx descriptor status flags
 */
static struct dma_async_tx_descriptor *
ftdmac020_prep_dma_cyclic(struct dma_chan *chan, dma_addr_t mem,
			  size_t buf_len, size_t period_len,
			  enum dma_transfer_direction direction,
			  unsigned long flags)
{
	struct ftdmac020 *ftdmac020;
	struct ftdmac020_dma_slave *slave = chan->private;
	struct ftdmac020_chan *ftchan;
	struct ftdmac020_desc *desc;
	struct ftdmac020_desc *first = NULL;
	unsigned int src_shift, dst_shift;
	size_t offset;

	dev_dbg(chan2dev(chan), "%s\n", __func__);
	ftchan = container_of(chan, struct ftdmac020_chan, common);
	ftchan->cyclic = true;

	ftdmac020 = ftchan->ftdmac020;

	if (unlikely(!slave)) {
		dev_err(chan2dev(chan), "%s: no slave data\n", __func__);
		return NULL;
	}

	if (unlikely(slave->common.src_maxburst * slave->common.src_addr_width <
		     slave->common.dst_addr_width)) {
		dev_err(chan2dev(chan), "%s: src maxburst * src width must equal or large than dst width\n",
			__func__);
		return NULL;
	}

	switch (slave->common.src_addr_width) {
	case DMA_SLAVE_BUSWIDTH_1_BYTE:
		src_shift = 0;
		break;
	case DMA_SLAVE_BUSWIDTH_2_BYTES:
		src_shift = 1;
		break;
	case DMA_SLAVE_BUSWIDTH_4_BYTES:
		src_shift = 2;
		break;
	default:
		dev_err(chan2dev(chan), "%s: incorrect src data width\n",
			__func__);
		BUG();
	}

	switch (slave->common.dst_addr_width) {
	case DMA_SLAVE_BUSWIDTH_1_BYTE:
		dst_shift = 0;
		break;
	case DMA_SLAVE_BUSWIDTH_2_BYTES:
		dst_shift = 1;
		break;
	case DMA_SLAVE_BUSWIDTH_4_BYTES:
		dst_shift = 2;
		break;
	default:
		dev_err(chan2dev(chan), "%s: incorrect dst data width\n",
			__func__);
		BUG();
	}

	switch (direction) {
	case DMA_MEM_TO_DEV:
		for (offset = 0; offset < buf_len; offset += period_len) {
			desc = ftdmac020_create_chain(ftchan, NULL, mem + offset,
						      slave->common.dst_addr, period_len,
						      src_shift, dst_shift,
						      slave->common.src_maxburst, 0, 1);
			if (!desc)
				goto err;

			if (has_handshake_select(ftdmac020) && slave->handshake >= 0)
				desc->cfg = FTDMAC020_CFG_DST_HANDSHAKE_EN |
					    FTDMAC020_CFG_DST_HANDSHAKE(slave->handshake);

			if (!first)
				first = desc;
			else
				list_add_tail(&desc->node, &first->cyclic_list);
		}
		break;

	case DMA_DEV_TO_MEM:
		for (offset = 0; offset < buf_len; offset += period_len) {
			desc = ftdmac020_create_chain(ftchan, NULL, slave->common.dst_addr,
						      mem + offset, period_len,
						      src_shift, dst_shift,
						      slave->common.src_maxburst, 1, 0);
			if (!desc)
				goto err;

			if (has_handshake_select(ftdmac020) && slave->handshake >= 0)
				desc->cfg = FTDMAC020_CFG_SRC_HANDSHAKE_EN |
					    FTDMAC020_CFG_SRC_HANDSHAKE(slave->handshake);

			if (!first)
				first = desc;
			else
				list_add_tail(&desc->node, &first->cyclic_list);
		}
		break;

	default:
		dev_err(chan2dev(chan), "%s: incorrect direction\n",
			__func__);
		goto err;
	}

	return &first->txd;

err:
	if (first)
		ftdmac020_remove_chain_cyclic(first);

	return NULL;
}
#if 0
/**
 * ftdmac020_terminate_all - terminate all transactions
 * @ftchan: channel to be terminated
 *
 * The DMA channel will be disabled and all activity for the channel
 * will be dropped. No callback functions will be called for any
 * incomplete transfers.
 */
static void ftdmac020_terminate_all(struct ftdmac020_chan *ftchan)
{
	struct dma_chan *chan = &ftchan->common;
	struct ftdmac020_desc *desc;
	struct ftdmac020_desc *tmp;
	unsigned long flags;
	LIST_HEAD(list);

	dev_dbg(chan2dev(chan), "%s\n", __func__);

	spin_lock_irqsave(&ftchan->lock, flags);
	ftdmac020_stop_channel(ftchan);
	list_splice_init(&ftchan->active_list, &list);
	spin_unlock_irqrestore(&ftchan->lock, flags);

	list_for_each_entry_safe(desc, tmp, &list, node) {
		list_del(&desc->node);
		ftdmac020_remove_chain(desc);
	}
}

static int ftdmac020_control(struct dma_chan *chan, enum dma_ctrl_cmd cmd,
		unsigned long arg)
{
	struct ftdmac020_chan *ftchan;


	dev_dbg(chan2dev(chan), "%s\n", __func__);
	ftchan = container_of(chan, struct ftdmac020_chan, common);

	/* Only supports DMA_TERMINATE_ALL */
	if (cmd != DMA_TERMINATE_ALL)
		return -ENXIO;

	ftdmac020_terminate_all(ftchan);
	return 0;
}
#endif
/**
 * ftdmac020_tx_status - poll for transaction completion
 * @chan: DMA channel
 * @cookie: transaction identifier to check status of
 * @txstate: if not %NULL updated with transaction state
 *
 * If @txstate is passed in, upon return it reflect the driver
 * internal state and can be used with dma_async_is_complete() to check
 * the status of multiple cookies without re-checking hardware state.
 */
static enum dma_status
ftdmac020_tx_status(struct dma_chan *chan, dma_cookie_t cookie,
		struct dma_tx_state *txstate)
{
	dev_dbg(chan2dev(chan), "%s\n", __func__);

	return dma_cookie_status(chan, cookie, txstate);
}

/**
 * ftdmac020_issue_pending - try to finish work
 * @chan: target DMA channel
 */
static void ftdmac020_issue_pending(struct dma_chan *chan)
{
	/*
	 * We are posting descriptors to the hardware as soon as
	 * they are ready, so this function does nothing.
	 */
}

static unsigned int ftdmac020_revision(struct ftdmac020 *ftdmac020)
{
	return ioread32(ftdmac020->base + FTDMAC020_OFFSET_REVISION) & 0xffffff;
}

static void ftdmac020_setup(struct ftdmac020 *ftdmac020)
{
	if (ftdmac020_revision(ftdmac020) == FTDMAC020_REVISION(0x1, 0x4, 0x2)) {
		ftdmac020->channel_nr = 4;
		ftdmac020->max_cycle_bits = 12;
		ftdmac020->flags = 0;
	} else {
		ftdmac020->channel_nr = 8;
		ftdmac020->max_cycle_bits = 22;
		ftdmac020->flags = FEAT_INDIVID_EA_IRQ | FEAT_HANDSHAKE_SELECT;
	}

	ftdmac020->cycle_mask = (1 << ftdmac020->max_cycle_bits) - 1;
	ftdmac020->max_cycle_per_block = (1 << ftdmac020->max_cycle_bits) >> 1;
}

/******************************************************************************
 * struct platform_driver functions
 *****************************************************************************/
static int ftdmac020_probe(struct platform_device *pdev)
{
	struct resource *res;
	struct ftdmac020 *ftdmac020;
	struct dma_device *dma;
	int tc_irq;
	int ea_irq = -1;
	int i;
	int err;

	if (pdev == NULL)
		return -ENODEV;

	if ((res = platform_get_resource(pdev, IORESOURCE_MEM, 0)) == 0) {
		return -ENXIO;
	}

	if ((tc_irq = platform_get_irq(pdev, 0)) < 0) {
		return tc_irq;
	}

	ftdmac020 = kzalloc(sizeof(*ftdmac020), GFP_KERNEL);
	if (!ftdmac020) {
		return -ENOMEM;
	}


	dma = &ftdmac020->dma;

	INIT_LIST_HEAD(&dma->channels);
	dma->dev = &pdev->dev;

	platform_set_drvdata(pdev, ftdmac020);
	ftdmac020->id = pdev->id;

	/* map io memory */

	ftdmac020->res = request_mem_region(res->start, res->end - res->start + 1,
			dev_name(&pdev->dev));
	if (ftdmac020->res == NULL) {
		dev_err(&pdev->dev, "Could not reserve memory region\n");
		err = -ENOMEM;
		goto err_req_mem;
	}

	ftdmac020->base = ioremap(res->start, res->end - res->start + 1);
	if (ftdmac020->base == NULL) {
		dev_err(&pdev->dev, "Failed to ioremap ethernet registers\n");
		err = -EIO;
		goto err_ioremap;
	}

	ftdmac020_setup(ftdmac020);

	/* create a pool of consistent memory blocks for hardware descriptors */
	ftdmac020->dma_desc_pool = dma_pool_create("ftdmac020_desc_pool",
			&pdev->dev, sizeof(struct ftdmac020_desc),
			4 /* word alignment */, 0);
	if (!ftdmac020->dma_desc_pool) {
		dev_err(&pdev->dev, "No memory for descriptor pool\n");
		err = -ENOMEM;
		goto err_pool_create;
	}

	/* force dma off, just in case */
	ftdmac020_disable(ftdmac020);

	/* initialize channels */
	for (i = 0; i < ftdmac020->channel_nr; i++) {
		struct ftdmac020_chan *ftchan = &ftdmac020->channel[i];

		INIT_LIST_HEAD(&ftchan->active_list);
		INIT_LIST_HEAD(&ftchan->free_list);
		ftchan->common.device	= dma;

		spin_lock_init(&ftchan->lock);
		ftchan->ftdmac020		= ftdmac020;

		dma_cookie_init(&ftchan->common);

		tasklet_init(&ftchan->tasklet, ftdmac020_tasklet,
				(unsigned long)ftchan);
		list_add_tail(&ftchan->common.device_node, &dma->channels);
	}

	/* initialize dma_device */
	dma->device_alloc_chan_resources = ftdmac020_alloc_chan_resources;
	dma->device_free_chan_resources	= ftdmac020_free_chan_resources;
	dma->device_prep_dma_memcpy	= ftdmac020_prep_dma_memcpy;
	dma->device_prep_slave_sg	= ftdmac020_prep_slave_sg;
	dma->device_prep_dma_cyclic	= ftdmac020_prep_dma_cyclic;
	//dma->device_control		= ftdmac020_control;
	dma->device_tx_status		= ftdmac020_tx_status;
	dma->device_issue_pending	= ftdmac020_issue_pending;

	/* set DMA capability */
	dma_cap_set(DMA_MEMCPY, dma->cap_mask);
	dma_cap_set(DMA_SLAVE, dma->cap_mask);
	dma_cap_set(DMA_CYCLIC, dma->cap_mask);

	err = request_irq(tc_irq, ftdmac020_tc_interrupt, IRQF_SHARED, pdev->name,
		ftdmac020);
	if (err) {
		dev_err(&pdev->dev, "failed to request irq %d\n", tc_irq);
		goto err_tc_irq;
	}

	ftdmac020->tc_irq = tc_irq;

	if (has_individ_ea_irq(ftdmac020)) {
		if ((ea_irq = platform_get_irq(pdev, 1)) < 0) {
			err = ea_irq;
			goto err_ea_irq;
		}

		err = request_irq(ea_irq, ftdmac020_ea_interrupt, IRQF_SHARED, pdev->name,
				  ftdmac020);
		if (err) {
			dev_err(&pdev->dev, "failed to request irq %d\n", ea_irq);
			goto err_ea_irq;
		}

		ftdmac020->ea_irq = ea_irq;
	}

	err = dma_async_device_register(dma);
	if (err) {
		dev_err(&pdev->dev, "failed to register dma device\n");
		goto err_register;
	}

	ftdmac020_enable(ftdmac020);
	dev_info(&pdev->dev, "DMA engine driver: tc irq %d, mapped at %p\n",
		 tc_irq, ftdmac020->base);

	if (has_individ_ea_irq(ftdmac020) && ea_irq >= 0)
		dev_info(&pdev->dev, "ea irq %d\n", ea_irq);

	return 0;

err_register:
	if (has_individ_ea_irq(ftdmac020) && ea_irq >= 0)
		free_irq(ea_irq, ftdmac020);
err_ea_irq:
	free_irq(tc_irq, ftdmac020);
err_tc_irq:
	dma_pool_destroy(ftdmac020->dma_desc_pool);
err_pool_create:
	for (i = 0; i < ftdmac020->channel_nr; i++) {
		struct ftdmac020_chan *ftchan = &ftdmac020->channel[i];

		list_del(&ftchan->common.device_node);
		tasklet_kill(&ftchan->tasklet);
	}

	iounmap(ftdmac020->base);
err_ioremap:
	release_resource(ftdmac020->res);
err_req_mem:
	kfree(ftdmac020);

	return err;
}

static int ftdmac020_remove(struct platform_device *pdev)
{
	struct ftdmac020 *ftdmac020;
	int i;

	ftdmac020 = platform_get_drvdata(pdev);

	ftdmac020_disable(ftdmac020);
	dma_async_device_unregister(&ftdmac020->dma);

	free_irq(ftdmac020->tc_irq, ftdmac020);
	if (has_individ_ea_irq(ftdmac020))
		free_irq(ftdmac020->ea_irq, ftdmac020);

	dma_pool_destroy(ftdmac020->dma_desc_pool);

	for (i = 0; i < ftdmac020->channel_nr; i++) {
		struct ftdmac020_chan *ftchan = &ftdmac020->channel[i];

		tasklet_kill(&ftchan->tasklet);
		list_del(&ftchan->common.device_node);
	}

	iounmap(ftdmac020->base);
	release_resource(ftdmac020->res);

	kfree(ftdmac020);
	return 0;
}

static const struct of_device_id ftdmac020_dt_ids[] = {
	{ .compatible = "faraday,ftdmac020", },
	{},
};

static struct platform_driver ftdmac020_driver = {
	.probe		= ftdmac020_probe,
	.remove		= ftdmac020_remove,
	.driver		= {
		.name	= DRV_NAME,
		.owner	= THIS_MODULE,
		.of_match_table = ftdmac020_dt_ids,
	},
};

/******************************************************************************
 * initialization / finalization
 *****************************************************************************/
module_platform_driver(ftdmac020_driver)

MODULE_AUTHOR("Po-Yu Chuang <ratbert@faraday-tech.com>");
MODULE_DESCRIPTION("FTDMAC020 DMA engine driver");
MODULE_LICENSE("GPL");
