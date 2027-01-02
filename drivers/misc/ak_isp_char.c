/*
 * ak39 h2 isp driver interface.
 *
 */
#include <linux/ioctl.h>
#include <linux/fs.h>
#include <linux/export.h>
#include <linux/bug.h>
#include <linux/module.h>
#include <linux/miscdevice.h>
#include <asm/uaccess.h>
#include <linux/gfp.h>
#include <linux/slab.h>
#include <linux/mm.h>
#include <linux/vmalloc.h>
#include <linux/platform_device.h>
#include <asm/io.h>
#include <linux/dma-mapping.h>
#include <linux/delay.h>
#include <linux/wait.h>

/*#include "../media/video/plat-anyka/ak39_isp2.h"
#include "../media/video/plat-anyka/ak39_isp2_3a.h"
#include "../media/video/plat-anyka/ak39_isp2_reg.h"
*/
#include <plat-anyka/ak_isp_drv.h>
#include <plat-anyka/ak_sensor.h>
#include <plat-anyka/ak_camera.h>
#include <plat-anyka/ak_isp_lifecycle.h>
#include <mach-anyka/ispdrv_interface.h>
#include "ak_isp_char.h"
#include "ak_isp_tuning.h"

//#define ISP_DEBUG
#ifdef ISP_DEBUG
#define ISP_PRINTF(stuff...)		printk(KERN_INFO " ISP: " stuff)
#else
#define ISP_PRINTF(fmt, args...)	do{}while(0)
#endif
#define isp_info(stuff...)		printk(KERN_INFO " ISP: " stuff)

#define AKISP_REG_MEM_START	0x20000000
#define AKISP_REG_MEM_END	0x2000004c
#define RESOURCE_SIZE		(AKISP_REG_MEM_END - AKISP_REG_MEM_START + 1)

#define AKISP_DEV_NAME	"isp_char"

/*
 * The ISP core's OSD: per output, 4-bit paletted regions it blends into the
 * picture it writes (colour 0 transparent, a 16-entry YUV table, one 4-bit
 * transparency per region, 0 opaque). EV200 has one region per output, the
 * EV300 parts three. The core double-buffers each region: a context set is
 * copied into the half the hardware is not reading, and the frame interrupt
 * points the hardware at it (ak_isp_osd_irq_update()).
 */
#ifdef CONFIG_CPU_AK3918EV200
#define AKISP_OSD_REGIONS	1
#else
#define AKISP_OSD_REGIONS	OSD_CHN_NUM
#endif
#define AKISP_OSD_MAIN		0
#define AKISP_OSD_SUB		1

/*
 * The memory a region's two halves live in. The vendor's ..._OSD_MEM_ATTR
 * ioctls had user space pass a physical address for the core to DMA from;
 * here the driver owns it, so nothing outside the kernel names memory the
 * ISP reads. A larger region replaces the allocation, and the one it
 * replaces stays allocated (retired) until the frame interrupt has moved the
 * hardware off it.
 */
struct akisp_osd_mem {
	void *va;
	dma_addr_t pa;
	size_t size;
	void *retired_va;
	dma_addr_t retired_pa;
	size_t retired_size;
};

struct akisp_char_pirv {
	struct akisp_osd_mem osd[2][AKISP_OSD_REGIONS];
	void *base;
	unsigned int capture_users;
	bool prepared;
	unsigned int tuning_style;
	struct ak_isp_tuning tuning;
	int (*set_style)(void *context, unsigned int style);
	void *capture_context;
	/* AK_ISP_SET_TUNING_STYLE calls running outside the lock */
	unsigned int style_calls;
	wait_queue_head_t style_wq;
	struct mutex lock;
	AK_ISP_SENSOR_CB *sensor_cb;
};

static struct akisp_char_pirv *priv = NULL;

static char *sensor_dir = "/etc/sensor";
module_param(sensor_dir, charp, 0444);
MODULE_PARM_DESC(sensor_dir, "Directory with <sensor name>.conf ISP tuning files");

static char *tuning_firmware = "anyka/isp.conf";
module_param(tuning_firmware, charp, 0444);
MODULE_PARM_DESC(tuning_firmware, "Tuning firmware (relative to /lib/firmware) for a sensor without a name or a file in sensor_dir");
MODULE_FIRMWARE("anyka/isp.conf");

/*
 * ak_sensor_set_sensor_cb() can be called before akisp_init() has
 * allocated priv (the sensor driver's own module_init can run before this
 * misc device's), silently dropping the callback block with no error
 * returned to the caller. Stash it here and install it once priv exists,
 * regardless of which module_init runs first.
 */
static AK_ISP_SENSOR_CB *pending_sensor_cb = NULL;

void ak_sensor_set_sensor_cb(AK_ISP_SENSOR_CB *cb)
{
	if (priv)
		priv->sensor_cb = cb;
	else
		pending_sensor_cb = cb;
}
EXPORT_SYMBOL(ak_sensor_set_sensor_cb);

AK_ISP_SENSOR_CB *ak_sensor_get_sensor_cb(void)
{
	return priv ? priv->sensor_cb : NULL;
}
EXPORT_SYMBOL(ak_sensor_get_sensor_cb);

static int  printk_blc(AK_ISP_BLC_ATTR  *blc_para)
{
   int i = 0;

   ISP_PRINTF("\n\n\n");
   ISP_PRINTF("blc_para->blc_mode=%d\n", blc_para->blc_mode);

   ISP_PRINTF("blc_para->m_blc.black_level_enable=%d\n", blc_para->m_blc.black_level_enable);
   ISP_PRINTF("blc_para->m_blc.bl_r_a=%d\n", blc_para->m_blc.bl_r_a);
   ISP_PRINTF("blc_para->m_blc.bl_r_offset=%d\n", blc_para->m_blc.bl_r_offset);
   ISP_PRINTF("blc_para->m_blc.bl_gr_a = %d\n", blc_para->m_blc.bl_gr_a);
   ISP_PRINTF("blc_para->m_blc.bl_gr_offset =%d\n", blc_para->m_blc.bl_gr_offset);
   ISP_PRINTF("blc_para->m_blc.bl_gb_a =%d\n", blc_para->m_blc.bl_gb_a);
   ISP_PRINTF("blc_para->m_blc.bl_gb_offset=%d", blc_para->m_blc.bl_gb_offset);
   ISP_PRINTF("blc_para->m_blc.bl_b_a=%d\n", blc_para->m_blc.bl_b_a);
   ISP_PRINTF("blc_para->m_blc.bl_b_offset=%d\n", blc_para->m_blc.bl_b_offset);

   for (i=0; i<9; i++)
   {
   		ISP_PRINTF("blc_para.linkage_blc[%d].black_level_enable=%d\n", i, blc_para->linkage_blc[i].black_level_enable);
		ISP_PRINTF("blc_para.linkage_blc[%d].bl_r_a=%d\n", i, blc_para->linkage_blc[i].bl_r_a);
		ISP_PRINTF("blc_para.linkage_blc[%d].bl_r_offset=%d\n", i, blc_para->linkage_blc[i].bl_r_offset);
		ISP_PRINTF("blc_para.linkage_blc[%d].bl_gr_a=%d\n", i, blc_para->linkage_blc[i].bl_gr_a);
		ISP_PRINTF("blc_para.linkage_blc[%d].bl_gr_offset=%d\n", i, blc_para->linkage_blc[i].bl_gr_offset);
		ISP_PRINTF("blc_para.linkage_blc[%d].bl_gb_a=%d\n", i, blc_para->linkage_blc[i].bl_gb_a);
		ISP_PRINTF("blc_para.linkage_blc[%d].bl_gb_offset=%d\n", i, blc_para->linkage_blc[i].bl_gb_offset);
		ISP_PRINTF("blc_para.linkage_blc[%d].bl_b_a=%d\n", i, blc_para->linkage_blc[i].bl_b_a);
		ISP_PRINTF("blc_para.linkage_blc[%d].bl_b_offset=%d\n", i, blc_para->linkage_blc[i].bl_b_offset);
   }

   return 0;
}

static int  printk_gb(AK_ISP_GB_ATTR  *gb_para)
{
	int i = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("gb_para->gb_mode = %d\n", gb_para->gb_mode);
	ISP_PRINTF("gb_para->manual_gb.gb_enable = %d\n", gb_para->manual_gb.gb_enable);
	ISP_PRINTF("gb_para->manual_gb.gb_en_th = %d\n", gb_para->manual_gb.gb_en_th);
	ISP_PRINTF("gb_para->manual_gb.gb_kstep=%d\n", gb_para->manual_gb.gb_kstep);
	ISP_PRINTF("gb_para->manual_gb.gb_threshold=%d\n",gb_para->manual_gb.gb_threshold);

	for (i=0; i<9; i++)
	{
		ISP_PRINTF("gb_para.linkage_gb[%d].gb_enable=%d\n", i, gb_para->linkage_gb[i].gb_enable);
		ISP_PRINTF("gb_para.linkage_gb[%d].gb_en_th=%d\n", i, gb_para->linkage_gb[i].gb_en_th);
		ISP_PRINTF("gb_para.linkage_gb[%d].gb_kstep=%d\n", i, gb_para->linkage_gb[i].gb_kstep);
		ISP_PRINTF("gb_para.linkage_gb[%d].gb_threshold=%d\n", i, gb_para->linkage_gb[i].gb_threshold);
	}

	return 0;
}

static int printk_raw_lut(AK_ISP_RAW_LUT_ATTR *lut_para)
{
	int i = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("lut_para->raw_gamma_enable=%d\n", lut_para->raw_gamma_enable);

	for (i=0; i<129; i++)
	{
		ISP_PRINTF("lut_para->raw_r[%d]=%d\n", i, lut_para->raw_r[i]);
		ISP_PRINTF("lut_para->raw_g[%d]=%d\n", i, lut_para->raw_g[i]);
		ISP_PRINTF("lut_para->raw_b[%d]=%d\n", i, lut_para->raw_b[i]);
	}

	return 0;
}

static int printk_nr1_para(AK_ISP_NR1_ATTR *nr1)
{
	int i = 0;
	int j = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("nr1->nr1_mode=%d\n", nr1->nr1_mode);
	ISP_PRINTF("nr1->manual_nr1.nr1_enable=%d\n", nr1->manual_nr1.nr1_enable);
	ISP_PRINTF("nr1->manual_nr1.nr1_calc_r_k=%d\n", nr1->manual_nr1.nr1_calc_r_k);
	ISP_PRINTF("nr1->manual_nr1.nr1_calc_g_k=%d\n", nr1->manual_nr1.nr1_calc_g_k);
	ISP_PRINTF("nr1->manual_nr1.nr1_calc_b_k=%d\n", nr1->manual_nr1.nr1_calc_b_k);

	for (i=0; i<17; i++)
	{
	   ISP_PRINTF("nr1->manual_nr1.nr1_weight_rtbl[%d]=%d\n", i, nr1->manual_nr1.nr1_weight_rtbl[i]);
	}

	for (i=0; i<17; i++)
	{
	   ISP_PRINTF("nr1->manual_nr1.nr1_weight_gtbl[%d]=%d\n", i, nr1->manual_nr1.nr1_weight_gtbl[i]);
	}

	for (i=0; i<17; i++)
	{
	   ISP_PRINTF("nr1->manual_nr1.nr1_weight_btbl[%d]=%d\n", i, nr1->manual_nr1.nr1_weight_btbl[i]);
	}

	for (i=0; i<17; i++)
	{
	   ISP_PRINTF("nr1->manual_nr1.nr1_lc_lut[%d]=%d\n", i, nr1->manual_nr1.nr1_lc_lut[i]);
	}

	for (j=0; j<9; j++)
	{
		ISP_PRINTF("nr1->linkage_nr1[%d].nr1_enable=%d\n", j, nr1->manual_nr1.nr1_enable);
	    ISP_PRINTF("nr1->linkage_nr1[%d]1.nr1_calc_r_k=%d\n", j, nr1->linkage_nr1[j].nr1_calc_r_k);
		ISP_PRINTF("nr1->linkage_nr1[%d].nr1_calc_g_k=%d\n", j, nr1->linkage_nr1[j].nr1_calc_g_k);
		ISP_PRINTF("nr1->linkage_nr1[%d].nr1_calc_b_k=%d\n", j, nr1->linkage_nr1[j].nr1_calc_b_k);

		for (i=0; i<17; i++)
		{
		   ISP_PRINTF("nr1->linkage_nr1[%d].nr1_weight_rtbl[%d]=%d\n", j, i, nr1->linkage_nr1[j].nr1_weight_rtbl[i]);
		}

		//ISP_PRINTF("nr1->linkage_nr1[%d].nr1_calc_g_k=%d\n",j,nr1->linkage_nr1[j].nr1_calc_g_k);
		for (i=0; i<17; i++)
		{
		   ISP_PRINTF("nr1->linkage_nr1[%d].nr1_weight_gtbl[%d]=%d\n", j, i, nr1->linkage_nr1[j].nr1_weight_gtbl[i]);
		}

		//ISP_PRINTF("nr1->linkage_nr1[%d].nr1_calc_b_k=%d\n",j,nr1->linkage_nr1[j].nr1_calc_b_k);

		for (i=0; i<17; i++)
		{
		   ISP_PRINTF("nr1->linkage_nr1[%d].nr1_weight_btbl[%d]=%d\n", j, i, nr1->linkage_nr1[j].nr1_weight_btbl[i]);
		}

		for (i=0; i<17; i++)
		{
		   ISP_PRINTF("nr1->linkage_nr1[%d].nr1_lc_lut[%d]=%d\n", j, i, nr1->linkage_nr1[j].nr1_lc_lut[i]);
		}
	}

	return 0;
}

static int printk_demo_para(AK_ISP_DEMO_ATTR *demo_para)
{
	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("demo_para->dm_bg_gain=%d\n", demo_para->dm_bg_gain);
	ISP_PRINTF("demo_para->dm_bg_thre=%d\n", demo_para->dm_bg_thre);
	ISP_PRINTF("demo_para->dm_gb_gain=%d\n", demo_para->dm_gb_gain);
	ISP_PRINTF("demo_para->dm_gr_gain=%d\n", demo_para->dm_gr_gain);
	ISP_PRINTF("demo_para->dm_hf_th1=%d\n", demo_para->dm_hf_th1);
	ISP_PRINTF("demo_para->dm_hf_th2=%d\n", demo_para->dm_hf_th2);
	ISP_PRINTF("demo_para->dm_HV_th=%d\n", demo_para->dm_HV_th);
	ISP_PRINTF("demo_para->dm_rg_gain=%d\n", demo_para->dm_rg_gain);
	ISP_PRINTF("demo_para->dm_rg_thre=%d\n", demo_para->dm_rg_thre);

	return 0;
}

static int printk_ccm_para(AK_ISP_CCM_ATTR *ccm_para)
{
    int i,j,k;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("ccm_para->cc_mode=%d\n", ccm_para->cc_mode);
	ISP_PRINTF("ccm_para->manual_ccm.cc_enable=%d\n", ccm_para->manual_ccm.cc_enable);
	ISP_PRINTF("ccm_para->manual_ccm.cc_cnoise_yth=%d\n", ccm_para->manual_ccm.cc_cnoise_yth);
	ISP_PRINTF("ccm_para->manual_ccm.cc_cnoise_gain=%d\n", ccm_para->manual_ccm.cc_cnoise_gain);
	ISP_PRINTF("ccm_para->manual_ccm.cc_cnoise_slop=%d\n", ccm_para->manual_ccm.cc_cnoise_slop);

	for (i=0; i<3; i++)
	{
		for (j=0; j<3; j++)
		{
		   ISP_PRINTF("ccm_para->manual_ccm.ccm[%d][%d]=%d\n", i, j, ccm_para->manual_ccm.ccm[i][j]);
		}
	}

	for (k=0; k<4; k++)
	{
		ISP_PRINTF("ccm_para->ccm[%d].cc_enable=%d\n", k, ccm_para->ccm[k].cc_enable);
		ISP_PRINTF("ccm_para->ccm[%d].cc_cnoise_yth=%d\n", k, ccm_para->ccm[k].cc_cnoise_yth);
		ISP_PRINTF("ccm_para->ccm[%d].cc_cnoise_gain=%d\n", k, ccm_para->ccm[k].cc_cnoise_gain);
		ISP_PRINTF("ccm_para->ccm[%d].cc_cnoise_slop=%d\n", k, ccm_para->ccm[k].cc_cnoise_slop);

		for (i=0; i<3; i++)
		{
			for (j=0; j<3; j++)
			{
			   ISP_PRINTF("ccm_para->ccm[%d].ccm[%d][%d]=%d\n", k, i, j, ccm_para->ccm[k].ccm[i][j]);
			}
		}
	}

	return 0;
}


static int printk_wdr_para(AK_ISP_WDR_ATTR *wdr_para)
{
	int i = 0, j = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("wdr_para->wdr_mode=%d\n", wdr_para->wdr_mode);

	ISP_PRINTF("wdr_para->manual_wdr.hdr_uv_adjust_level=%d\n", wdr_para->manual_wdr.hdr_uv_adjust_level);
	ISP_PRINTF("wdr_para->manual_wdr.hdr_cnoise_suppress_slop=%d\n", wdr_para->manual_wdr.hdr_cnoise_suppress_slop);
	ISP_PRINTF("wdr_para->manual_wdr.wdr_enable=%d\n", wdr_para->manual_wdr.wdr_enable);
	ISP_PRINTF("wdr_para->manual_wdr.hdr_uv_adjust_enable=%d\n", wdr_para->manual_wdr.hdr_uv_adjust_enable);
	ISP_PRINTF("wdr_para->manual_wdr.hdr_cnoise_suppress_yth1=%d\n", wdr_para->manual_wdr.hdr_cnoise_suppress_yth1);
	ISP_PRINTF("wdr_para->manual_wdr.hdr_cnoise_suppress_yth2=%d\n", wdr_para->manual_wdr.hdr_cnoise_suppress_yth2);
	ISP_PRINTF("wdr_para->manual_wdr.hdr_cnoise_suppress_gain=%d\n", wdr_para->manual_wdr.hdr_cnoise_suppress_gain);

	ISP_PRINTF("wdr_para->manual_wdr.wdr_th1=%d\n", wdr_para->manual_wdr.wdr_th1);
	ISP_PRINTF("wdr_para->manual_wdr.wdr_th2=%d\n", wdr_para->manual_wdr.wdr_th2);
	ISP_PRINTF("wdr_para->manual_wdr.wdr_th3=%d\n", wdr_para->manual_wdr.wdr_th3);
	ISP_PRINTF("wdr_para->manual_wdr.wdr_th4=%d\n", wdr_para->manual_wdr.wdr_th4);
	ISP_PRINTF("wdr_para->manual_wdr.wdr_th5=%d\n", wdr_para->manual_wdr.wdr_th5);

	for (i=0; i<65; i++)
	{
		ISP_PRINTF("wdr_para->manual_wdr.area_tb1[%d]=%d\n", i, wdr_para->manual_wdr.area_tb1[i]);
	}

	for (i=0; i<65; i++)
	{
		ISP_PRINTF("wdr_para->manual_wdr.area_tb2[%d]=%d\n", i, wdr_para->manual_wdr.area_tb2[i]);
	}

	for (i=0; i<65; i++)
	{
		ISP_PRINTF("wdr_para->manual_wdr.area_tb3[%d]=%d\n", i, wdr_para->manual_wdr.area_tb3[i]);
	}

	for (i=0; i<65; i++)
	{
		ISP_PRINTF("wdr_para->manual_wdr.area_tb4[%d]=%d\n", i, wdr_para->manual_wdr.area_tb4[i]);
	}

	for (i=0; i<65; i++)
	{
		ISP_PRINTF("wdr_para->manual_wdr.area_tb5[%d]=%d\n", i, wdr_para->manual_wdr.area_tb5[i]);
	}

	for (j=0; j<9; j++)
	{
		ISP_PRINTF("wdr_para->linkage_wdr[%d].hdr_uv_adjust_level=%d\n", j, wdr_para->linkage_wdr[j].hdr_uv_adjust_level);
		ISP_PRINTF("wdr_para->linkage_wdr[%d].hdr_cnoise_suppress_slop=%d\n", j, wdr_para->linkage_wdr[j].hdr_cnoise_suppress_slop);
		ISP_PRINTF("wdr_para->linkage_wdr[%d].wdr_enable=%d\n", j, wdr_para->linkage_wdr[j].wdr_enable);
		ISP_PRINTF("wdr_para->linkage_wdr[%d].hdr_uv_adjust_enable=%d\n", j, wdr_para->linkage_wdr[j].hdr_uv_adjust_enable);
		ISP_PRINTF("wdr_para->linkage_wdr[%d].hdr_cnoise_suppress_yth1=%d\n", j, wdr_para->linkage_wdr[j].hdr_cnoise_suppress_yth1);
		ISP_PRINTF("wdr_para->linkage_wdr[%d].hdr_cnoise_suppress_yth2=%d\n", j, wdr_para->linkage_wdr[j].hdr_cnoise_suppress_yth2);
		ISP_PRINTF("wdr_para->linkage_wdr[%d].hdr_cnoise_suppress_gain=%d\n", j, wdr_para->linkage_wdr[j].hdr_cnoise_suppress_gain);

		ISP_PRINTF("wdr_para->linkage_wdr[%d].wdr_th1=%d\n", j, wdr_para->linkage_wdr[j].wdr_th1);
		ISP_PRINTF("wdr_para->linkage_wdr[%d].wdr_th2=%d\n", j, wdr_para->linkage_wdr[j].wdr_th2);
		ISP_PRINTF("wdr_para->linkage_wdr[%d].wdr_th3=%d\n", j, wdr_para->linkage_wdr[j].wdr_th3);
		ISP_PRINTF("wdr_para->linkage_wdr[%d].wdr_th4=%d\n", j, wdr_para->linkage_wdr[j].wdr_th4);
		ISP_PRINTF("wdr_para->linkage_wdr[%d].wdr_th5=%d\n", j, wdr_para->linkage_wdr[j].wdr_th5);

		for (i=0; i<65; i++)
		{
			ISP_PRINTF("wdr_para->linkage_wdr[%d].area_tb1[%d]=%d\n", j, i, wdr_para->linkage_wdr[j].area_tb1[i]);
		}

		for (i=0; i<65; i++)
		{
			ISP_PRINTF("wdr_para->linkage_wdr[%d].area_tb2[%d]=%d\n", j, i, wdr_para->linkage_wdr[j].area_tb2[i]);
		}

		for (i=0; i<65; i++)
		{
			ISP_PRINTF("wdr_para->linkage_wdr[%d].area_tb3[%d]=%d\n", j, i, wdr_para->linkage_wdr[j].area_tb3[i]);
		}

		for (i=0; i<65; i++)
		{
			ISP_PRINTF("wdr_para->linkage_wdr[%d].area_tb4[%d]=%d\n", j, i, wdr_para->linkage_wdr[j].area_tb4[i]);
		}

		for (i=0; i<65; i++)
		{
			ISP_PRINTF("wdr_para->linkage_wdr[%d].area_tb5[%d]=%d\n", j, i, wdr_para->linkage_wdr[j].area_tb5[i]);
		}
	}

	return 0;
}

