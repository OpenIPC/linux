#include "include/nt72_nand.h"

static irqreturn_t nt72_nand_isr(int irq, void *devid)
{
#ifdef USE_INTERRUPT
	struct nt72_nand_info *info = (struct nt72_nand_info *)devid;

	nfc_write32(REG_NFC_INTCTR, 0);
	nt72_nand_comp(&info->nfc_completion);
#endif
	return IRQ_HANDLED;
}

#ifdef USE_ECC_INV_TABLE
void __init nt72_nand_inv_table_add(struct nt72_nand_info *info,
				    const char *name, u32 start_addr,
				    u32 size)
{
	int b;
	int block_size = info->nand_params.nr_page_per_block *
			 info->nand_params.page_size;
	int start_block = start_addr / block_size;
	int end_block = start_addr + size;

	if (strstr(name, "fs") || strstr(name, "ap") ||
	    strstr(name, "pridat") || strstr(name, "_inv")) {
		end_block /= block_size;
		for (b = start_block; b < end_block; b++)
			g_nt72_nand_inv_map.block[b].val = 1;
	}
}
#endif /* USE_ECC_INV_TABLE */

#ifdef USE_ECC_INV_TABLE
void __init nt72_nand_init_inv_table(struct nt72_nand_info *info,
				     struct npt_table *npt)
{
	int i;

	memset(&g_nt72_nand_inv_map, 0, sizeof(g_nt72_nand_inv_map));
	for (i = 0; i < NPT_MAX_NR_PART; i++) {
		if (!strcmp(npt->parts[i].name, ""))
			break;
		nt72_nand_inv_table_add(info, npt->parts[i].name,
					npt->parts[i].offset,
					npt->parts[i].size);
	}
}
#endif /* USE_ECC_INV_TABLE */

#ifdef HAS_NPT
struct npt_table *__init nt72_nand_part_npt_load(struct nt72_nand_info *info)
{
	struct nt72_nand_params *p = &info->nand_params;

	int i;
	int page;
	u32 crc;
	struct npt_table *npt;

	npt = devm_kzalloc(info->dev, sizeof(*npt), GFP_KERNEL);
	if (!npt) {
		nfc_err(info->dev, "no memory available for npt\n");
		goto has_errors;
	}

	for (i = 0; i < NPT_RESERVED_BLOCKS; i++) {
		page = (NPT_BASE_BLOCK + i) * p->nr_page_per_block;

		nt72_nand_nfc_read_page(info, 0, page, 1, 0, 0);
		if (info->retcode != ERR_NONE) {
			nfc_err(info->dev, "npt may be corrupted\n");
			goto has_errors;
		}
		if (info->oob[0] != 0xFF) {
			if ((i + 1) == NPT_RESERVED_BLOCKS) {
				nfc_err(info->dev, "no good blocks for npt\n");
				goto has_errors;
			} else {
				/* skip bad block */
				continue;
			}
		}
		/* NPT block found */
		memcpy(npt, info->data, sizeof(*npt));
		break;
	}

	crc = crc32(0, npt->parts, sizeof(npt->parts));
	crc = crc32(crc, npt->vols, sizeof(npt->vols));
	if (crc != npt->crc) {
		nfc_err(info->dev, "npt crc error: 0x%08X, expect 0x%08X\n",
			crc, npt->crc);
		goto has_errors;
	}

	nfc_infop(info->dev, "npt inited from page %d\n", page);
	return npt;
has_errors:
	return NULL;
}
#endif

#ifdef HAS_NPT
int __init nt72_nand_part_npt(struct nt72_nand_info *info,
			      struct npt_table *npt)
{
	int i;

	for (i = 0; i < NPT_MAX_NR_PART; i++) {
		if (!strcmp(npt->parts[i].name, ""))
			break;
		mtd_add_partition(info->mtd, npt->parts[i].name,
				  npt->parts[i].offset, npt->parts[i].size);
	}

	return 0;
}
#endif

void __init nt72_nand_print_mtd(struct nt72_nand_info *info)
{
	nfc_infop(info->dev, "mtd: bitflip_threshold=%d\n",
		  info->mtd->bitflip_threshold);
}

