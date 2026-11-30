#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/delay.h>
#include <linux/timer.h>
#include <linux/of.h>                // for DTS
#include <linux/cpe.h>
#include <linux/cpe_trim.h>

#define CPE_TRIM_DBG(fmt, args...)	//printk(fmt, ##args)

#ifndef TRUE
#define TRUE	(1)
#endif

#ifndef FALSE
#define FALSE	(0)
#endif

#define OTP_CHIP_ID_OFFSET	(1870)
#define OTP_TRIM_DATA_REGION1	(1872)
#define OTP_TRIM_DATA_REGION2	(128)
#define OTP_PROD_OPT	(1988)
#define OTP_PROD_OPT2	(152)

static union _st_prod_opt g_prod;
static union _st_trim g_strim;

static u8 g_prod_opt2[8];
static u8 g_trim_data_region2[EN_CPE_TRIMDATA_GROUP_NUM][EN_CPE_TRIMDATA_TYPE_REGION2_BYTES];

static void prod_otp_init(union _st_prod_opt *p_prod_opt)
{
	static u8 m_u8prod_init = FALSE;

	if (m_u8prod_init == FALSE) {
		NTCPE_Read_OTP(OTP_PROD_OPT, 8, p_prod_opt->ST_U8);
		NTCPE_Read_OTP(OTP_PROD_OPT2, 8, &g_prod_opt2[0]);
		m_u8prod_init = TRUE;
	}

}

static int cpe_load_trimming(void)
{
	int ret_val = 0;
	if (NTCPE_Read_OTP(OTP_TRIM_DATA_REGION1,
			sizeof(g_strim),
			&(g_strim.u8Trim[0])) != 0) {
		ret_val = -1;
	}
	if (NTCPE_Read_OTP(OTP_TRIM_DATA_REGION2,
			sizeof(g_trim_data_region2),
			g_trim_data_region2) != 0) {
		ret_val = -1;
	}
	return ret_val;
}

