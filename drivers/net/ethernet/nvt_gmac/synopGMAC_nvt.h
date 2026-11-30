#ifndef SYNOP_GMAC_NVT_H
#define SYNOP_GMAC_NVT_H 1

typedef enum nvt_hw
{
	/*nvt homw made hardware*/
	GMAC_RGMII = 100,
	MAC_MII = 101,
	MAC_RMII = 102,
}NVT_HW;

void synopGMAC_NVT_sel_mode(struct synop_device *gmacdev, NVT_HW hw);
int synopGMAC_NVT_hw_init(struct synop_device *gmacdev);
void ndp_mac_add_debugfs(struct synop_device *gmacdev);
void ndp_mac_remove_debugfs(struct synop_device *gmacdev);

#endif
