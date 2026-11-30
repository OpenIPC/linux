#include <linux/clk-provider.h>
#include <linux/kernel.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_device.h>
#include <linux/platform_device.h>
#include <linux/module.h>
#include <linux/delay.h>
#include <linux/gcd.h>

#include <soc/nvt/clk.h>

//#define to_clk_nvt(hw) container_of(hw, struct clk_nvt, clk_cpu_hw)
#define clk_dbg pr_debug

#define MHz 1000000ULL

static void __iomem *clk_base;
static void __iomem *mpll_base;
static void __iomem *apll_base;
static void __iomem *apll_page_en_base;

struct clk_nvt {
	u32 id;

	struct device *dev;
	struct clk_hw clk_cpu_hw;
};

static inline unsigned long timeout_init(const unsigned int seconds)
{
	return jiffies + seconds * HZ;
}

static inline int timeout_check(unsigned long stop_time)
{
	if (unlikely(time_after(jiffies, stop_time)))
		return 1;

	return 0;
}

static inline void clk_lock(unsigned long *flags)
{
	extern raw_spinlock_t clock_gen_lock;

	raw_spin_lock_irqsave(&clock_gen_lock, *flags);
}

static inline void clk_unlock(unsigned long *flags)
{
	extern raw_spinlock_t clock_gen_lock;

	raw_spin_unlock_irqrestore(&clock_gen_lock, *flags);
}

static u32 __maybe_unused clk_read(u32 offset)
{
	return readl(clk_base + offset);
}

static void clk_write(u32 offset, u32 val)
{
	writel(val, clk_base + offset);
}

static u32 mpll_read(u8 offset)
{
	return readl(mpll_base + (offset * 4));
}

static void mpll_write(u8 offset, u8 val)
{
	writel(val, mpll_base + (offset * 4));
}

static u32 apll_read(u8 offset)
{
	return readl(apll_base + (offset * 4));
}

static void apll_write(u8 offset, u8 val)
{
	writel(val, apll_base + (offset * 4));
}

static void mpll_page_sel(char c)
{
	u32 val;

	if (c == 'B')
		val = (0x1 << EN_SYS_CLK_PAGE_SEL_B) |
		      (0x1 << EN_SYS_CLK_PAGE_SEL_A);
	else if (c == '0')
		val = (0x1 << EN_SYS_CLK_PAGE_SEL_0) |
		      (0x1 << EN_SYS_CLK_PAGE_SEL_A);
	else if (c == 'A')
		val = (0x1 << EN_SYS_CLK_PAGE_SEL_A);
	else
		goto has_errors;

	clk_write(0xBC, val);
	return;

has_errors:
	pr_err("nvt-clk: mpll page sel error: %c", c);
}

static void apll_page_sel(int page)
{
	if (page == 0)
		writel(9, apll_page_en_base);
	else
		pr_err("nvt-clk: apll page sel error: %d", page);
}

static inline u32 hz_to_ratio(u32 rate_hz)
{
	/*
	 * ratio = (rate_mhz * 2^17) / 12
	 *       = ((rate_hz / rate_mhz) * 2^17) / 12
	 *       = rate_hz * (2^17 / (rate_mhz * 12))
	 *
	 * The result is used for acutal clock multiplier, round down to be safe
	 */
	return div_u64((u64)rate_hz * (1ULL << 17), (12ULL * MHz));
}

static inline u32 ratio_to_hz(u32 ratio)
{
	/*
	 * rate_hz = (ratio * 12 * MHz) / 2^17
	 *
	 * This one should be divisible if the ratio is calculated by
	 * hz_to_ratio()
	 */
	return ((u64)ratio * 12ULL * MHz) / (1ULL << 17);
}

static inline u32 hz_to_mhz(u32 hz)
{
	 /* The result is for display only, so be accurate here */
	return (u32)DIV_ROUND_CLOSEST_ULL(hz, MHz);
}

static u32 mpll_get_freq(u32 offset)
{
	u32 ratio;

	mpll_page_sel('B');
	ratio = (mpll_read(offset + 0) << 0) |
		(mpll_read(offset + 1) << 8) |
		(mpll_read(offset + 2) << 16);

	return ratio_to_hz(ratio);
}