int ntcpe_read_valid_bit(enum en_prod_opt en_valid_type)
{
	int m_32tmp = 0;

	prod_otp_init(&g_prod);
	switch (en_valid_type) {
		case EN_VDAC_TRIM1_VALID: {
			m_32tmp = g_prod.ST_U8bit.VDAC_TRIM1_VALID;
			break;
		}
		case EN_HDMI_RX_TRIM1_VALID: {
			m_32tmp = g_prod.ST_U8bit.HDMI_RX_TRIM1_VALID;
			break;
		}
		case EN_LVDS_TX_TRIM1_VALID: {
			m_32tmp = g_prod.ST_U8bit.LVDS_TX_TRIM1_VALID;
			break;
		}
		case EN_USB_01_TRIM1_VALID: {
			m_32tmp = g_prod.ST_U8bit.USB_01_TRIM1_VALID;
			break;
		}
		case EN_ETHERNET_TRIM1_VALID: {
			m_32tmp = g_prod.ST_U8bit.ETH_CURRENT_TRIM1_VALID;
			break;
		}
		case EN_VDAC_TRIM2_VALID: {
			m_32tmp = g_prod.ST_U8bit.VDAC_TRIM2_VALID;
			break;
		}
		case EN_HDMI_RX_TRIM2_VALID: {
			m_32tmp = g_prod.ST_U8bit.HDMI_RX_TRIM2_VALID;
			break;
		}
		case EN_LVDS_TX_TRIM2_VALID: {
			m_32tmp = g_prod.ST_U8bit.LVDS_TX_TRIM2_VALID;
			break;
		}
		case EN_USB_01_TRIM2_VALID: {
			m_32tmp = g_prod.ST_U8bit.USB_01_TRIM2_VALID;
			break;
		}
		case EN_ETHERNET_TRIM2_VALID: {
			m_32tmp = g_prod.ST_U8bit.ETH_CURRENT_TRIM2_VALID;
			break;
		}
		case EN_VDAC_TRIM3_VALID: {
			m_32tmp = g_prod.ST_U8bit.VDAC_TRIM3_VALID;
			break;
		}
		case EN_HDMI_RX_TRIM3_VALID: {
			m_32tmp = g_prod.ST_U8bit.HDMI_RX_TRIM3_VALID;
			break;
		}
		case EN_LVDS_TX_TRIM3_VALID: {
			m_32tmp = g_prod.ST_U8bit.LVDS_TX_TRIM3_VALID;
			break;
		}
		case EN_USB_01_TRIM3_VALID: {
			m_32tmp = g_prod.ST_U8bit.USB_01_TRIM3_VALID;
			break;
		}
		case EN_ETHERNET_TRIM3_VALID: {
			m_32tmp = g_prod.ST_U8bit.ETH_CURRENT_TRIM3_VALID;
			break;
		}
		case EN_TRAN_SEL: {
			m_32tmp = g_prod.ST_U8bit.TRAN_SEL;
			break;
		}
		case EN_MID1_VALID: {
			m_32tmp = g_prod.ST_U8bit.MID1_VALID;
			break;
		}
		case EN_MID2_VALID: {
			m_32tmp = g_prod.ST_U8bit.MID2_VALID;
			break;
		}
		case EN_MID3_VALID: {
			m_32tmp = g_prod.ST_U8bit.MID3_VALID;
			break;
		}
		case EN_MID4_VALID: {
			m_32tmp = g_prod.ST_U8bit.MID4_VALID;
			break;
		}
		case EN_USB23_TRIM1_VALID: {
			m_32tmp = g_prod.ST_U8bit.USB_PORT23_TRIM1_VALID;
			break;
		}
		case EN_USB23_TRIM2_VALID: {
			m_32tmp = g_prod.ST_U8bit.USB_PORT23_TRIM2_VALID;
			break;
		}
		case EN_USB23_TRIM3_VALID: {
			m_32tmp = g_prod.ST_U8bit.USB_PORT23_TRIM3_VALID;
			break;
		}
		case EN_ETH_RESISTANCE_TRIM1_VALID: {
			m_32tmp = g_prod.ST_U8bit.ETH_RESISTANCE_TRIM1_VALID;
			break;
		}
		case EN_ETH_RESISTANCE_TRIM2_VALID: {
			m_32tmp = g_prod.ST_U8bit.ETH_RESISTANCE_TRIM2_VALID;
			break;
		}
		case EN_ETH_RESISTANCE_TRIM3_VALID: {
			m_32tmp = g_prod.ST_U8bit.ETH_RESISTANCE_TRIM3_VALID;
			break;
		}
		case EN_USB_TRIM_EN: {
			m_32tmp = g_prod.ST_U8bit.USB_TRIM_EN;
			break;
		}
		default: {
			break;
		}
	}
	return m_32tmp;
}
EXPORT_SYMBOL(ntcpe_read_valid_bit);

