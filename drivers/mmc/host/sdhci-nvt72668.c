#include <linux/err.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_fdt.h>
#include <linux/of_irq.h>
#include <linux/of_platform.h>
#include <linux/delay.h>
#include <linux/debugfs.h>
#include <linux/fs.h>
#include <linux/reboot.h>     

#include "sdhci.h"
#include "sdhci-pltfm.h"
#include "linux/dma-mapping.h"
#include "nvt_sdc.h"

#define EN_MPLL_OFF_EMMC	 0xc4	///< EMMC
extern unsigned long SYS_CLK_SetMpll(unsigned long off, unsigned long freq);
#ifdef CONFIG_NVT_MMC_IO	
void set_emmc_io_driving(struct nvt_mmc_hwplat *hwplat,u32 value, void __iomem *reg,unsigned int emmc_item );
#endif
static void __iomem *g_sdc_vbase = NULL;
#if defined(CONFIG_NVT_MMC_CLK_CHANGE)
static int emmc_clk_sw = 0;
#endif
#if defined(CONFIG_NVT_MMC_SSC)
static int emmc_ssc_sw = 0;
#endif

//extern unsigned long get_nvt_chipid(void);
unsigned long chip_id;
static struct nvt_mmc_hwplat *_hwplat = NULL;
//#define NVT_MMC_HS200_TRACE_EACH_BLK//don't enable.... this may cause data-crc error on 658
//#define NVT_MMC_SUPPORT_POWER_OFF_NOTIFICATION
//#define NVT_MMC_SUPPORT_PACKED_CMD
#define NVT_HS200_LOW_FREQ_RESET
//#define NVT_SECURE_LOCK_SET_DISABLE
#define CONFIG_NVT_MMC_GATING_EXTERNAL_ONLY //668 use //New clk-gating method without changing clk frequency
#define CONFIG_MMC_SDHCI_NVT_POWERDOWN_ADLL //668 use
#define NVT_MMC_DEBUGFS
static void sdhci_nvt_writeb(struct sdhci_host *host, u8 val, int reg)
{
	//debug_log("[MMC] reg = 0x%x, val = 0x%x", reg, val);

	switch (reg) {
		case SDHCI_POWER_CONTROL:
			/* clear pwr setting */
			val &= (u8)(~(7<<1));
			/* even 1.8V bus voltage on the board, we need to set SDHCI_POWER_330 still
			   since we switch 1.8V/3.3V via other way
			*/
			val |= SDHCI_POWER_330;
			writeb(val, host->ioaddr + reg);
			return;
		case SDHCI_TIMEOUT_CONTROL:
			/* always use the longest data timeout to prevent poor devices failed */
			writeb(0xf, host->ioaddr + reg);
			return;
		case SDHCI_HOST_CONTROL:
			writeb(val&((u8)(~SDHCI_CTRL_LED)), host->ioaddr + reg);
			return;
		default:
			break;
	}

	writeb(val, host->ioaddr + reg);
}

/* sdhci_nvt_writew(), sdhci_nvt_writel() and sdhci_nvt_readw() callback functions do nothing than setting/reading register
   we attach these MMIO callback functions for debug use when we need to trace the control flow of mmc layer
 */

static void sdhci_nvt_writew(struct sdhci_host *host, u16 val, int reg)
{
	//debug_log("[MMC] reg = 0x%x, val = %x", reg, val);
	writew(val, host->ioaddr + reg);
}

static void sdhci_nvt_writel(struct sdhci_host *host, u32 val, int reg)
{
	//debug_log("[MMC] reg = 0x%x, val = %x", reg, val);
	writel(val, host->ioaddr + reg);
}

static u16 sdhci_nvt_readw(struct sdhci_host *host, int reg)
{
	//debug_log("[MMC] reg = 0x%x, val = %x", reg, val);
	return readw(host->ioaddr + reg);
}

static unsigned int sdhci_nvt_get_max_clock(struct sdhci_host *host)
{
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);

	return hwplat->max_bus_clk;
}

static unsigned int sdhci_nvt_get_min_clock(struct sdhci_host *host)
{
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);

	return hwplat->min_bus_clk;
}

static unsigned int sdhci_nvt_get_timeout_clock(struct sdhci_host *host)
{
	return 1;
}

static u32 nvt_mmc_clk2div(struct nvt_mmc_hwplat *hwplat, u32 clk)
{
	u32 q = 0;
	u32 r = 0;
	/* TODO: make sure we have select faster clk source */
	u32 clk_src = hwplat->src_clk;

	/* the max clk using this approach is clk_src divied by 8 */
	if (clk_src/8 <= clk) {
		return 0;
	}

	q = (clk_src/(clk*4));
	r = (clk_src%(clk*4));
	q -= 2;
	if (r) {
		q += 1;
	}

	return q;
}


static int nvt_mmc_init(struct nvt_mmc_hwplat *hwplat)
{
	void __iomem *fcr = hwplat->fcr_vbase;
	void __iomem *nfc = hwplat->nfc_vbase;
	static int ioremap_done = 0;

	g_sdc_vbase = hwplat->sdc_vbase;
	_hwplat = hwplat;
#if defined(CONFIG_NVT_MMC_CLK_CHANGE)
	hwplat->clk_chang_done = 0 ;
	hwplat->clk_restore_done = 0;
#endif
#if defined(CONFIG_NVT_MMC_SSC)
	hwplat->ssc_done = 0;
#endif

	if (!ioremap_done) {
#if defined(CONFIG_MMC_SDHCI_NVT_POWERDOWN_ADLL)
		hwplat->adll_ctrl_reg = ioremap_nocache(NVT_ADLL_CTL_REG, 4);

#endif
		hwplat->ioremap_base = ioremap_nocache(NVT_IOREMAP_BASE,
			NVT_IOREMAP_REGION);
		hwplat->key_ctrl = hwplat->ioremap_base +
		    (NVT_REG_PHY_KEY_CTRL - NVT_IOREMAP_BASE);
#ifdef NVT_SECURE_LOCK_SET_DISABLE
                hwplat->secure_lock_ctrl = ioremap_nocache(NVT_REG_PHY_SECURE_LOCK_CTRL, 4);
#endif
#if defined(CONFIG_NVT_MMC_SSC)
                hwplat->ioremap_ssc_clkgen_base = ioremap_nocache(NVT_REG_CLK_GEN_BASE, 4);
                hwplat->ioremap_ssc_mpll_base = ioremap_nocache(NVT_REG_MPLL_BASE, 4);
#endif
		hwplat->clk_src_ctrl = hwplat->ioremap_base +
		    (NVT_REG_PHY_SRC_CLK_CTRL - NVT_IOREMAP_BASE);
		hwplat->arbitor_ctrl = hwplat->ioremap_base +
		    (NVT_REG_PHY_MMC_ARBITOR_CTRL - NVT_IOREMAP_BASE);
		hwplat->hw_reset_ctrl = hwplat->ioremap_base +
		    (NVT_REG_PHY_HW_RESET_CTRL - NVT_IOREMAP_BASE);
		hwplat->mpll_ctrl = hwplat->ioremap_base +
		    (NVT_REG_PHY_MPLL - NVT_IOREMAP_BASE);
#ifdef CONFIG_NVT_MMC_IO
		hwplat->emmc_io_driving_vbase = hwplat->ioremap_base +
		    (NVT_REG_EMMC_IODRV - NVT_IOREMAP_BASE);
#endif
		if ((!hwplat->key_ctrl) || (!hwplat->clk_src_ctrl) ||
				(!hwplat->arbitor_ctrl) || (!hwplat->hw_reset_ctrl)) {
			info_log("key_ctrl(%p), clk_src_ctrl(%p), arbitor_ctrl(%p) or hw_reset_ctrl(%p) remap failed",
					hwplat->key_ctrl, hwplat->clk_src_ctrl, hwplat->arbitor_ctrl, hwplat->hw_reset_ctrl);
			return -1;
		}

		hwplat->ioremap_acp_base = ioremap_nocache(NVT_IOREMAP_ACP_BASE,
			NVT_IOREMAP_ACP_REGION);
		hwplat->acp_ctrl0 = ioremap_nocache(NVT_REG_PHY_ACP_CTRL0, 4);
		hwplat->acp_ctrl1 = hwplat->ioremap_acp_base +
		    (NVT_REG_PHY_ACP_CTRL1 - NVT_IOREMAP_ACP_BASE);
		hwplat->acp_ctrl2 = hwplat->ioremap_acp_base +
		    (NVT_REG_PHY_ACP_CTRL2 - NVT_IOREMAP_ACP_BASE);
		hwplat->acp_ctrl3 = ioremap_nocache(NVT_REG_PHY_ACP_CTRL3, 4);

		if ((!hwplat->acp_ctrl0) || (!hwplat->acp_ctrl1) || (!hwplat->acp_ctrl2) || (!hwplat->acp_ctrl3)) {
			info_log("acp_ctrl0(%p), acp_ctrl1(%p), acp_ctrl2(%p) or acp_ctrl3(%p) remap failed",
					hwplat->acp_ctrl0, hwplat->acp_ctrl1, hwplat->acp_ctrl2, hwplat->acp_ctrl3);
			return -1;
		}
#if defined(CONFIG_MMC_SDHCI_NVT_HS400)
		hwplat->adll_bg = ioremap_nocache(NVT_ADLL_BIAS, 4);

		if ((!hwplat->adll_bg)) {
			info_log("adll_bg(%p) remap failed", hwplat->adll_bg);
			return -1;
		}
#endif

		ioremap_done = 1;
	}

	/* set mmc controller arbitor to allow only mainchip to control mmc registers */
	writel(NVT_CTRL_KEY1, hwplat->key_ctrl);
	writel(NVT_CTRL_KEY2, hwplat->key_ctrl);
	writel((readl(hwplat->arbitor_ctrl) & (u32)(~NVT_EMMC_STBC_ENABLE)), hwplat->arbitor_ctrl);

	writel(NVT_CTRL_KEY1, hwplat->key_ctrl);
	writel(NVT_CTRL_KEY2, hwplat->key_ctrl);
	writel((readl(hwplat->arbitor_ctrl) | NVT_EMMC_MAINCHIP_ENABLE), hwplat->arbitor_ctrl);

#ifdef NVT_SECURE_LOCK_SET_DISABLE
	/*usually secure_lock setting is done by onboot/xboot , but if we load kernel using openocd ... 
		this setting may miss.  if this case is happened, enable following code.
	*/
        writel(NVT_CTRL_KEY1, hwplat->key_ctrl);
        writel(NVT_CTRL_KEY2, hwplat->key_ctrl);
        writel((readl(hwplat->secure_lock_ctrl) & ~(NVT_EMMC_SECURE_LOCK_ENABLE)), hwplat->secure_lock_ctrl);
#endif
	/**
	 Be Careful,
	 1. low MPLL
	 2. HW reset
	 3. use user MPLL (much higher clk)
	 */

	/* use low MPLL first before HW reset */
	SYS_CLK_SetMpll(EN_MPLL_OFF_EMMC, 208>>2);
	udelay(1);

	/* host HW reset */
	writel(NVT_CTRL_KEY1, hwplat->key_ctrl);
	writel(NVT_CTRL_KEY2, hwplat->key_ctrl);
	writel((readl(hwplat->hw_reset_ctrl) | NVT_EMMC_HW_RESET_START), hwplat->hw_reset_ctrl);

	udelay(1);

	writel(NVT_CTRL_KEY1, hwplat->key_ctrl);
	writel(NVT_CTRL_KEY2, hwplat->key_ctrl);
	writel((readl(hwplat->hw_reset_ctrl) & (u32)(~NVT_EMMC_HW_RESET_START)), hwplat->hw_reset_ctrl);
#if defined(CONFIG_MMC_SDHCI_NVT_POWERDOWN_ADLL)
	/*The adll control register will be reseted to default value after mmc hw reset */
		writel(NVT_POWERDOWN_ADLL, hwplat->adll_ctrl_reg);
#endif

	udelay(1);

	/* OK, we can use user-defined MPLL now */
	SYS_CLK_SetMpll(EN_MPLL_OFF_EMMC, (hwplat->src_clk/1000000)>>2);
	udelay(1);

	/* TODO: make sure the src clk value is correct */
	/* ... */

	/* change to high emmc clk src */
	writel(NVT_CTRL_KEY1, hwplat->key_ctrl);
	writel(NVT_CTRL_KEY2, hwplat->key_ctrl);
	writel(readl(hwplat->clk_src_ctrl)|NVT_EMMC_FAST_CLK_SRC_ENABLE, hwplat->clk_src_ctrl);

	/* this register might be modified by STBC, need to set its default value again, or cmd might error */
	writel(FCR_CPBLT_DEFAULT, fcr+REG_FCR_CPBLT);

	/* set DMA beat mode, 0x3:16_8_4, 0x2: 8_4, 0x1:4, 0x0:1*/
	writel(((0x3<<20) | FCR_FUNC_CTRL_DEFAULT), fcr+REG_FCR_FUNC_CTRL);

	/* enable SW card detect function */
	writel(readl(fcr+REG_FCR_FUNC_CTRL)|FCR_FUNC_CTRL_SW_CDWP_ENABLE, fcr+REG_FCR_FUNC_CTRL);

	/* force card always exists */
	writel((readl(fcr+REG_FCR_FUNC_CTRL) & (u32)(~FCR_FUNC_CTRL_SW_SD_CD)), fcr+REG_FCR_FUNC_CTRL);

	/* data bus is little endian */
	writel((readl(fcr+REG_FCR_FUNC_CTRL) | FCR_FUNC_CTRL_LITTLE_ENDIAN), fcr+REG_FCR_FUNC_CTRL);

	/* do not bypass sd clk */
	writel((readl(fcr+REG_FCR_CPBLT) & (u32)(~FCR_CPBLT_SD_CLK_BYPASS)), fcr+REG_FCR_CPBLT);

	/* since NFC has nand and eMMC, select eMMC */
	writel((readl(nfc+REG_NFC_SYS_CTRL) | NFC_EMMC_SEL), nfc+REG_NFC_SYS_CTRL);

	/* disable HS200 for now */
	writel(0, fcr+REG_FCR_HS200_CTRL);

	/* disable AHB to AXI ACP */
	writel((readl(hwplat->acp_ctrl1) & (u32)(~NVT_ACP_AHB2AXI_ENABLE)), hwplat->acp_ctrl1);
	hwplat->gating_status = 1;// we froce initial clock for cmd0
	udelay(1);
#ifdef CONFIG_NVT_MMC_IO	
	/*set io driving*/
	{
	    int i = 0;
	    /*enable stbc io setting */
	    for(i = 0; i <= 7; i++){
		set_emmc_io_driving( hwplat,hwplat->emmc_iodrv.data[i],hwplat->emmc_io_driving_vbase, i);
	    }
	    set_emmc_io_driving( hwplat,hwplat->emmc_iodrv.cmd,hwplat->emmc_io_driving_vbase, 8);
	    set_emmc_io_driving( hwplat,hwplat->emmc_iodrv.clk,hwplat->emmc_io_driving_vbase, 9);
#if defined(MMC_HS400_IO_DRIVING) 
	    set_emmc_io_driving( hwplat, hwplat->emmc_iodrv.ds,hwplat->emmc_io_driving_vbase,10);
#endif
	}
#endif

	return 0;
}

