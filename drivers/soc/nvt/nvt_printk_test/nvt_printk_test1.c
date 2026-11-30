#include <linux/nvt_printk.h>

void test1_0(struct device *dev)
{
	nvt_dbg(dev, "func1_0 debug message\n");
}

void test1_1(struct device *dev)
{
	nvt_dbg(dev, "func1_1 debug message\n");
}