int ntcpe_read_trimdata(enum en_cpe_trimdata_type entype)
{
#define TRIM_DATA_ERROR  CPE_OTP_NO_VALID_TRIM_DATA
	static u8 m_u8trim_init = FALSE;
	int m_u32Ret = TRIM_DATA_ERROR;
	int i, byte_idx, bit_pos;
	int trim_valid = FALSE;

	prod_otp_init(&g_prod);

	if (m_u8trim_init == FALSE) {
		cpe_load_trimming();
		m_u8trim_init = TRUE;
	}

	/*Separate*/
	switch (entype) {
		case EN_CPE_TRIMDATA_TYPE_VDAC: {
			if (g_prod.ST_U8bit.VDAC_TRIM3_VALID) {
				CPE_TRIM_DBG("VDAC_TRIM3_VALID");
				m_u32Ret = g_strim.DATA.TRIM3_VDAC;
			} else if (g_prod.ST_U8bit.VDAC_TRIM2_VALID) {
				CPE_TRIM_DBG("VDAC_TRIM2_VALID");
				m_u32Ret = g_strim.DATA.TRIM2_VDAC;
			} else if (g_prod.ST_U8bit.VDAC_TRIM1_VALID) {
				CPE_TRIM_DBG("VDAC_TRIM1_VALID");
				m_u32Ret = g_strim.DATA.TRIM1_VDAC;
			} else {
				CPE_TRIM_DBG("VDAC_TRIM Zero");
				m_u32Ret = TRIM_DATA_ERROR;
			}
			break;
		}
		case EN_CPE_TRIMDATA_TYPE_HDMIMHL: {
			if (g_prod.ST_U8bit.HDMI_RX_TRIM3_VALID) {
				CPE_TRIM_DBG("HDMI_RX_TRIM3_VALID");
				m_u32Ret = (g_strim.DATA.TRIM3_HDMI_RX[1]<<8)|
						(g_strim.DATA.TRIM3_HDMI_RX[0]);
			} else if (g_prod.ST_U8bit.HDMI_RX_TRIM2_VALID) {
				CPE_TRIM_DBG("HDMI_RX_TRIM2_VALID");
				m_u32Ret = (g_strim.DATA.TRIM2_HDMI_RX[1]<<8)|
						(g_strim.DATA.TRIM2_HDMI_RX[0]);
			} else if (g_prod.ST_U8bit.HDMI_RX_TRIM1_VALID) {
				CPE_TRIM_DBG("HDMI_RX_TRIM1_VALID");
				m_u32Ret = (g_strim.DATA.TRIM1_HDMI_RX[1]<<8)|
						(g_strim.DATA.TRIM1_HDMI_RX[0]);
			} else {
				CPE_TRIM_DBG("HDMI_RX_TRIM Zero");
				m_u32Ret = TRIM_DATA_ERROR;
			}
			break;
		}
		case EN_CPE_TRIMDATA_TYPE_LVDS: {
			if (g_prod.ST_U8bit.LVDS_TX_TRIM3_VALID) {
				CPE_TRIM_DBG("LVDS_TX_TRIM3_VALID");
				m_u32Ret = g_strim.DATA.TRIM3_LVDS_TX;
			} else if (g_prod.ST_U8bit.LVDS_TX_TRIM2_VALID) {
				CPE_TRIM_DBG("LVDS_TX_TRIM2_VALID");
				m_u32Ret = g_strim.DATA.TRIM2_LVDS_TX;
			} else if (g_prod.ST_U8bit.LVDS_TX_TRIM1_VALID) {
				CPE_TRIM_DBG("LVDS_TX_TRIM1_VALID");
				m_u32Ret = g_strim.DATA.TRIM1_LVDS_TX;
			} else {
				CPE_TRIM_DBG("LVDS_TX_TRIM Zero");
				m_u32Ret = TRIM_DATA_ERROR;
			}
			break;
		}
		case EN_CPE_TRIMDATA_TYPE_USB01: {
			if (g_prod.ST_U8bit.USB_01_TRIM3_VALID) {
				CPE_TRIM_DBG("USB_01_TRIM3_VALID");
				m_u32Ret = g_strim.DATA.TRIM3_USB_01;
			} else if (g_prod.ST_U8bit.USB_01_TRIM2_VALID) {
				CPE_TRIM_DBG("USB_01_TRIM2_VALID");
				m_u32Ret = g_strim.DATA.TRIM2_USB_01;
			} else if (g_prod.ST_U8bit.USB_01_TRIM1_VALID) {
				CPE_TRIM_DBG("USB_01_TRIM1_VALID");
				m_u32Ret = g_strim.DATA.TRIM1_USB_01;
			} else {
				CPE_TRIM_DBG("EN_CPE_TRIMDATA_TYPE_USB01 Zero");
				m_u32Ret = TRIM_DATA_ERROR;
			}
			break;
		}
		case EN_CPE_TRIMDATA_TYPE_ETH_CURRENT: {
			if (g_prod.ST_U8bit.ETH_CURRENT_TRIM3_VALID) {
				CPE_TRIM_DBG("ETH_CURRENT_TRIM3_VALID");
				m_u32Ret = g_strim.DATA.TRIM3_ETH_CURRENT;
			} else if (g_prod.ST_U8bit.ETH_CURRENT_TRIM2_VALID) {
				CPE_TRIM_DBG("ETH_CURRENT_TRIM2_VALID");
				m_u32Ret = g_strim.DATA.TRIM2_ETH_CURRENT;
			} else if (g_prod.ST_U8bit.ETH_CURRENT_TRIM1_VALID) {
				CPE_TRIM_DBG("ETH_CURRENT_TRIM1_VALID");
				m_u32Ret = g_strim.DATA.TRIM1_ETH_CURRENT;
			} else {
				CPE_TRIM_DBG("ETHERNET_TRIM Zero");
				m_u32Ret = TRIM_DATA_ERROR;
			}
			break;
		}
		case EN_CPE_TRIMDATA_TYPE_ETH_RESISTANCE: {
			if (g_prod.ST_U8bit.ETH_RESISTANCE_TRIM3_VALID) {
				CPE_TRIM_DBG("ETH_RESISTANCE_TRIM3_VALID Zero");
				m_u32Ret = g_strim.DATA.TRIM3_ETH_RESISTANCE;
			} else if (g_prod.ST_U8bit.ETH_RESISTANCE_TRIM2_VALID) {
				CPE_TRIM_DBG("ETH_RESISTANCE_TRIM2_VALID Zero");
				m_u32Ret = g_strim.DATA.TRIM2_ETH_RESISTANCE;
			} else if (g_prod.ST_U8bit.ETH_RESISTANCE_TRIM1_VALID) {
				CPE_TRIM_DBG("ETH_RESISTANCE_TRIM1_VALID Zero");
				m_u32Ret = g_strim.DATA.TRIM1_ETH_RESISTANCE;
			} else {
				CPE_TRIM_DBG("EN_CPE_TRIMDATA_TYPE_RESISTANCE Zero");
				m_u32Ret = TRIM_DATA_ERROR;
			}
			break;
		}
		case EN_CPE_TRIMDATA_TYPE_USB23: {
			if (g_prod.ST_U8bit.USB_PORT23_TRIM3_VALID) {
				CPE_TRIM_DBG("USB_PORT23_TRIM3_VALID");
				m_u32Ret = g_strim.DATA.TRIM3_USB_PORT23;
			} else if (g_prod.ST_U8bit.USB_PORT23_TRIM2_VALID) {
				CPE_TRIM_DBG("USB_PORT23_TRIM2_VALID");
				m_u32Ret = g_strim.DATA.TRIM2_USB_PORT23;
			} else if (g_prod.ST_U8bit.USB_PORT23_TRIM1_VALID) {
				CPE_TRIM_DBG("USB_PORT23_TRIM1_VALID");
				m_u32Ret = g_strim.DATA.TRIM1_USB_PORT23;
			} else {
				CPE_TRIM_DBG("EN_CPE_TRIMDATA_TYPE_USB23 Zero");
				m_u32Ret = TRIM_DATA_ERROR;
			}
			break;

		}
		case EN_CPE_TRIMDATA_TYPE_ETH_RTER_RX:
		case EN_CPE_TRIMDATA_TYPE_ETH_RTER_TX:
		{
			if (g_prod.ST_U8bit.LVDS_TX_TRIM3_VALID) {
				CPE_TRIM_DBG("ETH_RTER 3 valid");
				m_u32Ret = g_strim.DATA.TRIM3_ETH_CURRENT;
			} else if (g_prod.ST_U8bit.LVDS_TX_TRIM2_VALID) {
				CPE_TRIM_DBG("ETH_RTER 2 valid");
				m_u32Ret = g_strim.DATA.TRIM2_ETH_CURRENT;
			} else if (g_prod.ST_U8bit.LVDS_TX_TRIM1_VALID) {
				CPE_TRIM_DBG("ETH_RTER 1 valid");
				m_u32Ret = g_strim.DATA.TRIM1_ETH_CURRENT;
			} else {
				CPE_TRIM_DBG("No ETH_RTER trim data");
				m_u32Ret = TRIM_DATA_ERROR;
			}
			if (m_u32Ret != TRIM_DATA_ERROR) {
				if (entype == EN_CPE_TRIMDATA_TYPE_ETH_RTER_RX) {
					m_u32Ret &= OTP_ETH_TRIMDATA_RTEX_RX_MSK;
				} else {
					m_u32Ret >>= OTP_ETH_TRIMDATA_RTEX_TX_POS;
					m_u32Ret &= OTP_ETH_TRIMDATA_RTEX_TX_MSK;
				}
			}
			break;
		}
		case EN_CPE_TRIMDATA_TYPE_ETH_TX_ROUT:
		{
			if (g_prod.ST_U8bit.ETH_CURRENT_TRIM3_VALID) {
				CPE_TRIM_DBG("ETH_TX_ROUT 3 valid");
				m_u32Ret = g_strim.DATA.TRIM3_ETH_RESISTANCE;
			} else if (g_prod.ST_U8bit.ETH_CURRENT_TRIM2_VALID) {
				CPE_TRIM_DBG("ETH_TX_ROUT 2 valid");
				m_u32Ret = g_strim.DATA.TRIM2_ETH_RESISTANCE;
			} else if (g_prod.ST_U8bit.ETH_CURRENT_TRIM1_VALID) {
				CPE_TRIM_DBG("ETH_TX_ROUT 1 valid");
				m_u32Ret = g_strim.DATA.TRIM1_ETH_RESISTANCE;
			} else {
				CPE_TRIM_DBG("No ETH_TX_ROUT trim data");
				m_u32Ret = TRIM_DATA_ERROR;
			}
			if (m_u32Ret != TRIM_DATA_ERROR) {
				m_u32Ret &= OTP_ETH_TRIMDATA_TX_ROUT_MSK;
			}
			break;
		}
		case EN_CPE_TRIMDATA_TYPE_ETH_TX_SWING:
		{
			if (g_prod.ST_U8bit.ETH_RESISTANCE_TRIM3_VALID) {
				CPE_TRIM_DBG("ETH_TX_SWING 3 valid");
				m_u32Ret = g_strim.DATA.TRIM3_ETH_RESISTANCE;
			} else if (g_prod.ST_U8bit.ETH_RESISTANCE_TRIM2_VALID) {
				CPE_TRIM_DBG("ETH_TX_SWING 2 valid");
				m_u32Ret = g_strim.DATA.TRIM2_ETH_RESISTANCE;
			} else if (g_prod.ST_U8bit.ETH_RESISTANCE_TRIM1_VALID) {
				CPE_TRIM_DBG("ETH_TX_SWING 1 valid");
				m_u32Ret = g_strim.DATA.TRIM1_ETH_RESISTANCE;
			} else {
				CPE_TRIM_DBG("No ETH_TX_SWING trim data");
				m_u32Ret = TRIM_DATA_ERROR;
			}
			if (m_u32Ret != TRIM_DATA_ERROR) {
				m_u32Ret >>= OTP_ETH_TRIMDATA_TX_SWING_POS;
				m_u32Ret &= OTP_ETH_TRIMDATA_TX_SWING_MSK;
			}
			break;
		}
		case EN_CPE_TRIMDATA_TYPE_USB3_BIAS_ICDR_SEL:
		{
			for (i = EN_CPE_TRIMDATA_GROUP3; i >= EN_CPE_TRIMDATA_GROUP1; i--) {
				bit_pos = i + EN_CPE_TRIMVALID_TYPE_USB3_BIAS_ICDR_TRIM1_VALID_BIT_POS_BASE;
				byte_idx = bit_pos / 8;
				bit_pos = bit_pos % 8;
				if (g_prod_opt2[byte_idx] & (1 << bit_pos)) {
					// get valid trim data
					m_u32Ret = g_trim_data_region2[i][EN_CPE_TRIMDATA_TYPE_REGION2_USB3_BIAS_ICDR_SEL];
					trim_valid = TRUE;
					CPE_TRIM_DBG("USB3_BIAS_ICDR_SEL %d valid", i+1);
					break;
				}
			}
			if (trim_valid == FALSE) {
				m_u32Ret = TRIM_DATA_ERROR;
				CPE_TRIM_DBG("NO USB3_BIAS_ICDR_SEL valid data");
			}
			break;
		}
		default: {
			CPE_TRIM_DBG("EN_CPE_TRIMDATA_TYPE_MAX");
			break;
		}
	}
	CPE_TRIM_DBG(" TrimV = 0x%x %d\n", m_u32Ret, m_u32Ret);
	return m_u32Ret;

}
EXPORT_SYMBOL(ntcpe_read_trimdata);