static void nvt_mmc_deinit(struct nvt_mmc_hwplat *hwplat)
{
	iounmap(hwplat->ioremap_base);
#ifdef NVT_SECURE_LOCK_SET_DISABLE 
        iounmap(hwplat->secure_lock_ctrl);
#endif
	iounmap(hwplat->acp_ctrl0);
	iounmap(hwplat->acp_ctrl3);
	iounmap(hwplat->ioremap_acp_base);
#if defined(CONFIG_MMC_SDHCI_NVT_HS400)
	iounmap(hwplat->adll_bg);
#endif
#if defined(CONFIG_NVT_MMC_SSC)
	iounmap(hwplat->ioremap_ssc_clkgen_base);
	iounmap(hwplat->ioremap_ssc_mpll_base);
#endif
#if defined(CONFIG_MMC_SDHCI_NVT_POWERDOWN_ADLL)
	iounmap(hwplat->adll_ctrl_reg);
#endif
}

static int nvt_mmc_set_bus_width(struct nvt_mmc_hwplat *hwplat, int bus_width)
{
	void __iomem *sdc = hwplat->sdc_vbase;
	void __iomem *fcr = hwplat->fcr_vbase;

	debug_log("[MMC] bus width = %d", bus_width);

        switch (bus_width) {
		case MMC_BUS_WIDTH_1:
                        writeb((readb(sdc+REG_SDC_HOST_CTRL) & (u8)(~SDC_HOST_CTRL_4BIT)), sdc+REG_SDC_HOST_CTRL);
                        writel((readl(fcr+REG_FCR_FUNC_CTRL) & (u32)(~FCR_FUNC_CTRL_MMC_8BIT)), fcr+REG_FCR_FUNC_CTRL);
                        writeb((readb(sdc+REG_SDC_HOST_CTRL) & (u8)(~SDC_HOST_CTRL_8BIT)), sdc+REG_SDC_HOST_CTRL);
                        break;
                case MMC_BUS_WIDTH_4:
                        writeb((readb(sdc+REG_SDC_HOST_CTRL) | (u8)SDC_HOST_CTRL_4BIT), sdc+REG_SDC_HOST_CTRL);
                        writel((readl(fcr+REG_FCR_FUNC_CTRL) & (u32)(~FCR_FUNC_CTRL_MMC_8BIT)), fcr+REG_FCR_FUNC_CTRL);
                        writeb((readb(sdc+REG_SDC_HOST_CTRL) & (u8)(~SDC_HOST_CTRL_8BIT)), sdc+REG_SDC_HOST_CTRL);
                        break;
                case MMC_BUS_WIDTH_8:
			/* note: following setting sequence is very important, __NEVER__ try to change the sequence!! */
                        writeb((readb(sdc+REG_SDC_HOST_CTRL) | (u8)SDC_HOST_CTRL_4BIT), sdc+REG_SDC_HOST_CTRL);
                        writel((readl(fcr+REG_FCR_FUNC_CTRL) | (u32)FCR_FUNC_CTRL_MMC_8BIT), fcr+REG_FCR_FUNC_CTRL);
                        writeb((readb(sdc+REG_SDC_HOST_CTRL) | (u8)SDC_HOST_CTRL_8BIT), sdc+REG_SDC_HOST_CTRL);
                        break;
                default:
                        info_log("invalid bus width(%d)", bus_width);
                        //return 1;
                        return -1;
        }

	udelay(1);

	return 0;
}

static int _nvt_mmc_set_bus_timing_mode(struct nvt_mmc_hwplat *hwplat,
				   enum NVT_MMC_SPEED_MODE speed_mode,
                                   enum NVT_MMC_DATA_LATCH latch,
				   int  enhanced_strobe
					)
{
	void __iomem *sdc = hwplat->sdc_vbase;
	void __iomem *fcr = hwplat->fcr_vbase;

	debug_log("[MMC] speed_mode = %d", speed_mode);
	debug_log("[MMC] latch = %d", latch);

        if ((speed_mode == NVT_MMC_HIGH_SPEED) || (speed_mode == NVT_MMC_HS200)) {
                writeb(readb(sdc+REG_SDC_HOST_CTRL) | SDC_HOST_CTRL_HIGH_SPEED, sdc+REG_SDC_HOST_CTRL);
		mdelay(1);
                if (speed_mode == NVT_MMC_HS200) {
			writel(readl(fcr+REG_FCR_HS200_CTRL) | FCR_HS200_CTRL_DISABLE_CMD_CONFLICT, fcr+REG_FCR_HS200_CTRL);
			writel(readl(fcr+REG_FCR_HS200_CTRL) & (u32)(~(FCR_HS200_OUTPUT_SELECT_MASK)), fcr+REG_FCR_HS200_CTRL);
			writel(readl(fcr+REG_FCR_HS200_CTRL) | FCR_HS200_OUTPUT_SELECT_PHASE(hwplat->host_clk_shift), fcr+REG_FCR_HS200_CTRL);
		#ifdef NVT_MMC_HS200_TRACE_EACH_BLK
			writel(readl(fcr+REG_FCR_HS200_CTRL) | FCR_HS200_CTRL_HW_TRACK_EACH_BLK, fcr+REG_FCR_HS200_CTRL);
		#endif
                        writel(readl(fcr+REG_FCR_HS200_CTRL) | FCR_HS200_CTRL_ENABLE, fcr+REG_FCR_HS200_CTRL);
                } else {
                        writel(readl(fcr+REG_FCR_HS200_CTRL) & (u32)(~FCR_HS200_CTRL_ENABLE), fcr+REG_FCR_HS200_CTRL);
			writel(readl(fcr+REG_FCR_HS200_CTRL) & (u32)(~FCR_HS200_CTRL_DISABLE_CMD_CONFLICT), fcr+REG_FCR_HS200_CTRL);
                }
        } else if (speed_mode == NVT_MMC_LEGACY_SPEED) {
                writel(readl(fcr+REG_FCR_HS200_CTRL) & (u32)(~FCR_HS200_CTRL_ENABLE), fcr+REG_FCR_HS200_CTRL);
                writeb(readb(sdc+REG_SDC_HOST_CTRL) & (u8)(~SDC_HOST_CTRL_HIGH_SPEED), sdc+REG_SDC_HOST_CTRL);
        } else {
                info_log("[MMC] not support host speed mode(%d)", speed_mode);
                return -1;
        }

        if (latch == NVT_MMC_SINGLE_LATCH) {
                writel(readl(fcr+REG_FCR_CPBLT) & (u32)(~FCR_CPBLT_DUAL_DATA_RATE_ENABLE), fcr+REG_FCR_CPBLT);
        } else if (latch == NVT_MMC_DUAL_LATCH) {
                writel(readl(fcr+REG_FCR_CPBLT) | FCR_CPBLT_DUAL_DATA_RATE_ENABLE, fcr+REG_FCR_CPBLT);
        } else {
                info_log("[MMC] latch(%d) is invalid.", latch);
                return -1;
        }

	if(speed_mode == NVT_MMC_HS200 &&latch == NVT_MMC_DUAL_LATCH ){
                writel(readl(fcr+REG_FCR_HS200_CTRL) | (u32)(  FCR_HS200_CTRL_RESET_DLL  ), fcr+REG_FCR_HS200_CTRL);
	}
	
	if(enhanced_strobe == 1){
                writel(readl(fcr+REG_FCR_HS200_CTRL) 
			| (u32)(  FCR_HS200_CTRL_EXTEND_STROBE | FCR_HS200_CTRL_EXTSTRB_LATCH )
			, fcr+REG_FCR_HS200_CTRL);
	}else{
	}

	udelay(1);

        return 0;
}
static int nvt_mmc_set_bus_timing_mode(struct nvt_mmc_hwplat *hwplat,
				   enum NVT_MMC_SPEED_MODE speed_mode,
                                   enum NVT_MMC_DATA_LATCH latch)
{
	return  _nvt_mmc_set_bus_timing_mode(hwplat, speed_mode, latch,0);
}

static void nvt_mmc_set_adll_init(void __iomem *fcr)
{
	unsigned int reg_val = readl(fcr+REG_FCR_ADLL_CFG_REG);
        printk("MMC:  adll  init!!\n");
        //printk(" before adll init cfg = 0x%x\n",reg_val);
	reg_val = ADLL_CFG_SET_ADLL_EN(reg_val, 0x1);
	reg_val = ADLL_CFG_SET_RGL_LDOA(reg_val, 0x01);
	reg_val = ADLL_CFG_SET_REG_NM(reg_val, 0x1);
	reg_val = ADLL_CFG_SET_REG_SW(reg_val, 0x2);
	reg_val = ADLL_CFG_SET_BAND_SEL(reg_val, 0x1);
	writel(reg_val, fcr+REG_FCR_ADLL_CFG_REG);
	reg_val = readl(fcr+REG_FCR_ADLL_CFG_REG);
        //printk(" aflter adll init cfg = 0x%x\n",reg_val);
}
#if 0
static int nvt_mmc_set_adll_top(struct nvt_mmc_hwplat *hwplat)
{
	void __iomem *fcr = NULL;
	int retry = 0;
	if (unlikely(!hwplat)) {
		info_log("hwplat is null");
		return 0;
	}
	fcr = hwplat->fcr_vbase;
        nvt_mmc_set_adll_init(fcr);
	//printk("adll start!!\n");
	udelay(50);
	writel(readl(fcr+REG_FCR_ADLL_CFG_REG)&(~ADLL_CFG_ADS_RESET), fcr+REG_FCR_ADLL_CFG_REG);
	udelay(20);

	do
	{
		if((readl(fcr+REG_FCR_ADLL_STATUS_REG)&ADLL_STATUS_FDLOCK))
		{
			printk("MMC: adll Ready!!\n");
			return 1;
		}

		retry++;
		udelay(1);

		//    }while(retry<10);
	}while(1);

	return 0;
}
#endif
static int nvt_mmc_set_adll_top2(struct nvt_mmc_hwplat *hwplat,unsigned int clk)
{
    u32 divisor = 0;
    void __iomem *sdc = NULL;
    void __iomem *fcr = NULL;
    int retry = 0;
    u32 clk_src = 0;
    unsigned int reg_val = 0;

    if (unlikely(!hwplat)) {
        info_log("hwplat is null");
        return 0;
    }

    sdc = hwplat->sdc_vbase;
    fcr = hwplat->fcr_vbase;
    clk_src = hwplat->src_clk;

    debug_log("bus clk = %u", clk);
    //printk("emmc bus clk = %u\n", clk);

    if (clk != 0) {
        /* stop bus clk first */
        writel(0, sdc+REG_SDC_CLK_CTRL);


        /* if clk is higher than 1/4 of eMMC clk source, use 1/4 clk source, which is the max rate */

        //for mt case, onboot set emmc run 200 Mhz(emmc pll 800MHz) , but kernel config keep 180Mhz... 
        //if we don't enable fast clk.. it will be just 100Mhz
        //there are other solution like... 1. dtb set emmc 200Mhz  2. emmc set pll on kernel...
        // but add the mt case will make the smallest side-effect... 
        debug_log("[mmc]clk %d clk source %d\n", clk, clk_src);
#define HS200_FASTEST_CLK_THRESHOLD	(100000000) 
        if ( (clk >= (clk_src/4)) || (clk > HS200_FASTEST_CLK_THRESHOLD) ) {
            debug_log("mmc fast clk enable !!!!!!!!!!!\n");
#define FASTEST_CLK_ENABLE_THRESHOLD (180000000)
            if(clk_src > (FASTEST_CLK_ENABLE_THRESHOLD*4 ) ){
                //desgner talk us don't seting fastest_clk_enable at high frequency. 
                //becasue the design may not run normally at high frequency. this circuit is run x4 clk that others
                SYS_CLK_SetMpll(EN_MPLL_OFF_EMMC, (FASTEST_CLK_ENABLE_THRESHOLD/1000000));
                udelay(1);
            }
            writel(readl(fcr+REG_FCR_HS200_CTRL) | FCR_HS200_CRTL_FASTEST_CLK, fcr+REG_FCR_HS200_CTRL);
            if(clk_src > (FASTEST_CLK_ENABLE_THRESHOLD*4 ) ){
                SYS_CLK_SetMpll(EN_MPLL_OFF_EMMC, (hwplat->src_clk/1000000)>>2);
                udelay(1);
            }
        } else {
            writel(readl(fcr+REG_FCR_HS200_CTRL) & (u32)(~FCR_HS200_CRTL_FASTEST_CLK), fcr+REG_FCR_HS200_CTRL);

            divisor = nvt_mmc_clk2div(hwplat, clk);

            /* sanity check divisor */
            WARN_ON((divisor > SDC_MAX_CLK_DIV));

            /* use NVT's clk scheme */
            writel((readl(fcr+REG_FCR_FUNC_CTRL)|FCR_FUNC_CTRL_SD_FLEXIBLE_CLK), fcr+REG_FCR_FUNC_CTRL);
        }

        /* turn on bus internal clk */
        writel((SDC_CLK_CTRL_INCLK_ENABLE|SDC_CLK_CTRL_SDCLK_FREQ_SEL_EX(divisor)), sdc+REG_SDC_CLK_CTRL);

        /* wait internal clk stable */
        while (!(readl(sdc+REG_SDC_CLK_CTRL) & SDC_CLK_CTRL_INCLK_STABLE)) {
            debug_log("wait clk stable");
        }

		/* Switch hardware to ARM */
		writel((readl(hwplat->ioremap_base) | NVT_MMC_SW_TO_ARM),(hwplat->ioremap_base));

		/* Select clock from AHB clock  */
		writel((readl(hwplat->ioremap_base + NVT_ADLL_CLK_SEL_OFFSET) |
			(NVT_ADLL_CLK_SEL)),(hwplat->ioremap_base + NVT_ADLL_CLK_SEL_OFFSET));

		/* turn on ADLL BAIS for EMMC */
		writel((readl(hwplat->adll_bg) | (NVT_ADLL_BIAS_EMMC_PDN)),
				hwplat->adll_bg);
        
        nvt_mmc_set_adll_init(fcr);
        //printk("adll start!!\n");
        //
        //adll setting start
        udelay(50);
        writel(readl(fcr+REG_FCR_ADLL_CFG_REG)&(~ADLL_CFG_ADS_RESET), fcr+REG_FCR_ADLL_CFG_REG);
        udelay(20);

        do
        {
            if((readl(fcr+REG_FCR_ADLL_STATUS_REG)&ADLL_STATUS_FDLOCK))
            {
                reg_val = readl(fcr+REG_FCR_ADLL_CFG_REG);
                printk("MMC: adll Ready!!\n");
                printk("adll init cfg = 0x%x\n",reg_val);
                break;
            }

            retry++;
            udelay(1);

        }while(1);
        //adll setting end
        reg_val = readl(fcr+REG_FCR_ADLL_CFG_REG);
        
        reg_val = ADLL_CFG_SET_ADLL_WRITE_CLK_PHASE(reg_val,hwplat->host_adll_write_phase);
        reg_val = ADLL_CFG_SET_ADLL_READ_CLK_PHASE(reg_val,hwplat->host_adll_read_phase);
	writel(reg_val, fcr+REG_FCR_ADLL_CFG_REG);

        
        //
        /* OK, turn on the bus clk */
        writel((readl(sdc+REG_SDC_CLK_CTRL)|SDC_CLK_CTRL_SDCLK_ENABLE), sdc+REG_SDC_CLK_CTRL);

        ///* wait 10us to do anything further, in order to make sure bus clk is stable */
        //mdelay(1);
        udelay(10); 
    }
    return 0;
}