static int printk_nr2_para(AK_ISP_NR2_ATTR *nr2_para)
{
	int i = 0;
	int j = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("nr2_para->nr2_mode=%d\n", nr2_para->nr2_mode);
	ISP_PRINTF("nr2_para->manual_nr2.nr2_enable=%d\n", nr2_para->manual_nr2.nr2_enable);
	ISP_PRINTF("nr2_para->manual_nr2.nr2_calc_y_k=%d\n", nr2_para->manual_nr2.nr2_calc_y_k);
	ISP_PRINTF("nr2_para->manual_nr2.nr2_k=%d\n", nr2_para->manual_nr2.nr2_k);
	ISP_PRINTF("nr2_para->manual_nr2.y_dpc_enable=%d\n", nr2_para->manual_nr2.y_dpc_enable);
	ISP_PRINTF("nr2_para->manual_nr2.y_dpc_th=%d\n", nr2_para->manual_nr2.y_dpc_th);
	ISP_PRINTF("nr2_para->manual_nr2.y_black_dpc_enable=%d\n", nr2_para->manual_nr2.y_black_dpc_enable);
	ISP_PRINTF("nr2_para->manual_nr2.y_white_dpc_enable=%d\n", nr2_para->manual_nr2.y_white_dpc_enable);

	for (i=0; i<17; i++)
	{
		ISP_PRINTF("nr2_para->manual_nr2.nr2_weight_tbl[%d]=%d\n", i, nr2_para->manual_nr2.nr2_weight_tbl[i]);
	}

	for (i=0; i<9; i++)
	{
		ISP_PRINTF("nr2_para->linkage_nr2[%d].nr2_enable=%d\n", i, nr2_para->linkage_nr2[i].nr2_enable);
		ISP_PRINTF("nr2_para->linkage_nr2[%d].nr2_calc_y_k=%d\n", i, nr2_para->linkage_nr2[i].nr2_calc_y_k);
		ISP_PRINTF("nr2_para->linkage_nr2[%d].nr2_k=%d\n", i, nr2_para->linkage_nr2[i].nr2_k);
		ISP_PRINTF("nr2_para->linkage_nr2[%d].y_dpc_enable=%d\n", i, nr2_para->linkage_nr2[i].y_dpc_enable);
		ISP_PRINTF("nr2_para->linkage_nr2[%d].y_dpc_th=%d\n", i, nr2_para->linkage_nr2[i].y_dpc_th);
		ISP_PRINTF("nr2_para->linkage_nr2[%d].y_black_dpc_enable=%d\n", i, nr2_para->linkage_nr2[i].y_black_dpc_enable);
		ISP_PRINTF("nr2_para->linkage_nr2[%d].y_white_dpc_enable=%d\n", i, nr2_para->linkage_nr2[i].y_white_dpc_enable);

		for (j=0; j<17; j++)
		{
			ISP_PRINTF("nr2_para->linkage_nr2[%d].nr2_weight_tbl[%d]=%d\n", i, j, nr2_para->linkage_nr2[i].nr2_weight_tbl[j]);
		}
	}

	return 0;
}

static int printk_rgb_gamma_para(AK_ISP_RGB_GAMMA_ATTR *gamma_para)
{
	int i = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("gamma_para->rgb_gamma_enable=%d\n", gamma_para->rgb_gamma_enable);

	for (i=0; i<129; i++)
	{
		ISP_PRINTF("gamma_para->r_gamma[%d]=%d\n", i, gamma_para->r_gamma[i]);
	}

	for (i=0; i<129; i++)
	{
		ISP_PRINTF("gamma_para->g_gamma[%d]=%d\n", i, gamma_para->g_gamma[i]);
	}

	for (i=0; i<129; i++)
	{
		ISP_PRINTF("gamma_para->b_gamma[%d]=%d\n", i, gamma_para->b_gamma[i]);
	}

	return 0;
}

static int 	printk_fcs_para(AK_ISP_FCS_ATTR *fcs_para)
{
	int i = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("fcs_para->fcs_mode=%d\n", fcs_para->fcs_mode);
	ISP_PRINTF("fcs_para->manual_fcs.fcs_enable=%d\n", fcs_para->manual_fcs.fcs_enable);
	ISP_PRINTF("fcs_para->manual_fcs.fcs_gain_slop=%d\n", fcs_para->manual_fcs.fcs_gain_slop);
	ISP_PRINTF("fcs_para->manual_fcs.fcs_th=%d\n", fcs_para->manual_fcs.fcs_th);
	ISP_PRINTF("fcs_para->manual_fcs.fcs_uv_nr_enable=%d\n", fcs_para->manual_fcs.fcs_uv_nr_enable);
	ISP_PRINTF("fcs_para->manual_fcs.fcs_uv_nr_th=%d\n", fcs_para->manual_fcs.fcs_uv_nr_th);

	for (i=0; i<9; i++)
	{
		ISP_PRINTF("fcs_para->linkage_fcs[%d].fcs_enable=%d\n", i, fcs_para->linkage_fcs[i].fcs_enable);
		ISP_PRINTF("fcs_para->linkage_fcs[%d].fcs_gain_slop=%d\n", i, fcs_para->linkage_fcs[i].fcs_gain_slop);
		ISP_PRINTF("fcs_para->linkage_fcs[%d].fcs_th=%d\n", i, fcs_para->linkage_fcs[i].fcs_th);
		ISP_PRINTF("fcs_para->linkage_fcs[%d].fcs_uv_nr_enable=%d\n", i, fcs_para->linkage_fcs[i].fcs_uv_nr_enable);
		ISP_PRINTF("fcs_para->linkage_fcs[%d].fcs_uv_nr_th=%d\n", i, fcs_para->linkage_fcs[i].fcs_uv_nr_th);
	}

	return 0;
}

//static int 	printk_fcs_para(AK_ISP_FCS_ATTR *fcs_para)
static int printk_contrast_para(AK_ISP_CONTRAST_ATTR *contrast)
{
	int i = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("contrast->cc_mode=%d\n", contrast->cc_mode);
	ISP_PRINTF("contrast->manual_contrast.y_contrast=%d\n", contrast->manual_contrast.y_contrast);
	ISP_PRINTF("contrast->manual_contrast.y_shift=%d\n", contrast->manual_contrast.y_shift);

	for (i=0; i<9; i++)
	{
		ISP_PRINTF("contrast->linkage_contrast[%d].dark_pixel_area=%d\n", i ,contrast->linkage_contrast[i].dark_pixel_area);
		ISP_PRINTF("contrast->linkage_contrast[%d].dark_pixel_rate=%d\n", i ,contrast->linkage_contrast[i].dark_pixel_rate);
		ISP_PRINTF("contrast->linkage_contrast[%d].shift_max=%d\n", i ,contrast->linkage_contrast[i].shift_max);
	}

	return 0;
}

static int printk_satu_para(AK_ISP_SATURATION_ATTR *satu_para)
{
    int i = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("satu_para->SE_mode=%d\n", satu_para->SE_mode);
	ISP_PRINTF("satu_para->manual_sat.SE_enable=%d\n", satu_para->manual_sat.SE_enable);
	ISP_PRINTF("satu_para->manual_sat.SE_th1=%d\n", satu_para->manual_sat.SE_th1);
	ISP_PRINTF("satu_para->manual_sat.SE_th2=%d\n", satu_para->manual_sat.SE_th2);
	ISP_PRINTF("satu_para->manual_sat.SE_th3=%d\n", satu_para->manual_sat.SE_th3);
	ISP_PRINTF("satu_para->manual_sat.SE_th4=%d\n", satu_para->manual_sat.SE_th4);
	ISP_PRINTF("satu_para->manual_sat.SE_scale_slop1=%d\n", satu_para->manual_sat.SE_scale_slop1);
	ISP_PRINTF("satu_para->manual_sat.SE_scale_slop2=%d\n", satu_para->manual_sat.SE_scale_slop2);
	ISP_PRINTF("satu_para->manual_sat.SE_scale1=%d\n", satu_para->manual_sat.SE_scale1);
	ISP_PRINTF("satu_para->manual_sat.SE_scale2=%d\n", satu_para->manual_sat.SE_scale2);
	ISP_PRINTF("satu_para->manual_sat.SE_scale3=%d\n", satu_para->manual_sat.SE_scale3);

	for (i=0; i<9; i++)
	{
		ISP_PRINTF("satu_para->linkage_sat[%d].SE_enable=%d\n", i, satu_para->linkage_sat[i].SE_enable);
		ISP_PRINTF("satu_para->linkage_sat[%d].SE_th1=%d\n", i, satu_para->linkage_sat[i].SE_th1);
		ISP_PRINTF("satu_para->linkage_sat[%d].SE_th2=%d\n", i, satu_para->linkage_sat[i].SE_th2);
		ISP_PRINTF("satu_para->linkage_sat[%d].SE_th3=%d\n", i, satu_para->linkage_sat[i].SE_th3);
		ISP_PRINTF("satu_para->linkage_sat[%d].SE_th4=%d\n", i, satu_para->linkage_sat[i].SE_th4);
		ISP_PRINTF("satu_para->linkage_sat[%d].SE_scale_slop1=%d\n", i, satu_para->linkage_sat[i].SE_scale_slop1);
		ISP_PRINTF("satu_para->linkage_sat[%d].SE_scale_slop2=%d\n", i, satu_para->linkage_sat[i].SE_scale_slop2);
		ISP_PRINTF("satu_para->linkage_sat[%d].SE_scale1=%d\n", i, satu_para->linkage_sat[i].SE_scale1);
		ISP_PRINTF("satu_para->linkage_sat[%d].SE_scale2=%d\n", i, satu_para->linkage_sat[i].SE_scale2);
		ISP_PRINTF("satu_para->linkage_sat[%d].SE_scale3=%d\n", i, satu_para->linkage_sat[i].SE_scale3);
	}

	return 0;
}

static int printk_lsc(AK_ISP_LSC_ATTR *lsc_para)
{
	int i = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("lsc_para->enable=%d\n", lsc_para->enable);
	ISP_PRINTF("lsc_para->xref=%d\n", lsc_para->xref);
	ISP_PRINTF("lsc_para->yref=%d\n", lsc_para->yref);
	ISP_PRINTF("lsc_para->lsc_shift=%d\n", lsc_para->lsc_shift);

	for (i=0; i<10; i++)
	{
   		ISP_PRINTF("lsc_para->range[%d]=%d\n", i, lsc_para->range[i]);
	}

	for (i=0; i<10; i++)
	{
       ISP_PRINTF("lsc_para->lsc_r_coef.coef_b[%d]=%d\n", i, lsc_para->lsc_r_coef.coef_b[i]);
	   ISP_PRINTF("lsc_para->lsc_r_coef.coef_c[%d]=%d\n", i, lsc_para->lsc_r_coef.coef_c[i]);
	}

	for (i=0; i<10; i++)
	{
       ISP_PRINTF("lsc_para->lsc_gr_coef.coef_b[%d]=%d\n", i, lsc_para->lsc_gr_coef.coef_b[i]);
	   ISP_PRINTF("lsc_para->lsc_gr_coef.coef_c[%d]=%d\n", i, lsc_para->lsc_gr_coef.coef_c[i]);
	}

	for (i=0; i<10; i++)
	{
       ISP_PRINTF("lsc_para->lsc_gb_coef.coef_b[%d]=%d\n", i, lsc_para->lsc_gb_coef.coef_b[i]);
	   ISP_PRINTF("lsc_para->lsc_gb_coef.coef_c[%d]=%d\n", i, lsc_para->lsc_gb_coef.coef_c[i]);
	}

	for (i=0; i<10; i++)
	{
		ISP_PRINTF("lsc_para->lsc_b_coef.coef_b[%d]=%d\n", i, lsc_para->lsc_b_coef.coef_b[i]);
		ISP_PRINTF("lsc_para->lsc_b_coef.coef_c[%d]=%d\n", i, lsc_para->lsc_b_coef.coef_c[i]);
	}

	return 0;
}

static int printk_dpc(AK_ISP_DDPC_ATTR *dpc_para)
{
	int i = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("dpc_para->ddpc_mode=%d\n", dpc_para->ddpc_mode);
	ISP_PRINTF("dpc_para->manual_ddpc.ddpc_enable=%d\n", dpc_para->manual_ddpc.ddpc_enable);
	ISP_PRINTF("dpc_para->manual_ddpc.ddpc_th=%d\n", dpc_para->manual_ddpc.ddpc_th);
	ISP_PRINTF("dpc_para->manual_ddpc.white_dpc_enable=%d\n", dpc_para->manual_ddpc.white_dpc_enable);
	ISP_PRINTF("dpc_para->manual_ddpc.black_dpc_enable=%d\n", dpc_para->manual_ddpc.black_dpc_enable);

	for (i=0; i<9; i++)
	{
		ISP_PRINTF("dpc_para->linkage_ddpc[%d].ddpc_enable=%d\n", i, dpc_para->linkage_ddpc[i].ddpc_enable);
		ISP_PRINTF("dpc_para->linkage_ddpc[%d].ddpc_th=%d\n", i, dpc_para->linkage_ddpc[i].ddpc_th);
		ISP_PRINTF("dpc_para->linkage_ddpc[%d].white_dpc_enable=%d\n", i, dpc_para->linkage_ddpc[i].white_dpc_enable);
		ISP_PRINTF("dpc_para->linkage_ddpc[%d].black_dpc_enable=%d\n", i, dpc_para->linkage_ddpc[i].black_dpc_enable);
	}

	return 0;
}

static int printk_sharp_para(AK_ISP_SHARP_ATTR *sharp_para)
{
    int i = 0;
	int j = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("sharp_para.ysharp_mode=%d\n", sharp_para->ysharp_mode);
	ISP_PRINTF("sharp_para->manual_sharp_attr.ysharp_enable=%d\n", sharp_para->manual_sharp_attr.ysharp_enable);
	ISP_PRINTF("sharp_para->manual_sharp_attr.hf_hpf_k=%d\n", sharp_para->manual_sharp_attr.hf_hpf_k);
	ISP_PRINTF("sharp_para->manual_sharp_attr.hf_hpf_shift=%d\n", sharp_para->manual_sharp_attr.hf_hpf_shift);
	ISP_PRINTF("sharp_para->manual_sharp_attr.mf_hpf_k=%d\n", sharp_para->manual_sharp_attr.mf_hpf_k);
	ISP_PRINTF("sharp_para->manual_sharp_attr.mf_hpf_shift=%d\n", sharp_para->manual_sharp_attr.mf_hpf_shift);
	ISP_PRINTF("sharp_para->manual_sharp_attr.sharp_method=%d\n", sharp_para->manual_sharp_attr.sharp_method);
	ISP_PRINTF("sharp_para->manual_sharp_attr.sharp_skin_detect_enable=%d\n", sharp_para->manual_sharp_attr.sharp_skin_detect_enable);
	ISP_PRINTF("sharp_para->manual_sharp_attr.sharp_skin_gain_th=%d\n", sharp_para->manual_sharp_attr.sharp_skin_gain_th);
	ISP_PRINTF("sharp_para->manual_sharp_attr.sharp_skin_gain_weaken%d\n", sharp_para->manual_sharp_attr.sharp_skin_gain_weaken);

    for (i=0; i<256; i++)
    {
    	ISP_PRINTF("sharp_para->manual_sharp_attr.MF_HPF_LUT[%d]=%d\n", i, sharp_para->manual_sharp_attr.MF_HPF_LUT[i]);
    }

	for (i=0; i<256; i++)
    {
    	ISP_PRINTF("sharp_para->manual_sharp_attr.HF_HPF_LUT[%d]=%d\n", i, sharp_para->manual_sharp_attr.HF_HPF_LUT[i]);
    }

	for (j=0; j<9; j++)
	{
		ISP_PRINTF("sharp_para->linkage_sharp_attr[%d].ysharp_enable=%d\n", j, sharp_para->linkage_sharp_attr[j].ysharp_enable);
		ISP_PRINTF("sharp_para->linkage_sharp_attr[%d].hf_hpf_k=%d\n", j, sharp_para->linkage_sharp_attr[j].hf_hpf_k);
		ISP_PRINTF("sharp_para->linkage_sharp_attr[%d].hf_hpf_shift=%d\n", j, sharp_para->linkage_sharp_attr[j].hf_hpf_shift);
		ISP_PRINTF("sharp_para->linkage_sharp_attr[%d].mf_hpf_k=%d\n", j, sharp_para->linkage_sharp_attr[j].mf_hpf_k);
		ISP_PRINTF("sharp_para->linkage_sharp_attr[%d].mf_hpf_shift=%d\n", j, sharp_para->linkage_sharp_attr[j].mf_hpf_shift);
		ISP_PRINTF("sharp_para->linkage_sharp_attr[%d].sharp_method=%d\n", j, sharp_para->linkage_sharp_attr[j].sharp_method);
		ISP_PRINTF("sharp_para->linkage_sharp_attr[%d].sharp_skin_detect_enable=%d\n", j, sharp_para->linkage_sharp_attr[j].sharp_skin_detect_enable);
		ISP_PRINTF("sharp_para->linkage_sharp_attr[%d].sharp_skin_gain_th=%d\n", j, sharp_para->linkage_sharp_attr[j].sharp_skin_gain_th);
		ISP_PRINTF("sharp_para->linkage_sharp_attr[%d].sharp_skin_gain_weaken=%d\n", j, sharp_para->linkage_sharp_attr[j].sharp_skin_gain_weaken);

        for (i=0; i<256; i++)
        {
           ISP_PRINTF("sharp_para->linkage_sharp_attr[%d].MF_HPF_LUT[%d]=%d\n", j, i, sharp_para->linkage_sharp_attr[j].MF_HPF_LUT[i]);
        }

		for (i=0; i<256; i++)
        {
           ISP_PRINTF("sharp_para->linkage_sharp_attr[%d].HF_HPF_LUT[%d]=%d\n", j, i, sharp_para->linkage_sharp_attr[j].HF_HPF_LUT[i]);
        }
	}

	return 0;
}