u8 ntcpe_get_chip_type(void)
{
	static u8 m_u8init = FALSE;
	static u8 m_u8chip_type = FALSE;
	u8 m_u8chiptmp[2]  = {0};

	if (m_u8init == FALSE) {
		NTCPE_Read_OTP(OTP_CHIP_ID_OFFSET, 2, &m_u8chiptmp);
		if (m_u8chiptmp[0] == 0xFF)
			m_u8chip_type = m_u8chiptmp[1];
		else
			m_u8chip_type = m_u8chiptmp[0];
		m_u8init = TRUE;
	}
	return m_u8chip_type;
}
EXPORT_SYMBOL(ntcpe_get_chip_type);

#if 1    
/**
 * @fn int ntcpe_get_Offset_FromDTS(char *pc8Node, char *pc8Name, ST_OTP_OFFSET *stOTPItems)
 *
 * @brief Get the offset/length/mask value by the given OTP item name
 *
 * @param[in] *pc8Node	    Node
 * @param[in] *pc8Name	    OTP item
 * @param[in] *stOTPItems	variable to store offset/length/mask
 *
 * @retval EN_OTP_COMPARE_OK ( Successfully )
 * @retval EN_OTP_COMPARE_ERROR ( Fail )
 */
int ntcpe_get_Offset_FromDTS(char *pc8Node, char *pc8Name, ST_OTP_OFFSET *stOTPItems)
{
		
		struct device_node *node;		
		struct device_node *child_node ;
		int    ret = EN_OTP_COMPARE_ERROR,  ret1 = 0;
				
		//printk("%s:\n", __func__);	   				
		node = of_find_node_by_name(NULL, "OTP_TBL");	
		
		if (node) {			
			
			for_each_child_of_node(node, child_node)	
				if (!strcmp(pc8Node, child_node->name)) {                                     
					ret1 = of_property_read_u32_index(child_node, pc8Name,
									0, &(stOTPItems->u32Offset) );
					ret1 |= of_property_read_u32_index(child_node, pc8Name,
									1, &(stOTPItems->u32Len));
					ret1 |= of_property_read_u32_index(child_node, pc8Name,
									2, &(stOTPItems->u32Mask));					
					CPE_TRIM_DBG("%x[CPE][%s][%s]: offset=%x, len=%x, mask=%x\n", ret1, pc8Node, pc8Name, (stOTPItems->u32Offset), (stOTPItems->u32Len), (stOTPItems->u32Mask));
					
                    if(ret1==0 && ((stOTPItems->u32Offset)<4096) )
                    {						
					   ret = EN_OTP_COMPARE_OK;
                    }
					else
					{
					   pr_err("[CPE_ERR]%s node : no %s item-(ret1=%x)\n", pc8Node, pc8Name, ret1);
					}
					break;   
				}
		}
		else {
			pr_err("[CPE_ERR]can not find OTP_TBL node###\n");
		}

        if(ret==EN_OTP_COMPARE_ERROR)
        {
			pr_err("[CPE_ERR]find OTP node error###\n");        
        }
			
		return ret;
}
EXPORT_SYMBOL(ntcpe_get_Offset_FromDTS);
#endif