static int nvt_mmc_set_bus_clk(struct nvt_mmc_hwplat *hwplat,unsigned int clk)
{
	u32 divisor = 0;
	void __iomem *sdc = NULL;
	void __iomem *fcr = NULL;
	u32 clk_src = 0;

	if (unlikely(!hwplat)) {
		info_log("hwplat is null");
		return 0;
	}

	sdc = hwplat->sdc_vbase;
	fcr = hwplat->fcr_vbase;
	clk_src = hwplat->src_clk;

	debug_log("bus clk = %u", clk);
	//printk("emmc bus clk = %u\n", clk);

	if (clk != 0) {
		/* stop bus clk first */
		writel(0, sdc+REG_SDC_CLK_CTRL);

		/* if clk is higher than 1/4 of eMMC clk source, use 1/4 clk source, which is the max rate */

		//for mt case, onboot set emmc run 200 Mhz(emmc pll 800MHz) , but kernel config keep 180Mhz... 
		//if we don't enable fast clk.. it will be just 100Mhz
		//there are other solution like... 1. dtb set emmc 200Mhz  2. emmc set pll on kernel...
		// but add the mt case will make the smallest side-effect... 
		debug_log("[mmc]clk %d clk source %d\n", clk, clk_src);
		#define HS200_FASTEST_CLK_THRESHOLD	(100000000) 
		if ( (clk >= (clk_src/4)) || (clk > HS200_FASTEST_CLK_THRESHOLD) ) {
			debug_log("mmc fast clk enable !!!!!!!!!!!\n");
			#define FASTEST_CLK_ENABLE_THRESHOLD (180000000)
			if(clk_src > (FASTEST_CLK_ENABLE_THRESHOLD*4 ) ){
			//desgner talk us don't seting fastest_clk_enable at high frequency. 
			//becasue the design may not run normally at high frequency. this circuit is run x4 clk that others
				SYS_CLK_SetMpll(EN_MPLL_OFF_EMMC, (FASTEST_CLK_ENABLE_THRESHOLD/1000000));
				udelay(1);
			}
			writel(readl(fcr+REG_FCR_HS200_CTRL) | FCR_HS200_CRTL_FASTEST_CLK, fcr+REG_FCR_HS200_CTRL);
			if(clk_src > (FASTEST_CLK_ENABLE_THRESHOLD*4 ) ){
				SYS_CLK_SetMpll(EN_MPLL_OFF_EMMC, (hwplat->src_clk/1000000)>>2);
				udelay(1);
			}
		} else {
			writel(readl(fcr+REG_FCR_HS200_CTRL) & (u32)(~FCR_HS200_CRTL_FASTEST_CLK), fcr+REG_FCR_HS200_CTRL);

			divisor = nvt_mmc_clk2div(hwplat, clk);

			/* sanity check divisor */
			WARN_ON((divisor > SDC_MAX_CLK_DIV));

			/* use NVT's clk scheme */
			writel((readl(fcr+REG_FCR_FUNC_CTRL)|FCR_FUNC_CTRL_SD_FLEXIBLE_CLK), fcr+REG_FCR_FUNC_CTRL);
		}

		/* turn on bus internal clk */
		writel((SDC_CLK_CTRL_INCLK_ENABLE|SDC_CLK_CTRL_SDCLK_FREQ_SEL_EX(divisor)), sdc+REG_SDC_CLK_CTRL);

		/* wait internal clk stable */
		while (!(readl(sdc+REG_SDC_CLK_CTRL) & SDC_CLK_CTRL_INCLK_STABLE)) {
			debug_log("wait clk stable");
		}

		/* OK, turn on the bus clk */
		writel((readl(sdc+REG_SDC_CLK_CTRL)|SDC_CLK_CTRL_SDCLK_ENABLE), sdc+REG_SDC_CLK_CTRL);

		///* wait 10us to do anything further, in order to make sure bus clk is stable */
		//mdelay(1);
		udelay(10); 
		//printk("clk ungated\n");
	}
#if defined (CONFIG_MMC_CLKGATE) || defined(CONFIG_NVT_MMC_CLKGATE)
	else{
		//this is clock gated status.
		writel(0, sdc+REG_SDC_CLK_CTRL);
		//printk("clk gated\n");
	}
#endif

	return 0;
}
#if defined(CONFIG_NVT_MMC_SSC)
static int nvt_mmc_ssc_init(struct nvt_mmc_hwplat *hwplat)
{
	writeb(0x02, hwplat->ioremap_ssc_clkgen_base);
	printk("Set 0x02, [0xFD0200BC] = 0x%p\n", readl(hwplat->ioremap_ssc_clkgen_base));
	writeb(0x22, hwplat->ioremap_ssc_mpll_base);
	printk("Set 0x22, [0xFD670250] = 0x%p\n",  readl(hwplat->ioremap_ssc_mpll_base));
	writeb(0x32, hwplat->ioremap_ssc_mpll_base);
	printk("Set 0x32, [0xFD670250] = 0x%p\n", readl(hwplat->ioremap_ssc_mpll_base));
	writeb(0x52, hwplat->ioremap_ssc_mpll_base);
	printk("Set 0x52, [0xFD670250] = 0x%p\n", readl(hwplat->ioremap_ssc_mpll_base));
}

static int nvt_mmc_ssc(struct nvt_mmc_hwplat *hwplat)
{
    //if(!hwplat->ssc_done && emmc_ssc_sw)
    if(!hwplat->ssc_done )
    {
	printk("[DBG]MMC SSC Enable!\n");

	nvt_mmc_ssc_init(hwplat);

	/* 30K 1% */
	writeb(0x64, hwplat->ioremap_ssc_mpll_base + NVT_REG_MMC_SSC_VAR1);
	writeb(0x1A, hwplat->ioremap_ssc_mpll_base + NVT_REG_MMC_SSC_VAR2);
	printk("Set 0x64, [0xFD670254] = 0x%p\n", readl(hwplat->ioremap_ssc_mpll_base + NVT_REG_MMC_SSC_VAR1));
	printk("Set 0x1A, [0xFD67025C] = 0x%p\n", readl(hwplat->ioremap_ssc_mpll_base + NVT_REG_MMC_SSC_VAR2));
	hwplat->ssc_done = 1;
    }
}
#endif

#if defined(CONFIG_NVT_MMC_CLK_CHANGE)
static int nvt_mmc_change_bus_clk(struct nvt_mmc_hwplat *hwplat, unsigned int clk)
{
	u32 divisor = 0;
	void __iomem *sdc = NULL;
	void __iomem *fcr = NULL;
	u32 clk_src = 0;

	if (unlikely(!hwplat)) {
		info_log("hwplat is null");
		return 0;
	}

	sdc = hwplat->sdc_vbase;
	fcr = hwplat->fcr_vbase;
	clk_src = hwplat->src_clk;

	debug_log("bus clk = %u", clk);
	//printk("emmc bus clk = %u\n", clk);

	if (clk != 0) {
		/* stop bus clk first */
		writel(0, sdc+REG_SDC_CLK_CTRL);

		/* if clk is higher than 1/4 of eMMC clk source, use 1/4 clk source, which is the max rate */

		//for mt case, onboot set emmc run 200 Mhz(emmc pll 800MHz) , but kernel config keep 180Mhz...
		//if we don't enable fast clk.. it will be just 100Mhz
		//there are other solution like... 1. dtb set emmc 200Mhz  2. emmc set pll on kernel...
		// but add the mt case will make the smallest side-effect... 
		debug_log("[mmc]clk %d clk source %d\n", clk, clk_src);
		#define HS200_FASTEST_CLK_THRESHOLD	(100000000) 
		if ( ((clk >= (clk_src/4)) || (clk > HS200_FASTEST_CLK_THRESHOLD))) {
			debug_log("mmc fast clk enable !!!!!!!!!!!\n");
			#define FASTEST_CLK_ENABLE_THRESHOLD (180000000)
			if(clk_src > (FASTEST_CLK_ENABLE_THRESHOLD*4 ) ){
			//desgner talk us don't seting fastest_clk_enable at high frequency. 
			//becasue the design may not run normally at high frequency. this circuit is run x4 clk that others
				SYS_CLK_SetMpll(EN_MPLL_OFF_EMMC, (FASTEST_CLK_ENABLE_THRESHOLD/1000000));
				udelay(1);
			}
			writel(readl(fcr+REG_FCR_HS200_CTRL) | FCR_HS200_CRTL_FASTEST_CLK, fcr+REG_FCR_HS200_CTRL);
			if(clk_src > (FASTEST_CLK_ENABLE_THRESHOLD*4 ) ){
				SYS_CLK_SetMpll(EN_MPLL_OFF_EMMC, (hwplat->src_clk/1000000)>>2);
				udelay(1);
			}
			else
			{
			    #define EMMC_CHANGE_CLK 170000000 
			    if (emmc_clk_sw)
			    {
				if (!hwplat->clk_chang_done)
				{
				    SYS_CLK_SetMpll(EN_MPLL_OFF_EMMC,
					    EMMC_CHANGE_CLK/1000000);
				    hwplat->clk_chang_done = true;
				}
				hwplat->clk_restore_done = false;
			    }
			    else
			    {
				if (!hwplat->clk_restore_done)
				{
				    SYS_CLK_SetMpll(EN_MPLL_OFF_EMMC,
					    (clk/1000000));
				    hwplat->clk_restore_done = true;
				}
				hwplat->clk_chang_done = false;
			    }
				udelay(1);

			}
		} else {
			writel(readl(fcr+REG_FCR_HS200_CTRL) & (u32)(~FCR_HS200_CRTL_FASTEST_CLK), fcr+REG_FCR_HS200_CTRL);

			divisor = nvt_mmc_clk2div(hwplat, clk);

			/* sanity check divisor */
			WARN_ON((divisor > SDC_MAX_CLK_DIV));

			/* use NVT's clk scheme */
			writel((readl(fcr+REG_FCR_FUNC_CTRL)|FCR_FUNC_CTRL_SD_FLEXIBLE_CLK), fcr+REG_FCR_FUNC_CTRL);
		}

		/* turn on bus internal clk */
		writel((SDC_CLK_CTRL_INCLK_ENABLE|SDC_CLK_CTRL_SDCLK_FREQ_SEL_EX(divisor)), sdc+REG_SDC_CLK_CTRL);

		/* wait internal clk stable */
		while (!(readl(sdc+REG_SDC_CLK_CTRL) & SDC_CLK_CTRL_INCLK_STABLE)) {
			debug_log("wait clk stable");
		}

		/* OK, turn on the bus clk */
		writel((readl(sdc+REG_SDC_CLK_CTRL)|SDC_CLK_CTRL_SDCLK_ENABLE), sdc+REG_SDC_CLK_CTRL);

		///* wait 10us to do anything further, in order to make sure bus clk is stable */
		//mdelay(1);
		udelay(10); 
		//printk("clk ungated\n");
	}
#if defined (CONFIG_MMC_CLKGATE) || defined(CONFIG_NVT_MMC_CLKGATE)
	else{
		//this is clock gated status.
		writel(0, sdc+REG_SDC_CLK_CTRL);
		//printk("clk gated\n");
	}
#endif

	return 0;
}
#endif

static void nvt_mmc_host_reset(struct sdhci_host *host)
{
	int timeout_count = 1000;

	writeb(SDHCI_RESET_CMD|SDHCI_RESET_DATA, host->ioaddr + SDHCI_SOFTWARE_RESET);
	while (sdhci_readb(host, SDHCI_SOFTWARE_RESET) & (SDHCI_RESET_CMD|SDHCI_RESET_DATA)) {
		udelay(1);
		timeout_count--;
		if (timeout_count == 0) {
			info_log("EMMC : nvt_mmc_host_reset timeout\n");	
			break;
		}
	}

}