static int printk_sharp_ex_para(AK_ISP_SHARP_EX_ATTR *sharp_ex_para)
{
	int i = 0;

	ISP_PRINTF("\n\n\n");

	for (i=0; i<3; i++)
	{
		ISP_PRINTF("sharp_ex_para->hf_HPF[%d]=%d\n", i, sharp_ex_para->hf_HPF[i]);
   	}

	for (i=0; i<6; i++)
	{
		ISP_PRINTF("sharp_ex_para->mf_HPF[%d]=%d\n", i, sharp_ex_para->mf_HPF[i]);
	}

	ISP_PRINTF("sharp_ex_para->sharp_skin_max_th=%d\n", sharp_ex_para->sharp_skin_max_th);
	ISP_PRINTF("sharp_ex_para->sharp_skin_min_th=%d\n", sharp_ex_para->sharp_skin_min_th);
	ISP_PRINTF("sharp_ex_para->sharp_skin_y_max_th=%d\n", sharp_ex_para->sharp_skin_y_max_th);
	ISP_PRINTF("sharp_ex_para->sharp_skin_y_min_th=%d\n", sharp_ex_para->sharp_skin_y_min_th);
	ISP_PRINTF("sharp_ex_para->sharp_skin_v_max_th=%d\n", sharp_ex_para->sharp_skin_v_max_th);
	ISP_PRINTF("sharp_ex_para->sharp_skin_v_min_th=%d\n", sharp_ex_para->sharp_skin_v_min_th);

	return 0;
}

static int printk_nr_3d_para(AK_ISP_3D_NR_ATTR *nr_3d_para)
{
    int i = 0, j = 0;

	ISP_PRINTF("\n\n\n");
	//printk("size =%d\n",sizeof(AK_ISP_3D_NR_ATTR));

	ISP_PRINTF("nr_3d_para->_3d_nr_mode=%d\n", nr_3d_para->_3d_nr_mode);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.uv_min_enable=%d\n", nr_3d_para->manual_3d_nr.uv_min_enable);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.tnr_y_enable=%d\n", nr_3d_para->manual_3d_nr.tnr_y_enable);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.tnr_uv_enable=%d\n", nr_3d_para->manual_3d_nr.tnr_uv_enable);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.updata_ref_y=%d\n", nr_3d_para->manual_3d_nr.updata_ref_y);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.updata_ref_uv=%d\n", nr_3d_para->manual_3d_nr.updata_ref_uv);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.tnr_refFrame_format=%d\n", nr_3d_para->manual_3d_nr.tnr_refFrame_format);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.y_2dnr_enable=%d\n", nr_3d_para->manual_3d_nr.y_2dnr_enable);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.uv_2dnr_enable=%d\n", nr_3d_para->manual_3d_nr.uv_2dnr_enable);

	ISP_PRINTF("nr_3d_para->manual_3d_nr.uvnr_k=%d\n", nr_3d_para->manual_3d_nr.uvnr_k);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.uvlp_k=%d\n", nr_3d_para->manual_3d_nr.uvlp_k);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_uv_k=%d\n", nr_3d_para->manual_3d_nr.t_uv_k);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_uv_minstep=%d\n", nr_3d_para->manual_3d_nr.t_uv_minstep);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_uv_mf_th1=%d\n", nr_3d_para->manual_3d_nr.t_uv_mf_th1);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_uv_mf_th2=%d\n", nr_3d_para->manual_3d_nr.t_uv_mf_th2);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_uv_diffth_k1=%d\n", nr_3d_para->manual_3d_nr.t_uv_diffth_k1);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_uv_diffth_k2=%d\n", nr_3d_para->manual_3d_nr.t_uv_diffth_k2);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_uv_diffth_slop=%d\n", nr_3d_para->manual_3d_nr.t_uv_diffth_slop);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_uv_mc_k=%d\n", nr_3d_para->manual_3d_nr.t_uv_mc_k);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_uv_ac_th=%d\n", nr_3d_para->manual_3d_nr.t_uv_ac_th);

	ISP_PRINTF("nr_3d_para->manual_3d_nr.ynr_calc_k=%d\n", nr_3d_para->manual_3d_nr.ynr_calc_k);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.ynr_k=%d\n", nr_3d_para->manual_3d_nr.ynr_k);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.ynr_diff_shift=%d\n", nr_3d_para->manual_3d_nr.ynr_diff_shift);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.ylp_k=%d\n", nr_3d_para->manual_3d_nr.ylp_k);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_y_th1=%d\n", nr_3d_para->manual_3d_nr.t_y_th1);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_y_k1=%d\n", nr_3d_para->manual_3d_nr.t_y_k1);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_y_k2=%d\n", nr_3d_para->manual_3d_nr.t_y_k2);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_y_kslop=%d\n", nr_3d_para->manual_3d_nr.t_y_kslop);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_y_minstep=%d\n", nr_3d_para->manual_3d_nr.t_y_minstep);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_y_mf_th1=%d\n", nr_3d_para->manual_3d_nr.t_y_mf_th1);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_y_mf_th2=%d\n", nr_3d_para->manual_3d_nr.t_y_mf_th2);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_y_diffth_k1=%d\n", nr_3d_para->manual_3d_nr.t_y_diffth_k1);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_y_diffth_k2=%d\n", nr_3d_para->manual_3d_nr.t_y_diffth_k2);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_y_diffth_slop=%d\n", nr_3d_para->manual_3d_nr.t_y_diffth_slop);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_y_mc_k=%d\n", nr_3d_para->manual_3d_nr.t_y_mc_k);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.t_y_ac_th=%d\n", nr_3d_para->manual_3d_nr.t_y_ac_th);
	ISP_PRINTF("nr_3d_para->manual_3d_nr.md_th=%d\n", nr_3d_para->manual_3d_nr.md_th);
#ifndef CONFIG_CPU_AK3918EV200
	ISP_PRINTF("nr_3d_para->manual_3d_nr.tnr_t_y_ex_k_cfg=%d\n", nr_3d_para->manual_3d_nr.tnr_t_y_ex_k_cfg);
#endif

	for (j=0; j<17; j++)
	{
		ISP_PRINTF("nr_3d_para->manual_3d_nr.ynr_weight_tbl[%d]=%d\n", j, nr_3d_para->manual_3d_nr.ynr_weight_tbl[j]);
	}


	for (i=0; i<9; i++)
	{
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].uv_min_enable=%d\n", i, nr_3d_para->linkage_3d_nr[i].uv_min_enable);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].tnr_y_enable=%d\n", i, nr_3d_para->linkage_3d_nr[i].tnr_y_enable);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].tnr_uv_enable=%d\n", i, nr_3d_para->linkage_3d_nr[i].tnr_uv_enable);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].updata_ref_y=%d\n", i, nr_3d_para->linkage_3d_nr[i].updata_ref_y);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].updata_ref_uv=%d\n", i, nr_3d_para->linkage_3d_nr[i].updata_ref_uv);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].tnr_refFrame_format=%d\n", i, nr_3d_para->linkage_3d_nr[i].tnr_refFrame_format);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].y_2dnr_enable=%d\n", i, nr_3d_para->linkage_3d_nr[i].y_2dnr_enable);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].uv_2dnr_enable=%d\n", i, nr_3d_para->linkage_3d_nr[i].uv_2dnr_enable);

		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].uvnr_k=%d\n", i, nr_3d_para->linkage_3d_nr[i].uvnr_k);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].uvlp_k=%d\n", i, nr_3d_para->linkage_3d_nr[i].uvlp_k);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_uv_k=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_uv_k);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_uv_minstep=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_uv_minstep);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_uv_mf_th1=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_uv_mf_th1);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_uv_mf_th2=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_uv_mf_th2);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_uv_diffth_k1=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_uv_diffth_k1);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_uv_diffth_k2=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_uv_diffth_k2);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_uv_diffth_slop=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_uv_diffth_slop);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_uv_mc_k=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_uv_mc_k);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_uv_ac_th=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_uv_ac_th);

		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].ynr_calc_k=%d\n", i, nr_3d_para->linkage_3d_nr[i].ynr_calc_k);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].ynr_k=%d\n", i, nr_3d_para->linkage_3d_nr[i].ynr_k);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].ynr_diff_shift=%d\n", i, nr_3d_para->linkage_3d_nr[i].ynr_diff_shift);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].ylp_k=%d\n", i, nr_3d_para->linkage_3d_nr[i].ylp_k);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_y_th1=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_y_th1);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_y_k1=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_y_k1);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_y_k2=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_y_k2);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_y_kslop=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_y_kslop);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_y_minstep=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_y_minstep);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_y_mf_th1=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_y_mf_th1);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_y_mf_th2=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_y_mf_th2);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_y_diffth_k1=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_y_diffth_k1);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_y_diffth_k2=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_y_diffth_k2);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_y_diffth_slop=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_y_diffth_slop);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_y_mc_k=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_y_mc_k);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].t_y_ac_th=%d\n", i, nr_3d_para->linkage_3d_nr[i].t_y_ac_th);
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].md_th=%d\n", i, nr_3d_para->linkage_3d_nr[i].md_th);
#ifndef CONFIG_CPU_AK3918EV200
		ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].tnr_t_y_ex_k_cfg=%d\n", i, nr_3d_para->linkage_3d_nr[i].tnr_t_y_ex_k_cfg);
#endif

		for (j=0; j<17; j++)
		{
			ISP_PRINTF("nr_3d_para->linkage_3d_nr[%d].ynr_weight_tbl[%d]=%d\n", i, j, nr_3d_para->linkage_3d_nr[i].ynr_weight_tbl[j]);
		}
	}

	return 0;
}

static int printk_rgb2yuv_para(AK_ISP_RGB2YUV_ATTR *rgb2yuv_para)
{
	ISP_PRINTF("rgb2yuv_para->mode=%d\n", rgb2yuv_para->mode);
	return 0;
}

static int printk_effect_para(AK_ISP_EFFECT_ATTR *effect_para)
{
    ISP_PRINTF("\n\n\n");
	ISP_PRINTF("effect_para->dark_margin_en=%d\n", effect_para->dark_margin_en);
	ISP_PRINTF("effect_para->y_a=%d\n", effect_para->y_a);
	ISP_PRINTF("effect_para->y_b=%d\n", effect_para->y_b);
	ISP_PRINTF("effect_para->uv_a=%d\n", effect_para->uv_a);
	ISP_PRINTF("effect_para->uv_b=%d\n", effect_para->uv_b);

	return 0;
}

static int printk_frame_rate_para(AK_ISP_FRAME_RATE_ATTR *frame_rate_para)
{
    ISP_PRINTF("\n\n\n");
	ISP_PRINTF("frame_rate_para->hight_light_frame_rate=%d\n", frame_rate_para->hight_light_frame_rate);
	ISP_PRINTF("frame_rate_para->hight_light_max_exp_time=%d\n", frame_rate_para->hight_light_max_exp_time);
	ISP_PRINTF("frame_rate_para->hight_light_to_low_light_gain=%d\n", frame_rate_para->hight_light_to_low_light_gain);
	ISP_PRINTF("frame_rate_para->low_light_frame_rate=%d\n", frame_rate_para->low_light_frame_rate);
	ISP_PRINTF("frame_rate_para->low_light_max_exp_time=%d\n", frame_rate_para->low_light_max_exp_time);
	ISP_PRINTF("frame_rate_para->low_light_to_hight_light_gain=%d\n", frame_rate_para->low_light_to_hight_light_gain);

	return 0;
}

static int printk_ae_para(AK_ISP_AE_ATTR *ae_para)
{
	int i = 0, j = 0;

    ISP_PRINTF("\n\n\n");
	ISP_PRINTF("ae_para->exp_time_max=%d\n", (int)ae_para->exp_time_max);
	ISP_PRINTF("ae_para->exp_time_min=%d\n", (int)ae_para->exp_time_min);
	ISP_PRINTF("ae_para->d_gain_max=%d\n", (int)ae_para->d_gain_max);
	ISP_PRINTF("ae_para->d_gain_min=%d\n", (int)ae_para->d_gain_min);
	ISP_PRINTF("ae_para->isp_d_gain_max=%d\n", (int)ae_para->isp_d_gain_max);
	ISP_PRINTF("ae_para->isp_d_gain_min=%d\n", (int)ae_para->isp_d_gain_min);
	ISP_PRINTF("ae_para->a_gain_max=%d\n", (int)ae_para->a_gain_max);
	ISP_PRINTF("ae_para->a_gain_min=%d\n", (int)ae_para->a_gain_min);
	ISP_PRINTF("ae_para->exp_step=%d\n", (int)ae_para->exp_step);
	ISP_PRINTF("ae_para->exp_stable_range=%d\n", (int)ae_para->exp_stable_range);
	ISP_PRINTF("ae_para->target_lumiance=%d\n", (int)ae_para->target_lumiance);
	ISP_PRINTF("ae_para->OE_suppress_en=%d\n", (int)ae_para->OE_suppress_en);
	ISP_PRINTF("ae_para->OE_detect_scope=%d\n", (int)ae_para->OE_detect_scope);
	ISP_PRINTF("ae_para->OE_rate_max=%d\n", (int)ae_para->OE_rate_max);
	ISP_PRINTF("ae_para->OE_rate_min=%d\n", (int)ae_para->OE_rate_min);

	for (i=0; i<10; i++)
	{
		for (j=0; j<2; j++)
		{
			ISP_PRINTF("ae_para->envi_gain_range[%d][%d]=%d\n", i, j, (int)ae_para->envi_gain_range[i][j]);
		}
	}

	for (i=0; i<16; i++)
	{
		ISP_PRINTF("ae_para->hist_weight[%d]=%d\n", i, (int)ae_para->hist_weight[i]);
	}

	return 0;
}

static int printk_mae_para(AK_ISP_MAE_ATTR *mae_para)
{
    ISP_PRINTF("\n\n\n");
	ISP_PRINTF("mae_para->exp_time=%d\n", (int)mae_para->exp_time);
    ISP_PRINTF("mae_para->a_gain=%d\n", (int)mae_para->a_gain);
    ISP_PRINTF("mae_para->d_gain=%d\n", (int)mae_para->d_gain);
    ISP_PRINTF("mae_para->isp_d_gain=%d\n", (int)mae_para->isp_d_gain);

	return 0;
}


static int printk_exp_type_para(AK_ISP_EXP_TYPE *exp_type_para)
{
    ISP_PRINTF("\n\n\n");
	ISP_PRINTF("exp_type_para->exp_type=%d\n", exp_type_para->exp_type);
	return 0;
}

static int printk_awb_para(AK_ISP_AWB_ATTR *awb_para)
{
	int i = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("awb_para->auto_wb_step=%d\n", awb_para->auto_wb_step);
	ISP_PRINTF("awb_para->colortemp_stable_cnt_thresh=%d\n", awb_para->colortemp_stable_cnt_thresh);
	ISP_PRINTF("awb_para->total_cnt_thresh=%d\n", awb_para->total_cnt_thresh);
	ISP_PRINTF("awb_para->y_high=%d\n", awb_para->y_high);
	ISP_PRINTF("awb_para->y_low=%d\n", awb_para->y_low);
	ISP_PRINTF("awb_para->err_est=%d\n", awb_para->err_est);

	for(i=0; i<10; i++)
	{
		ISP_PRINTF("awb_para->gr_low[%d]=%d\n", i, awb_para->gr_low[i]);
		ISP_PRINTF("awb_para->gr_high[%d]=%d\n", i, awb_para->gr_high[i]);
		ISP_PRINTF("awb_para->gb_low[%d]=%d\n", i, awb_para->gb_low[i]);
		ISP_PRINTF("awb_para->gb_high[%d]=%d\n", i, awb_para->gb_high[i]);
		ISP_PRINTF("awb_para->rb_low[%d]=%d\n", i, awb_para->rb_low[i]);
		ISP_PRINTF("awb_para->rb_high[%d]=%d\n", i, awb_para->rb_high[i]);
	}

	for(i=0; i<16; i++)
	{
		ISP_PRINTF("awb_para->g_weight[%d]=%d\n", i, awb_para->g_weight[i]);
	}

	for(i=0; i<10; i++)
	{
		ISP_PRINTF("awb_para->colortemp_envi[%d]=%d\n", i, awb_para->colortemp_envi[i]);
	}

	return 0;
}

static int printk_awb_ex_para(AK_ISP_AWB_EX_ATTR *awb_ex_para)
{
	int i = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("awb_ex_para->awb_ex_ctrl_enable=%d\n", awb_ex_para->awb_ex_ctrl_enable);

	for(i=0; i<10; i++)
	{
	  	ISP_PRINTF("awb_ex_para->awb_ctrl[%d].rgain_max=%d\n", i, awb_ex_para->awb_ctrl[i].rgain_max);
		ISP_PRINTF("awb_ex_para->awb_ctrl[%d].rgain_min=%d\n", i, awb_ex_para->awb_ctrl[i].rgain_min);
		ISP_PRINTF("awb_ex_para->awb_ctrl[%d].ggain_max=%d\n", i, awb_ex_para->awb_ctrl[i].ggain_max);
		ISP_PRINTF("awb_ex_para->awb_ctrl[%d].ggain_min=%d\n", i, awb_ex_para->awb_ctrl[i].ggain_min);
		ISP_PRINTF("awb_ex_para->awb_ctrl[%d].bgain_max=%d\n", i, awb_ex_para->awb_ctrl[i].bgain_max);
		ISP_PRINTF("awb_ex_para->awb_ctrl[%d].bgain_min=%d\n", i, awb_ex_para->awb_ctrl[i].bgain_min);
		ISP_PRINTF("awb_ex_para->awb_ctrl[%d].rgain_ex=%d\n", i, awb_ex_para->awb_ctrl[i].rgain_ex);
		ISP_PRINTF("awb_ex_para->awb_ctrl[%d].bgain_ex=%d\n", i, awb_ex_para->awb_ctrl[i].bgain_ex);
	}

	return 0;
}

static int printk_wb_type_para(AK_ISP_WB_TYPE_ATTR *wb_type_para)
{
    ISP_PRINTF("\n\n\n");
	ISP_PRINTF("wb_type_para->wb_type=%d\n",wb_type_para->wb_type);
	return 0;
}

static int printk_af_para(AK_ISP_AF_ATTR *af_para)
{
    ISP_PRINTF("\n\n\n");
	ISP_PRINTF("af_para->af_th=%d\n", af_para->af_th);
	ISP_PRINTF("af_para->af_win0_left=%d\n", af_para->af_win0_left);
	ISP_PRINTF("af_para->af_win0_right=%d\n", af_para->af_win0_right);
	ISP_PRINTF("af_para->af_win0_top=%d\n", af_para->af_win0_top);
	ISP_PRINTF("af_para->af_win0_bottom=%d\n", af_para->af_win0_bottom);

	ISP_PRINTF("af_para->af_win1_left=%d\n", af_para->af_win1_left);
	ISP_PRINTF("af_para->af_win1_right=%d\n", af_para->af_win1_right);
	ISP_PRINTF("af_para->af_win1_top=%d\n", af_para->af_win1_top);
	ISP_PRINTF("af_para->af_win1_bottom=%d\n", af_para->af_win1_bottom);

	ISP_PRINTF("af_para->af_win2_left=%d\n", af_para->af_win2_left);
	ISP_PRINTF("af_para->af_win2_right=%d\n", af_para->af_win2_right);
	ISP_PRINTF("af_para->af_win2_top=%d\n", af_para->af_win2_top);
	ISP_PRINTF("af_para->af_win2_bottom=%d\n", af_para->af_win2_bottom);

	ISP_PRINTF("af_para->af_win3_left=%d\n", af_para->af_win3_left);
	ISP_PRINTF("af_para->af_win3_right=%d\n", af_para->af_win3_right);
	ISP_PRINTF("af_para->af_win3_top=%d\n", af_para->af_win3_top);
	ISP_PRINTF("af_para->af_win3_bottom=%d\n", af_para->af_win3_bottom);

	ISP_PRINTF("af_para->af_win4_left=%d\n", af_para->af_win4_left);
	ISP_PRINTF("af_para->af_win4_right=%d\n", af_para->af_win4_right);
	ISP_PRINTF("af_para->af_win4_top=%d\n", af_para->af_win4_top);
	ISP_PRINTF("af_para->af_win4_bottom=%d\n", af_para->af_win4_bottom);

    return 0;
}

static int printk_weight_para(AK_ISP_WEIGHT_ATTR *weight_para)
{
	int i = 0;
	int j = 0;

	ISP_PRINTF("\n\n\n");

	for (i=0; i<8; i++)
	{
		for (j=0; j<16; j++)
		{
			ISP_PRINTF("weight_para->zone_weight[%d][%d]=%d\n", i, j, weight_para->zone_weight[i][j]);
		}
	}

	return 0;
}

static int printk_mwb_para(AK_ISP_MWB_ATTR *mwb_para)
{
	 ISP_PRINTF("\n\n\n");
	 ISP_PRINTF("mwb_para->r_gain=%d\n", mwb_para->r_gain);
	 ISP_PRINTF("mwb_para->g_gain=%d\n", mwb_para->g_gain);
	 ISP_PRINTF("mwb_para->b_gain=%d\n", mwb_para->b_gain);
	 ISP_PRINTF("mwb_para->r_offset=%d\n", mwb_para->r_offset);
	 ISP_PRINTF("mwb_para->g_offset=%d\n", mwb_para->g_offset);
	 ISP_PRINTF("mwb_para->b_offset=%d\n", mwb_para->b_offset);

	 return 0;
}