#if 1
int ntcpe_get_OTPData( char *pc8Node, char *pc8Name, void *pbuf )
{

	ST_OTP_OFFSET   stOTPItems;	
	u32   u32Ret = EN_OTP_COMPARE_ERROR;

	u32Ret = ntcpe_get_Offset_FromDTS( pc8Node, pc8Name, &stOTPItems );	
    if(u32Ret == EN_OTP_COMPARE_OK)
    {		
        NTCPE_Read_OTP(stOTPItems.u32Offset, stOTPItems.u32Len, pbuf);        			
    }

	CPE_TRIM_DBG("###%x[%s][%s][%s]: %x-%x-%x-%x\n",  u32Ret, __func__, pc8Node, pc8Name, stOTPItems.u32Offset, stOTPItems.u32Len, stOTPItems.u32Mask, (u32)pbuf ); 	

	return u32Ret;
}

bool ntcpe_get_OTPValid( char *pc8Node, char *pc8Name )
{

	u8    u8Data=0, u8Val = FALSE;
	u32   u32Ret;	
	ST_OTP_OFFSET   stOTPItems;

	u32Ret = ntcpe_get_Offset_FromDTS( pc8Node, pc8Name, &stOTPItems );
    if(u32Ret == EN_OTP_COMPARE_OK)
    {
		u8Data = NTCPE_GetU8FuseBuf(stOTPItems.u32Offset);
		if( ( u8Data & stOTPItems.u32Mask ) == stOTPItems.u32Mask )
		{    
		     u8Val = TRUE;
	    }		
    }

	CPE_TRIM_DBG("###%x[%s][%s][%s]: %x-%x-%x-%x\n",  u8Val, __func__, pc8Node, pc8Name, stOTPItems.u32Offset, stOTPItems.u32Len, stOTPItems.u32Mask, u8Data ); 	

	return u8Val;

}
#endif