static void sdhci_nvt_platform_bus_width(struct sdhci_host *host, int width)
{
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);
	void __iomem *fcr = hwplat->fcr_vbase;
	unsigned char timing = host->mmc->ios.timing;
	unsigned int reg_val;
	int err = 0;

	debug_log("[MMC] mmc ask bus width = %d", width);
	if( (err = nvt_mmc_set_bus_width(hwplat ,width) ) ){
		return; 
	}

	reg_val = readl(fcr+REG_FCR_ADLL_CFG_REG);
	reg_val = ADLL_CFG_SET_ADLL_EN(reg_val, 0x0);
	writel(reg_val, fcr+REG_FCR_ADLL_CFG_REG);

	/* since sdhci layer only set DDR/SDR/HS200 when host is capable of SD 3.0,
	   we set them here
	 */
	switch (timing) {
		case MMC_TIMING_LEGACY:
		case MMC_TIMING_MMC_HS:
		case MMC_TIMING_SD_HS:	
		case MMC_TIMING_UHS_SDR12:
		case MMC_TIMING_UHS_SDR25:
		case MMC_TIMING_UHS_SDR50:
			//printk("MMC TIMING: SDR \n");
			//if(hwplat->cur_clk > MMC_HIGH_52_MAX_DTR )
			//	nvt_mmc_set_bus_clk(hwplat,52000000);
			nvt_mmc_set_bus_timing_mode(hwplat, NVT_MMC_HIGH_SPEED, NVT_MMC_SINGLE_LATCH);
			break;
		case MMC_TIMING_UHS_DDR50:
			//if(hwplat->cur_clk > MMC_HIGH_52_MAX_DTR )
			//	nvt_mmc_set_bus_clk(hwplat,52000000);
			//printk("MMC TIMING: DDR52 \n");
			nvt_mmc_set_bus_timing_mode(hwplat, NVT_MMC_HIGH_SPEED, NVT_MMC_DUAL_LATCH);
			break;
		case MMC_TIMING_MMC_HS200:
			//printk("MMC TIMING: HS200 \n");
			nvt_mmc_set_bus_timing_mode(hwplat,NVT_MMC_HS200, NVT_MMC_SINGLE_LATCH);
#ifdef NVT_HS200_LOW_FREQ_RESET 
			/* SW workaround for NVT controller when switch to HS200 */
			nvt_mmc_set_bus_clk(hwplat,52000000);
#endif
			nvt_mmc_host_reset(host);
			nvt_mmc_set_bus_clk(hwplat, hwplat->cur_clk);
			break;
		case MMC_TIMING_MMC_HS400:
			printk("MMC TIMING: HS400 \n");
			if(hwplat->cur_clk <hwplat->max_bus_clk){
				hwplat->cur_clk = hwplat->max_bus_clk;
				nvt_mmc_set_bus_clk(hwplat, hwplat->cur_clk);
			//	printk("MMC TIMING: HS400 force set 180\n");
			}
			//mdelay(1);
			//nvt_mmc_host_reset(host);	
			nvt_mmc_set_bus_timing_mode(hwplat, NVT_MMC_HS200, NVT_MMC_DUAL_LATCH);

			nvt_mmc_host_reset(host);	
			//nvt_mmc_set_bus_clk(hwplat, hwplat->cur_clk);
			//nvt_mmc_set_adll_top(hwplat);
			nvt_mmc_set_adll_top2(hwplat, hwplat->cur_clk);
			nvt_mmc_host_reset(host);	

			break;
		default:
			return;
	}
			
	nvt_mmc_host_reset(host);
	mdelay(1);
	return;
}

static void sdhci_nvt_set_clock(struct sdhci_host *host, unsigned int clock)
{
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);

	hwplat->cur_clk = clock;
	nvt_mmc_set_bus_clk(hwplat, clock);
}
void nvt_mmc_extclk_gating_control(struct nvt_mmc_hwplat *hwplat, int gating)
{
	void __iomem *sdc = hwplat->sdc_vbase;

	if(gating){
		writel((readl(sdc+REG_SDC_CLK_CTRL)&~SDC_CLK_CTRL_SDCLK_ENABLE), sdc+REG_SDC_CLK_CTRL);
	}else{
		writel((readl(sdc+REG_SDC_CLK_CTRL)|SDC_CLK_CTRL_SDCLK_ENABLE), sdc+REG_SDC_CLK_CTRL);
		udelay(1);
	}
}
#ifdef CONFIG_NVT_MMC_CLKGATE

void nvt_mmc_clk_gating(struct sdhci_host *host, struct mmc_command *cmd)
{
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);
	if(hwplat->gating_status == 0){
#ifdef CONFIG_NVT_MMC_GATING_EXTERNAL_ONLY
		//void __iomem *sdc = hwplat->sdc_vbase;
		//writel((readl(sdc+REG_SDC_CLK_CTRL)&~SDC_CLK_CTRL_SDCLK_ENABLE), sdc+REG_SDC_CLK_CTRL);
		nvt_mmc_extclk_gating_control(hwplat, 1);
#else
		nvt_mmc_set_bus_clk(hwplat, 0);
#endif
	}else{
		if(cmd)
			info_log("%s check host command : %x \n",__FUNCTION__, cmd->opcode);
		else
			info_log("%s check host command : NULL \n",__FUNCTION__);
	}
	hwplat->gating_status = 1;
	//printk("<mmc clk gate>\n");
}
EXPORT_SYMBOL(nvt_mmc_clk_gating);

void nvt_mmc_clk_ungating(struct sdhci_host *host, struct mmc_command *cmd)
{
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);
	
	if(hwplat->gating_status == 1){
#ifdef CONFIG_NVT_MMC_GATING_EXTERNAL_ONLY
		//void __iomem *sdc = hwplat->sdc_vbase;
		//writel((readl(sdc+REG_SDC_CLK_CTRL)|SDC_CLK_CTRL_SDCLK_ENABLE), sdc+REG_SDC_CLK_CTRL);
		//udelay(1); 
		nvt_mmc_extclk_gating_control(hwplat, 0);
#else
#if defined(CONFIG_NVT_MMC_SSC)
		nvt_mmc_ssc(hwplat);
#endif
#if defined(CONFIG_NVT_MMC_CLK_CHANGE)
		    nvt_mmc_change_bus_clk(hwplat, hwplat->cur_clk);
#else
		    nvt_mmc_set_bus_clk(hwplat, hwplat->cur_clk);

#endif
#endif
	}else{
		if(cmd)
			info_log("%s check host command : %x \n",__FUNCTION__, cmd->opcode);
		else
			info_log("%s check host command : NULL \n",__FUNCTION__);
	}
	hwplat->gating_status = 0;
	//printk("<mmc clk ungate>\n");
}
EXPORT_SYMBOL(nvt_mmc_clk_ungating);
#endif

#ifdef NVT_MMC_DEBUGFS
#define FCR_HS200_GET_CLK_DELAY(value)             ((value>>26)&3)
static int mmc_clk_delay_get(void *data, u64 *val)
{	
	struct mmc_host *host = data;
	struct sdhci_host *nvt_host = mmc_priv(host);
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(nvt_host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);
	void __iomem *fcr = hwplat->fcr_vbase;
	printk("clk-delay 0 ~ 3: \n");

	*val =  FCR_HS200_GET_CLK_DELAY(readl(fcr+REG_FCR_HS200_CTRL));
	return 0;
}

static int mmc_clk_delay_opt_set(void *data, u64 val)
{
	struct mmc_host *host = data;
	struct sdhci_host *nvt_host = mmc_priv(host);
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(nvt_host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);
	void __iomem *fcr = hwplat->fcr_vbase;

	if (val > 3 || val < 0)
	{
	    printk("Input clk_delay is wrong \n");
		return -EINVAL;
	}
	printk("clk-delay choice is %d \n",(unsigned int)val);
	
	writel(readl(fcr+REG_FCR_HS200_CTRL) & (u32)(~(FCR_HS200_OUTPUT_SELECT_MASK)), fcr+REG_FCR_HS200_CTRL);
	writel(readl(fcr+REG_FCR_HS200_CTRL) | FCR_HS200_OUTPUT_SELECT_PHASE(val), fcr+REG_FCR_HS200_CTRL);
	
	return 0;
}

DEFINE_SIMPLE_ATTRIBUTE(mmc_clkdelay_fops, mmc_clk_delay_get, mmc_clk_delay_opt_set,
	"%llu\n");


unsigned int emmc_ds_pos = 0;
unsigned int emmc_ds_vol = 2;

//#if( !defined(CONFIG_NVT_MMC_IO)   )
#if 0
#define STBC_GPF_20       (0xF156)
#define STBC_GPF_21       (0xF157)
#define STBC_GPF_22       (0xF158)
#define STBC_GPF_23       (0xF159)
#define STBC_GPF_24       (0xF15A)
#define STBC_GPF_25       (0xF15B)
#define STBC_GPF_26       (0xF15C)
#define STBC_GPF_27       (0xF15D)
#define STBC_GPF_29       (0xF15F)
#define STBC_GPF_31       (0xF161)
#define PAD_DATA0_SHIFT   (0x4) 
#define PAD_DS_MASK       (0x3)

struct EMMC_DS_SET {
	char name[5];
	unsigned short reg;
	unsigned int ds_shift;
};

struct EMMC_DS_SET emmc_ds_set[] = 
{
	{
		.name = "d0",
		.reg = STBC_GPF_20,
		.ds_shift = PAD_DATA0_SHIFT,
	},
	{
	    .name = "d1",
		.reg = STBC_GPF_21,
		.ds_shift = PAD_DATA0_SHIFT,
	},
	{
	    .name = "d2",
		.reg = STBC_GPF_22,
		.ds_shift = PAD_DATA0_SHIFT,
	},
	{
		.name = "d3",
		.reg = STBC_GPF_23,
		.ds_shift = PAD_DATA0_SHIFT,
	},
	{
		.name = "d4",
		.reg = STBC_GPF_24,
		.ds_shift = PAD_DATA0_SHIFT,
	},
	{
		.name = "d5",
		.reg = STBC_GPF_25,
		.ds_shift = PAD_DATA0_SHIFT,
	},
	{
		.name = "d6",
		.reg = STBC_GPF_26,
		.ds_shift = PAD_DATA0_SHIFT,
	},
	{
		.name = "d7",
		.reg = STBC_GPF_27,
		.ds_shift = PAD_DATA0_SHIFT,
	},
	{
		.name = "clk",
		.reg = STBC_GPF_29,
		.ds_shift = PAD_DATA0_SHIFT,
	},
	{
		.name = "cmd",
		.reg = STBC_GPF_31,
		.ds_shift = PAD_DATA0_SHIFT,
	},
};
static int mmc_ioselect_opt_get(void *data, u64 *val)
{
	printk("0 -> DATA0, 1 -> DATA1, 2 -> DATA2\n");
	printk("3 -> DATA3, 4 -> DATA4, 5 -> DATA5\n");
	printk("6 -> DATA6, 7 -> DATA7, 8 -> CLK\n");
	printk("9 -> CMD,   10 -> ALL\n");

	*val = emmc_ds_pos;
	return 0;
}

static int mmc_ioselect_opt_set(void *data, u64 val)
{
	if (val > 10 || val < 0)
	{
	    printk("Input io wrong: range 0~10\n");
		return -EINVAL;
	}
	printk("io choice is %d \n",(unsigned int)val);

	emmc_ds_pos = (unsigned int) val;
	return 0;
}
DEFINE_SIMPLE_ATTRIBUTE(mmc_ioselect_fops, mmc_ioselect_opt_get, mmc_ioselect_opt_set,
	"%llu\n");

static u8 mmc_get_ds(int pos)
{
	u8 reg_val;

	reg_val = nvt_stbc_read_reg(emmc_ds_set[pos].reg);
	reg_val =((reg_val >> emmc_ds_set[pos].ds_shift)&3);
	return reg_val;
}

static int mmc_set_ds(unsigned int pos, unsigned int vol)
{
	u8 reg_val;

	reg_val = nvt_stbc_read_reg(emmc_ds_set[pos].reg);
    reg_val &= (~(PAD_DS_MASK<<emmc_ds_set[pos].ds_shift));
    reg_val |= (vol<<emmc_ds_set[pos].ds_shift);
    nvt_stbc_write_reg(reg_val, emmc_ds_set[pos].reg);

    return 0;
}

static int mmc_driver_strength_get(void *data, u64 *val)
{	
	int i;
	u8 reg_val = 0;

	if((emmc_ds_pos >=0) && (emmc_ds_pos <=9)) {
		reg_val = mmc_get_ds(emmc_ds_pos);
		printk("Get io_strength:%s [%d] \n",emmc_ds_set[emmc_ds_pos].name,reg_val);
	}
	else if(emmc_ds_pos == 10){
		printk("Get io_strength: \n");
		for(i=0; i<sizeof(emmc_ds_set)/sizeof(struct EMMC_DS_SET); i++){
			reg_val = mmc_get_ds(i);
			printk("%d ->%s [%d]\n",i,emmc_ds_set[i].name,reg_val);
		}
	}

	*val = reg_val;
	return 0;
}

static int mmc_driver_strength_opt_set(void *data, u64 val)
{
    int i;
	if (val > 3 || val < 0)
	{
	    printk("Input driver_strength is wrong: range 0~3\n");
		return -EINVAL;
	}
	emmc_ds_vol = (unsigned int) val;

    if((emmc_ds_pos >=0) && (emmc_ds_pos <=9)){
		printk("Set io_strength: %s [%d] \n",emmc_ds_set[emmc_ds_pos].name,emmc_ds_vol);
		mmc_set_ds(emmc_ds_pos, emmc_ds_vol);
    }
	else if (emmc_ds_pos == 10){
		printk("Set All io_strength: [%d] \n",emmc_ds_vol);
		for(i=0; i<sizeof(emmc_ds_set)/sizeof(struct EMMC_DS_SET); i++){
			mmc_set_ds(i, emmc_ds_vol);
	    }
	}
	
	return 0;
}
DEFINE_SIMPLE_ATTRIBUTE(mmc_driver_strength_fops, mmc_driver_strength_get, mmc_driver_strength_opt_set,
	"%llu\n");