static int printk_main_chan_mask_area_para(AK_ISP_MAIN_CHAN_MASK_AREA_ATTR *mask_area_para)
{
    int i = 0;

	ISP_PRINTF("\n\n\n");

    for (i=0; i<4; i++)
    {
		ISP_PRINTF("main_chan_mask_area_para->mask_area[%d].enable=%d\n", i, mask_area_para->mask_area[i].enable);
		ISP_PRINTF("main_chan_mask_area_para->mask_area[%d].start_xpos=%d\n", i, mask_area_para->mask_area[i].start_xpos);
		ISP_PRINTF("main_chan_mask_area_para->mask_area[%d].start_ypos=%d\n", i, mask_area_para->mask_area[i].start_ypos);
		ISP_PRINTF("main_chan_mask_area_para->mask_area[%d].end_xpos=%d\n", i, mask_area_para->mask_area[i].end_xpos);
		ISP_PRINTF("main_chan_mask_area_para->mask_area[%d].end_ypos=%d\n", i, mask_area_para->mask_area[i].end_ypos);
    }

	return 0;
}

static int printk_sub_chan_mask_area_para(AK_ISP_SUB_CHAN_MASK_AREA_ATTR *mask_area_para)
{
    int i = 0;

	ISP_PRINTF("\n\n\n");

    for (i=0; i<4; i++)
    {
		ISP_PRINTF("sub_chan_mask_area_para->mask_area[%d].enable=%d\n", i, mask_area_para->mask_area[i].enable);
		ISP_PRINTF("sub_chan_mask_area_para->mask_area[%d].start_xpos=%d\n", i, mask_area_para->mask_area[i].start_xpos);
		ISP_PRINTF("sub_chan_mask_area_para->mask_area[%d].start_ypos=%d\n", i, mask_area_para->mask_area[i].start_ypos);
		ISP_PRINTF("sub_chan_mask_area_para->mask_area[%d].end_xpos=%d\n", i, mask_area_para->mask_area[i].end_xpos);
		ISP_PRINTF("sub_chan_mask_area_para->mask_area[%d].end_ypos=%d\n", i, mask_area_para->mask_area[i].end_ypos);
    }

	return 0;
}

static int printk_mask_color_para(AK_ISP_MASK_COLOR_ATTR *mask_color_para)
{
    ISP_PRINTF("\n\n\n");
    ISP_PRINTF("mask_color_para->color_type=%d\n", mask_color_para->color_type);
	ISP_PRINTF("mask_color_para->mk_alpha=%d\n", mask_color_para->mk_alpha);
	ISP_PRINTF("mask_color_para->y_mk_color=%d\n", mask_color_para->y_mk_color);
	ISP_PRINTF("mask_color_para->u_mk_color=%d\n", mask_color_para->u_mk_color);
	ISP_PRINTF("mask_color_para->v_mk_color=%d\n", mask_color_para->v_mk_color);

	return 0;
}

static int printk_af_stat_para(AK_ISP_AF_STAT_INFO *af_stat_para)
{
	int i = 0;

	ISP_PRINTF("\n\n\n");

	for (i=0; i<5; i++)
	{
		ISP_PRINTF("af_stat_para->af_statics[%d]=%d\n", i, (int)af_stat_para->af_statics[i]);
	}

   return 0;
}

static int printk_awb_stat_info_para(AK_ISP_AWB_STAT_INFO *awb_stat_info)
{
   int i = 0;

   ISP_PRINTF("\n\n\n");
   ISP_PRINTF("awb_stat_info->r_gain=%d\n", awb_stat_info->r_gain);
   ISP_PRINTF("awb_stat_info->r_offset=%d\n", awb_stat_info->r_offset);
   ISP_PRINTF("awb_stat_info->g_gain=%d\n", awb_stat_info->g_gain);
   ISP_PRINTF("awb_stat_info->g_offset=%d\n", awb_stat_info->g_offset);
   ISP_PRINTF("awb_stat_info->b_gain=%d\n", awb_stat_info->b_gain);
   ISP_PRINTF("awb_stat_info->b_offset=%d\n", awb_stat_info->b_offset);

   ISP_PRINTF("awb_stat_info->current_colortemp_index=%d\n", awb_stat_info->current_colortemp_index);

   for(i=0; i<10; i++)
   {
       ISP_PRINTF("awb_stat_info->total_R[%d]=%d\n", i, (int)awb_stat_info->total_R[i]);
	   ISP_PRINTF("awb_stat_info->total_G[%d]=%d\n", i, (int)awb_stat_info->total_G[i]);
	   ISP_PRINTF("awb_stat_info->total_B[%d]=%d\n", i, (int)awb_stat_info->total_B[i]);
	   ISP_PRINTF("awb_stat_info->total_cnt[%d]=%d\n", i, (int)awb_stat_info->total_cnt[i]);
	   ISP_PRINTF("awb_stat_info->colortemp_stable_cnt[%d]=%d\n", i,(int)awb_stat_info->colortemp_stable_cnt[i]);
   }

   return 0;
}

static int printk_ae_run_para(AK_ISP_AE_RUN_INFO *ae_run_para)
{
   ISP_PRINTF("\n\n\n");
   ISP_PRINTF("ae_run_para->current_a_gain=%d\n", (int)ae_run_para->current_a_gain);
   ISP_PRINTF("ae_run_para->current_a_gain_step=%d\n", (int)ae_run_para->current_a_gain_step);
   ISP_PRINTF("ae_run_para->current_exp_time=%d\n", (int)ae_run_para->current_exp_time);
   ISP_PRINTF("ae_run_para->current_exp_time_step=%d\n", (int)ae_run_para->current_exp_time_step);
   ISP_PRINTF("ae_run_para->current_d_gain=%d\n", (int)ae_run_para->current_d_gain);
   ISP_PRINTF("ae_run_para->current_d_gain_step=%d\n", (int)ae_run_para->current_d_gain_step);
   ISP_PRINTF("ae_run_para->current_isp_d_gain=%d\n", (int)ae_run_para->current_isp_d_gain);
   ISP_PRINTF("ae_run_para->current_isp_d_gain_step=%d\n", (int)ae_run_para->current_isp_d_gain_step);
   ISP_PRINTF("ae_run_para->current_calc_avg_lumi=%d\n", ae_run_para->current_calc_avg_lumi);
   ISP_PRINTF("ae_run_para->current_calc_avg_compensation_lumi=%d\n", ae_run_para->current_calc_avg_compensation_lumi);
   ISP_PRINTF("ae_run_para->current_darked_flag=%d\n ", ae_run_para->current_darked_flag);

   return 0;
}

static int printk_raw_hist_stat_info(AK_ISP_RAW_HIST_STAT_INFO *raw_hist_stat_info)
{
     int i = 0;

	 ISP_PRINTF("\n\n\n");
	 ISP_PRINTF("raw_g_total=%d\n", (int)raw_hist_stat_info->raw_g_total);

	 for (i=0; i<256; i++)
	 {
	 	ISP_PRINTF("raw_g_hist[%d] = %d\n", i, (int)raw_hist_stat_info->raw_g_hist[i]);
	 }

	 return 0;
}

static int printk_rgb_hist_stat_info(AK_ISP_RGB_HIST_STAT_INFO *rgb_hist_stat_info)
{
     int i = 0;

	 ISP_PRINTF("\n\n\n");
	 ISP_PRINTF("rgb_total=%d\n", (int)rgb_hist_stat_info->rgb_total);

	 for (i=0; i<256; i++)
	 {
	 	ISP_PRINTF("rgb_hist[%d] = %d\n", i, (int)rgb_hist_stat_info->rgb_hist[i]);
	 }

	 return 0;
}

static int printk_yuv_hist_stat_info(AK_ISP_YUV_HIST_STAT_INFO *yuv_hist_stat_info)
{
     int i = 0;

	 ISP_PRINTF("\n\n\n");
	 ISP_PRINTF("y_total=%d\n", (int)yuv_hist_stat_info->y_total);

	 for (i=0; i<256; i++)
	 {
	 	ISP_PRINTF("y_hist[%d] = %d\n", i, (int)yuv_hist_stat_info->y_hist[i]);
	 }

	 return 0;
}

static int printk_raw_hist_para(AK_ISP_RAW_HIST_ATTR *raw_hist_para)
{
    ISP_PRINTF("\n\n\n");
    ISP_PRINTF("raw_hist_para->enable=%d\n", raw_hist_para->enable);
	return 0;
}

static int printk_rgb_hist_para(AK_ISP_RGB_HIST_ATTR *rgb_hist_para)
{
    ISP_PRINTF("\n\n\n");
    ISP_PRINTF("rgb_hist_para->enable=%d\n", rgb_hist_para->enable);
	return 0;
}

static int printk_yuv_hist_para(AK_ISP_YUV_HIST_ATTR *yuv_hist_para)
{
    ISP_PRINTF("\n\n\n");
    ISP_PRINTF("yuv_hist_para->enable=%d\n", yuv_hist_para->enable);
	return 0;
}

static int printk_3d_nr_ref(AK_ISP_3D_NR_REF_ATTR *ref_para)
{
    ISP_PRINTF("\n\n\n");
	ISP_PRINTF("ref_para->yaddr_3d=%d\n", (int)ref_para->yaddr_3d);
	ISP_PRINTF("ref_para->ysize_3d=%d\n", (int)ref_para->ysize_3d);
	ISP_PRINTF("ref_para->uaddr_3d=%d\n", (int)ref_para->uaddr_3d);
	ISP_PRINTF("ref_para->usize_3d=%d\n", (int)ref_para->usize_3d);
	ISP_PRINTF("ref_para->vaddr_3d=%d\n", (int)ref_para->vaddr_3d);
	ISP_PRINTF("ref_para->vsize_3d=%d\n", (int)ref_para->vsize_3d);

	return 0;
}

static int printk_3d_nr_stat_info(AK_ISP_3D_NR_STAT_INFO *nr_3d_stat_info)
{
	int i = 0, j = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("nr_3d_stat_info->MD_stat_max=%d\n", nr_3d_stat_info->MD_stat_max);
	ISP_PRINTF("nr_3d_stat_info->MD_level=%d\n", nr_3d_stat_info->MD_level);

	for(i=0; i<16; i++)
	{
		for(j=0; j<32; j++)
		{
			ISP_PRINTF("nr_3d_stat_info->MD_stat[%d][%d]=%d\n", i, j, nr_3d_stat_info->MD_stat[i][j]);
		}
	}

	return 0;
}


static int printk_misc_para(AK_ISP_MISC_ATTR *misc_para)
{
	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("misc_para->hsyn_pol=%d\n", misc_para->hsyn_pol);
	ISP_PRINTF("misc_para->vsync_pol=%d\n", misc_para->vsync_pol);
	ISP_PRINTF("misc_para->pclk_pol=%d\n", misc_para->pclk_pol);
	ISP_PRINTF("misc_para->test_pattern_en=%d\n", misc_para->test_pattern_en);
	ISP_PRINTF("misc_para->test_pattern_cfg=%d\n", misc_para->test_pattern_cfg);
	ISP_PRINTF("misc_para->cfa_mode=%d\n", misc_para->cfa_mode);
	ISP_PRINTF("misc_para->inputdataw=%d\n", misc_para->inputdataw);
	ISP_PRINTF("misc_para->one_line_cycle=%d\n", misc_para->one_line_cycle);
	ISP_PRINTF("misc_para->hblank_cycle=%d\n", misc_para->hblank_cycle);
	ISP_PRINTF("misc_para->frame_start_delay_en=%d\n", misc_para->frame_start_delay_en);
	ISP_PRINTF("misc_para->frame_start_delay_num=%d\n", misc_para->frame_start_delay_num);
	ISP_PRINTF("misc_para->flip_en=%d\n", misc_para->flip_en);
	ISP_PRINTF("misc_para->mirror_en=%d\n", misc_para->mirror_en);
#ifndef CONFIG_CPU_AK3918EV200
	ISP_PRINTF("misc_para->twoframe_merge_en=%d\n", misc_para->twoframe_merge_en);
	ISP_PRINTF("misc_para->mipi_line_end_sel=%d\n", misc_para->mipi_line_end_sel);
	ISP_PRINTF("misc_para->mipi_line_end_cnt_en_cfg=%d\n", misc_para->mipi_line_end_cnt_en_cfg);
	ISP_PRINTF("misc_para->mipi_count_time=%d\n", misc_para->mipi_count_time);
#endif

	return 0;
}


static int printk_y_gamma_para(AK_ISP_Y_GAMMA_ATTR *y_gamma_para)
{
	int i = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("y_gamma_para->ygamma_uv_adjust_enable=%d\n", y_gamma_para->ygamma_uv_adjust_enable);
	ISP_PRINTF("y_gamma_para->ygamma_uv_adjust_level=%d\n", y_gamma_para->ygamma_uv_adjust_level);
	ISP_PRINTF("y_gamma_para->ygamma_cnoise_yth1=%d\n", y_gamma_para->ygamma_cnoise_yth1);
	ISP_PRINTF("y_gamma_para->ygamma_cnoise_yth2=%d\n", y_gamma_para->ygamma_cnoise_yth2);
	ISP_PRINTF("y_gamma_para->ygamma_cnoise_slop=%d\n", y_gamma_para->ygamma_cnoise_slop);
	ISP_PRINTF("y_gamma_para->ygamma_cnoise_gain=%d\n", y_gamma_para->ygamma_cnoise_gain);

	for (i=0; i<129; i++)
	{
		ISP_PRINTF("y_gamma_para->ygamma[%d]=%d\n", i, y_gamma_para->ygamma[i]);
	}

	return 0;
}


static int printk_hue_para(AK_ISP_HUE_ATTR *hue_para)
{
	int i = 0, j = 0;

	ISP_PRINTF("\n\n\n");
	ISP_PRINTF("hue_para->hue_mode=%d\n", hue_para->hue_mode);
	ISP_PRINTF("hue_para->manual_hue.hue_sat_en=%d\n", hue_para->manual_hue.hue_sat_en);

	for(i=0; i<65; i++)
	{
		ISP_PRINTF("hue_para->manual_hue.hue_lut_a[%d]=%d\n", i, hue_para->manual_hue.hue_lut_a[i]);
	}

	for(i=0; i<65; i++)
	{
		ISP_PRINTF("hue_para->manual_hue.hue_lut_b[%d]=%d\n", i, hue_para->manual_hue.hue_lut_b[i]);
	}

	for(i=0; i<65; i++)
	{
		ISP_PRINTF("hue_para->manual_hue.hue_lut_s[%d]=%d\n", i, hue_para->manual_hue.hue_lut_s[i]);
	}

	for(j=0; j<4; j++)
	{
		ISP_PRINTF("hue_para->hue[%d].hue_sat_en=%d\n", j, hue_para->hue[j].hue_sat_en);

		for(i=0; i<65; i++)
		{
			ISP_PRINTF("hue_para->hue[%d].hue_lut_a[%d]=%d\n", j, i, hue_para->hue[j].hue_lut_a[i]);
		}

		for(i=0; i<65; i++)
		{
			ISP_PRINTF("hue_para->hue[%d].hue_lut_b[%d]=%d\n", j, i, hue_para->hue[j].hue_lut_b[i]);
		}

		for(i=0; i<65; i++)
		{
			ISP_PRINTF("hue_para->hue[%d].hue_lut_s[%d]=%d\n", j, i, hue_para->hue[j].hue_lut_s[i]);
		}
	}

	return 0;
}


/* Whether the frame interrupt has yet to apply the last context set. */
static bool akisp_osd_pending(int out)
{
	return out == AKISP_OSD_MAIN ? ak_isp_vpp_mainchn_osdmem_useok() :
				       ak_isp_vpp_subchn_osdmem_useok();
}

static void akisp_osd_set_mem(int out, int chn, struct akisp_osd_mem *m)
{
	AK_ISP_OSD_MEM_ATTR mem = {
		.chn = chn,
		.dma_paddr = (T_U8 *)(uintptr_t)m->pa,
		.dma_vaddr = m->va,
		.size = m->size,
	};

	if (out == AKISP_OSD_MAIN)
		ak_isp_vpp_set_main_channel_osd_mem_attr(&mem);
	else
		ak_isp_vpp_set_sub_channel_osd_mem_attr(&mem);
}

static int akisp_osd_set(int out, AK_ISP_OSD_CONTEXT_ATTR *k)
{
	return out == AKISP_OSD_MAIN ?
		ak_isp_vpp_set_main_channel_osd_context_attr(k) :
		ak_isp_vpp_set_sub_channel_osd_context_attr(k);
}

/*
 * AK_ISP_USER_CID_SET_{MAIN,SUB}_CHANNEL_OSD_CONTEXT_ATTR. The vendor's
 * handler gave the core the user pointer to copy from; the bitmap is copied
 * in here first, and nothing the hardware reads changes until it is. Called
 * with priv->lock held, while capturing.
 */
static int akisp_osd_set_context(int out, const void __user *uarg)
{
	struct isp_osd_context_attr u;
	AK_ISP_OSD_CONTEXT_ATTR k = { 0 };
	struct akisp_osd_mem *m;
	int out_w = 0, out_h = 0;
	dma_addr_t new_pa = 0;
	void *new_va = NULL;
	size_t bytes, size;
	unsigned long flags;
	void *bitmap;
	int ret;

	if (copy_from_user(&u, uarg, sizeof(u)))
		return -EFAULT;
	if ((unsigned int)u.chn >= AKISP_OSD_REGIONS)
		return -EINVAL;
	m = &priv->osd[out][u.chn];

	/* A replaced allocation is freed once the interrupt has moved off it. */
	if (m->retired_va && !akisp_osd_pending(out)) {
		dma_free_coherent(NULL, m->retired_size, m->retired_va,
				  m->retired_pa);
		m->retired_va = NULL;
	}

	k.chn = u.chn;
	if (!u.enable) {
		/* Off needs no memory: the core only clears the enable. */
		local_irq_save(flags);
		ret = akisp_osd_set(out, &k);
		local_irq_restore(flags);
		return ret ? -EIO : 0;
	}

	if (out == AKISP_OSD_MAIN)
		ak_isp_vo_get_main_channel_scale(&out_w, &out_h);
	else
		ak_isp_vo_get_sub_channel_scale(&out_w, &out_h);
	/*
	 * Even sizes and positions, as Anyka's own OSD library demands, inside
	 * the output and within the core's 13-bit coordinates. Each sum is
	 * compared as a difference, so nothing here can wrap.
	 */
	if (out_w <= 0 || out_h <= 0 || out_w > 8192 || out_h > 8192 ||
	    !u.osd_width || !u.osd_height ||
	    u.osd_width > (unsigned int)out_w ||
	    u.osd_height > (unsigned int)out_h ||
	    u.start_xpos > (unsigned int)out_w - u.osd_width ||
	    u.start_ypos > (unsigned int)out_h - u.osd_height ||
	    (u.osd_width | u.osd_height | u.start_xpos | u.start_ypos) & 1 ||
	    u.alpha > 15)
		return -EINVAL;

	/* at most 8192 * 8192 / 2, so this fits */
	bytes = (size_t)u.osd_width * u.osd_height / 2;
	bitmap = vmalloc(bytes);
	if (!bitmap)
		return -ENOMEM;
	if (copy_from_user(bitmap, (const void __user *)u.osd_context_addr,
			   bytes)) {
		vfree(bitmap);
		return -EFAULT;
	}

	/* Room for the region in each half; memory only ever grows. */
	size = PAGE_ALIGN(2 * bytes);
	if (m->size < size) {
		/* Still read by the hardware, and nowhere to keep a second one. */
		if (m->retired_va) {
			vfree(bitmap);
			return -EBUSY;
		}
		new_va = dma_alloc_coherent(NULL, size, &new_pa, GFP_KERNEL);
		if (!new_va) {
			vfree(bitmap);
			return -ENOMEM;
		}
	}

	k.osd_context_addr = bitmap;
	k.osd_width = u.osd_width;
	k.osd_height = u.osd_height;
	k.start_xpos = u.start_xpos;
	k.start_ypos = u.start_ypos;
	k.alpha = u.alpha;
	k.enable = 1;
	/*
	 * The new memory and the context that points the hardware at it go in
	 * together: the frame interrupt reads both (ak_cam_irq() runs the
	 * core's commit), and these parts have one CPU. Until it commits, the
	 * old allocation is the one the hardware reads, so it is kept.
	 */
	local_irq_save(flags);
	if (new_va) {
		if (m->va) {
			m->retired_va = m->va;
			m->retired_pa = m->pa;
			m->retired_size = m->size;
		}
		m->va = new_va;
		m->pa = new_pa;
		m->size = size;
		akisp_osd_set_mem(out, u.chn, m);
	}
	ret = akisp_osd_set(out, &k);
	local_irq_restore(flags);
	vfree(bitmap);
	return ret ? -EIO : 0;
}

