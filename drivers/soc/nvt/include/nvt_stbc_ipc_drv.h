/*
 *  Author: Rich Lee	
 *  Created: Aug 22, 2018
 *  Copyright:	Novatek Inc.
 */

#ifndef __NVT_STBC_DRV_H__
#define __NVT_STBC_DRV_H__

#include "nvt_stbc_regs.h"

struct nvt_stbc_hwplat {
	void __iomem *stbc_vbase;
	void __iomem *stbc_download;
	void __iomem *stbc_upload;
	void __iomem *stbc_int_stat;
	void __iomem *stbc_pattern;
	void __iomem *stbc_keypass;
	void __iomem *stbc_bootstrap_reg;
};

typedef enum _EN_DRV_STBC_CMD_TYPE
{
	IPC_CMD_REPLY_ACK,
	IPC_CMD_REPLY_DATA,

	IPC_CMD_REPLY_TOTAL
} EN_DRV_STBC_CMD_TYPE;

typedef enum _EN_DRV_STBC_CMD_COMMON_RV
{
	STBC_CMD_OK = 0,
	STBC_CMD_TIMEOUT = (-1),
	STBC_ACK_CMD_NACK = (-2),
	STBC_DATA_CMD_NOMATCH = (-3),
	STBC_DATA_CMD_INVALID_INPUT = (-4),
	STBC_ACK_CMD_NOMATCH = (-5),
	STBC_ACK_DATA_NO_INPUT = (-6)

} EN_DRV_STBC_CMD_COMMON_RV;

int __init nvt_stbc_ipc_init(void);
void __exit nvt_stbc_ipc_exit(void);

int ipc_send_and_wait_reply(
		EN_DRV_STBC_CMD_TYPE only_ack_or_data,
		unsigned char send_cmdID,
		unsigned char send_data0,
		unsigned char send_data1,
		unsigned char send_data2,
		unsigned char expect_receive_cmdID,
		unsigned int *receive_data_result);
		
#endif
