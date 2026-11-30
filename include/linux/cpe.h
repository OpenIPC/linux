/**\file
 *  To distinguish different manufacture
 * \internal
 * ----------------------------REVISION HISTORY-----------------------------
 * NVT			2016/0205       SamKuo
 */


#ifndef _CPE_H_
#define _CPE_H_
/**
 * @fn int NTCPE_Send_Crypto(uint32_t bank, uint32_t offset, uint32_t xor_val)
 *
 * @brief Get key from specified offset in OTP, xor with specified xor_val and then send the result to specified bank of crypto
 *
 * @param[in] bank		Select bank of crypto engine
 * @param[in] offset	Offset of crypto key in OTP
 * @param[in] xor_val	XOR value
 *
 * @retval zero Successfully
 * @retval Negative_number Fail 
 *
 */
int NTCPE_Send_Crypto(uint32_t bank, uint32_t offset, uint32_t xor_val);

/**
 * @fn int NTCPE_Send_HDCP14(void)
 *
 * @brief Send HDCP 1.4 key to HDCP 1.4 SRAM
 *
 * @retval zero Successfully
 * @retval Negative_number Fail 
 *
 */
int NTCPE_Send_HDCP14(void);

/**
 * @fn int NTCPE_Send_HDCP22(void)
 *
 * @brief Send HDCP 2.2 key to HDCP 2.2 SRAM
 *
 * @retval zero Successfully
 * @retval Negative_number Fail 
 *
 */
int NTCPE_Send_HDCP22(void);

/**
 * @fn int NTCPE_Read_OTP(uint32_t offset, uint32_t num, void* otp_val)
 *
 *
 * @brief Get specified number of byte from specified offset in OTP
 *
 * @param[in] offset	Offset key in OTP
 * @param[in] num		Number of bytes to read
 * @param[in] otp_val	Pointer to the destination array where the content is to be copied	
 *
 * @retval zero Successfully
 * @retval Negative_number Fail 
 *
 */
int NTCPE_Read_OTP(uint32_t offset, uint32_t num, void* otp_val);

/**
 * @fn u8 NTCPE_GetU8FuseBuf(u32 m_u32Addr)
 *
 *
 * @brief Get one byte from specified offset in OTP
 *
 * @param[in] m_u32Addr  Offset in OTP
 *
 * @retval the read value from OTP
 *
 */
u8 NTCPE_GetU8FuseBuf(u32 m_u32Addr);

#endif
