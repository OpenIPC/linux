#include "include/nt72_nand.h"

#if LINUX_VERSION_CODE < KERNEL_VERSION(4, 9, 0)

struct nand_ecclayout g_hw_2KB_page_bch8_16_ecclayout = {
	.eccbytes	= 52,
	.eccpos		= {
		3,  4,	5,  6,	7,  8,	9,  10, 11, 12, 13, 14, 15,
		19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31,
		35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47,
		51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63
	},
	.oobfree	= { {2, 1}, {16, 3}, {32, 3}, {48, 3 } }
};

struct nand_ecclayout g_hw_4KB_page_bch8_16_ecclayout = {
	.eccbytes       = 104,
	.eccpos         = {
		3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15,
		19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31,
		35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47,
		51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63,
		67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79,
		83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95,
		99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111,
		115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127
	},
	.oobfree        = {
		{2, 1}, {16, 3}, {32, 3}, {48, 3},
		{64, 3}, {80, 3}, {96, 3}, {112, 3}
	}
};

struct nand_ecclayout g_hw_2KB_page_rs4_16_ecclayout = {
	.eccbytes	= 40,
	.eccpos		= {
		6,  7,	8,  9,	10, 11, 12, 13, 14, 15,
		22, 23, 24, 25, 26, 27, 28, 29, 30, 31,
		38, 39, 40, 41, 42, 43, 44, 45, 46, 47,
		54, 55, 56, 57, 58, 59, 60, 61, 62, 63
	},
	.oobfree	= { {2, 4}, {16, 6}, {32, 6}, {48, 6} }
};

struct nand_ecclayout g_hw_4KB_page_rs4_16_ecclayout = {
	.eccbytes = 80,
	.eccpos = {
		6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
		22, 23, 24, 25, 26, 27, 28, 29, 30, 31,
		38, 39, 40, 41, 42, 43, 44, 45, 46, 47,
		54, 55, 56, 57, 58, 59, 60, 61, 62, 63,
		70, 71, 72, 73, 74, 75, 76, 77, 78, 79,
		86, 87, 88, 89, 90, 91, 92, 93, 94, 95,
		102, 103, 104, 105, 106, 107, 108, 109, 110, 111,
		118, 119, 120, 121, 122, 123, 124, 125, 126, 127
	},
	.oobfree = {
		{2, 4},  {16, 6}, {32, 6}, {48, 6},
		{64, 6}, {80, 6}, {96, 6}, {112, 6}
	}
};

#else

static int nvt_ooblayout_ecc(struct mtd_info *mtd, int section,
			     struct mtd_oob_region *oobregion)
{
	struct nt72_nand_info *info = mtd->priv;
	struct nt72_nand_params *p = &info->nand_params;

	int section_2k = (p->page_size == 2048) && (section < 4);
	int section_4k = (p->page_size == 4096) && (section < 8);

	if (!section_2k && !section_4k)
		return -ERANGE;

	oobregion->offset = section * 16 + 3;
	if (p->ecc.type == BCH)
		oobregion->length = 13;
	else /* if (p->ecc.type == RS) */
		oobregion->length = 10;

	return 0;
}

static int nvt_ooblayout_free(struct mtd_info *mtd, int section,
			      struct mtd_oob_region *oobregion)
{
	struct nt72_nand_info *info = mtd->priv;
	struct nt72_nand_params *p = &info->nand_params;

	int section_2k = (p->page_size == 2048) && (section < 4);
	int section_4k = (p->page_size == 4096) && (section < 8);

	if (!section_2k && !section_4k)
		return -ERANGE;

	if (p->ecc.type == BCH) {
		if (!section) {
			oobregion->offset = 2;
			oobregion->length = 1;
		} else {
			oobregion->offset = section * 16;
			oobregion->length = 3;
		}
	} else { /* if (p->ecc.type == RS) */
		if (!section) {
			oobregion->offset = 2;
			oobregion->length = 4;
		} else {
			oobregion->offset = section * 16;
			oobregion->length = 6;
		}
	}

	return 0;
}

const struct mtd_ooblayout_ops nvt_ooblayout_ops = {
	.ecc = nvt_ooblayout_ecc,
	.free = nvt_ooblayout_free,
};

#endif /* LINUX_VERSION_CODE <= KERNEL_VERSION(4,9,0) */
