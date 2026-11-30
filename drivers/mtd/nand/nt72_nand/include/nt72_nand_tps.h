#ifndef __NVT_NAND_TPS_H__
#define __NVT_NAND_TPS_H__

#include "nt72_nand.h"

enum nvt_nand_tps_master_e
{
	TPS_MST_TEE = 0,
	TPS_MST_REE,
	TPS_MST_51C,
	TPS_MST_51E,
	TPS_MST_NUM,
	TPS_MST_INVALID = 0xffffffff,
};

#define TPS_FLAG_TEE_DEMAND	0x54454500
#define TPS_FLAG_TEE_INACTIVE	0x54000000
#define TPS_FLAG_REE_INUSE	0x52454500
#define TPS_FLAG_REE_NOUSE	0x52000000

int nvt_nand_tps_get_enable(void);
int nvt_nand_tps_reset(u32 set);
void nvt_nand_tps_dump_ctrl_regs(const char *who);

#ifdef IS_SECOS
int nvt_nand_tps_check_ree_inuse(void);
#endif

/* set master and initailize for tps */
int nvt_nand_tps_init(struct nt72_nand_info * info, u32 master);

int nvt_nand_tps_wait_tee(const char *who);

int nvt_nand_tps_hold_nfc(struct nt72_nand_info * info);
int nvt_nand_tps_free_nfc(struct nt72_nand_info * info);

#endif