#if 0
// function owned by user
u32 ntcpe_get_USBTrim(EN_OTP_USB_TRIM enType)
{	

	u32  u32TrimData = 0, u32Idx, u32Ret = EN_OTP_COMPARE_ERROR;
	char* ac8OTPTrimValid[3]={0};
	char* ac8OTPTrim[3]={0};

	switch (enType) 
	{
		case EN_OTP_USB01_TRIM: 
		{
			ac8OTPTrimValid[0] = "USB_01_TRIM1_VALID";						
			ac8OTPTrimValid[1] = "USB_01_TRIM2_VALID";
			ac8OTPTrimValid[2] = "USB_01_TRIM3_VALID";						
			ac8OTPTrim[0] = "TRIM1_USB_01";
			ac8OTPTrim[1] = "TRIM2_USB_01";
			ac8OTPTrim[2] = "TRIM3_USB_01";
			break;
		}	
		case EN_OTP_USB34_TRIM: 
		{
			ac8OTPTrimValid[0] = "USB_34_TRIM1_VALID";						
			ac8OTPTrimValid[1] = "USB_34_TRIM2_VALID";
			ac8OTPTrimValid[2] = "USB_34_TRIM3_VALID";						
			ac8OTPTrim[0] = "TRIM1_USB_34";
			ac8OTPTrim[1] = "TRIM2_USB_34";
			ac8OTPTrim[2] = "TRIM3_USB_34";
			break;
		}	
		case EN_OTP_USB3_BIASICDR: 
		{
			ac8OTPTrimValid[0] = "USB3_BIAS_ICDR_SEL_TRIM1_VALID";						
			ac8OTPTrimValid[1] = "USB3_BIAS_ICDR_SEL_TRIM2_VALID";
			ac8OTPTrimValid[2] = "USB3_BIAS_ICDR_SEL_TRIM3_VALID";						
			ac8OTPTrim[0] = "TRIM1_USB3_BIAS_ICDR_SEL";
			ac8OTPTrim[1] = "TRIM2_USB3_BIAS_ICDR_SEL";
			ac8OTPTrim[2] = "TRIM3_USB3_BIAS_ICDR_SEL";			
			break;
		}		
		default: 
		{
			break;
		}

	}

    //for(u32Idx=EN_CPE_TRIMDATA_GROUP3; u32Idx>0; u32Idx--)
	for (u32Idx = EN_CPE_TRIMDATA_GROUP_NUM; u32Idx > EN_CPE_TRIMDATA_GROUP1; u32Idx--)		
    {  
    
		if( ntcpe_get_OTPValid("USB", ac8OTPTrimValid[(u32Idx-1)]) )
		{		    
			u32Ret = ntcpe_get_OTPData( "USB", ac8OTPTrim[(u32Idx-1)], &u32TrimData); 	
			break;
		}
		
	    CPE_TRIM_DBG("###%x[%s][%s][%s]: %x-%x\n",  u32Ret, __func__, ac8OTPTrimValid[(u32Idx-1)], ac8OTPTrim[(u32Idx-1)], u32TrimData, u32Idx ); 			
    }
	
	if(u32Ret!=EN_OTP_COMPARE_OK)
	{
	   u32TrimData = 0;
	}
					
    return u32TrimData;
}
#endif 


