#ifndef __MTD_NAND_STATISTIC_H__
#define __MTD_NAND_STATISTIC_H__
int mtd_nand_statistic_init(u64 mtd_size, u64 block_size);
int mtd_nand_ec_add(u64 addr);
void mtd_nand_set_ubi_devices(void *temp, int ubi_num);
void mtd_nand_remove_ubi_devices(int ubi_num);
#endif