static u32 mpll_set_freq(u32 offset, u32 rate_hz)
{
	u32 ratio;

	ratio = hz_to_ratio(rate_hz);

	mpll_page_sel('B');
	mpll_write(offset + 0, ((ratio >>  0) & 0xff));
	mpll_write(offset + 1, ((ratio >>  8) & 0xff));
	mpll_write(offset + 2, ((ratio >> 16) & 0xff));

	return ratio;
}

static int apll_8x_enabled(void)
{
	apll_page_sel(0);

	return (apll_read(0) & 0x3) == 0x3;
}

static int apll_8x_diabled(void)
{
	return !apll_8x_enabled();
}

static void disable_8x_apll(void)
{
	if (apll_8x_enabled()) {
#if 0
		u32 loop = 0;

		apll_page_sel(0);
		apll_write(0, 0x2)
		while (1) {
			if (((apll_read(0) & 0x1) == 0) || (loop++ > 10000))
				break;
			udelay(1);
		}
		apll_write(0, 0x0);
#else
		apll_page_sel(0);
		apll_write(0, 0x2);
#endif
	}
}

static void enable_8x_apll(void)
{
	if (apll_8x_diabled()) {
#if 0
		u32 loop = 0;

		apll_page_sel(0);
		apll_write(0, 0x2);

		while (1) {
			if (((apll_read(0) & 0x2) == 0x2) || (loop++ > 10000))
				break;
			udelay(1);
		}
		apll_write(0, 0x3);
#else
		apll_page_sel(0);
		apll_write(0, 0x2);
		apll_write(0, 0x3);
#endif
	}
}

static u32 pll_get_cpu_clk(void)
{
	u32 rate_hz;
	bool apll_8x_en;
	unsigned long flags;

	clk_lock(&flags);
	rate_hz = mpll_get_freq(EN_MPLL_OFF_ARM);
	apll_8x_en = apll_8x_enabled();
	clk_unlock(&flags);

	if (apll_8x_en) {
		rate_hz *= 8;
		clk_dbg("nvt-clk: get CPU clock from APLL\n");
	} else {
		clk_dbg("nvt-clk: get CPU clock from MPLL\n");
	}

	return rate_hz;
}

static int pll_set_cpu_clk(u32 rate_hz)
{
	int use_8x_apll = rate_hz >= (800 * MHz);
	unsigned long stop_time;
	unsigned long flags;

	clk_lock(&flags);
	disable_8x_apll();

	/*
	 * Enable APLL when target frequency >= 800 MHz.
	 * APLL-freq = MPLL-freq * 8
	 */ 
	if (use_8x_apll)
		rate_hz /= 8;

	mpll_set_freq(EN_MPLL_OFF_ARM, rate_hz);
	udelay(2);

	stop_time = timeout_init(10);
	while ((mpll_read(0xd0 / 4) & 0x60) != 0x60) {
		/* wait */
		if (timeout_check(stop_time)) {
			clk_unlock(&flags);
			pr_err("nvt-clk: wait pll timeout\n");
			return -EIO;
		}
	}

	disable_8x_apll();
	if (use_8x_apll)
		enable_8x_apll();

	clk_unlock(&flags);
	return 0;
}

static void __maybe_unused print_cpu_pll(void)
{
	u32 rate_mhz = hz_to_mhz(pll_get_cpu_clk());

	pr_err("nvt-clk: %uMhz, apll_en: %d\n", rate_mhz, apll_8x_enabled());
}

/*
 * Common Clock Framework
 */

static unsigned long clk_cpu_recalc_rate(struct clk_hw *hw,
					 unsigned long parent_rate)
{
	return (unsigned long)pll_get_cpu_clk();
}

static long clk_cpu_round_rate(struct clk_hw *hw, unsigned long rate,
			       unsigned long *parent_rate)
{
	//struct clk_nvt *clk_nvt = to_clk_nvt(hw);
	u32 ratio = hz_to_ratio(rate); /* round down */

	return ratio_to_hz(ratio); /* reverse calculate */
}

static int clk_cpu_set_rate(struct clk_hw *hw, unsigned long rate,
			    unsigned long parent_rate)
{
	//struct clk_nvt *clk_nvt = to_clk_nvt(hw);

	return pll_set_cpu_clk(rate);
}