#if 0
u32 ntcpe_get_USBBiasTrim(void)
{	

	u32  u32TrimData = 0;
	u32  u32Ret = EN_OTP_COMPARE_ERROR;
						
	if( ntcpe_get_OTPValid("USB", "USB3_BIAS_ICDR_SEL_TRIM3_VALID") )
	{
	    u32Ret = ntcpe_get_OTPData( "USB", "TRIM3_USB3_BIAS_ICDR_SEL", &u32TrimData);	    
    }
	else if( ntcpe_get_OTPValid("USB", "USB3_BIAS_ICDR_SEL_TRIM2_VALID" ) )
	{
	    u32Ret = ntcpe_get_OTPData( "USB", "TRIM2_USB3_BIAS_ICDR_SEL", &u32TrimData);
	}
	else if( ntcpe_get_OTPValid("USB", "USB3_BIAS_ICDR_SEL_TRIM1_VALID") )
	{
	    u32Ret = ntcpe_get_OTPData( "USB", "TRIM1_USB3_BIAS_ICDR_SEL", &u32TrimData);
	}

	CPE_TRIM_DBG("###%x[%s][USB][USB3_BIAS]: %x\n",  u32Ret, __func__, u32TrimData );			

	if(u32Ret!=EN_OTP_COMPARE_OK)
	{
	   u32TrimData = 0;
	}
					
    return u32TrimData;
}
#endif

