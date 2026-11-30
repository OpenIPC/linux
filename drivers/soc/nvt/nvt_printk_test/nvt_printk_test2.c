#include <linux/nvt_printk.h>

void test2_0(struct device *dev)
{
	nvt_dbg(dev, "func2_0 debug message\n");
}

void test2_1(struct device *dev)
{
	nvt_dbg(dev, "func2_1 debug message\n");
}
