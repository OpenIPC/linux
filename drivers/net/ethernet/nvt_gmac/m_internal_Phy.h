/**\file
 *  To distinguish different manufacture
 * \internal
 * ----------------------------REVISION HISTORY-----------------------------
 * NVT			15/Apr/2007			Created
 */

#ifndef M_INTERNAL_PHY_H
#define M_INTERNAL_PHY_H 1
#include <linux/spinlock_types.h>
#include "synopGMAC_Dev.h"



extern raw_spinlock_t clock_gen_lock;

/*Form synopGMAC_Dev.h*/
#ifdef CONFIG_NVT_INTERNAL_PHY
void synopGMAC_set_nvt_phy_mii(struct synop_device *gmacdev);
s32 synopGMAC_nvt_phy_disable_isolate(struct synop_device *gmacdev);
s32 synopGMAC_nvt_phy_power_down(struct synop_device *gmacdev);
s32 synopGMAC_nvt_phy_power_on(struct synop_device *gmacdev);
u16 synopGMAC_get_nvt_phy_link_trigger_level(struct synop_device *gmacdev);
void synopGMAC_set_nvt_phy_link_trigger_level(struct synop_device *gmacdev);

void synopGMAC_eq_reset_function(u32);
void synopGMAC_eq_set_function(void);
void nvt_internal_PHY_inverse_clock(struct synop_device *gmacdev);
void nvt_nternal_PHY_display_status(struct synop_device *gmacdev);
void SysPlat_nvt_Init_Ethernet_Phy(void);
#endif

#ifdef CONFIG_NVT_ETH_PHY_POWER_DOWN
void nvt_internal_PHY_power_down(void);
s32 nvt_internal_PHY_check_power_status(void);
#endif
#endif