#else
struct EMMC_DS_SET {
	char name[5];
	u32 offset;//register offset
	unsigned int ds_shift;
};

#define GEN_DS_ITEM(NAME,REG_OFFSET ,DS_SHIFT ) {.name = #NAME, .offset = REG_OFFSET, .ds_shift = DS_SHIFT},
struct EMMC_DS_SET emmc_ds_set[] = 
{
#if defined(MMC_HS400_IO_DRIVING) 
	GEN_DS_ITEM(D0, 0x0, 0x0)
	GEN_DS_ITEM(D1, 0x4, 0x0)
	GEN_DS_ITEM(D2, 0x8, 0x0)
	GEN_DS_ITEM(D3, 0xc, 0x0)
	GEN_DS_ITEM(D4, 0x10, 0x0)
	GEN_DS_ITEM(D5, 0x14, 0x0)
	GEN_DS_ITEM(D6, 0x18, 0x0)
	GEN_DS_ITEM(D7, 0x1c, 0x0)
	GEN_DS_ITEM(CMD, 0x24, 0x0)
	GEN_DS_ITEM(CLK, 0x20, 0x0)
	GEN_DS_ITEM(DS, 0x28, 0x0)
#elif defined(MMC_658_IO_DRIVING) 
	GEN_DS_ITEM(D0, 0x0, 0x14)
	GEN_DS_ITEM(D1, 0x0, 0x1c)
	GEN_DS_ITEM(D2, 0x4, 0x4)
	GEN_DS_ITEM(D3, 0x4, 0xc)
	GEN_DS_ITEM(D4, 0x4, 0x14)
	GEN_DS_ITEM(D5, 0x4, 0x1c)
	GEN_DS_ITEM(D6, 0x8, 0x4)
	GEN_DS_ITEM(D7, 0x8, 0xc)
	GEN_DS_ITEM(CMD,0xc, 0xc)
	GEN_DS_ITEM(CLK,0x8, 0x1c)
#elif defined(MMC_668_IO_DRIVING) 
	GEN_DS_ITEM(D0, 0x0, 0x14)
	GEN_DS_ITEM(D1, 0x0, 0x1c)
	GEN_DS_ITEM(D2, 0x4, 0x4)
	GEN_DS_ITEM(D3, 0x4, 0xc)
	GEN_DS_ITEM(D4, 0x4, 0x14)
	GEN_DS_ITEM(D5, 0x4, 0x1c)
	GEN_DS_ITEM(D6, 0x8, 0x4)
	GEN_DS_ITEM(D7, 0x8, 0xc)
	GEN_DS_ITEM(CMD,0xc, 0xc)
	GEN_DS_ITEM(CLK,0x8, 0x1c)
#endif
};

void set_emmc_io_driving(struct nvt_mmc_hwplat *hwplat,u32 value, void __iomem *reg,unsigned int emmc_item )
{
	//i is position , cmd 8 clk 9 ds 10
	u32 reg_value = 0;
	if(value != DEFAULT_DRIVING){
		u32 reg_long_term_key = 0;
		u32 reg_auth = 0;

		writel(NVT_CTRL_KEY1, hwplat->key_ctrl);
		writel(NVT_CTRL_KEY2, hwplat->key_ctrl);
		reg_long_term_key = readl(hwplat->key_ctrl + OFFSET_LONG_TERM_KEY);
		reg_auth = readl(hwplat->key_ctrl + OFFSET_AUTH);	
		writel( MAGIC_KEY, hwplat->key_ctrl + OFFSET_LONG_TERM_KEY);
		writel( MAGIC_AUTH, hwplat->key_ctrl + OFFSET_AUTH);

		reg_value = readl(reg + emmc_ds_set[emmc_item].offset);
#if defined(MMC_668_IO_DRIVING) 
		if(emmc_item == 0x9)
		    reg_value &= ~(CMD_DRIVING_MASK<<emmc_ds_set[emmc_item].ds_shift);
		else
		    reg_value &= ~(DATA_DRIVING_MASK<<emmc_ds_set[emmc_item].ds_shift);
#else
		reg_value &= ~(DRIVING_MASK<<emmc_ds_set[emmc_item].ds_shift);

#endif
		reg_value |= (value<<emmc_ds_set[emmc_item].ds_shift);
		writel( reg_value, reg + emmc_ds_set[emmc_item].offset);
		printk("EMMC set driving %d @%p\n", value, reg);
		writel( reg_auth, hwplat->key_ctrl + OFFSET_AUTH);
		writel( reg_long_term_key, hwplat->key_ctrl + OFFSET_LONG_TERM_KEY);
	}

}
static u32 mmc_get_ds(int pos)
{
    u32 reg_val = 0 ;

    if(pos <= sizeof(emmc_ds_set)/sizeof(struct EMMC_DS_SET)){
	reg_val = readl(_hwplat->emmc_io_driving_vbase + emmc_ds_set[pos].offset) ;	
	reg_val &=((DRIVING_MASK<<emmc_ds_set[pos].ds_shift)) ;
#if defined(MMC_668_IO_DRIVING) 
	if(pos == 0x9)
	    reg_val &=((CMD_DRIVING_MASK<<emmc_ds_set[pos].ds_shift)) ;
	else
	    reg_val &=((DATA_DRIVING_MASK<<emmc_ds_set[pos].ds_shift)) ;
#else
	reg_val &=((DRIVING_MASK<<emmc_ds_set[pos].ds_shift)) ;


#endif
	reg_val =((reg_val>>emmc_ds_set[pos].ds_shift)) ;	
    }
    return reg_val;
}
static u32 mmc_get_ds_by_name(unsigned char str[8])
{
	int i = 0;
	int ret = 0;
	for(i = 0; i < sizeof(emmc_ds_set)/sizeof(struct EMMC_DS_SET); i++){
		struct EMMC_DS_SET  ds_item =  emmc_ds_set[i];

		if(strcmp(str, ds_item.name) == 0){
			return mmc_get_ds(i);
		}
	}	
	printk("[EMMC ERROR]emmc driving %s is not found!!!\n", str);
	return ret ;
}

static int mmc_ioselect_opt_get(void *data, u64 *val)
{
#if defined(MMC_HS400_IO_DRIVING) 
#define IODRV_ITEM_ADD 2	//ALL DATA & ALL DATA + DS
#else
#define IODRV_ITEM_ADD 0
#endif
#define LIST_IODRV(NAME, OPT)	printk("%d-> [%s]: %x \n", OPT, #NAME, mmc_get_ds_by_name(#NAME));	
	LIST_IODRV(D0,0);
	LIST_IODRV(D1,1);
	LIST_IODRV(D2,2);
	LIST_IODRV(D3,3);
	LIST_IODRV(D4,4);
	LIST_IODRV(D5,5);
	LIST_IODRV(D6,6);
	LIST_IODRV(D7,7);
	LIST_IODRV(CMD,8);
	LIST_IODRV(CLK,9);
#if defined(MMC_HS400_IO_DRIVING) 
	LIST_IODRV(DS,10);
	printk("11-> ALL DATA+ CMD\n");
	printk("12-> ALL DATA + DS\n");
#elif (defined(MMC_658_IO_DRIVING) || defined(MMC_668_IO_DRIVING))
	printk("10-> ALL DATA+ CMD\n");

#endif
	
	*val = emmc_ds_pos;
	return 0;
}

static int mmc_ioselect_opt_set(void *data, u64 val)
{
	int io_ds_num = sizeof(emmc_ds_set)/sizeof(struct EMMC_DS_SET);
	if (val > (io_ds_num-1 +IODRV_ITEM_ADD) || val < 0)
	{
	    printk("Input io wrong: range 0~%d\n",io_ds_num -1 +IODRV_ITEM_ADD );
		return -EINVAL;
	}
	printk("io choice is %d \n",(unsigned int)val);

	emmc_ds_pos = (unsigned int) val;
	return 0;
}

DEFINE_SIMPLE_ATTRIBUTE(mmc_ioselect_fops, mmc_ioselect_opt_get, mmc_ioselect_opt_set,
	"%llu\n");


static int mmc_set_ds(unsigned int pos, unsigned int val)
{
	set_emmc_io_driving(_hwplat, val, _hwplat->emmc_io_driving_vbase, pos);
	return 0;
}

static int mmc_driver_strength_get(void *data, u64 *val)
{	
	u32 reg_val = 0;

	if((emmc_ds_pos >=0) && (emmc_ds_pos <=10)) {
		reg_val = mmc_get_ds(emmc_ds_pos);
		printk("Get io_strength:  %s => [%x] \n",emmc_ds_set[emmc_ds_pos].name,reg_val);
	}
#if 0
	else if(emmc_ds_pos == 11){
		printk("Get io_strength: \n");
		for(i=0; i<sizeof(emmc_ds_set)/sizeof(struct EMMC_DS_SET); i++){
			reg_val = mmc_get_ds(i);
			printk("%d ->%s [%d]\n",i,emmc_ds_set[i].name,reg_val);
		}
	}
#endif
	*val = reg_val;
	return 0;
}

static int mmc_driver_strength_opt_set(void *data, u64 val)
{
	int i;
#if defined(MMC_668_IO_DRIVING) 
	if ( val >((emmc_ds_pos != 0x9)?DRIVING_MASK:DRIVING_MASK+2) || val < 0)
	{
		printk("Input driver_strength is wrong: range 0~%x\n", 
			((emmc_ds_pos != 0x9)?DRIVING_MASK:DRIVING_MASK+2));
		return -EINVAL;
	}
#else
	if ( val >DRIVING_MASK || val < 0)
	{
		printk("Input driver_strength is wrong: range 0~%x\n", DRIVING_MASK);
		return -EINVAL;
	}
#endif
	emmc_ds_vol = (unsigned int) val;

	if((emmc_ds_pos >=0) && (emmc_ds_pos <=9)){
		printk("Set io_strength: %s [%x] \n",emmc_ds_set[emmc_ds_pos].name,emmc_ds_vol);
		mmc_set_ds(emmc_ds_pos, emmc_ds_vol);
		printk("changed io_strength: %s [%x] \n",emmc_ds_set[emmc_ds_pos].name, mmc_get_ds_by_name(emmc_ds_set[emmc_ds_pos].name));
	}
	else if (emmc_ds_pos == 11){
		printk("Set All io_strength: [%x] \n",emmc_ds_vol);
		for(i=0; i<8; i++){
			mmc_set_ds(i, emmc_ds_vol);
		}
	}
	else if (emmc_ds_pos == 12){
		printk("Set All io_strength: [%x] \n",emmc_ds_vol);
		for(i=0; i<8; i++){
			mmc_set_ds(i, emmc_ds_vol);
		}
			mmc_set_ds(10, emmc_ds_vol);
	}
	else if (emmc_ds_pos == 13){
		printk("Set All io_strength: [%x] \n",emmc_ds_vol);
		for(i=0; i<sizeof(emmc_ds_set)/sizeof(struct EMMC_DS_SET); i++){
			mmc_set_ds(i, emmc_ds_vol);
		}
	}
	return 0;
}
DEFINE_SIMPLE_ATTRIBUTE(mmc_driver_strength_fops, mmc_driver_strength_get, mmc_driver_strength_opt_set,
	"%llu\n");

#define RDQS_BIT_SHIFT	(22)
#define RDQS_MASK	(((1<<4)-1)<<22)
static int mmc_rdqs_get(void *data, u64 *val)
{	
	struct mmc_host *host = data;
	struct sdhci_host *nvt_host = mmc_priv(host);
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(nvt_host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);
	void __iomem *fcr = hwplat->fcr_vbase;

	*val =  (readl(fcr+REG_FCR_ADLL_CFG_REG) & RDQS_MASK) >> RDQS_BIT_SHIFT;
	printk("read DQS phase selection :  0~ 0x%x (0x%x) \n", RDQS_MASK>>RDQS_BIT_SHIFT, (u32)*val );
	return 0;
}

static int mmc_rdqs_set(void *data, u64 val)
{
	struct mmc_host *host = data;
	struct sdhci_host *nvt_host = mmc_priv(host);
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(nvt_host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);
	void __iomem *fcr = hwplat->fcr_vbase;
	u32 reg_value =  readl(fcr+REG_FCR_ADLL_CFG_REG);
	unsigned long flags;

	if (val > (RDQS_MASK >>RDQS_BIT_SHIFT) || val < 0)
	{
	    printk("Input RDQS is wrong \n");
		return -EINVAL;
	}
	printk("RDQS reg_val %x regq %x\n", reg_value, (reg_value &RDQS_MASK)>> RDQS_BIT_SHIFT);
	reg_value &= (~RDQS_MASK);
	reg_value |= (val <<RDQS_BIT_SHIFT);
	printk("RDQS choice is 0x%x \n",(unsigned int)val);
	
	spin_lock_irqsave(&nvt_host->lock, flags);
	if(hwplat->gating_status == 0 )
		nvt_mmc_extclk_gating_control(hwplat, 1);
	writel(reg_value, fcr+REG_FCR_ADLL_CFG_REG);
	if(hwplat->gating_status == 0 )
		nvt_mmc_extclk_gating_control(hwplat, 0);
	spin_unlock_irqrestore(&nvt_host->lock, flags);
	printk("RDQS reg_val %x regq %x\n", readl(fcr+REG_FCR_ADLL_CFG_REG), (readl(fcr+REG_FCR_ADLL_CFG_REG) &RDQS_MASK)>> RDQS_BIT_SHIFT);
	;
	
	return 0;
}

DEFINE_SIMPLE_ATTRIBUTE(mmc_rdqs_fops, mmc_rdqs_get, mmc_rdqs_set,
	"%llu\n");
