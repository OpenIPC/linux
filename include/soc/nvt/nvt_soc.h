#ifndef _NVT_SOC_H_
#define _NVT_SOC_H_

#include <linux/compiler.h>
enum nvt_chipid {
	NON_CHIPID = 0,
	NVT72171_CHIPID,
	NVT72172_CHIPID,
	NVT72563_CHIPID,
	NVT72658_CHIPID,
	NVT72668_CHIPID,
	NVT72670_CHIPID,
	NVT72673_CHIPID,
	NVT72671_CHIPID,
	NVT72675_CHIPID,
};

unsigned long get_soc_id(void);
#endif