static long akisp_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	long ret = 0;

	/* Capture queues own geometry, DMA buffers and ISP start/stop. */
	switch (cmd) {
	case AK_ISP_INIT_SENSOR_DEV:
	case AK_ISP_SET_3D_NR_REF:
	case AK_ISP_SET_3D_NR_PHYADDR:
	case AK_ISP_SET_USER_PARAMS:
	case AK_ISP_SET_ISP_CAPTURING:
		return -ENOTTY;
	}

	if (cmd == AK_ISP_SET_TUNING_STYLE) {
		unsigned int style;
		int (*set_style)(void *context, unsigned int style);
		void *context;

		if (copy_from_user(&style, (void __user *)arg, sizeof(style)))
			return -EFAULT;
		mutex_lock(&priv->lock);
		if (!priv->capture_users || !priv->prepared || !priv->set_style) {
			mutex_unlock(&priv->lock);
			return -ENODEV;
		}
		if (style >= priv->tuning.style_count) {
			mutex_unlock(&priv->lock);
			return -EINVAL;
		}
		set_style = priv->set_style;
		context = priv->capture_context;
		priv->style_calls++;
		mutex_unlock(&priv->lock);
		/* The capture mutex must precede the ISP control mutex. */
		ret = set_style(context, style);
		mutex_lock(&priv->lock);
		if (!--priv->style_calls)
			wake_up_all(&priv->style_wq);
		mutex_unlock(&priv->lock);
		return ret;
	}

	mutex_lock(&priv->lock);
	if (!priv->capture_users || !priv->prepared) {
		ret = -ENODEV;
		goto fini;
	}
	switch(cmd)
	{
	case AK_ISP_GET_TUNING_STYLE:
		if (copy_to_user((void __user *)arg, &priv->tuning_style,
				 sizeof(priv->tuning_style)))
			ret = -EFAULT;
		break;
	case AK_ISP_VP_SET_BLC:
		{
			AK_ISP_BLC_ATTR  *blc_para;
			blc_para = kmalloc(sizeof(AK_ISP_BLC_ATTR),GFP_KERNEL);
			if (!blc_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(blc_para,0,sizeof(AK_ISP_BLC_ATTR));
			if(copy_from_user(blc_para,(AK_ISP_BLC_ATTR *)arg, sizeof(AK_ISP_BLC_ATTR)))
			{
				ret = -EFAULT;
				kfree(blc_para);
				goto fini;
			}
			ak_isp_vp_set_blc_attr(blc_para);
			printk_blc(blc_para);
			kfree(blc_para);
		}
		break;
	case AK_ISP_VP_GET_BLC:
		{
			AK_ISP_BLC_ATTR  *blc_para;
			blc_para = kmalloc(sizeof(AK_ISP_BLC_ATTR),GFP_KERNEL);
			if (!blc_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(blc_para,0,sizeof(AK_ISP_BLC_ATTR));
			ak_isp_vp_get_blc_attr(blc_para);
			if(copy_to_user((AK_ISP_BLC_ATTR *)arg,blc_para, sizeof(AK_ISP_BLC_ATTR))){
			    ret = -EFAULT;
			    kfree(blc_para);
			    goto fini;
			}
			printk_blc(blc_para);
			kfree(blc_para);
		}
		break;

	case AK_ISP_VP_SET_LSC:
		{
			AK_ISP_LSC_ATTR  *lsc_para;
			lsc_para = kmalloc(sizeof(AK_ISP_LSC_ATTR),GFP_KERNEL);
			if (!lsc_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(lsc_para,0,sizeof(AK_ISP_LSC_ATTR));
			if(copy_from_user(lsc_para,(AK_ISP_LSC_ATTR *)arg, sizeof(AK_ISP_LSC_ATTR))){
			    ret = -EFAULT;
			    kfree(lsc_para);
			    goto fini;
			}
			ak_isp_vp_set_lsc_attr(lsc_para);
			printk_lsc(lsc_para);
			kfree(lsc_para);
		}
		break;
	case AK_ISP_VP_GET_LSC:
		{
			AK_ISP_LSC_ATTR  *lsc_para;
			lsc_para = kmalloc(sizeof(AK_ISP_LSC_ATTR),GFP_KERNEL);
			if (!lsc_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_lsc_attr(lsc_para);
			if(copy_to_user((AK_ISP_LSC_ATTR *)arg,lsc_para,sizeof(AK_ISP_LSC_ATTR))){
			    ret = -EFAULT;
			    kfree(lsc_para);
			    goto fini;
			}
			printk_lsc(lsc_para);
			kfree(lsc_para);
		}
		break;

	case AK_ISP_VP_SET_GB:
		{
			AK_ISP_GB_ATTR   *gb_para;
			gb_para = kmalloc(sizeof(AK_ISP_GB_ATTR),GFP_KERNEL);
			if (!gb_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(gb_para,0,sizeof(AK_ISP_GB_ATTR));
			if(copy_from_user(gb_para,(AK_ISP_GB_ATTR *)arg, sizeof(AK_ISP_GB_ATTR))){
			    ret = -EFAULT;
			    kfree(gb_para);
			    goto fini;
			}
			ak_isp_vp_set_gb_attr(gb_para);
			printk_gb(gb_para);
			kfree(gb_para);
		}
		break;
	case AK_ISP_VP_GET_GB:
		{
			AK_ISP_GB_ATTR   *gb_para;
			gb_para = kmalloc(sizeof(AK_ISP_GB_ATTR),GFP_KERNEL);
			if (!gb_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_gb_attr(gb_para);
			if(copy_to_user((AK_ISP_GB_ATTR *)arg,gb_para,sizeof(AK_ISP_GB_ATTR))){
			    ret = -EFAULT;
			    kfree(gb_para);
			    goto fini;
			}
			printk_gb(gb_para);
			kfree(gb_para);
		}
		break;

	case AK_ISP_VP_SET_RAW_LUT:
		{
			AK_ISP_RAW_LUT_ATTR *raw_lut_para;
			raw_lut_para = kmalloc(sizeof(AK_ISP_RAW_LUT_ATTR),GFP_KERNEL);
			if (!raw_lut_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(raw_lut_para,0,sizeof(AK_ISP_RAW_LUT_ATTR));
			if(copy_from_user(raw_lut_para,(AK_ISP_RAW_LUT_ATTR *)arg, sizeof(AK_ISP_RAW_LUT_ATTR))){
			    ret = -EFAULT;
			    kfree(raw_lut_para);
			    goto fini;
			}
			ak_isp_vp_set_raw_lut_attr(raw_lut_para);
			printk_raw_lut(raw_lut_para);
			kfree(raw_lut_para);
		}
		break;
	case AK_ISP_VP_GET_RAW_LUT:
		{
			AK_ISP_RAW_LUT_ATTR *raw_lut_para;
		    raw_lut_para = kmalloc(sizeof(AK_ISP_RAW_LUT_ATTR),GFP_KERNEL);
			if (!raw_lut_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_raw_lut_attr(raw_lut_para);
			if(copy_to_user((AK_ISP_RAW_LUT_ATTR *)arg,raw_lut_para, sizeof(AK_ISP_RAW_LUT_ATTR))){
			    ret = -EFAULT;
			    kfree(raw_lut_para);
			    goto fini;
			}
			printk_raw_lut(raw_lut_para);
			kfree(raw_lut_para);
		}
		break;

	case AK_ISP_VP_SET_RAW_NR1:
		{
			AK_ISP_NR1_ATTR    *nr1_para;
			nr1_para = kmalloc(sizeof(AK_ISP_NR1_ATTR),GFP_KERNEL);
			if (!nr1_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(nr1_para,0,sizeof(AK_ISP_NR1_ATTR));
			if(copy_from_user(nr1_para,(AK_ISP_NR1_ATTR *)arg, sizeof(AK_ISP_NR1_ATTR))){
			    ret = -EFAULT;
			    kfree(nr1_para);
			    goto fini;
			}
			ak_isp_vp_set_nr1_attr(nr1_para);
			printk_nr1_para(nr1_para);
			kfree(nr1_para);
		}
		break;
	case AK_ISP_VP_GET_RAW_NR1:
		{
			AK_ISP_NR1_ATTR    *nr1_para;
			nr1_para = kmalloc(sizeof(AK_ISP_NR1_ATTR),GFP_KERNEL);
			if (!nr1_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_nr1_attr(nr1_para);
			if(copy_to_user((AK_ISP_NR1_ATTR *)arg, nr1_para, sizeof(AK_ISP_NR1_ATTR))){
			    ret = -EFAULT;
			    kfree(nr1_para);
			    goto fini;
			}
			printk_nr1_para(nr1_para);
			kfree(nr1_para);
		}
		break;

	case AK_ISP_VP_SET_DEMO:
		{
			AK_ISP_DEMO_ATTR   *demo_para;
			demo_para = kmalloc(sizeof(AK_ISP_DEMO_ATTR),GFP_KERNEL);
			if (!demo_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(demo_para,0,sizeof(AK_ISP_DEMO_ATTR));
			if(copy_from_user(demo_para,(AK_ISP_DEMO_ATTR *)arg, sizeof(AK_ISP_DEMO_ATTR))){
			    ret = -EFAULT;
			    kfree(demo_para);
			    goto fini;
			}
			ak_isp_vp_set_demo_attr(demo_para);
			printk_demo_para(demo_para);
			kfree(demo_para);
		}
		break;
	case AK_ISP_VP_GET_DEMO:
		{
			AK_ISP_DEMO_ATTR   *demo_para;
			demo_para = kmalloc(sizeof(AK_ISP_DEMO_ATTR),GFP_KERNEL);
			if (!demo_para){
				ret = -ENOMEM;
				goto fini;
			}
		    ak_isp_vp_get_demo_attr(demo_para);
			if(copy_to_user((AK_ISP_DEMO_ATTR *)arg,demo_para, sizeof(AK_ISP_DEMO_ATTR))){
			    ret = -EFAULT;
			    kfree(demo_para);
			    goto fini;
			}
			printk_demo_para(demo_para);
			kfree(demo_para);
		}
		break;

   case AK_ISP_SET_DPC:
   		{
	   		AK_ISP_DDPC_ATTR  *dpc_para;
			dpc_para = kmalloc(sizeof(AK_ISP_DDPC_ATTR),GFP_KERNEL);
			if (!dpc_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(dpc_para,0,sizeof(AK_ISP_DDPC_ATTR));
			if(copy_from_user(dpc_para,(AK_ISP_DDPC_ATTR *)arg, sizeof(AK_ISP_DDPC_ATTR)))
			{
			    ret = -EFAULT;
			    kfree(dpc_para);
			    goto fini;
			}
			ak_isp_vp_set_dpc_attr(dpc_para);
			printk_dpc(dpc_para);
			kfree(dpc_para);
   		}
		break;
	case AK_ISP_GET_DPC:
		{
			AK_ISP_DDPC_ATTR  *dpc_para;
			dpc_para = kmalloc(sizeof(AK_ISP_DDPC_ATTR),GFP_KERNEL);
			if (!dpc_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_dpc_attr(dpc_para);
			if(copy_to_user((AK_ISP_DDPC_ATTR *)arg,dpc_para, sizeof(AK_ISP_DDPC_ATTR))){
			    ret = -EFAULT;
			    kfree(dpc_para);
			    goto fini;
			}
			printk_dpc(dpc_para);
			kfree(dpc_para);
		}
		break;

	case AK_ISP_SET_CCM:
		{
			AK_ISP_CCM_ATTR    *ccm_para;
			ccm_para = kmalloc(sizeof(AK_ISP_CCM_ATTR),GFP_KERNEL);
			if (!ccm_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(ccm_para,0,sizeof(AK_ISP_CCM_ATTR));
			if(copy_from_user(ccm_para,(AK_ISP_CCM_ATTR *)arg, sizeof(AK_ISP_CCM_ATTR))){
			    ret = -EFAULT;
			    kfree(ccm_para);
			    goto fini;
			}
			ak_isp_vp_set_ccm_attr(ccm_para);
			printk_ccm_para(ccm_para);
			kfree(ccm_para);
		}
		break;
	case AK_ISP_GET_CCM:
		{
			AK_ISP_CCM_ATTR    *ccm_para;
			ccm_para = kmalloc(sizeof(AK_ISP_CCM_ATTR),GFP_KERNEL);
			if (!ccm_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_ccm_attr(ccm_para);
			if(copy_to_user((AK_ISP_CCM_ATTR *)arg,ccm_para,sizeof(AK_ISP_CCM_ATTR))){
			    ret = -EFAULT;
			    kfree(ccm_para);
			    goto fini;
			}
			printk_ccm_para(ccm_para);
			kfree(ccm_para);
		}
		break;

    case AK_ISP_SET_RGB_GAMMA:
		{
			AK_ISP_RGB_GAMMA_ATTR *rgb_gamma_para;
			rgb_gamma_para = kmalloc(sizeof(AK_ISP_RGB_GAMMA_ATTR),GFP_KERNEL);
			if (!rgb_gamma_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(rgb_gamma_para,0,sizeof(AK_ISP_RGB_GAMMA_ATTR));
			if(copy_from_user(rgb_gamma_para,(AK_ISP_RGB_GAMMA_ATTR *)arg, sizeof(AK_ISP_RGB_GAMMA_ATTR)))
			{
			    ret = -EFAULT;
			    kfree(rgb_gamma_para);
			    goto fini;
			}
			ak_isp_vp_set_rgb_gamma_attr(rgb_gamma_para);
			printk_rgb_gamma_para(rgb_gamma_para);
			kfree(rgb_gamma_para);
    	}
		break;
	case AK_ISP_GET_RGB_GAMMA:
		{
			AK_ISP_RGB_GAMMA_ATTR *rgb_gamma_para;
			rgb_gamma_para = kmalloc(sizeof(AK_ISP_RGB_GAMMA_ATTR),GFP_KERNEL);
			if (!rgb_gamma_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_rgb_gamma_attr(rgb_gamma_para);
			if(copy_to_user((AK_ISP_RGB_GAMMA_ATTR *)arg,rgb_gamma_para, sizeof(AK_ISP_RGB_GAMMA_ATTR))){
			    ret = -EFAULT;
			    kfree(rgb_gamma_para);
			    goto fini;
			}
			printk_rgb_gamma_para(rgb_gamma_para);
			kfree(rgb_gamma_para);
		}
		break;

	case AK_ISP_SET_WDR:
		{
			AK_ISP_WDR_ATTR       *wdr_para;
			wdr_para = kmalloc(sizeof(AK_ISP_WDR_ATTR),GFP_KERNEL);
			if (!wdr_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(wdr_para,0,sizeof(AK_ISP_WDR_ATTR));
			if(copy_from_user(wdr_para,(AK_ISP_WDR_ATTR *)arg, sizeof(AK_ISP_WDR_ATTR))){
			    ret = -EFAULT;
			    kfree(wdr_para);
			    goto fini;
			}
			ak_isp_vp_set_wdr_attr(wdr_para);
			printk_wdr_para(wdr_para);
			kfree(wdr_para);
		}
		break;
	case AK_ISP_GET_WDR:
		{
			AK_ISP_WDR_ATTR       *wdr_para;
			wdr_para = kmalloc(sizeof(AK_ISP_WDR_ATTR),GFP_KERNEL);
			if (!wdr_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_wdr_attr(wdr_para);
			if(copy_to_user((AK_ISP_WDR_ATTR *)arg,wdr_para, sizeof(AK_ISP_WDR_ATTR))){
			    ret = -EFAULT;
			    kfree(wdr_para);
			    goto fini;
			}
			printk_wdr_para(wdr_para);
			kfree(wdr_para);
		}
		break;

	case AK_ISP_SET_SHARP:
		{
			AK_ISP_SHARP_ATTR   *sharp_para;
			sharp_para = kmalloc(sizeof(AK_ISP_SHARP_ATTR),GFP_KERNEL);
			if (!sharp_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(sharp_para,0,sizeof(AK_ISP_SHARP_ATTR));
			if(copy_from_user(sharp_para,(AK_ISP_SHARP_ATTR *)arg, sizeof(AK_ISP_SHARP_ATTR))){
			    ret = -EFAULT;
			    kfree(sharp_para);
			    goto fini;
			}
			ak_isp_vp_set_sharp_attr(sharp_para);
			printk_sharp_para(sharp_para);
			kfree(sharp_para);
		}
		break;

	case AK_ISP_GET_SHARP:
		{
			AK_ISP_SHARP_ATTR   *sharp_para;
			sharp_para = kmalloc(sizeof(AK_ISP_SHARP_ATTR),GFP_KERNEL);
			if (!sharp_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_sharp_attr(sharp_para);
			if(copy_to_user((AK_ISP_SHARP_ATTR *)arg,sharp_para, sizeof(AK_ISP_SHARP_ATTR))){
			    ret = -EFAULT;
			    kfree(sharp_para);
			    goto fini;
			}
			printk_sharp_para(sharp_para);
			kfree(sharp_para);
		}
		break;

	case AK_ISP_SET_SHARP_EX:
		{
			AK_ISP_SHARP_EX_ATTR *sharp_ex_para;
			sharp_ex_para = kmalloc(sizeof(AK_ISP_SHARP_EX_ATTR),GFP_KERNEL);
			if (!sharp_ex_para){
				ret = -ENOMEM;
				goto fini;
			}
			if(copy_from_user(sharp_ex_para,(AK_ISP_SHARP_EX_ATTR *)arg, sizeof(AK_ISP_SHARP_EX_ATTR)))
			{
			    ret = -EFAULT;
			    kfree(sharp_ex_para);
			    goto fini;
			}
			ak_isp_vp_set_sharp_ex_attr(sharp_ex_para);
			printk_sharp_ex_para(sharp_ex_para);
			kfree(sharp_ex_para);
		}
		break;
	case AK_ISP_GET_SHARP_EX:
		{
			AK_ISP_SHARP_EX_ATTR *sharp_ex_para;
			sharp_ex_para = kmalloc(sizeof(AK_ISP_SHARP_EX_ATTR),GFP_KERNEL);
			if (!sharp_ex_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_sharp_ex_attr(sharp_ex_para);
			if(copy_to_user((AK_ISP_SHARP_EX_ATTR *)arg,sharp_ex_para, sizeof(AK_ISP_SHARP_EX_ATTR))){
			    ret = -EFAULT;
			    kfree(sharp_ex_para);
			    goto fini;
			}
			printk_sharp_ex_para(sharp_ex_para);
			kfree(sharp_ex_para);
		}
		break;

	case AK_ISP_SET_Y_NR2:
		{
			AK_ISP_NR2_ATTR     *nr2_para;
			nr2_para = kmalloc(sizeof(AK_ISP_NR2_ATTR),GFP_KERNEL);
			if (!nr2_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(nr2_para,0,sizeof(AK_ISP_NR2_ATTR));
			if(copy_from_user(nr2_para,(AK_ISP_NR2_ATTR *)arg, sizeof(AK_ISP_NR2_ATTR))){
			    ret = -EFAULT;
			    kfree(nr2_para);
			    goto fini;
			}
			ak_isp_vp_set_nr2_attr(nr2_para);
			printk_nr2_para(nr2_para);
			kfree(nr2_para);
		}
		break;
	case AK_ISP_GET_Y_NR2:
		{
			AK_ISP_NR2_ATTR     *nr2_para;
			nr2_para = kmalloc(sizeof(AK_ISP_NR2_ATTR),GFP_KERNEL);
			if (!nr2_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_nr2_attr(nr2_para);
			if(copy_to_user((AK_ISP_NR2_ATTR *)arg,nr2_para, sizeof(AK_ISP_NR2_ATTR))){
			    ret = -EFAULT;
			    kfree(nr2_para);
			    goto fini;
			}
			printk_nr2_para(nr2_para);
			kfree(nr2_para);
		}
		break;

	case AK_ISP_SET_3D_NR:
		{
			AK_ISP_3D_NR_ATTR    *nr_3d_para;
			nr_3d_para = kmalloc(sizeof(AK_ISP_3D_NR_ATTR),GFP_KERNEL);
			if (!nr_3d_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(nr_3d_para,0,sizeof(AK_ISP_3D_NR_ATTR));
			if(copy_from_user(nr_3d_para,(AK_ISP_3D_NR_ATTR *)arg, sizeof(AK_ISP_3D_NR_ATTR))){
			    ret = -EFAULT;
			    kfree(nr_3d_para);
			    goto fini;
			}
			ak_isp_vp_set_3d_nr_attr(nr_3d_para);
			printk_nr_3d_para(nr_3d_para);
			kfree(nr_3d_para);
		}
		break;
	case AK_ISP_GET_3D_NR:
		{
			AK_ISP_3D_NR_ATTR    *nr_3d_para;
			nr_3d_para = kmalloc(sizeof(AK_ISP_3D_NR_ATTR),GFP_KERNEL);
			if (!nr_3d_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(nr_3d_para,0,sizeof(AK_ISP_3D_NR_ATTR));
			ak_isp_vp_get_3d_nr_attr(nr_3d_para);
			if(copy_to_user((AK_ISP_3D_NR_ATTR *)arg,nr_3d_para, sizeof(AK_ISP_3D_NR_ATTR))){
			    ret = -EFAULT;
			    kfree(nr_3d_para);
			    goto fini;
			}
			printk_nr_3d_para(nr_3d_para);
			kfree(nr_3d_para);
		}
		break;


	case AK_ISP_GET_3D_NR_REF:
		{
			AK_ISP_3D_NR_REF_ATTR *nr_3d_ref_para;
			nr_3d_ref_para = kmalloc(sizeof(AK_ISP_3D_NR_REF_ATTR),GFP_KERNEL);
			if (!nr_3d_ref_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_3d_nr_ref_addr(nr_3d_ref_para);
			if(copy_to_user((AK_ISP_3D_NR_REF_ATTR *)arg,nr_3d_ref_para, sizeof(AK_ISP_3D_NR_REF_ATTR))){
			    ret = -EFAULT;
			    kfree(nr_3d_ref_para);
			    goto fini;
			}
			printk_3d_nr_ref(nr_3d_ref_para);
			kfree(nr_3d_ref_para);
		}
		break;
	case AK_ISP_GET_3D_NR_STAT_INFO:
		{
			AK_ISP_3D_NR_STAT_INFO  *nr_3d_stat_info;
			void *yuv_paddr, *mdinfo, *MD_stat = NULL;
			int md_sz = 24*32*2;
			int flip_en, mirror_en, height_block_num;
			int i,j;
			nr_3d_stat_info= kmalloc(sizeof(AK_ISP_3D_NR_STAT_INFO),GFP_KERNEL);
			if (!nr_3d_stat_info){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_3d_nr_stat_info(nr_3d_stat_info);

			ak_isp_get_yuvaddr_and_mdinfo(-1, &yuv_paddr, &mdinfo);
			ak_isp_get_flip_mirror(&flip_en, &mirror_en, &height_block_num);

			/* cat to nr_3d_stat_info struct */
			MD_stat = (void *)nr_3d_stat_info->MD_stat;

			if (flip_en == 0 && mirror_en == 0) {
				memcpy(MD_stat, mdinfo, md_sz);
			} else if (flip_en == 0 && mirror_en == 1) {
				for (i = 0; i < height_block_num; i++) {
					for (j = 0; j < 32; j++) {
						memcpy(MD_stat + 2*(32*i + j), mdinfo + 2*(32*i + 31 - j), 2);
					}
				}
			} else if (flip_en == 1 && mirror_en == 0) {
				for (i = 0; i < height_block_num; i++) {
					memcpy(MD_stat + 2*32*i, mdinfo + 2*32*(height_block_num - 1 - i), 2*32);
				}
			} else if (flip_en == 1 && mirror_en == 1) {
				for (i = 0; i < height_block_num; i++) {
					for (j = 0; j < 32; j++) {
						memcpy(MD_stat + 2*(32*i + j), mdinfo + 2*(32*(height_block_num - 1 - i) + 31 - j), 2);
					}
				}
			}

			if(copy_to_user((AK_ISP_3D_NR_STAT_INFO *)arg,nr_3d_stat_info, sizeof(AK_ISP_3D_NR_STAT_INFO))){
			    ret = -EFAULT;
			    kfree(nr_3d_stat_info);
			    goto fini;
			}
			printk_3d_nr_stat_info(nr_3d_stat_info);
			kfree(nr_3d_stat_info);
		}
		break;
	case AK_ISP_GET_FCS:
		{
			AK_ISP_FCS_ATTR      *fcs_para;
			fcs_para = kmalloc(sizeof(AK_ISP_FCS_ATTR),GFP_KERNEL);
			if (!fcs_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_fcs_attr(fcs_para);
			if(copy_to_user((AK_ISP_FCS_ATTR *)arg,fcs_para, sizeof(AK_ISP_FCS_ATTR))){
			    ret = -EFAULT;
			    kfree(fcs_para);
			    goto fini;
			}
			printk_fcs_para(fcs_para);
			kfree(fcs_para);
		}
		break;
	case AK_ISP_SET_FCS:
		{
			AK_ISP_FCS_ATTR      *fcs_para;
			fcs_para = kmalloc(sizeof(AK_ISP_FCS_ATTR),GFP_KERNEL);
			if (!fcs_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(fcs_para,0,sizeof(AK_ISP_FCS_ATTR));
			if(copy_from_user(fcs_para,(AK_ISP_FCS_ATTR *)arg, sizeof(AK_ISP_FCS_ATTR))){
			    ret = -EFAULT;
			    kfree(fcs_para);
			    goto fini;
			}
			ak_isp_vp_set_fcs_attr(fcs_para);
			printk_fcs_para(fcs_para);
			kfree(fcs_para);
		}
		break;

	case AK_ISP_SET_CONTRAST:
		{
			AK_ISP_CONTRAST_ATTR  *contrast_para;
			contrast_para = kmalloc(sizeof(AK_ISP_CONTRAST_ATTR),GFP_KERNEL);
			if (!contrast_para){
				ret = -ENOMEM;
				goto fini;
			}

			memset(contrast_para,0,sizeof(AK_ISP_CONTRAST_ATTR));
			if(copy_from_user(contrast_para,(AK_ISP_CONTRAST_ATTR *)arg, sizeof(AK_ISP_CONTRAST_ATTR))){
			    ret = -EFAULT;
			    kfree(contrast_para);
			    goto fini;
			}
			ak_isp_vp_set_contrast_attr(contrast_para);
			printk_contrast_para(contrast_para);
			kfree(contrast_para);
		}
		break;
	case AK_ISP_GET_CONTRAST:
		{
			AK_ISP_CONTRAST_ATTR  *contrast_para;
			contrast_para = kmalloc(sizeof(AK_ISP_CONTRAST_ATTR),GFP_KERNEL);
			if (!contrast_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_contrast_attr(contrast_para);
			if(copy_to_user((AK_ISP_CONTRAST_ATTR *)arg,contrast_para, sizeof(AK_ISP_CONTRAST_ATTR))){
			    ret = -EFAULT;
			    kfree(contrast_para);
			    goto fini;
			}
			printk_contrast_para(contrast_para);
			kfree(contrast_para);
		}
		break;


	case AK_ISP_SET_SAT:
		{
			AK_ISP_SATURATION_ATTR *satu_para;
			satu_para = kmalloc(sizeof(AK_ISP_SATURATION_ATTR),GFP_KERNEL);
			if (!satu_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(satu_para,0,sizeof(AK_ISP_SATURATION_ATTR));
			if(copy_from_user(satu_para,(AK_ISP_SATURATION_ATTR *)arg, sizeof(AK_ISP_SATURATION_ATTR))){
			    ret = -EFAULT;
			    kfree(satu_para);
			    goto fini;
			}
			ak_isp_vp_set_saturation_attr(satu_para);
			printk_satu_para(satu_para);
			kfree(satu_para);
		}
		break;
	case AK_ISP_GET_SAT:
		{
			AK_ISP_SATURATION_ATTR *satu_para;
			satu_para = kmalloc(sizeof(AK_ISP_SATURATION_ATTR),GFP_KERNEL);
			if (!satu_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_saturation_attr(satu_para);
			if(copy_to_user((AK_ISP_SATURATION_ATTR *)arg,satu_para, sizeof(AK_ISP_SATURATION_ATTR))){
			    ret = -EFAULT;
			    kfree(satu_para);
			    goto fini;
			}
			printk_satu_para(satu_para);
			kfree(satu_para);
		}
		break;

	case AK_ISP_SET_RGB2YUV:
		{
			AK_ISP_RGB2YUV_ATTR  *rgb2yuv_para;
			rgb2yuv_para = kmalloc(sizeof(AK_ISP_RGB2YUV_ATTR),GFP_KERNEL);
			if (!rgb2yuv_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(rgb2yuv_para,0,sizeof(AK_ISP_RGB2YUV_ATTR));

			if(copy_from_user(rgb2yuv_para,(AK_ISP_RGB2YUV_ATTR *)arg, sizeof(AK_ISP_RGB2YUV_ATTR))){
			    ret = -EFAULT;
			    kfree(rgb2yuv_para);
			    goto fini;
			}
			ak_isp_vp_set_rgb2yuv_attr(rgb2yuv_para);
			printk_rgb2yuv_para(rgb2yuv_para);
			kfree(rgb2yuv_para);
		}
		break;
	case AK_ISP_GET_RGB2YUV:
		{
			AK_ISP_RGB2YUV_ATTR  *rgb2yuv_para;
			rgb2yuv_para = kmalloc(sizeof(AK_ISP_RGB2YUV_ATTR),GFP_KERNEL);
			if (!rgb2yuv_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_rgb2yuv_attr(rgb2yuv_para);
			if(copy_to_user((AK_ISP_RGB2YUV_ATTR *)arg,rgb2yuv_para, sizeof(AK_ISP_RGB2YUV_ATTR))){
			    ret = -EFAULT;
			    kfree(rgb2yuv_para);
			    goto fini;
			}
			printk_rgb2yuv_para(rgb2yuv_para);
			kfree(rgb2yuv_para);
		}
		break;

	case AK_ISP_SET_YUV_EFFECT:
		{
			AK_ISP_EFFECT_ATTR    *effect_para;
			effect_para = kmalloc(sizeof(AK_ISP_EFFECT_ATTR),GFP_KERNEL);
			if (!effect_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(effect_para,0,sizeof(AK_ISP_EFFECT_ATTR));
			if(copy_from_user(effect_para,(AK_ISP_EFFECT_ATTR *)arg, sizeof(AK_ISP_EFFECT_ATTR))){
			    ret = -EFAULT;
			    kfree(effect_para);
			    goto fini;
			}
			ak_isp_vp_set_effect_attr(effect_para);
			printk_effect_para(effect_para);
			kfree(effect_para);
		}
		break;
	case AK_ISP_GET_YUV_EFFECT:
		{
			AK_ISP_EFFECT_ATTR    *effect_para;
			effect_para = kmalloc(sizeof(AK_ISP_EFFECT_ATTR),GFP_KERNEL);
			if (!effect_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_effect_attr(effect_para);
			if(copy_to_user((AK_ISP_EFFECT_ATTR *)arg,effect_para, sizeof(AK_ISP_EFFECT_ATTR))){
			    ret = -EFAULT;
			    kfree(effect_para);
			    goto fini;
			}
			printk_effect_para(effect_para);
			kfree(effect_para);
		}
		break;

	case AK_ISP_SET_RAW_HIST:
		{
			AK_ISP_RAW_HIST_ATTR       *raw_hist_para;
			raw_hist_para = kmalloc(sizeof(AK_ISP_RAW_HIST_ATTR),GFP_KERNEL);
			if (!raw_hist_para){
				ret = -ENOMEM;
				goto fini;
			}
			if(copy_from_user(raw_hist_para,(AK_ISP_RAW_HIST_ATTR *)arg, sizeof(AK_ISP_RAW_HIST_ATTR))){
			    ret = -EFAULT;
			    kfree(raw_hist_para);
			    goto fini;
			}
			ak_isp_vp_set_raw_hist_attr(raw_hist_para);
			printk_raw_hist_para(raw_hist_para);
			kfree(raw_hist_para);
		}
		break;

	case AK_ISP_GET_RAW_HIST:
		{
			AK_ISP_RAW_HIST_ATTR       *raw_hist_para;
			raw_hist_para = kmalloc(sizeof(AK_ISP_RAW_HIST_ATTR),GFP_KERNEL);
			if (!raw_hist_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_raw_hist_attr(raw_hist_para);
			if(copy_to_user((AK_ISP_RAW_HIST_ATTR *)arg,raw_hist_para, sizeof(AK_ISP_RAW_HIST_ATTR))){
			    ret = -EFAULT;
			    kfree(raw_hist_para);
			    goto fini;
			}
			printk_raw_hist_para(raw_hist_para);
			kfree(raw_hist_para);
		}

		break;
	case AK_ISP_GET_RAW_HIST_STAT:
		{
			AK_ISP_RAW_HIST_STAT_INFO  *raw_hist_stat_info;
			raw_hist_stat_info = kmalloc(sizeof(AK_ISP_RAW_HIST_STAT_INFO),GFP_KERNEL);
			if (!raw_hist_stat_info){
				ret = -ENOMEM;
				goto fini;
			}
			memset(raw_hist_stat_info,0,sizeof(AK_ISP_RAW_HIST_STAT_INFO));

			ak_isp_vp_get_raw_hist_stat_info(raw_hist_stat_info);
			//raw_hist_stat_info->raw_g_total = 1000;
			if(copy_to_user((AK_ISP_RAW_HIST_STAT_INFO *)arg,raw_hist_stat_info, sizeof(AK_ISP_RAW_HIST_STAT_INFO))){
			    ret = -EFAULT;
			    kfree(raw_hist_stat_info);
			    goto fini;
			}
			printk_raw_hist_stat_info(raw_hist_stat_info);
			kfree(raw_hist_stat_info);
		}
		break;

	case AK_ISP_SET_RGB_HIST:
		{
			AK_ISP_RGB_HIST_ATTR       *rgb_hist_para;
			rgb_hist_para = kmalloc(sizeof(AK_ISP_RGB_HIST_ATTR),GFP_KERNEL);
			if (!rgb_hist_para){
				ret = -ENOMEM;
				goto fini;
			}
			if(copy_from_user(rgb_hist_para,(AK_ISP_RGB_HIST_ATTR *)arg, sizeof(AK_ISP_RGB_HIST_ATTR))){
			    ret = -EFAULT;
			    kfree(rgb_hist_para);
			    goto fini;
			}
			ak_isp_vp_set_rgb_hist_attr(rgb_hist_para);
			printk_rgb_hist_para(rgb_hist_para);
			kfree(rgb_hist_para);
		}
		break;

	case AK_ISP_GET_RGB_HIST:
		{
			AK_ISP_RGB_HIST_ATTR       *rgb_hist_para;
			rgb_hist_para = kmalloc(sizeof(AK_ISP_RGB_HIST_ATTR),GFP_KERNEL);
			if (!rgb_hist_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_rgb_hist_attr(rgb_hist_para);
			if(copy_to_user((AK_ISP_RGB_HIST_ATTR *)arg,rgb_hist_para, sizeof(AK_ISP_RGB_HIST_ATTR))){
			    ret = -EFAULT;
			    kfree(rgb_hist_para);
			    goto fini;
			}
			printk_rgb_hist_para(rgb_hist_para);
			kfree(rgb_hist_para);
		}
		break;

	case AK_ISP_GET_RGB_HIST_STAT:
		{
			AK_ISP_RGB_HIST_STAT_INFO  *rgb_hist_stat_info;
			rgb_hist_stat_info = kmalloc(sizeof(AK_ISP_RGB_HIST_STAT_INFO),GFP_KERNEL);
			if (!rgb_hist_stat_info){
				ret = -ENOMEM;
				goto fini;
			}
			memset(rgb_hist_stat_info,0,sizeof(AK_ISP_RGB_HIST_STAT_INFO));

			ak_isp_vp_get_rgb_hist_stat_info(rgb_hist_stat_info);
			if(copy_to_user((AK_ISP_RGB_HIST_STAT_INFO *)arg,rgb_hist_stat_info, sizeof(AK_ISP_RGB_HIST_STAT_INFO))){
			    ret = -EFAULT;
			    kfree(rgb_hist_stat_info);
			    goto fini;
			}
			printk_rgb_hist_stat_info(rgb_hist_stat_info);
			kfree(rgb_hist_stat_info);
		}
		break;
	case AK_ISP_SET_Y_HIST:
		{
			AK_ISP_YUV_HIST_ATTR       *yuv_hist_para;
			yuv_hist_para = kmalloc(sizeof(AK_ISP_YUV_HIST_ATTR),GFP_KERNEL);
			if (!yuv_hist_para){
				ret = -ENOMEM;
				goto fini;
			}
			if(copy_from_user(yuv_hist_para,(AK_ISP_YUV_HIST_ATTR *)arg, sizeof(AK_ISP_YUV_HIST_ATTR))){
			    ret = -EFAULT;
			    kfree(yuv_hist_para);
			    goto fini;
			}
			ak_isp_vp_set_yuv_hist_attr(yuv_hist_para);
			printk_yuv_hist_para(yuv_hist_para);
			kfree(yuv_hist_para);
		}
		break;
	case AK_ISP_GET_Y_HIST:
		{
			AK_ISP_YUV_HIST_ATTR       *yuv_hist_para;
			yuv_hist_para = kmalloc(sizeof(AK_ISP_YUV_HIST_ATTR),GFP_KERNEL);
			if (!yuv_hist_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_yuv_hist_attr(yuv_hist_para);
			if(copy_to_user((AK_ISP_YUV_HIST_ATTR *)arg,yuv_hist_para, sizeof(AK_ISP_YUV_HIST_ATTR))){
			    ret = -EFAULT;
			    kfree(yuv_hist_para);
			    goto fini;
			}
			printk_yuv_hist_para(yuv_hist_para);
			kfree(yuv_hist_para);
		}
		break;
	case AK_ISP_GET_Y_HIST_STAT:
		{
			AK_ISP_YUV_HIST_STAT_INFO  *yuv_hist_stat_info;
			yuv_hist_stat_info = kmalloc(sizeof(AK_ISP_YUV_HIST_STAT_INFO),GFP_KERNEL);
			if (!yuv_hist_stat_info){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_yuv_hist_stat_info(yuv_hist_stat_info);
			if(copy_to_user((AK_ISP_YUV_HIST_STAT_INFO *)arg,yuv_hist_stat_info, sizeof(AK_ISP_YUV_HIST_STAT_INFO))){
			    ret = -EFAULT;
			    kfree(yuv_hist_stat_info);
			    goto fini;
			}
			printk_yuv_hist_stat_info(yuv_hist_stat_info);
			kfree(yuv_hist_stat_info);
		}
		break;

	case AK_ISP_SET_EXP_TYPE:
		{
			AK_ISP_EXP_TYPE       *exp_type_para;
			exp_type_para = kmalloc(sizeof(AK_ISP_EXP_TYPE),GFP_KERNEL);
			if (!exp_type_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(exp_type_para,0,sizeof(AK_ISP_EXP_TYPE));
			if(copy_from_user(exp_type_para,(AK_ISP_EXP_TYPE *)arg, sizeof(AK_ISP_EXP_TYPE))){
			    ret = -EFAULT;
			    kfree(exp_type_para);
			    goto fini;
			}
			ak_isp_vp_set_exp_type(exp_type_para);
			printk_exp_type_para(exp_type_para);
		    kfree(exp_type_para);
		}
		break;
	case AK_ISP_GET_EXP_TYPE:
		{
			AK_ISP_EXP_TYPE       *exp_type_para;
			exp_type_para = kmalloc(sizeof(AK_ISP_EXP_TYPE),GFP_KERNEL);
			if (!exp_type_para){
				ret = -ENOMEM;
				goto fini;
			}
		    ak_isp_vp_get_exp_type(exp_type_para);
			if(copy_to_user((AK_ISP_EXP_TYPE *)arg,exp_type_para, sizeof(AK_ISP_EXP_TYPE))){
			    ret = -EFAULT;
			    kfree(exp_type_para);
			    goto fini;
			}
			printk_exp_type_para(exp_type_para);
			kfree(exp_type_para);
		}
		break;

	case AK_ISP_SET_FRAME_RATE:
		{
			AK_ISP_FRAME_RATE_ATTR        *frame_rate_para;
			frame_rate_para = kmalloc(sizeof(AK_ISP_FRAME_RATE_ATTR),GFP_KERNEL);
			if (!frame_rate_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(frame_rate_para,0,sizeof(AK_ISP_FRAME_RATE_ATTR));
			if(copy_from_user(frame_rate_para,(AK_ISP_FRAME_RATE_ATTR *)arg, sizeof(AK_ISP_FRAME_RATE_ATTR))){
			    ret = -EFAULT;
			    kfree(frame_rate_para);
			    goto fini;
			}
			ak_isp_vp_set_frame_rate(frame_rate_para);
			printk_frame_rate_para(frame_rate_para);
		    kfree(frame_rate_para);
		}
		break;
	case AK_ISP_GET_FRAME_RATE:
		{
			AK_ISP_FRAME_RATE_ATTR        *frame_rate_para;
			frame_rate_para = kmalloc(sizeof(AK_ISP_FRAME_RATE_ATTR),GFP_KERNEL);
			if (!frame_rate_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_frame_rate(frame_rate_para);
			if(copy_to_user((AK_ISP_FRAME_RATE_ATTR *)arg,frame_rate_para, sizeof(AK_ISP_FRAME_RATE_ATTR))){
			    ret = -EFAULT;
			    kfree(frame_rate_para);
			    goto fini;
			}
			printk_frame_rate_para(frame_rate_para);
			kfree(frame_rate_para);
		}
		break;

	case AK_ISP_SET_AE:
		{
			AK_ISP_AE_ATTR        *ae_para;
			ae_para = kmalloc(sizeof(AK_ISP_AE_ATTR),GFP_KERNEL);
			if (!ae_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(ae_para,0,sizeof(AK_ISP_AE_ATTR));
			if(copy_from_user(ae_para,(AK_ISP_AE_ATTR *)arg, sizeof(AK_ISP_AE_ATTR))){
			    ret = -EFAULT;
			    kfree(ae_para);
			    goto fini;
			}
			printk_ae_para(ae_para);
		    ak_isp_vp_set_ae_attr(ae_para);
			kfree(ae_para);
		}
		break;
	case AK_ISP_GET_AE:
		{
			AK_ISP_AE_ATTR        *ae_para;
			ae_para = kmalloc(sizeof(AK_ISP_AE_ATTR),GFP_KERNEL);
			if (!ae_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_ae_attr(ae_para);
			if(copy_to_user((AK_ISP_AE_ATTR *)arg,ae_para, sizeof(AK_ISP_AE_ATTR))){
			    ret = -EFAULT;
			    kfree(ae_para);
			    goto fini;
			}
			printk_ae_para(ae_para);
			kfree(ae_para);
		}
		break;

    case AK_ISP_SET_MAE:
		{
			AK_ISP_MAE_ATTR        *mae_para;
			mae_para = kmalloc(sizeof(AK_ISP_MAE_ATTR),GFP_KERNEL);
			if (!mae_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(mae_para,0,sizeof(AK_ISP_MAE_ATTR));
			if(copy_from_user(mae_para,(AK_ISP_MAE_ATTR *)arg, sizeof(AK_ISP_MAE_ATTR))){
			    ret = -EFAULT;
			    kfree(mae_para);
			    goto fini;
			}
			printk_mae_para(mae_para);
		    ak_isp_vp_set_mae_attr(mae_para);
			kfree(mae_para);
		}
		break;
	case AK_ISP_GET_MAE:
		{
			AK_ISP_MAE_ATTR        *mae_para;
			mae_para = kmalloc(sizeof(AK_ISP_MAE_ATTR),GFP_KERNEL);
			if (!mae_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_mae_attr(mae_para);
			if(copy_to_user((AK_ISP_MAE_ATTR *)arg,mae_para, sizeof(AK_ISP_MAE_ATTR))){
			    ret = -EFAULT;
			    kfree(mae_para);
			    goto fini;
			}
			printk_mae_para(mae_para);
			kfree(mae_para);
		}
		break;

	case AK_ISP_GET_AE_RUN_INFO:
		{
			AK_ISP_AE_RUN_INFO    *ae_run_para;
		    ae_run_para = kmalloc(sizeof(AK_ISP_AE_RUN_INFO),GFP_KERNEL);
			if (!ae_run_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(ae_run_para,0,sizeof(AK_ISP_AE_RUN_INFO));

			ak_isp_vp_get_ae_run_info(ae_run_para);
			//ae_run_para->current_a_gain  =100;
			if(copy_to_user((AK_ISP_AE_RUN_INFO*)arg,ae_run_para, sizeof(AK_ISP_AE_RUN_INFO))){
			    ret = -EFAULT;
			    kfree(ae_run_para);
			    goto fini;
			}
			printk_ae_run_para(ae_run_para);
			kfree(ae_run_para);
		}
		break;

	case AK_ISP_SET_WB_TYPE:
		{
			AK_ISP_WB_TYPE_ATTR        *wb_type_para;
			wb_type_para = kmalloc(sizeof(AK_ISP_WB_TYPE_ATTR),GFP_KERNEL);
			if (!wb_type_para){
				ret = -ENOMEM;
				goto fini;
			}

			memset(wb_type_para,0,sizeof(AK_ISP_WB_TYPE_ATTR));
			if(copy_from_user(wb_type_para,(AK_ISP_WB_TYPE_ATTR *)arg, sizeof(AK_ISP_WB_TYPE_ATTR))){
			    ret = -EFAULT;
			    kfree(wb_type_para);
			    goto fini;
			}
			ak_isp_vp_set_wb_type(wb_type_para);
			printk_wb_type_para(wb_type_para);
			kfree(wb_type_para);
		}
		break;
	case AK_ISP_GET_WB_TYPE:
		{
			AK_ISP_WB_TYPE_ATTR        *wb_type_para;
			wb_type_para = kmalloc(sizeof(AK_ISP_WB_TYPE_ATTR),GFP_KERNEL);
			if (!wb_type_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_wb_type(wb_type_para);
			if(copy_to_user((AK_ISP_WB_TYPE_ATTR *)arg,wb_type_para,sizeof(AK_ISP_WB_TYPE_ATTR))){
			    ret = -EFAULT;
			    kfree(wb_type_para);
			    goto fini;
			}
			printk_wb_type_para(wb_type_para);
			kfree(wb_type_para);
		}
		break;


	case AK_ISP_SET_AWB:
		{
			AK_ISP_AWB_ATTR            *awb_para;
			awb_para = kmalloc(sizeof(AK_ISP_AWB_ATTR),GFP_KERNEL);
			if (!awb_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(awb_para,0,sizeof(AK_ISP_AWB_ATTR));
			if(copy_from_user(awb_para,(AK_ISP_AWB_ATTR *)arg, sizeof(AK_ISP_AWB_ATTR))){
			    ret = -EFAULT;
			    kfree(awb_para);
			    goto fini;
			}
			ak_isp_vp_set_awb_attr(awb_para);
			printk_awb_para(awb_para);
			kfree(awb_para);
		}
		break;
	case AK_ISP_GET_AWB:
		{
			AK_ISP_AWB_ATTR            *awb_para;
			awb_para = kmalloc(sizeof(AK_ISP_AWB_ATTR),GFP_KERNEL);
			if (!awb_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_awb_attr(awb_para);
			if(copy_to_user((AK_ISP_AWB_ATTR *)arg, awb_para,sizeof(AK_ISP_AWB_ATTR))){
			    ret = -EFAULT;
			    kfree(awb_para);
			    goto fini;
			}
			printk_awb_para(awb_para);
			kfree(awb_para);
		}
		break;

	case AK_ISP_SET_AWB_EX:
		{
			AK_ISP_AWB_EX_ATTR            *awb_ex_para;
			awb_ex_para = kmalloc(sizeof(AK_ISP_AWB_EX_ATTR),GFP_KERNEL);
			if (!awb_ex_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(awb_ex_para,0,sizeof(AK_ISP_AWB_EX_ATTR));
			if(copy_from_user(awb_ex_para,(AK_ISP_AWB_EX_ATTR *)arg, sizeof(AK_ISP_AWB_EX_ATTR))){
			    ret = -EFAULT;
			    kfree(awb_ex_para);
			    goto fini;
			}
			ak_isp_vp_set_awb_ex_attr(awb_ex_para);
			printk_awb_ex_para(awb_ex_para);
			kfree(awb_ex_para);
		}
		break;
	case AK_ISP_GET_AWB_EX:
		{
			AK_ISP_AWB_EX_ATTR            *awb_ex_para;
			awb_ex_para = kmalloc(sizeof(AK_ISP_AWB_EX_ATTR),GFP_KERNEL);
			if (!awb_ex_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_awb_ex_attr(awb_ex_para);
			if(copy_to_user((AK_ISP_AWB_EX_ATTR *)arg, awb_ex_para,sizeof(AK_ISP_AWB_EX_ATTR))){
			    ret = -EFAULT;
			    kfree(awb_ex_para);
			    goto fini;
			}
			printk_awb_ex_para(awb_ex_para);
			kfree(awb_ex_para);
		}
		break;

	case AK_ISP_GET_AWB_STAT_INFO:
		{
			AK_ISP_AWB_STAT_INFO        *awb_stat_info;
			awb_stat_info = kmalloc(sizeof(AK_ISP_AWB_STAT_INFO),GFP_KERNEL);
			if (!awb_stat_info){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_awb_stat_info(awb_stat_info);
			//awb_stat_info->r_gain = 100;
			if(copy_to_user((AK_ISP_AWB_STAT_INFO*)arg,awb_stat_info,sizeof(AK_ISP_AWB_STAT_INFO))){
			    ret = -EFAULT;
			    kfree(awb_stat_info);
			    goto fini;
			}
			printk_awb_stat_info_para(awb_stat_info);
			kfree(awb_stat_info);
		}
		break;

	case  AK_ISP_SET_AF:
		{
			AK_ISP_AF_ATTR       *af_para;
			af_para = kmalloc(sizeof(AK_ISP_AF_ATTR),GFP_KERNEL);
			if (!af_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(af_para,0,sizeof(AK_ISP_AF_ATTR));
			if(copy_from_user(af_para,(AK_ISP_AF_ATTR*)arg, sizeof(AK_ISP_AF_ATTR))){
			    ret = -EFAULT;
			    kfree(af_para);
			    goto fini;
			}
			ak_isp_vp_set_af_attr(af_para);
			printk_af_para(af_para);
			kfree(af_para);
		}
		break;
    case  AK_ISP_SET_AF_WIN34:
		{
			AK_ISP_AF_ATTR       *af_para;
			af_para = kmalloc(sizeof(AK_ISP_AF_ATTR),GFP_KERNEL);
			if (!af_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(af_para,0,sizeof(AK_ISP_AF_ATTR));
			if(copy_from_user(af_para,(AK_ISP_AF_ATTR*)arg, sizeof(AK_ISP_AF_ATTR))){
			    ret = -EFAULT;
			    kfree(af_para);
			    goto fini;
			}
			ak_isp_vp_set_af_win34_attr(af_para);
			printk_af_para(af_para);
			kfree(af_para);
		}
		break;
	case  AK_ISP_GET_AF:
		{
			AK_ISP_AF_ATTR       *af_para;
			af_para = kmalloc(sizeof(AK_ISP_AF_ATTR),GFP_KERNEL);
			if (!af_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_af_attr(af_para);
			if(copy_to_user((AK_ISP_AF_ATTR*)arg, af_para,sizeof(AK_ISP_AF_ATTR))){
			    ret = -EFAULT;
			    kfree(af_para);
			    goto fini;
			}
			printk_af_para(af_para);
			kfree(af_para);
		}
		break;

	case  AK_ISP_GET_AF_STAT:
		{
			AK_ISP_AF_STAT_INFO  *af_stat_para;
			af_stat_para = kmalloc(sizeof(AK_ISP_AF_STAT_INFO),GFP_KERNEL);
			if (!af_stat_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_af_stat_info(af_stat_para);
			if(copy_to_user((AK_ISP_AF_STAT_INFO*)arg, af_stat_para,sizeof(AK_ISP_AF_STAT_INFO)))
			{
			    ret = -EFAULT;
			    kfree(af_stat_para);
			    goto fini;
			}
			printk_af_stat_para(af_stat_para);
			kfree(af_stat_para);
		}
		break;

	case  AK_ISP_SET_MWB:
		{
			AK_ISP_MWB_ATTR            *mwb_para;
			mwb_para = kmalloc(sizeof(AK_ISP_MWB_ATTR),GFP_KERNEL);
			if (!mwb_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(mwb_para,0,sizeof(AK_ISP_MWB_ATTR));
			if(copy_from_user(mwb_para,(AK_ISP_MWB_ATTR*)arg, sizeof(AK_ISP_MWB_ATTR))){
			    ret = -EFAULT;
			    kfree(mwb_para);
			    goto fini;
			}
			ak_isp_vp_set_mwb_attr(mwb_para);
			printk_mwb_para(mwb_para);
			kfree(mwb_para);
		}
		break;
	case  AK_ISP_GET_MWB:
		{
			AK_ISP_MWB_ATTR            *mwb_para;
			mwb_para = kmalloc(sizeof(AK_ISP_MWB_ATTR),GFP_KERNEL);
			if (!mwb_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_mwb_attr(mwb_para);
			if(copy_to_user((AK_ISP_MWB_ATTR*)arg,mwb_para, sizeof(AK_ISP_MWB_ATTR))){
			    ret = -EFAULT;
			    kfree(mwb_para);
			    goto fini;
			}
			printk_mwb_para(mwb_para);
			kfree(mwb_para);
		}
		break;

	case  AK_ISP_SET_WEIGHT:
		{
			AK_ISP_WEIGHT_ATTR          *weight_para;
			weight_para = kmalloc(sizeof(AK_ISP_WEIGHT_ATTR),GFP_KERNEL);
			if (!weight_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(weight_para,0,sizeof(AK_ISP_WEIGHT_ATTR));
			if(copy_from_user(weight_para,(AK_ISP_WEIGHT_ATTR*)arg, sizeof(AK_ISP_WEIGHT_ATTR))){
			    ret = -EFAULT;
			    kfree(weight_para);
			    goto fini;
			}
			ak_isp_vp_set_zone_weight(weight_para);
			printk_weight_para(weight_para);
			kfree(weight_para);
		}
		break;

	case  AK_ISP_GET_WEIGHT:
		{
			AK_ISP_WEIGHT_ATTR          *weight_para;
			weight_para = kmalloc(sizeof(AK_ISP_WEIGHT_ATTR),GFP_KERNEL);
			if (!weight_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vp_get_zone_weight(weight_para);
			if(copy_to_user((AK_ISP_WEIGHT_ATTR*)arg,weight_para, sizeof(AK_ISP_WEIGHT_ATTR)))
			{
			    ret = -EFAULT;
			    kfree(weight_para);
			    goto fini;
			}
			printk_weight_para(weight_para);
			kfree(weight_para);
		}
		break;

	case  AK_ISP_SET_MAIN_CHAN_MASK_AREA:
		{
			AK_ISP_MAIN_CHAN_MASK_AREA_ATTR  *main_chan_mask_area_para;
			main_chan_mask_area_para = kmalloc(sizeof(AK_ISP_MAIN_CHAN_MASK_AREA_ATTR),GFP_KERNEL);
			if (!main_chan_mask_area_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(main_chan_mask_area_para,0,sizeof(AK_ISP_MAIN_CHAN_MASK_AREA_ATTR));
			if(copy_from_user(main_chan_mask_area_para,(AK_ISP_MAIN_CHAN_MASK_AREA_ATTR*)arg, sizeof(AK_ISP_MAIN_CHAN_MASK_AREA_ATTR)))
			{
			    ret = -EFAULT;
			    kfree(main_chan_mask_area_para);
			    goto fini;
			}
			ak_isp_vpp_set_main_chan_mask_area_attr(main_chan_mask_area_para);
			printk_main_chan_mask_area_para(main_chan_mask_area_para);
			kfree(main_chan_mask_area_para);
		}
		break;
	case  AK_ISP_GET_MAIN_CHAN_MASK_AREA:
		{
			AK_ISP_MAIN_CHAN_MASK_AREA_ATTR  *main_chan_mask_area_para;
			main_chan_mask_area_para = kmalloc(sizeof(AK_ISP_MAIN_CHAN_MASK_AREA_ATTR),GFP_KERNEL);
			if (!main_chan_mask_area_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vpp_get_main_chan_mask_area_attr(main_chan_mask_area_para);
			if(copy_to_user((AK_ISP_MASK_AREA_ATTR*)arg,main_chan_mask_area_para, sizeof(AK_ISP_MAIN_CHAN_MASK_AREA_ATTR)))
			{
			    ret = -EFAULT;
			    kfree(main_chan_mask_area_para);
			    goto fini;
			}
			printk_main_chan_mask_area_para(main_chan_mask_area_para);
			kfree(main_chan_mask_area_para);
		}
		break;
	case  AK_ISP_SET_SUB_CHAN_MASK_AREA:
		{
			AK_ISP_SUB_CHAN_MASK_AREA_ATTR   *sub_chan_mask_area_para;
			sub_chan_mask_area_para = kmalloc(sizeof(AK_ISP_SUB_CHAN_MASK_AREA_ATTR),GFP_KERNEL);
			if (!sub_chan_mask_area_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(sub_chan_mask_area_para,0,sizeof(AK_ISP_SUB_CHAN_MASK_AREA_ATTR));
			if(copy_from_user(sub_chan_mask_area_para,(AK_ISP_SUB_CHAN_MASK_AREA_ATTR*)arg, sizeof(AK_ISP_SUB_CHAN_MASK_AREA_ATTR)))
			{
			    ret = -EFAULT;
			    kfree(sub_chan_mask_area_para);
			    goto fini;
			}
			ak_isp_vpp_set_sub_chan_mask_area_attr(sub_chan_mask_area_para);
			printk_sub_chan_mask_area_para(sub_chan_mask_area_para);
			kfree(sub_chan_mask_area_para);
		}
		break;

	case  AK_ISP_GET_SUB_CHAN_MASK_AREA:
		{
			AK_ISP_SUB_CHAN_MASK_AREA_ATTR   *sub_chan_mask_area_para;
			sub_chan_mask_area_para = kmalloc(sizeof(AK_ISP_SUB_CHAN_MASK_AREA_ATTR),GFP_KERNEL);
			if (!sub_chan_mask_area_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vpp_get_sub_chan_mask_area_attr(sub_chan_mask_area_para);
			if(copy_to_user((AK_ISP_SUB_CHAN_MASK_AREA_ATTR*)arg,sub_chan_mask_area_para, sizeof(AK_ISP_SUB_CHAN_MASK_AREA_ATTR)))
			{
			    ret = -EFAULT;
			    kfree(sub_chan_mask_area_para);
			    goto fini;
			}
			printk_sub_chan_mask_area_para(sub_chan_mask_area_para);
			kfree(sub_chan_mask_area_para);
		}
		break;

	case  AK_ISP_SET_MASK_COLOR:
		{
			AK_ISP_MASK_COLOR_ATTR       *mask_color_para;
			mask_color_para = kmalloc(sizeof(AK_ISP_MASK_COLOR_ATTR),GFP_KERNEL);
			if (!mask_color_para){
				ret = -ENOMEM;
				goto fini;
			}
			memset(mask_color_para,0,sizeof(AK_ISP_MASK_COLOR_ATTR));
			if(copy_from_user(mask_color_para,(AK_ISP_MASK_COLOR_ATTR*)arg, sizeof(AK_ISP_MASK_COLOR_ATTR)))
			{
			    ret = -EFAULT;
			    kfree(mask_color_para);
			    goto fini;
			}
			ak_isp_vpp_set_mask_color(mask_color_para);
			printk_mask_color_para(mask_color_para);
			kfree(mask_color_para);
		}
		break;
	case  AK_ISP_GET_MASK_COLOR:
		{
			AK_ISP_MASK_COLOR_ATTR       *mask_color_para;
			mask_color_para = kmalloc(sizeof(AK_ISP_MASK_COLOR_ATTR),GFP_KERNEL);
			if (!mask_color_para){
				ret = -ENOMEM;
				goto fini;
			}
			ak_isp_vpp_get_mask_color(mask_color_para);
			if(copy_to_user((AK_ISP_MASK_COLOR_ATTR*)arg,mask_color_para, sizeof(AK_ISP_MASK_COLOR_ATTR)))
			{
			    ret = -EFAULT;
			    kfree(mask_color_para);
			    goto fini;
			}
			printk_mask_color_para(mask_color_para);
			kfree(mask_color_para);
		}
		break;

	case AK_ISP_SET_SENSOR_REG:
		{
			AK_ISP_SENSOR_CB *sensor_cb = ak_sensor_get_sensor_cb();
			AK_ISP_SENSOR_REG_INFO reg_info;

			if (!sensor_cb) {
				ret = -ENODEV;
				goto fini;
			}

			if (copy_from_user(&reg_info, (void *)arg, sizeof(AK_ISP_SENSOR_REG_INFO)))
			{
			    ret = -EFAULT;
			    goto fini;
			}
			sensor_cb->sensor_write_reg_func(reg_info.reg_addr, reg_info.value);
		}
		break;

	case AK_ISP_GET_SENSOR_REG:
		{
			AK_ISP_SENSOR_CB *sensor_cb = ak_sensor_get_sensor_cb();
			AK_ISP_SENSOR_REG_INFO reg_info;

			if (!sensor_cb) {
				ret = -ENODEV;
				goto fini;
			}

			if (copy_from_user(&reg_info, (void *)arg, sizeof(AK_ISP_SENSOR_REG_INFO)))
			{
			    ret = -EFAULT;
			    goto fini;
			}
			reg_info.value = sensor_cb->sensor_read_reg_func(reg_info.reg_addr);
			if (copy_to_user((void *)arg, &reg_info, sizeof(AK_ISP_SENSOR_REG_INFO)))
			{
			    ret = -EFAULT;
			    goto fini;
			}
		}
		break;

	case AK_ISP_GET_SENSOR_ID:
		{
			int id;
			AK_ISP_SENSOR_CB *sensor_cb = ak_sensor_get_sensor_cb();

			if (!sensor_cb) {
				ret = -ENODEV;
				goto fini;
			}

			id = sensor_cb->sensor_read_id_func();
			if (copy_to_user((void *)arg, &id, sizeof(int)))
			{
			    ret = -EFAULT;
			    goto fini;
			}
		}
		break;


	case AK_ISP_SET_MISC_ATTR:
		{
			AK_ISP_MISC_ATTR misc = {0};
			if (copy_from_user(&misc, (void *)arg, sizeof(AK_ISP_MISC_ATTR)))
			{
			    ret = -EFAULT;
			    goto fini;
			}
			ret = ak_isp_vo_set_misc_attr(&misc);
			printk_misc_para(&misc);
		}
		break;

	case AK_ISP_GET_MISC_ATTR:
		{
			AK_ISP_MISC_ATTR misc = {0};
			ret = ak_isp_vo_get_misc_attr(&misc);
			if (copy_to_user((void *)arg, &misc, sizeof(AK_ISP_MISC_ATTR)))
			{
			    ret = -EFAULT;
			    goto fini;
			}
			printk_misc_para(&misc);
		}
		break;


	case AK_ISP_SET_Y_GAMMA:
		{
			AK_ISP_Y_GAMMA_ATTR *y_gamma;
			y_gamma = kmalloc(sizeof(AK_ISP_Y_GAMMA_ATTR),GFP_KERNEL);
			if (!y_gamma){
				ret = -ENOMEM;
				goto fini;
			}
			memset(y_gamma,0,sizeof(AK_ISP_Y_GAMMA_ATTR));
			if(copy_from_user(y_gamma,(AK_ISP_Y_GAMMA_ATTR *)arg, sizeof(AK_ISP_Y_GAMMA_ATTR)))
			{
				ret = -EFAULT;
				kfree(y_gamma);
				goto fini;
			}
			ak_isp_vp_set_y_gamma_attr(y_gamma);
			printk_y_gamma_para(y_gamma);
			kfree(y_gamma);
		}
		break;
	case AK_ISP_GET_Y_GAMMA:
		{
			AK_ISP_Y_GAMMA_ATTR *y_gamma;
			y_gamma = kmalloc(sizeof(AK_ISP_Y_GAMMA_ATTR),GFP_KERNEL);
			if (!y_gamma){
				ret = -ENOMEM;
				goto fini;
			}
			memset(y_gamma,0,sizeof(AK_ISP_Y_GAMMA_ATTR));
			ak_isp_vp_get_y_gamma_attr(y_gamma);
			if(copy_to_user((AK_ISP_Y_GAMMA_ATTR *)arg,y_gamma, sizeof(AK_ISP_Y_GAMMA_ATTR))){
			    ret = -EFAULT;
			    kfree(y_gamma);
			    goto fini;
			}
			printk_y_gamma_para(y_gamma);
			kfree(y_gamma);
		}
		break;


	case AK_ISP_SET_HUE:
		{
			AK_ISP_HUE_ATTR *hue;
			hue = kmalloc(sizeof(AK_ISP_HUE_ATTR),GFP_KERNEL);
			if (!hue){
				ret = -ENOMEM;
				goto fini;
			}
			memset(hue,0,sizeof(AK_ISP_HUE_ATTR));
			if(copy_from_user(hue,(AK_ISP_HUE_ATTR *)arg, sizeof(AK_ISP_HUE_ATTR)))
			{
				ret = -EFAULT;
				kfree(hue);
				goto fini;
			}
			ak_isp_vp_set_hue_attr(hue);
			printk_hue_para(hue);
			kfree(hue);
		}
		break;
	case AK_ISP_GET_HUE:
		{
			AK_ISP_HUE_ATTR *hue;
			hue = kmalloc(sizeof(AK_ISP_HUE_ATTR),GFP_KERNEL);
			if (!hue){
				ret = -ENOMEM;
				goto fini;
			}
			memset(hue,0,sizeof(AK_ISP_HUE_ATTR));
			ak_isp_vp_get_hue_attr(hue);
			if(copy_to_user((AK_ISP_HUE_ATTR *)arg,hue, sizeof(AK_ISP_HUE_ATTR))){
			    ret = -EFAULT;
			    kfree(hue);
			    goto fini;
			}
			printk_hue_para(hue);
			kfree(hue);
		}
		break;

	case AK_ISP_SET_FLIP_MIRROR:
		{
			struct isp_flip_mirror_info info;
			if (copy_from_user(&info, (struct isp_flip_mirror_info *)arg, sizeof(struct isp_flip_mirror_info))){
			    ret = -EFAULT;
			    goto fini;
			}

			ret = ak_isp_set_flip_mirror(info.flip_en, info.mirror_en);
		}
		break;

	case AK_ISP_SET_SENSOR_FPS:
		{
			int fps;
			AK_ISP_SENSOR_CB *sensor_cb;

			if (copy_from_user(&fps,(int *)arg, sizeof(int))) {
				pr_err("copy from user for fps failed\n");
				ret = -EFAULT;
			} else {
				sensor_cb = ak_sensor_get_sensor_cb();
				if (sensor_cb) {
					ret = sensor_cb->sensor_set_fps_func(fps);
				} else {
					printk(KERN_ERR "get sensor_cb failed int set sensor fps\n");
					ret = -ENODEV;
				}
			}
		}
		break;
	case AK_ISP_GET_SENSOR_FPS:
		{
			int fps;
			AK_ISP_SENSOR_CB *sensor_cb;

			sensor_cb = ak_sensor_get_sensor_cb();
			if (sensor_cb) {
				fps = sensor_cb->sensor_get_fps_func();
				if (copy_to_user((int *)arg, &fps, sizeof(int))) {
					pr_err("copy to user for fps failed\n");
					ret = -EFAULT;
				}
			} else {
				printk(KERN_ERR "get sensor_cb failed int set sensor fps\n");
				ret = -ENODEV;
			}
		}
		break;
	case AK_ISP_GET_WORK_SCENE:
		{
			int scene = ak_isp_get_scene();
			if (copy_to_user((int *)arg, &scene, sizeof(int))) {
				pr_err("copy to user for scene failed\n");
				ret = -EFAULT;
			}
		}
		break;

	case AK_ISP_GET_ISO:
		{
			int iso = ak_isp_get_iso();
			if (copy_to_user((int *)arg, &iso, sizeof(int))) {
				pr_err("copy to user for iso failed\n");
				ret = -EFAULT;
			}
		}
		break;

	case AK_ISP_USER_CID_SET_OSD_COLOR_TABLE_ATTR:
		{
			AK_ISP_OSD_COLOR_TABLE_ATTR table;

			BUILD_BUG_ON(sizeof(table) !=
				     sizeof(struct isp_osd_color_table_attr));
			if (copy_from_user(&table, (void __user *)arg,
					   sizeof(table)))
				ret = -EFAULT;
			else if (ak_isp_vpp_set_osd_color_table_attr(&table))
				ret = -EIO;
		}
		break;
	case AK_ISP_USER_CID_SET_MAIN_CHANNEL_OSD_CONTEXT_ATTR:
		ret = akisp_osd_set_context(AKISP_OSD_MAIN, (void __user *)arg);
		break;
	case AK_ISP_USER_CID_SET_SUB_CHANNEL_OSD_CONTEXT_ATTR:
		ret = akisp_osd_set_context(AKISP_OSD_SUB, (void __user *)arg);
		break;
	/* The driver owns the OSD memory (struct akisp_osd_mem). */
	case AK_ISP_USER_CID_SET_MAIN_CHANNEL_OSD_MEM_ATTR:
	case AK_ISP_USER_CID_SET_SUB_CHANNEL_OSD_MEM_ATTR:
		ret = -EPERM;
		break;
	default:
		ret = -ENOTTY;
		break;
	}

fini:
	mutex_unlock(&priv->lock);
	return ret;
}

void *dmamalloc(unsigned long bytes, void *handle)
{
	void *ptr;

	ptr = dma_alloc_coherent(NULL, bytes, handle, GFP_KERNEL);

	return ptr;
}

void dmafree(void *ptr, unsigned long bytes, unsigned long handle)
{
	dma_free_coherent(NULL, bytes, ptr, handle);
}

void *ispmalloc(unsigned long bytes)
{
	void *ptr = kzalloc(bytes, GFP_KERNEL | __GFP_NOWARN | __GFP_NORETRY);

	if (!ptr)
		ptr = vzalloc(bytes);

	return ptr;
}

void ispfree(void *ptr)
{
	kvfree(ptr);
}

/*
 * These ioctls hand the kernel a bare user pointer and copy sizeof(attr) bytes
 * through it; nothing on the wire carries a length. So if a struct here is
 * larger than the one userspace passes, the copy runs off the end of the
 * caller's object and the only symptom is a wrong picture. Stock's conf blob
 * pins both of these - 1084 and 26, each after its 4-byte module header - so
 * assert them at build time rather than discover it on a flashed board.
 */
#ifdef CONFIG_CPU_AK3918EV200
static inline void akisp_abi_build_assertions(void)
{
	BUILD_BUG_ON(sizeof(AK_ISP_3D_NR_ATTR) != 1084);
	BUILD_BUG_ON(sizeof(AK_ISP_MISC_ATTR) != 26);
}
#endif

int ak_isp_acquire(int (*set_style)(void *context, unsigned int style),
		   void *context)
{
	int err;
	void *base;
	AK_ISP_FUNC_CB cb;
	AK_ISP_SENSOR_CB *sensor_cb;


	if (!priv)
		return -EPROBE_DEFER;
	mutex_lock(&priv->lock);
	sensor_cb = ak_sensor_get_sensor_cb();
	if (!sensor_cb) {
		err = -EPROBE_DEFER;
		goto fail_req4reg;
	}

	if (priv->base) {
		pr_debug("isp already initialised\n");
		goto fini;
	}

	cb.cb_printk	= (ISPDRV_CB_PRINTK)printk;
	cb.cb_memcpy	= (ISPDRV_CB_MEMCPY)memcpy;
	cb.cb_memset	= (ISPDRV_CB_MEMSET)memset;
	cb.cb_malloc	= (ISPDRV_CB_MALLOC)ispmalloc;
	cb.cb_free		= (ISPDRV_CB_FREE)ispfree;
	cb.cb_dmamalloc	= dmamalloc;
	cb.cb_dmafree	= dmafree;
	cb.cb_msleep	= (ISPDRV_CB_MSLEEP)msleep;
	
	if (!request_mem_region(AKISP_REG_MEM_START, RESOURCE_SIZE, AKISP_DEV_NAME)) {
		err = -EBUSY;
		goto fail_req4reg;
	}

	base = ioremap_nocache(AKISP_REG_MEM_START, RESOURCE_SIZE);
	if (!base) {
		err = -ENOMEM;
		goto fail_ior4reg;
	}

	err = isp2_module_init(&cb, sensor_cb, base);
	if (err) {
		goto fail_isp2_init;
	}
	priv->base = base;

fini:
	priv->set_style = set_style;
	priv->capture_context = context;
	priv->capture_users++;
	mutex_unlock(&priv->lock);
	return 0;

fail_isp2_init:
	iounmap(base);
fail_ior4reg:
	release_mem_region(AKISP_REG_MEM_START, RESOURCE_SIZE);
fail_req4reg:
	mutex_unlock(&priv->lock);
	return err;
}
EXPORT_SYMBOL_GPL(ak_isp_acquire);

int ak_isp_prepare(struct device *dev)
{
	int ret, sensor_id;

	if (!priv)
		return -ENODEV;
	mutex_lock(&priv->lock);
	if (!priv->capture_users || !priv->base || !priv->sensor_cb ||
	    !priv->sensor_cb->sensor_read_id_func) {
		ret = -ENODEV;
		goto out;
	}
	if (priv->prepared) {
		ret = 0;
		goto out;
	}
	sensor_id = priv->sensor_cb->sensor_read_id_func();
	if (sensor_id <= 0) {
		ret = -ENODEV;
		goto out;
	}
	if (!priv->tuning.data) {
		ret = ak_isp_tuning_load(dev, sensor_dir,
					 ispdrv_get_sensor_name(priv->sensor_cb),
					 tuning_firmware, sensor_id,
					 &priv->tuning);
		if (ret)
			goto out;
	}
	ret = ak_isp_tuning_apply(&priv->tuning, 0, priv->sensor_cb, true);
	if (!ret) {
		priv->tuning_style = 0;
		priv->prepared = true;
	}
out:
	mutex_unlock(&priv->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(ak_isp_prepare);

int ak_isp_apply_tuning_style(unsigned int style)
{
	int ret;

	if (!priv)
		return -ENODEV;
	mutex_lock(&priv->lock);
	if (!priv->capture_users || !priv->prepared) {
		ret = -ENODEV;
		goto out;
	}
	if (style >= priv->tuning.style_count) {
		ret = -EINVAL;
		goto out;
	}
	ret = ak_isp_tuning_apply(&priv->tuning, style, priv->sensor_cb, false);
	if (!ret)
		priv->tuning_style = style;
	else
		priv->prepared = false;
out:
	mutex_unlock(&priv->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(ak_isp_apply_tuning_style);

int ak_isp_restart_sensor(void)
{
	AK_ISP_AE_RUN_INFO ae;
	AK_ISP_SENSOR_CB *cb;
	int ret;

	if (!priv)
		return -ENODEV;
	mutex_lock(&priv->lock);
	if (!priv->capture_users || !priv->prepared) {
		ret = -ENODEV;
		goto out;
	}
	cb = priv->sensor_cb;
	ret = ak_isp_tuning_restart_sensor(&priv->tuning, 0, cb);
	if (ret)
		goto out;
	/* The AE only writes what it changes: at its limit, never again. */
	memset(&ae, 0, sizeof(ae));
	if (ak_isp_vp_get_ae_run_info(&ae))
		goto out;
	if (ae.current_exp_time > 0 && cb->sensor_updata_exp_time_func)
		cb->sensor_updata_exp_time_func(ae.current_exp_time);
	if (ae.current_a_gain > 0 && cb->sensor_update_a_gain_func)
		cb->sensor_update_a_gain_func(ae.current_a_gain);
	if (ae.current_d_gain > 0 && cb->sensor_update_d_gain_func)
		cb->sensor_update_d_gain_func(ae.current_d_gain);
out:
	mutex_unlock(&priv->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(ak_isp_restart_sensor);

int ak_isp_get_awb_auto(int *enabled)
{
	AK_ISP_WB_TYPE_ATTR type;
	int ret;

	if (!priv || !enabled)
		return -ENODEV;
	mutex_lock(&priv->lock);
	if (!priv->capture_users || !priv->prepared) {
		ret = -ENODEV;
		goto out;
	}
	ret = ak_isp_vp_get_wb_type(&type);
	if (!ret) {
		if (type.wb_type > 1)
			ret = -EIO;
		else
			*enabled = type.wb_type;
	}
out:
	mutex_unlock(&priv->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(ak_isp_get_awb_auto);

int ak_isp_set_awb_auto(int enabled)
{
	AK_ISP_WB_TYPE_ATTR type;
	int ret;

	if (enabled != 0 && enabled != 1)
		return -EINVAL;
	if (!priv)
		return -ENODEV;
	mutex_lock(&priv->lock);
	if (!priv->capture_users || !priv->prepared)
		ret = -ENODEV;
	else {
		type.wb_type = enabled;
		ret = ak_isp_vp_set_wb_type(&type);
	}
	mutex_unlock(&priv->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(ak_isp_set_awb_auto);

int ak_isp_orientation(int *hflip, int *vflip)
{
	AK_ISP_MISC_ATTR misc;
	int flip, mirror, height_block_num;
	int ret;

	if (!priv || !hflip || !vflip)
		return -ENODEV;
	mutex_lock(&priv->lock);
	if (!priv->capture_users || !priv->prepared) {
		ret = -ENODEV;
		goto out;
	}
	/*
	 * The register is what the ISP does; AK_ISP_SET_FLIP_MIRROR sets it
	 * without the misc attributes.
	 */
	ak_isp_get_flip_mirror(&flip, &mirror, &height_block_num);
	if (*hflip >= 0)
		mirror = !!*hflip;
	if (*vflip >= 0)
		flip = !!*vflip;
	if (*hflip >= 0 || *vflip >= 0) {
		/* The misc attributes too, so the ISP's re-init keeps them. */
		ret = ak_isp_vo_get_misc_attr(&misc);
		if (ret)
			goto out;
		misc.mirror_en = mirror;
		misc.flip_en = flip;
		ret = ak_isp_vo_set_misc_attr(&misc);
		if (!ret)
			ret = ak_isp_set_flip_mirror(flip, mirror);
		if (ret)
			goto out;
	}
	*hflip = mirror;
	*vflip = flip;
	ret = 0;
out:
	mutex_unlock(&priv->lock);
	return ret;
}
EXPORT_SYMBOL_GPL(ak_isp_orientation);

static void akisp_osd_free_all(void)
{
	int out, chn;

	for (out = 0; out < 2; out++) {
		for (chn = 0; chn < AKISP_OSD_REGIONS; chn++) {
			struct akisp_osd_mem *m = &priv->osd[out][chn];

			if (m->retired_va)
				dma_free_coherent(NULL, m->retired_size,
						  m->retired_va, m->retired_pa);
			if (m->va)
				dma_free_coherent(NULL, m->size, m->va, m->pa);
			memset(m, 0, sizeof(*m));
		}
	}
}

static void akisp_put_locked(void)
{
	if (priv->capture_users)
		return;

	isp2_module_fini();
	/* The core is gone, so nothing reads the OSD memory any more. */
	akisp_osd_free_all();
	iounmap(priv->base);
	release_mem_region(AKISP_REG_MEM_START, RESOURCE_SIZE);
	priv->base = NULL;
	ak_isp_tuning_free(&priv->tuning);
}

void ak_isp_release(void)
{
	if (!priv)
		return;
	mutex_lock(&priv->lock);
	if (WARN_ON(!priv->capture_users)) {
		mutex_unlock(&priv->lock);
		return;
	}
	priv->capture_users--;
	if (!priv->capture_users) {
		priv->prepared = false;
		priv->set_style = NULL;
		priv->capture_context = NULL;
	}
	akisp_put_locked();
	mutex_unlock(&priv->lock);
}
EXPORT_SYMBOL_GPL(ak_isp_release);

/*
 * A style switch runs the capture driver's callback after dropping the
 * lock, so it can still be inside it when the capture user releases the
 * core. That is harmless while the driver exists: the callback finds the
 * core gone and returns -ENODEV. Before freeing the context it registered,
 * a capture driver calls this to wait those calls out. It is not done in
 * ak_isp_release(), which ak-cam calls holding the mutex its callback takes.
 */
void ak_isp_sync_style(void)
{
	if (priv)
		wait_event(priv->style_wq, !READ_ONCE(priv->style_calls));
}
EXPORT_SYMBOL_GPL(ak_isp_sync_style);

static int akisp_open(struct inode *node, struct file *file)
{
	int ret = 0;

	if (!priv)
		return -ENODEV;
	mutex_lock(&priv->lock);
	if (!priv->capture_users || !priv->prepared)
		ret = -ENODEV;
	mutex_unlock(&priv->lock);
	return ret;
}

static int akisp_release(struct inode *node, struct file *file)
{
	return 0;
}

static const struct file_operations akisp_ops = {
	.owner	= THIS_MODULE,
	.open	= akisp_open,
	.release = akisp_release,
	.unlocked_ioctl	= akisp_ioctl,
};

static struct miscdevice akisp_dev = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = AKISP_DEV_NAME,
	.fops = &akisp_ops,
	.mode	= 0600,
};

int __init akisp_init(void)
{
	int err = 0;

	priv = kzalloc(sizeof(struct akisp_char_pirv), GFP_KERNEL);
	if (!priv) {
		pr_err("%s: no mem\n", __func__);
		err = -ENOMEM;
		return err;
	}

	mutex_init(&priv->lock);
	init_waitqueue_head(&priv->style_wq);

	/* Install a callback that was registered before priv existed. */
	if (pending_sensor_cb) {
		priv->sensor_cb = pending_sensor_cb;
		pending_sensor_cb = NULL;
	}
	err = misc_register(&akisp_dev);
	if (err) {
		kfree(priv);
		priv = NULL;
		return err;
	}

	return 0;
}

void __exit akisp_exit(void)
{
	misc_deregister(&akisp_dev);
	kfree(priv);
	priv = NULL;
}

module_init(akisp_init);
module_exit(akisp_exit);

MODULE_AUTHOR("Anyka Microelectronic Ltd.");
MODULE_DESCRIPTION("Anyka isp apply for user space control");
MODULE_ALIAS("Anyka ISP Apply");
MODULE_LICENSE("GPL");