#define WRITE_PHASE_MASK	((1<<5)-1)
static int mmc_write_phase_get(void *data, u64 *val)
{	
	struct mmc_host *host = data;
	struct sdhci_host *nvt_host = mmc_priv(host);
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(nvt_host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);
	void __iomem *fcr = hwplat->fcr_vbase;
	*val =  readl(fcr+REG_FCR_ADLL_CFG_REG) & WRITE_PHASE_MASK;
	printk("WRITE  phase selection :  0 ~ %x: %x  \n", WRITE_PHASE_MASK, (u32)*val);
	return 0;
}

static int mmc_write_phase_set(void *data, u64 val)
{
	struct mmc_host *host = data;
	struct sdhci_host *nvt_host = mmc_priv(host);
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(nvt_host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);
	void __iomem *fcr = hwplat->fcr_vbase;

	u32 reg_value =  readl(fcr+REG_FCR_ADLL_CFG_REG);
	unsigned long flags;

	if (val > WRITE_PHASE_MASK || val < 0)
	{
	    printk("Input write phase is wrong \n");
		return -EINVAL;
	}
	printk("write phase reg_val %x write_phase %x\n", reg_value, (reg_value &WRITE_PHASE_MASK));
	reg_value &= ~WRITE_PHASE_MASK;
	reg_value |= val ;
	printk("write choice is 0x%x \n",(unsigned int)val);
	
	spin_lock_irqsave(&nvt_host->lock, flags);
	if(hwplat->gating_status == 0 )
		nvt_mmc_extclk_gating_control(hwplat, 1);
	writel(reg_value, fcr+REG_FCR_ADLL_CFG_REG);
	if(hwplat->gating_status == 0 )
		nvt_mmc_extclk_gating_control(hwplat, 0);
	spin_unlock_irqrestore(&nvt_host->lock, flags);
	printk("write_phase reg_val %x write_phase %x\n", readl(fcr+REG_FCR_ADLL_CFG_REG), (readl(fcr+REG_FCR_ADLL_CFG_REG) &WRITE_PHASE_MASK));
	return 0;
}

DEFINE_SIMPLE_ATTRIBUTE(mmc_write_phse_fops, mmc_write_phase_get, mmc_write_phase_set,
	"%llu\n");
#endif
//#define DEBUG_FS_INTERRUPT
#ifdef DEBUG_FS_INTERRUPT

static int mmc_dbg_interrupt_status_get(void *data, u32 *val)
{	
	struct mmc_host *host = data;
	struct sdhci_host *nvt_host = mmc_priv(host);
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(nvt_host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);

#define SDHCI_INT_STATUS	0x30
	/* we may need save interrupt first*/
	*val = readl(g_sdc_vbase+SDHCI_INT_STATUS) &~(0xefff) ; /* 0xefff to clear correct interrupt status*/
	printk("nvt mmc interrupt status :  %u  \n",  (u32)*val);
	return 0;
}

DEFINE_SIMPLE_ATTRIBUTE(mmc_dbg_interrupt_status, mmc_dbg_interrupt_status_get, NULL,
	"%llx\n");
#endif
#if defined( CONFIG_MMC_SDHCI_NVT_HS400_RDQS_TUNING)
static int nvt_mmc_rdqs_tuning_get(void *data, u64 *val)
{	
	struct mmc_host *host = data;
	struct sdhci_host *nvt_host = mmc_priv(host);
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(nvt_host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);
	void __iomem *fcr = hwplat->fcr_vbase;

	*val =  (readl(fcr+REG_FCR_ADLL_CFG_REG) & RDQS_MASK) >> RDQS_BIT_SHIFT;
//	printk("read dqs phase selection :  0~ 0x%x (0x%x) \n", RDQS_MASK>>RDQS_BIT_SHIFT, (u32)*val );
	return 0;
}

static int nvt_mmc_rdqs_tuning_set(void *data, u64 val)
{
	struct mmc_host *host = data;
	struct sdhci_host *nvt_host = mmc_priv(host);
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(nvt_host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);
	void __iomem *fcr = hwplat->fcr_vbase;
	u32 reg_value =  readl(fcr+REG_FCR_ADLL_CFG_REG);
	unsigned long flags;

	if (val > (RDQS_MASK >>RDQS_BIT_SHIFT) || val < 0)
	{
	    printk("Input RDQS is wrong \n");
		return -EINVAL;
	}
//	printk("RDQS reg_val %x regq %x\n", reg_value, (reg_value &RDQS_MASK)>> RDQS_BIT_SHIFT);
	reg_value &= (~RDQS_MASK);
	reg_value |= (val <<RDQS_BIT_SHIFT);
//	printk("RDQS choice is 0x%x \n",(unsigned int)val);
	
	spin_lock_irqsave(&nvt_host->lock, flags);
	if(hwplat->gating_status == 0 )
		nvt_mmc_extclk_gating_control(hwplat, 1);
	writel(reg_value, fcr+REG_FCR_ADLL_CFG_REG);
	if(hwplat->gating_status == 0 )
		nvt_mmc_extclk_gating_control(hwplat, 0);
	spin_unlock_irqrestore(&nvt_host->lock, flags);
//	printk("RDQS reg_val %x regq %x\n", readl(fcr+REG_FCR_ADLL_CFG_REG), (readl(fcr+REG_FCR_ADLL_CFG_REG) &RDQS_MASK)>> RDQS_BIT_SHIFT);
	;
	
	return 0;
}

void nvt_mmc_rdqs_setup(struct mmc_host *host )
{
    if(host->rdqs.emmc_rdqs_set ==NULL)
    {
        host->rdqs.emmc_rdqs_set=nvt_mmc_rdqs_tuning_set;
    }

    if(host->rdqs.emmc_rdqs_get ==NULL)
    {

        host->rdqs.emmc_rdqs_get=nvt_mmc_rdqs_tuning_get;
    }

}
EXPORT_SYMBOL(nvt_mmc_rdqs_setup);
#endif
static int error_reboot = 0;
static int mmc_error_reboot_get(void *data, u64 *val)
{	
	*val =  error_reboot;
	return 0;
}

static int mmc_error_reboot_set(void *data, u64 val)
{
	error_reboot = val;
	printk("nvt mmc error_reboot %d\n", error_reboot);
	return 0;
}


DEFINE_SIMPLE_ATTRIBUTE(mmc_error_reboot_fops, mmc_error_reboot_get, mmc_error_reboot_set,
	"%llu\n");
#if defined(CONFIG_NVT_MMC_CLK_CHANGE)
static int mmc_clk_sw_get(void *data, u64 *val)
{
	*val = emmc_clk_sw;
	printk("Clock Switch:  %s\n", emmc_clk_sw ?"ON" : "OFF");
	return 0;
}

static int mmc_clk_sw_set(void *data, u64 val)
{
	if (val > 1)
	{
	    printk("Input is wrong \n");
		return -EINVAL;
	}
	emmc_clk_sw = val;
	printk("Clock Switch:  %s\n", emmc_clk_sw ?"ON" : "OFF");
	return 0;
}

DEFINE_SIMPLE_ATTRIBUTE(mmc_clk_sw_fops, mmc_clk_sw_get, mmc_clk_sw_set,
	"%llu\n");
#endif

#if defined(CONFIG_NVT_MMC_SSC)
static int mmc_ssc_sw_get(void *data, u64 *val)
{
	*val = emmc_ssc_sw;
	printk("MMC SSC Switch:  %s\n", emmc_ssc_sw ?"ON" : "OFF");
	return 0;
}

static int mmc_ssc_sw_set(void *data, u64 val)
{
	if (val > 1)
	{
	    printk("Input is wrong \n");
		return -EINVAL;
	}
	emmc_ssc_sw = val;
	printk("MMC SSC Switch:  %s\n", emmc_ssc_sw ?"ON" : "OFF");
	return 0;
}

DEFINE_SIMPLE_ATTRIBUTE(mmc_ssc_fops, mmc_ssc_sw_get, mmc_ssc_sw_set,
	"%llu\n");
#endif

void nvt_handle_irq_error(void)
{
	if(error_reboot)
		emergency_restart();		
}

struct dentry *nvt_debugfs_root;
void mmc_add_nvt_host_debugfs(struct mmc_host *host)
{
	if (!host->debugfs_root)
		return;

	nvt_debugfs_root = debugfs_create_dir("nvt_mmc", host->debugfs_root);
	if (IS_ERR(nvt_debugfs_root))
		return;
	if (!nvt_debugfs_root)
		goto err;

	if (!debugfs_create_file("clk_delay", S_IRUSR | S_IWUSR, nvt_debugfs_root, host,
			&mmc_clkdelay_fops))
		goto err;
	if (!debugfs_create_file("io_select", S_IRUSR | S_IWUSR, nvt_debugfs_root, host,
			&mmc_ioselect_fops))
		goto err;
	if (!debugfs_create_file("io_strength", S_IRUSR | S_IWUSR, nvt_debugfs_root, host,
			&mmc_driver_strength_fops))
		goto err;
#ifdef CONFIG_NVT_MMC_IO
#if defined(MMC_HS400_IO_DRIVING) 
	if (!debugfs_create_file("rdqs", S_IRUSR | S_IWUSR, nvt_debugfs_root, host,
			&mmc_rdqs_fops))
		goto err;

	if (!debugfs_create_file("write_phase", S_IRUSR | S_IWUSR, nvt_debugfs_root, host,
			&mmc_write_phse_fops))
		goto err;
#endif
#ifdef DEBUG_FS_INTERRUPT
	if (!debugfs_create_file("error", S_IRUSR , nvt_debugfs_root, host,
			&mmc_dbg_interrupt_status))
		goto err;
#endif
#endif
	if (!debugfs_create_file("error_reboot", S_IRUSR | S_IWUSR, nvt_debugfs_root, host,
			&mmc_error_reboot_fops))
		goto err;

#if defined(CONFIG_NVT_MMC_CLK_CHANGE)
	if (!debugfs_create_file("clk_sw", S_IRUSR | S_IWUSR, nvt_debugfs_root, host,
			&mmc_clk_sw_fops))
		goto err;
#endif
#if defined(CONFIG_NVT_MMC_SSC)
	if (!debugfs_create_file("mmc_ssc_sw", S_IRUSR | S_IWUSR, nvt_debugfs_root, host,
			&mmc_ssc_fops))
		goto err;
#endif
	return;

err:
	debugfs_remove_recursive(nvt_debugfs_root);
	dev_err(&host->class_dev, "failed to initialize nvt_debugfs\n");

}

void mmc_remove_nvt_host_debugfs(struct mmc_host *host)
{
	debugfs_remove_recursive(nvt_debugfs_root);
}

#else
void mmc_add_nvt_host_debugfs(struct mmc_host *host)
{
}
void mmc_remove_nvt_host_debugfs(struct mmc_host *host)
{
}
#endif

static void sdhci_nvt_platform_reset_enter(struct sdhci_host *host, u8 mask)
{
	struct sdhci_pltfm_host *pltfm_host = NULL;
	struct nvt_mmc_hwplat *hwplat = NULL;

	if (mask & SDHCI_RESET_ALL) {
		printk("*** %s:%d\n", __func__, __LINE__);
		pltfm_host = sdhci_priv(host);
		hwplat = sdhci_pltfm_priv(pltfm_host);
		/* sdhci layer have ioremap SD base, we need to keep it in our own for later use */
		hwplat->sdc_vbase = host->ioaddr;
		if (nvt_mmc_init(hwplat) != 0) {
			printk("*** mmc hw reset failed\n");
		}
	}
}


