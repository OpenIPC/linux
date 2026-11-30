#ifndef _NT72_NAND_ECC_LAYOUTS_H_
#define _NT72_NAND_ECC_LAYOUTS_H_

#include <linux/mtd/nand.h>

#if LINUX_VERSION_CODE < KERNEL_VERSION(4, 9, 0)

extern struct nand_ecclayout g_hw_2KB_page_bch8_16_ecclayout;
extern struct nand_ecclayout g_hw_4KB_page_bch8_16_ecclayout;
extern struct nand_ecclayout g_hw_2KB_page_rs4_16_ecclayout;
extern struct nand_ecclayout g_hw_4KB_page_rs4_16_ecclayout;

#else

extern const struct mtd_ooblayout_ops nvt_ooblayout_ops;

#endif

#endif /* _NT72_NAND_ECC_LAYOUTS_H_ */
