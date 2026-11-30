#include "include/nt72_nand.h"

#ifdef HAS_DEBUGFS
static struct nt72_nand_info *_info;

static int nt72_nand_dfs_cmd(void *data, u64 value)
{
	struct nt72_nand_params *p = &(_info->nand_params);

	int i;
	int j;
	u32 data0;
	u32 cmd = value;

	_info->retcode = ERR_NONE;

	switch (cmd) {
	case 0:
		nfc_dbg(_info->dev, "dfs: addr = %d\n", _info->dfs_addr);
		break;
	case 1:
		nfc_dbg(_info->dev, "dfs: read page: %d\n", _info->dfs_addr);
		nt72_nand_nfc_read_page(_info, 0, _info->dfs_addr, 1, 0, 0);
		break;
	case 2:
		nfc_dbg(_info->dev, "dfs: read page: %d\n", _info->dfs_addr);
		nt72_nand_nfc_read_page(_info, 0, _info->dfs_addr, 1, 0, 0);
		nfc_dbg(_info->dev, "dfs: dump page: %d\n", _info->dfs_addr);
		nt72_nand_nfc_dump_data(_info, _info->dfs_addr);
		break;
	case 3:
		nfc_dbg(_info->dev, "dfs: rand write page (rand): %d\n",
							_info->dfs_addr);
		for (i = 0; i < p->page_size; i++)
			_info->data[i] = nt72_nand_rand8();
		nt72_nand_nfc_write_page(_info, 0, _info->dfs_addr, 1, 0);
		break;
	case 4:
		nfc_dbg(_info->dev, "dfs: write page (zero): %d\n",
							_info->dfs_addr);
		memset(_info->data, 0, p->page_size);
		nt72_nand_nfc_write_page(_info, 0, _info->dfs_addr, 1, 0);
		break;
	case 5:
		nfc_dbg(_info->dev, "dfs: erase block: %d\n", _info->dfs_addr);
		nt72_nand_nfc_erase_block(_info, _info->dfs_addr);
		break;
	case 6:
		nt72_nand_nfc_read_status(_info, &data0);
		nfc_dbg(_info->dev, "dfs: read status = 0x%08X\n", data0);
		break;
	case 7:
		nt72_nand_nfc_read_id(_info, 0, &data0, 0, 0);
		nfc_dbg(_info->dev, "dfs: read id = 0x%08X\n", data0);
		break;
	case 505:
		nfc_dbg(_info->dev, "dfs: shutdown via STBC IPC\n");
		stbc_write32(REG_STBC_IPC, 0x31000000);
		break;
	case 506:
		nfc_dbg(_info->dev, "dfs: fill DMA buffer randomly\n");
		for (i = 0; i < p->page_size; i++)
			_info->data[i] = nt72_nand_rand8();
		break;
	case 507:
		nfc_dbg(_info->dev, "dfs: fill DMA buffer with 0\n");
		memset(_info->data, 0, p->page_size);
		break;
	case 508:
		nfc_dbg(_info->dev, "dfs: fill block %d randomly\n", _info->dfs_addr);
		for (i = 0; i < p->nr_page_per_block; i++) {
			for (j = 0; j < p->page_size; j++)
				_info->data[j] = nt72_nand_rand8();
			nt72_nand_nfc_write_page(_info, 0,
						 _info->dfs_addr + i, 1, 0);
		}
		break;
	case 509:
		nfc_dbg(_info->dev, "dfs: fill block %d with 0\n", _info->dfs_addr);
		memset(_info->data, 0, p->page_size);
		for (i = 0; i < p->nr_page_per_block; i++)
			nt72_nand_nfc_write_page(_info, 0,
						 _info->dfs_addr + i, 1, 0);
		break;
	default:
		nfc_dbg(_info->dev, "dfs command %d ignored\n", cmd);
		break;
	}

	return 0;
}
DEFINE_SIMPLE_ATTRIBUTE(dfs_fops, NULL, nt72_nand_dfs_cmd, "%llu\n");
#endif /* HAS_DEBUGFS */

#ifdef HAS_DEBUGFS
int nt72_nand_dfs_init(struct nt72_nand_info *info)
{
	struct dentry *d;

	_info = info;

	_info->dfs = debugfs_create_dir("nt72_nand", 0);
	if (!_info->dfs) {
		nfc_err(info->dev, "debugfs create dir failed\n");
		goto has_errors;
	}

	d = debugfs_create_u32("addr", 0660, _info->dfs, &_info->dfs_addr);
	if (!d) {
		nfc_err(info->dev, "debugfs create dfs_addr failed\n");
		goto has_errors;
	}

	d = debugfs_create_file("cmd", 0220, _info->dfs, 0, &dfs_fops);
	if (!d) {
		nfc_err(info->dev, "debugfs create dfs_cmd failed\n");
		goto has_errors;
	}

	return 0;
has_errors:
	return -1;
}

void nt72_nand_dfs_remove(struct nt72_nand_info *info)
{
	 debugfs_remove_recursive(info->dfs);
}
#endif /* HAS_DEBUGFS */