static const struct clk_ops clk_cpu_ops = {
	.recalc_rate	= clk_cpu_recalc_rate,
	.round_rate	= clk_cpu_round_rate,
	.set_rate	= clk_cpu_set_rate,
};

static const struct clk_init_data clk_cpu_init_data = {
	.name = "nvt-clk-cpu",
	.ops = &clk_cpu_ops,
	.parent_names = NULL,
	.num_parents = 0,
	.flags = 0,
};

static int __init clk_nvt_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct clk_nvt *clk_nvt;
	struct clk *clk_cpu;
	struct device_node *np = pdev->dev.of_node;
	int ret;

	clk_nvt = devm_kzalloc(dev, sizeof(*clk_nvt), GFP_KERNEL);
	if (!clk_nvt)
		return -ENOMEM;

	if (np) {
		clk_base = of_iomap(np, 0);
		if (!clk_base)
			return -EINVAL;
		mpll_base = of_iomap(np, 1);
		if (!mpll_base)
			return -EINVAL;
		apll_base = of_iomap(np, 2);
		if (!apll_base)
			return -EINVAL;
		apll_page_en_base = of_iomap(np, 3);
		if (!apll_page_en_base)
			return -EINVAL;
	} else {
		return -EINVAL;
	}

	/* CPU clock */
	clk_nvt->clk_cpu_hw.init = &clk_cpu_init_data;
	clk_nvt->dev = dev;

	clk_cpu = devm_clk_register(dev, &clk_nvt->clk_cpu_hw);
	if (IS_ERR(clk_cpu))
		return PTR_ERR(clk_cpu);

	ret = of_clk_add_provider(np, of_clk_src_simple_get, clk_cpu);
	if (ret) {
		dev_err(dev, "failed to register cpu clock provider\n");
		return ret;
	}

	pr_info("Registered clock '%s'\n", clk_cpu_init_data.name);

	return 0;
}

static const struct of_device_id clk_nvt_of_match[] = {
	{ .compatible = "nvt,clk", },
	{}
};

static struct platform_driver clk_nvt_driver = {
	.driver	= {
		.name = "nvt-clk",
		.of_match_table = clk_nvt_of_match,
	},
	.probe = clk_nvt_probe,
	.remove = NULL,
};
/* Normal (late) init */
/* module_platform_driver(clk_nvt_driver); */

/* Early init */
static int __init clk_nvt_init(void)
{
	return platform_driver_register(&clk_nvt_driver);
}
core_initcall(clk_nvt_init);

#if 0
struct clk_src_sel {
	u32 reg_offset;
	u32 field_size;
	u32 field_pos;
};

static const struct clk_src_sel clk_src_sel[] = {
	/* Engine clock select (0x30) */
	{0x30,	2, 5}, /* EN_SYS_CLK_SRC_AHB, bit[6:5] */
	{0x30,	2, 8}, /* EN_SYS_CLK_SRC_AXI, bit[9:8] */
	/* Engine clock select (0x38) */
	{0x38,	2, 5}, /* EN_SYS_CLK_SRC_USB_20PHY_12M, bit[6:5] */
	/* Engine clock select (0x48) */
	{0x48,	1, 22}, /* EN_SYS_CLK_SRC_USB_U2_U3_30M, bit[22] */
	{0x48,	1, 27}, /* EN_SYS_CLK_SRC_USB_U0_U1_30M, bit[27] */
	{0x48,	1, 30}, /* EN_SYS_CLK_SRC_USB30, bit[30] */
};

static void nvt_set_clk_src(enum EN_SYS_CLK_SRC sel, u32 src_val)
{
	unsigned long flags;
	u32 val;
	u32 reg_off = clk_src_sel[sel].reg_offset;
	u32 field_size = clk_src_sel[sel].field_size;
	u32 field_pos = clk_src_sel[sel].field_pos;

	clk_dbg("SrcReg(%u) = 0x%08x, pos = %u, size = %u, src = %u\n",
		reg_off, clk_read(reg_off), field_pos, field_size, src_val);

	if (src_val >= (1UL << field_size))
		return;

	val = clk_read(reg_off);
	val &= ~(((1UL << field_size) - 1) << field_pos);
	val |= (src_val << field_pos);
	clk_write(val, reg_off);

	clk_dbg("New: SrcReg(%u) = 0x%08x\n", reg_off, clk_read(reg_off));
}

#endif