static u64 mmc_dmamask = DMA_BIT_MASK(32);
unsigned long get_mmc_clk(void);
unsigned long get_ahb_clk(void);
static int nvt_mmc_parse_dt(struct nvt_mmc_hwplat * hwplat, struct platform_device * plt_dev)
{
	struct device *dev = &plt_dev->dev;
	struct device_node *node = dev->of_node;
	if(!hwplat || !plt_dev)
		return -1;
	
	//node = of_find_compatible_node(NULL, NULL, "nvt,hsmmc");
	if (node) {
		struct sdhci_host *host = dev_get_drvdata(dev);
		/* get regs */
		//of_address_to_resource(node, 0, &mmc_resources0[0]);
		//TOCHECK: get sdc_base back?
		hwplat->nfc_vbase = of_iomap(node, 1);
		hwplat->fcr_vbase = of_iomap(node, 2);
		//hwplat->emmc_io_driving_vbase= of_iomap(node, 3);

		/* get irq */
		//irq_of_parse_and_map(node, 0);

		/*set irq*/	
		
		/* get specific info of our controller */
		hwplat->src_clk = get_mmc_clk();
		of_property_read_u32(node, "max-bus-frequency", &hwplat->max_bus_clk);
		of_node_put(node);
		
		mmc_of_parse(host->mmc);
		if (of_property_read_u32(node, "clk-shift", &hwplat->host_clk_shift) < 0) {
			hwplat->host_clk_shift = 0x2; //668 default. //designer suggest result 0
		}
		printk("mmc clk-shift setting %x\n",hwplat->host_clk_shift);
		
#ifdef CONFIG_MMC_SDHCI_NVT_HS400
                if (of_property_read_u32(node, "adll-read-phase", &hwplat->host_adll_read_phase) < 0) {
			hwplat->host_adll_read_phase = 0x5;
		}
                
                if (of_property_read_u32(node, "adll-write-phase", &hwplat->host_adll_write_phase) < 0) {
			hwplat->host_adll_write_phase = 0x1F;
                }

#endif

#define OF_GET_DRIVING(STR, FIELD)									\
		if (of_property_read_u32(node, #STR, &hwplat->emmc_iodrv.FIELD) < 0) {			\
			hwplat->emmc_iodrv.FIELD = DEFAULT_DRIVING;					\
		}

		OF_GET_DRIVING(drv_d0, data[0]);
		OF_GET_DRIVING(drv_d1, data[1]);
		OF_GET_DRIVING(drv_d2, data[2]);
		OF_GET_DRIVING(drv_d3, data[3]);
		OF_GET_DRIVING(drv_d4, data[4]);
		OF_GET_DRIVING(drv_d5, data[5]);
		OF_GET_DRIVING(drv_d6, data[6]);
		OF_GET_DRIVING(drv_d7, data[7]);
		OF_GET_DRIVING(drv_cmd, cmd);
		OF_GET_DRIVING(drv_clk, clk);
#if defined(MMC_HS400_IO_DRIVING) 
		OF_GET_DRIVING(drv_ds, ds);
#endif
								
		debug_log("*** [MMC] src_clk = %d, max bus clk = %d, irq= %d\n",
			hwplat->src_clk, hwplat->max_bus_clk, host->irq);
	} else {
		debug_log("*** [MMC] can not find mmc device tree node.\n");
	}

	return 0;
	
}

static struct sdhci_ops sdhci_nvt_ops = {
	.write_b = sdhci_nvt_writeb,
	.write_w = sdhci_nvt_writew,
	.write_l = sdhci_nvt_writel,
	.read_w = sdhci_nvt_readw,
	.get_max_clock = sdhci_nvt_get_max_clock,
	.get_min_clock = sdhci_nvt_get_min_clock,
	.get_timeout_clock = sdhci_nvt_get_timeout_clock,
	.set_clock = sdhci_nvt_set_clock,
	.set_bus_width = sdhci_nvt_platform_bus_width,
	.reset = sdhci_nvt_platform_reset_enter,
};


static struct sdhci_pltfm_data sdhci_nvt_pdata = {
        .ops    = &sdhci_nvt_ops, /* some register setting must be defined by our own to make NVT controller happy */
        .quirks =
#ifndef CONFIG_NVT_MMC_REDUCE_DELAY		 
		SDHCI_QUIRK_DELAY_AFTER_POWER | /* this will be several millisecond delay after bus pwr on */
#endif
		  SDHCI_QUIRK_MISSING_CAPS | /* we want to fine tune controller's behaviors, set this */
		  SDHCI_QUIRK_FORCE_DMA | /* always use DMA to transfer DATA */
		  SDHCI_QUIRK_CAP_CLOCK_BASE_BROKEN | /* we have our own clk scheme, not te same as standard SD host spec */
		  SDHCI_QUIRK_NONSTANDARD_CLOCK | /* we do not use clk setting in spec */
		  SDHCI_QUIRK_BROKEN_ADMA_ZEROLEN_DESC | /* we do not support zero length descriptor in ADMA table */
		  SDHCI_QUIRK_FORCE_BLK_SZ_2048 | /* use max block size as 2K as default value, can fine fune */
		  SDHCI_QUIRK_NO_ENDATTR_IN_NOPDESC /* we ask the very last descriptor must be valid in ADMA table */
#ifdef CONFIG_MMC_SDHCI_NVT_OPEN_ENDED_RW
		  | SDHCI_QUIRK_MULTIBLOCK_READ_ACMD12 /* enable AUTO CMD12, might save a little time for issuing seperate CMD12 */
#endif
};


static const struct of_device_id sdhci_nvt_dt_match[] = {
	{ .compatible = "novatek,nvt7266x-sdhci", .data = &sdhci_nvt_pdata },
	{ .compatible = "nvt,hsmmc", .data = &sdhci_nvt_pdata },
	{},
};

MODULE_DEVICE_TABLE(of, sdhci_nvt_dt_match);


static int sdhci_nvt_probe(struct platform_device *pdev)
{
	const struct of_device_id *match;
	struct sdhci_host *host = NULL;
	struct sdhci_pltfm_host *pltfm_host = NULL;
	struct nvt_mmc_hwplat *hwplat = NULL;
	int ret = 0;

	match = of_match_device(sdhci_nvt_dt_match, &pdev->dev);
	if (!match){
		printk("[MMC] OF not found \n");
		return -EINVAL;
	}
	

	debug_log("%s %d: match->compatible = %s \n", __FUNCTION__, __LINE__,  match->compatible);
		host = sdhci_pltfm_init(pdev, &sdhci_nvt_pdata, sizeof(*hwplat));
	
	if (IS_ERR(host)) {
		printk("[MMC] sdhci plat init fail\n");
		ret = PTR_ERR(host);
		goto err_sdhci_pltfm_init;
	}

	if( pdev->dev.platform_data){
		printk("[MMC] nvt mmc platform data should be NULL when initial\n");
		goto err_sdhci_pltfm_init;
	}

#ifdef CONFIG_MMC_SDHCI_NVT_OPEN_ENDED_RW
	/* disable CMD23, always use CMD12 to stop multiple block read/write */
	host->quirks2 |= SDHCI_QUIRK2_HOST_NO_CMD23;
#endif
	host->caps |= SDHCI_CAN_DO_ADMA2 |
		      SDHCI_CAN_DO_HISPD |
		      SDHCI_CAN_DO_8BIT  |
		      SDHCI_CAN_DO_SDMA  |
		      SDHCI_CAN_VDD_330  |
		      SDHCI_CAN_VDD_180
		     ;

#ifdef CONFIG_MMC_SDHCI_NVT_PIO_MODE
	host->caps &= (u32)(~(SDHCI_CAN_DO_ADMA2 | SDHCI_CAN_DO_SDMA));
	host->quirks &= (u32)(~(SDHCI_QUIRK_FORCE_DMA));
#endif

	host->mmc->caps |= MMC_CAP_NONREMOVABLE  |
			   MMC_CAP_8_BIT_DATA    |
			   MMC_CAP_MMC_HIGHSPEED |
			   MMC_CAP_UHS_DDR50	 |
			   MMC_CAP_1_8V_DDR
			;
#ifdef CONFIG_MMC_SDHCI_NVT_ENABLE_DEV_CACHE
	host->mmc->caps2 |= MMC_CAP2_CACHE_CTRL;
#endif
#ifdef NVT_MMC_HS200_TRACE_EACH_BLK
	printk("NVT_MMC_HS200_TRACE_EACH_BLK\n");
#endif
#ifdef CONFIG_MMC_SDHCI_NVT_HS200
	host->mmc->caps2 |= MMC_CAP2_HS200_1_8V_SDR |
			    MMC_CAP2_HS200
			;
#endif

#ifdef NVT_MMC_SUPPORT_POWER_OFF_NOTIFICATION
	host->mmc->caps2 |= MMC_CAP2_POWEROFF_NOTIFY;
	printk("NVT_MMC_SUPPORT_POWER_OFF_NOTIFICATION\n");
#endif

#ifdef NVT_MMC_SUPPORT_PACKED_CMD
	host->mmc->caps2 |= MMC_CAP2_PACKED_CMD;
	printk("NVT_MMC_SUPPORT_PACKED_CMD\n");
#endif


	{
	    chip_id = 0x2668;//get_nvt_chipid();
	    printk("##### mmc : %lx \n", chip_id);
#if (defined(CONFIG_ARCH_NVT72563))
#ifdef CONFIG_MMC_SDHCI_NVT_HS400
		    host->mmc->caps2 |= MMC_CAP2_HS400;
#ifdef CONFIG_MMC_SDHCI_NVT_HS400_EXTDS
		    host->mmc->caps2 |= MMC_CAP2_HS400_EXTDS;
#endif
#endif
#else
	    switch(chip_id){
#ifdef CONFIG_MMC_SDHCI_NVT_HS400
		case 0x2670:
		    host->mmc->caps2 |= MMC_CAP2_HS400;
#ifdef CONFIG_MMC_SDHCI_NVT_HS400_EXTDS
		    host->mmc->caps2 |= MMC_CAP2_HS400_EXTDS;
#endif
		    break;
#endif	
	    }
#endif
	}
	pltfm_host = sdhci_priv(host);
	hwplat = sdhci_pltfm_priv(pltfm_host);
	nvt_mmc_parse_dt(hwplat, pdev);
	

	/* set platform  device information*/
	pdev->dev.dma_mask = &mmc_dmamask;
	pdev->dev.coherent_dma_mask = DMA_BIT_MASK(32);
		
	ret = sdhci_add_host(host);
	if (ret) {
		goto err_sdhci_add;
	}

#ifdef CONFIG_NVT_MMC_CLKGATE
	printk("novatek mmc clk-gating\n");
#endif
	debug_log("[MMC] add NVT host\n");

	return 0;

err_sdhci_add:
	sdhci_pltfm_free(pdev);
err_sdhci_pltfm_init:
	return ret;
}

static int sdhci_nvt_remove(struct platform_device *pdev)
{
    struct sdhci_host *host = platform_get_drvdata(pdev);
    struct sdhci_pltfm_host *pltfm_host = sdhci_priv(host);
    struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);
	nvt_mmc_deinit(hwplat);
	devm_kfree(&pdev->dev, hwplat);	
	pdev->dev.platform_data = NULL;
	sdhci_pltfm_unregister(pdev);

    return 0;
}

#ifdef CONFIG_PM_SLEEP
static int sdhci_nvt_suspend(struct device *dev)
{
	struct sdhci_host *host = dev_get_drvdata(dev);

	return sdhci_suspend_host(host);
}

static int sdhci_nvt_resume(struct device *dev)
{
	struct sdhci_host *host = dev_get_drvdata(dev);
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);

	/* re-initialize hw state in case it's lost in low power mode */
	nvt_mmc_init(hwplat);

	return sdhci_resume_host(host);
}
#endif

#ifdef CONFIG_PM
static int sdhci_nvt_runtime_suspend(struct device *dev)
{
	struct sdhci_host *host = dev_get_drvdata(dev);
//	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(host);
//	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);
	int ret;

	ret = sdhci_runtime_suspend_host(host);
#if 0
	if (!sdhci_sdio_irq_enabled(host)) {
		clk_disable_unprepare(hwplat->clk_per);
		clk_disable_unprepare(hwplat->clk_ipg);
	}
	clk_disable_unprepare(hwplat->clk_ahb);
#endif
	return ret;
}

static int sdhci_nvt_runtime_resume(struct device *dev)
{
	struct sdhci_host *host = dev_get_drvdata(dev);
#if 0
	struct sdhci_pltfm_host *pltfm_host = sdhci_priv(host);
	struct nvt_mmc_hwplat *hwplat = sdhci_pltfm_priv(pltfm_host);

	if (!sdhci_sdio_irq_enabled(host)) {
		clk_prepare_enable(imx_data->clk_per);
		clk_prepare_enable(imx_data->clk_ipg);
	}
	clk_prepare_enable(imx_data->clk_ahb);
#endif
	return sdhci_runtime_resume_host(host);
}
#endif

static const struct dev_pm_ops sdhci_nvt_pmops = {
	SET_SYSTEM_SLEEP_PM_OPS(sdhci_nvt_suspend, sdhci_nvt_resume)
	SET_RUNTIME_PM_OPS(sdhci_nvt_runtime_suspend,
				sdhci_nvt_runtime_resume, NULL)
};

static struct platform_driver sdhci_nvt_driver = {
	.driver         = {
		.name   = "sdhci_nvt",
		.owner  = THIS_MODULE,
		.pm	= &sdhci_nvt_pmops,
		.of_match_table = sdhci_nvt_dt_match,
	},
	.probe          = sdhci_nvt_probe,
	.remove         = sdhci_nvt_remove,
};

#ifdef CONFIG_EMRG_SAVE_KLOG
#include <linux/vmalloc.h>
#include <linux/slab.h>
#include <linux/scatterlist.h>
#include <linux/highmem.h>
#include <linux/dma-mapping.h>
#include <linux/mmc/mmc.h>

static void nvt_sdhci_reset(struct sdhci_host *host, u8 mask)
{
	unsigned long timeout;

	sdhci_writeb(host, mask, SDHCI_SOFTWARE_RESET);

	/* Wait max 100 ms */
	timeout = 100;

	/* hw clears the bit when it's done */
	while (sdhci_readb(host, SDHCI_SOFTWARE_RESET) & mask) {
		if (timeout == 0) {
			pr_err("%s: Reset 0x%x never completed.\n",
				mmc_hostname(host->mmc), (int)mask);
			//sdhci_dumpregs(host);
			return;
		}
		timeout--;
		mdelay(1);
	}
}

static void nvt_sdhci_tasklet_finish(unsigned long param)
{
	struct sdhci_host *host;
	unsigned long flags;
	struct mmc_request *mrq;
	host = (struct sdhci_host*)param;
	spin_lock_irqsave(&host->lock, flags);
	if (!host->mrq) {
		spin_unlock_irqrestore(&host->lock, flags);
		return;
	}

	del_timer(&host->timer);

	mrq = host->mrq;

	if (!(host->flags & SDHCI_DEVICE_DEAD) &&
	    ((mrq->cmd && mrq->cmd->error) ||
		 (mrq->data && (mrq->data->error ||
		  (mrq->data->stop && mrq->data->stop->error))) ||
		   (host->quirks & SDHCI_QUIRK_RESET_AFTER_REQUEST))) {
		/* Spec says we should do both at the same time, but Ricoh
		   controllers do not like that. */
		nvt_sdhci_reset(host, SDHCI_RESET_CMD);
		nvt_sdhci_reset(host, SDHCI_RESET_DATA);
	}

	host->mrq = NULL;
	host->cmd = NULL;
	host->data = NULL;

	mmiowb();
	spin_unlock_irqrestore(&host->lock, flags);

	mmc_request_done(host->mmc, mrq);
}

static void nvt_mmc_prepare_mrq(struct mmc_card	*card,
	struct mmc_request *mrq, struct scatterlist *sg, unsigned sg_len,
	unsigned dev_addr, unsigned blocks, unsigned blksz, int write)
{
	BUG_ON(!mrq || !mrq->cmd || !mrq->data || !mrq->stop);

	if (blocks > 1) {
		mrq->cmd->opcode = write ?
			MMC_WRITE_MULTIPLE_BLOCK : MMC_READ_MULTIPLE_BLOCK;
	} else {
		mrq->cmd->opcode = write ?
			MMC_WRITE_BLOCK : MMC_READ_SINGLE_BLOCK;
	}
	mrq->cmd->arg = dev_addr;
	mrq->cmd->flags = MMC_RSP_R1 | MMC_CMD_ADTC;
	if (!mmc_card_blockaddr(card))
		mrq->cmd->arg <<= 9;
	
	if (blocks == 1)
		mrq->stop = NULL;
	else {
		mrq->stop->opcode = MMC_STOP_TRANSMISSION;
		mrq->stop->arg = 0;
		if(write)
		    mrq->stop->flags = MMC_RSP_R1B | MMC_CMD_AC;
		else
			mrq->stop->flags =  MMC_RSP_R1 | MMC_CMD_AC;;
	}

	mrq->data->blksz = blksz;
	mrq->data->blocks = blocks;
	mrq->data->flags = write ? MMC_DATA_WRITE : MMC_DATA_READ;
	mrq->data->sg = sg;
	mrq->data->sg_len = sg_len;

	mmc_set_data_timeout(mrq->data, card);
}

