#include "include/nt72_nand.h"

#ifdef USE_DT

const struct of_device_id g_match_table[] = {
	{
		.compatible = "nvt,nfc",
	},
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, g_match_table);

struct platform_driver nt72_nand_driver = {
	.driver			= {
		.name		= "nfc",
		.owner		= THIS_MODULE,
		.of_match_table = g_match_table,
	},
	.probe			= nt72_nand_probe,
	.remove			= nt72_nand_remove,
};
module_platform_driver(nt72_nand_driver);

#endif /* USE_DT */