int __init nt72_nand_probe(struct platform_device *pdev)
{
	struct nt72_nand_info *info;
	struct nt72_nand_params *p;
	struct mtd_info *mtd;
	struct device *dev;
	int ret = 0;
	int irq = 0;
	struct nt72_nand_spec *nand_spec = NULL;
#ifdef USE_DT
	struct resource *resource = NULL;
	const struct of_device_id *match;
#endif
#ifdef HAS_NPT
	struct npt_table *npt = NULL;
#endif

#ifdef CONFIG_NVT_PRINTK
	nvt_printk_register(&pdev->dev);
#endif

	/* init nand_info */
	info = devm_kzalloc(&pdev->dev, sizeof(*info), GFP_KERNEL);
	if (!info)
		return -ENOMEM;
	info->mtd = &info->chip.mtd;
	info->pdev = pdev;
	info->dev = &pdev->dev;
	g_info = info;

	/*
	 * init mtd_info:
	 * mtd->priv should point to nand_chip, which is also the first item of
	 * nand_info, so we can use priv to access both of them.
	 * */
	mtd = info->mtd;
	mtd->priv = &info->chip;
	mtd->owner = THIS_MODULE;

	/* local pointers */
	dev = &pdev->dev;
	p = &info->nand_params;

	platform_set_drvdata(pdev, info);

#ifdef USE_DT
	match = of_match_device(g_match_table, dev);
	if (!match)
		return -ENODEV;

	ret = nt72_nand_ioremap_peripherals(info);
	if (ret)
		return -ENODEV;

	nt72_nand_init_io(info);
	nt72_nand_switch_io(info);

	if (info->io_param.type == ARM_CI_IO)
		resource = platform_get_resource(pdev, IORESOURCE_MEM, 1);
	else
		resource = platform_get_resource(pdev, IORESOURCE_MEM, 0);

	if (resource == NULL) {
		nfc_err(info->dev, "no IO memory resource defined\n");
		return -ENODEV;
	}

	resource = devm_request_mem_region(info->dev, resource->start,
					   resource_size(resource), pdev->name);
	if (resource == NULL) {
		nfc_err(info->dev, "failed to request memory resource\n");
		return -ENOMEM;
	}

	ret = nt72_nand_ioremap(info, resource);
	if (ret)
		return -ENODEV;
#endif

#ifdef HAS_TPS
	/* setup TPS for REE */
	ret = nvt_nand_tps_init(info, TPS_MST_REE);
	if (ret) {
		nfc_err(info->dev, "fail to init tps\n");
	}
#endif
	
	if (nvt_nand_tps_get_enable()) {
#if !defined(HAS_TPS)
		nfc_err(info->dev, "TPS enabled without NFC support\n");
#endif
	}

	/* for Linux device driver */
	irq = platform_get_irq(pdev, 0);
	if (irq < 0) {
		nfc_err(info->dev, "no IRQ resource defined\n");
		return -ENODEV;
	}

	ret = devm_request_irq(info->dev, irq, nt72_nand_isr, 0, pdev->name,
			       info);
	if (ret) {
		nfc_err(info->dev, "fail to request IRQ\n");
		return -ENODEV;
	}

	/* Start getting up our NFC */
	nt72_nand_cmd_hist_init();
	nt72_nand_bus_sniffer_init();

	ret = nt72_nand_detect_flash(info, &nand_spec);
	if (ret) {
		nfc_err(info->dev, "fail to detect flash\n");
		return -ENODEV;
	}

	nt72_nand_print_params(info);
	nt72_nand_print_params_verbose(info);
	nt72_nand_init_nand_chip(info);

	info->data = dmam_alloc_coherent(dev, p->page_size + p->oob_size,
					 &info->dma_data, GFP_KERNEL);
	if (dma_mapping_error(info->dev, info->dma_data)) {
		nfc_err(info->dev, "fail to request dma buffer\n");
		return -ENOMEM;
	}
	check_cache_alignment(info, "d_data", (unsigned char *)info->dma_data);
	info->oob = info->data + p->page_size;
	info->dma_oob = info->dma_data + p->page_size;

#ifdef MTD_COPY_FREE
	/* This is the default driver DMA buffer */
	info->dma_data_kernel = info->dma_data;
	info->data_kernel = info->data;

	/* Initialize the bounce buffer for MTD for unaligned or non-direct
	 * access. The structure is:
	 * | ecccalc (oob) | ecccode (oob) | databuf (data + oob) |
	 */
	info->_data_mtd_ua =
		dmam_alloc_coherent(dev, p->page_size + p->oob_size * 3,
				    &info->_dma_data_mtd_ua, GFP_KERNEL);
	if (dma_mapping_error(info->dev, info->_dma_data_mtd_ua)) {
		nfc_err(info->dev, "fail to request mtd dma bounce buffer\n");
		return -ENOMEM;
	}

	/* Configure the MTD bounce buffer */
	info->chip.buffers = devm_kmalloc(info->dev,
					  sizeof(struct nand_buffers),
					  GFP_KERNEL);
	info->chip.buffers->ecccalc = info->_data_mtd_ua;
	info->chip.buffers->ecccalc = info->_data_mtd_ua + p->oob_size;
	info->chip.buffers->databuf = info->_data_mtd_ua + p->oob_size * 2;
	/* Set bounce buffer so we don't get kmap'ed, vmalloc'ed highmem buffers
	 * being passed from upper layers
	 */
	info->chip.options |= (NAND_OWN_BUFFERS | NAND_USE_BOUNCE_BUFFER);

	/* Extract the databuf from the MTD bounce buffer */
	info->data_mtd_ua = info->_data_mtd_ua + p->oob_size * 2;
	info->dma_data_mtd_ua = info->_dma_data_mtd_ua + p->oob_size * 2;
	check_cache_alignment(info, "d_mtd_ua",
			      (unsigned char *)info->dma_data_mtd_ua);
	check_cache_alignment(info, "mtd_ua",
			      (unsigned char *)info->data_mtd_ua);

#endif

#ifdef HAS_NPT
	npt = nt72_nand_part_npt_load(info);
	if (!npt)
		return -ENODEV;
#ifdef USE_ECC_INV_TABLE
	nt72_nand_init_inv_table(info, npt);
#endif
#endif

	ret = nand_scan(mtd, 1);
	if (ret) {
		nfc_err(info->dev, "nand_scan return: %d\n", ret);
		return -ENODEV;
	}

#ifdef HAS_NPT
	nt72_nand_part_npt(info, npt);
#endif

	nt72_nand_print_mtd(info);
	nt72_nand_params_selftest(info);
#ifdef HAS_DEBUGFS
	nt72_nand_dfs_init(info);
#endif

#ifdef SHARE_GPIO_WITH_CI
	g_nfc_ready = 1;
#endif

	return 0;
}

int nt72_nand_remove(struct platform_device *pdev)
{
	struct nt72_nand_info *info = platform_get_drvdata(pdev);
	struct mtd_info *mtd = info->mtd;

	nand_release(mtd);
	nt72_nand_dfs_remove(info);

#ifdef CONFIG_NVT_PRINTK
	nvt_printk_unregister(&pdev->dev);
#endif
	return 0;
}