void nvt_mmc_start_request(struct mmc_host *host, struct mmc_request *mrq)
{
	void sdhci_send_command(struct sdhci_host *host, struct mmc_command *cmd);
	struct sdhci_host * nvt_host = mmc_priv(host);

	WARN_ON(!host->claimed);
	mrq->cmd->error = 0;
	mrq->cmd->mrq = mrq;
	if (mrq->data) {
		BUG_ON(mrq->data->blksz > host->max_blk_size);
		BUG_ON(mrq->data->blocks > host->max_blk_count);
		BUG_ON(mrq->data->blocks * mrq->data->blksz >
			host->max_req_size);

		mrq->cmd->data = mrq->data;
		mrq->data->error = 0;
		mrq->data->mrq = mrq;
		if (mrq->stop) {
			mrq->data->stop = mrq->stop;
			mrq->stop->error = 0;
			mrq->stop->mrq = mrq;
		}
	}
	//sdhci_request
	WARN_ON(nvt_host->mrq != NULL);

	if (!mrq->sbc && (nvt_host->flags & SDHCI_AUTO_CMD12)) {
		if (mrq->stop) {
			mrq->data->stop = NULL;
			mrq->stop = NULL;
		}
    }
	nvt_host->mrq = mrq;
	sdhci_send_command(nvt_host, mrq->cmd);
}

#define CMD_ERRORS							\
	(R1_OUT_OF_RANGE |	/* Command argument out of range */	\
	 R1_ADDRESS_ERROR |	/* Misaligned address */		\
	 R1_BLOCK_LEN_ERROR |	/* Transferred block length incorrect */\
	 R1_WP_VIOLATION |	/* Tried to write to protected block */	\
	 R1_CC_ERROR |		/* Card controller error */		\
	 R1_ERROR)		/* General/unknown error */
static void nvt_sdhci_cmd_irq(struct sdhci_host *host)
{
	debug_log(" %s Enter \n", __FUNCTION__);
	if (!host->cmd) {
		printk("no command operation was in progress.\n");
		return;
	}

	while(!( SDHCI_INT_RESPONSE & (sdhci_readl(host , SDHCI_INT_STATUS))) ){
		debug_log(" mmc intr status 1: %x \n", sdhci_readl(host , SDHCI_INT_STATUS));
		if(SDHCI_INT_ERROR & (sdhci_readl(host , SDHCI_INT_STATUS)) ){
			host->cmd->error = -EILSEQ;
			return;
		}
	}

	sdhci_writel(host, SDHCI_INT_RESPONSE,SDHCI_INT_STATUS);

	//sdhci_finish_command(host);
	if (host->cmd->flags & MMC_RSP_PRESENT) {
		if (host->cmd->flags & MMC_RSP_136) {
			int i = 0;
			/* CRC is stripped so we need to do some shifting. */
			for (i = 0;i < 4;i++) {
				host->cmd->resp[i] = sdhci_readl(host,
					SDHCI_RESPONSE + (3-i)*4) << 8;
				if (i != 3)
					host->cmd->resp[i] |=
						sdhci_readb(host,
						SDHCI_RESPONSE + (3-i)*4-1);
			}
		} else {
			host->cmd->resp[0] = sdhci_readl(host, SDHCI_RESPONSE);
		}
	}

	if(host->cmd->resp[0] & CMD_ERRORS){ //CMD_ERRORS 0XFDF90008
		host->cmd->error = -EILSEQ;
		return;
	}

	host->cmd->error = 0;
	host->cmd = NULL;
	debug_log(" %s Exit \n", __FUNCTION__);
}

static void nvt_sdhci_adma_table_post(struct sdhci_host *host,
	struct mmc_data *data)
{
#ifdef CONFIG_ARCH_NVT72668
#define ADMA_MAX_SEGS		(32)
#else
#define ADMA_MAX_SEGS		(128)
#endif
	int direction;

	struct scatterlist *sg;
	int i, size;
	u8 *align;
	char *buffer;
	unsigned long flags;

	if (data->flags & MMC_DATA_READ)
		direction = DMA_FROM_DEVICE;
	else
		direction = DMA_TO_DEVICE;

	dma_unmap_single(mmc_dev(host->mmc), host->adma_addr,
		(128 * 2 + 1) * 4, DMA_TO_DEVICE);

	dma_unmap_single(mmc_dev(host->mmc), host->align_addr,
		ADMA_MAX_SEGS * 4, direction);

	if (data->flags & MMC_DATA_READ) {
		dma_sync_sg_for_cpu(mmc_dev(host->mmc), data->sg,
			data->sg_len, direction);

		align = host->align_buffer;

		for_each_sg(data->sg, sg, host->sg_count, i) {
			if (sg_dma_address(sg) & 0x3) {
				size = 4 - (sg_dma_address(sg) & 0x3);

				//buffer = sdhci_kmap_atomic(sg, &flags);
				local_irq_save(flags);
	            buffer = (char *)(kmap_atomic(sg_page(sg)) + sg->offset);
				
				//WARN_ON(((long)buffer & PAGE_MASK) > (PAGE_SIZE - 3));
				memcpy(buffer, align, size);
				
				//sdhci_kunmap_atomic(buffer, &flags);
				kunmap_atomic(buffer);
				local_irq_restore(flags);

				align += 4;
			}
		}
	}

	dma_unmap_sg(mmc_dev(host->mmc), data->sg,
		data->sg_len, direction);
}
static void nvt_sdhci_data_irq(struct sdhci_host *host)
{
	struct mmc_data *data;
	//void sdhci_adma_table_post(struct sdhci_host *host, struct mmc_data *data);
	debug_log(" %s Enter \n", __FUNCTION__);
	if (!host->data) {
		printk("no data operation was in progress.\n");
		return;
	}

	while(!(SDHCI_INT_DATA_END & (sdhci_readl(host , SDHCI_INT_STATUS))) ){
		debug_log("mmc  intr status 2: %x \n", sdhci_readl(host , SDHCI_INT_STATUS));
		if(SDHCI_INT_ERROR & (sdhci_readl(host , SDHCI_INT_STATUS)) ){
			host->data->error = -EILSEQ;
		}
	}
	sdhci_writel(host, SDHCI_INT_DATA_END,SDHCI_INT_STATUS);

    //sdhci_finish_data(host);
	data = host->data;
	host->data = NULL;
	
	if (host->flags & SDHCI_REQ_USE_DMA) {
		if (host->flags & SDHCI_USE_ADMA)
			nvt_sdhci_adma_table_post(host, data);
		else {
			dma_unmap_sg(mmc_dev(host->mmc), data->sg,
				data->sg_len, (data->flags & MMC_DATA_READ) ?
					DMA_FROM_DEVICE : DMA_TO_DEVICE);
		}
	}
	if (data->error)
		data->bytes_xfered = 0;
	else
		data->bytes_xfered = data->blksz * data->blocks;

	/*
	 * Need to send CMD12 if -
	 * a) open-ended multiblock transfer (no CMD23)
	 * b) error in multiblock transfer
	 */
	if (data->stop &&
	    (data->error ||
	     !host->mrq->sbc)) {

		/*
		 * The controller needs a reset of internal state machines
		 * upon error conditions.
		 */ 
		if (data->error) {
			nvt_sdhci_reset(host, SDHCI_RESET_CMD);
			nvt_sdhci_reset(host, SDHCI_RESET_DATA);
		}
		sdhci_send_command(host, data->stop);
		nvt_sdhci_cmd_irq(host);
	}
	debug_log(" %s Exit \n", __FUNCTION__);

}

void nvt_mmc_wait_for_req_rw(struct mmc_host *_host, struct mmc_request *mrq)
{
	struct sdhci_host *host = mmc_priv(_host);

	nvt_mmc_start_request(_host, mrq);

	nvt_sdhci_cmd_irq(host);
	nvt_sdhci_data_irq(host);

	nvt_sdhci_tasklet_finish((unsigned long)host);	
}

static int nvt_mmc_wait_busy(struct mmc_card *card)
{
	int ret;
	struct sdhci_host *nvt_host = mmc_priv(card->host);
	struct mmc_request mrq = {NULL};
	struct mmc_command cmd = {0};
	debug_log(" %s Enter \n", __FUNCTION__);

	do {
		cmd.opcode = MMC_SEND_STATUS;
		cmd.arg = card->rca << 16;
		cmd.flags = MMC_RSP_R1 | MMC_CMD_AC;	
		
		memset(cmd.resp, 0, sizeof(cmd.resp));
		cmd.retries = 0;//retries;
		mrq.cmd = &cmd;
		cmd.data = NULL;

		nvt_mmc_start_request(card->host, &mrq);
	    nvt_sdhci_cmd_irq(nvt_host);
		ret = cmd.error;
		nvt_sdhci_tasklet_finish((unsigned long)nvt_host);	
		if (ret)
			break;
	} while (!(cmd.resp[0] & R1_READY_FOR_DATA));
	debug_log(" %s Exit \n", __FUNCTION__);
	return ret;
}

#define NR_SG 0x400            
#define ALIGH_MASK	(32/8-1)
int nvt_mmc_rw_request(struct mmc_host *host, u32 blk_addr, u32 blk_count, u8 *buf, bool is_write) 
{
	static struct scatterlist sg[NR_SG];
	const unsigned int sgnum = (blk_count/(host->max_seg_size/512)) + (blk_count%(host->max_seg_size/512)?1:0);

	int i;
	struct mmc_card *card = host->card;
	struct mmc_request mrq = {0};
	struct mmc_command cmd = {0};
	struct mmc_command stop = {0};
	struct mmc_data data = {0};
	struct sdhci_host * nvt_mmch = mmc_priv(host);

	unsigned int seg_size = host->max_seg_size& ~(ALIGH_MASK);

	printk("mmc_read_write_block Enter (buf: %p start=%x blcokcount=%d.is_write=%d) \n",buf,blk_addr,blk_count,is_write);
	printk("nvt_mmc_: in_irq(%lx), in_softirq(%lx), in_interrupt(%lx), in_serving_softirq(%lx)\n",
			in_irq(), in_softirq(), in_interrupt(), in_serving_softirq());

	mrq.cmd = &cmd;
	mrq.data = &data;
	mrq.stop = &stop;
	
	sg_init_table(sg, sgnum);
	for(i = 0; i < sgnum-1; i++) {
		sg_set_buf(sg+i, buf+(seg_size * i), seg_size);
	}
	sg_set_buf(sg+i, buf+(seg_size * (i)), (blk_count*512)-(seg_size*(i)));
	

	nvt_mmc_prepare_mrq(card, &mrq, sg, sgnum, blk_addr, blk_count, 512, is_write);

	if(host->claimed){
		printk( "%s: forced release host->claimed\n", mmc_hostname(nvt_mmch->mmc));
		host->claimed = 0;
	}
	if(spin_is_locked(&nvt_mmch->lock)) {
		printk( "%s: forced unlock mmc->lock\n", mmc_hostname(nvt_mmch->mmc));
		spin_unlock(&nvt_mmch->lock);
	}
	if(nvt_mmch->mrq != NULL ) 
	{
		printk("%s : host mrq is not finish force clear\n",__FUNCTION__);
		nvt_sdhci_tasklet_finish((unsigned long)nvt_mmch);
	}

    //nvt_sdhci_reset(nvt_mmch, SDHCI_RESET_ALL);
	
	//we don't dependo on interrupt 
	disable_irq(nvt_mmch->irq);
	tasklet_disable(&nvt_mmch->finish_tasklet);
	del_timer(&nvt_mmch->timer);

	host->claimed = 1;

	nvt_mmc_wait_for_req_rw(host,&mrq);

	if (cmd.error){
		printk("%s cmd.error %x \n", __FUNCTION__, cmd.error);
		return cmd.error;
	}
	if (data.error){
		printk("%s data.error %x \n", __FUNCTION__, data.error);
		return data.error;
	}
	if (stop.error){
		printk("%s stop.error %x \n", __FUNCTION__, stop.error);
		return stop.error;
	}
	nvt_mmc_wait_busy(card);
	
	enable_irq(nvt_mmch->irq);
	tasklet_enable(&nvt_mmch->finish_tasklet);
	host->claimed = 0;

	return 0;
}
EXPORT_SYMBOL(nvt_mmc_rw_request);

int nvt_mmc_read_write_log(struct mmc_host *host, u32 blk_addr, u32 blk_count, u8 *buf, bool is_write) 
{
	int ret;

	char * content_buf = kmalloc(blk_count*512, GFP_KERNEL);
	int i = 0;
	memset(content_buf, 0x0, blk_count*512);
#if 0
	for(i = 0 ; i <blk_count*512;i++){
	printk("[%x]",(unsigned int)buf[i]);
		if((i%32) == 0 && (i!=0))
			printk("\n");
	}
#endif
	ret = nvt_mmc_rw_request(host, blk_addr, blk_count, buf, true);
	ret = nvt_mmc_rw_request(host, blk_addr, blk_count, content_buf, false);

	for( i = 0 ;  i< blk_count*512;i++){
		if(buf[i] != content_buf[i]){
			printk("the %d data is not correct %x %x \n", i, buf[i], content_buf[i]);
			break;
		}
		//else{
		//	printk("[%x]",(unsigned int)content_buf[i]);
		//}
	}
	
	if(i == blk_count*512)
		printk("====>w/r emerg_log test correct\n");
	else{
		printk("====>w/r emerg_log test wrong at %d \n",i);
		}
	kfree(content_buf);
	return ret;
}

EXPORT_SYMBOL(nvt_mmc_read_write_log);
#endif

module_platform_driver(sdhci_nvt_driver);

MODULE_DESCRIPTION("SDHCI driver for NVT");
MODULE_AUTHOR("Novatek Corp.");
MODULE_LICENSE("GPL v2");
