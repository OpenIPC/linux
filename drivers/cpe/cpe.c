#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/delay.h>
#include <linux/timer.h>
#include <linux/clk.h>
#include <linux/cpe.h>
#include <linux/io.h>
#include <linux/semaphore.h>
#include <asm/uaccess.h>
//#include <linux/cpe_trim.h>       // for test

static int ioremap_write(u32 address, u32 value)
{
	u32 *remap_address;

	remap_address = ioremap(address, 0x4);
	if (remap_address == NULL)
		return -1;

	writel(value, remap_address);
	iounmap(remap_address);

	return 0;
}
static int ioremap_read(u32 address)
{
	u32 *remap_address = NULL;
	u32 value = 0;

	remap_address = ioremap(address, 0x4);

	if (remap_address == NULL)
		return -1;

	value = readl(remap_address);
	iounmap(remap_address);
	return value;
}

#define u32_IPC_BUF_Addr	0xFD058020
#define u32_IPC_CMD_Offset  0xFD058018
//#define u32_IPC_BUF_Addr	0xFC1B7014
//#define u32_IPC_CMD_Offset  0xFC1B7008
#ifdef CONFIG_NVT_CPE_DRV_NO_RETRY
#define CPE_TIME_OUT		1
#else
#define CPE_TIME_OUT		5000
#endif
#define CPE_LOG printk
#define C_OK        (0)
#define C_NOT_OK    (-1)
#define	COPY_MASTER_TO_CRYPT      0x01
#define	COPY_HDCPKEY_TO_HDCP	  0x07
#define READ_OTP    0x36
#define DUMMY       0
static DEFINE_SEMAPHORE(ipc_sem);
static int __init init_otp(void)
{
	CPE_LOG("[KER_IPC] OTP init\n");
	return 0;
}
module_init(init_otp);

int NTCPE_IPC_Command(const uint32_t cmdid,const uint32_t cmdoffset,const uint32_t cmdlength,const uint32_t cmdto, void *pdata)
{
	u32 m_u32cnt = 0;
	u32 m_cmdid = cmdid&0x3F;
	u32 m_cmdoffset = (cmdoffset&0x7F)<<17|((cmdoffset&0x180)>>7)<<6|
					((cmdoffset&0x600)>>9)<<8|((cmdoffset&0x800)>>11)<<16;
	u32 m_cmdto = (cmdto&0x3F)<<10;
	u32 m_cmdlength = (cmdlength&0xFF)<<24;
	u32 m_command = m_cmdid|m_cmdoffset|m_cmdto|m_cmdlength;
	u32 m_u32tmp[4] = {0};
	int timeout;

	//CPE_LOG("[KER_IPC] cmd %x,cmdoff %x, cmdlen %x, cmdto %x \n",cmdid,cmdoffset,cmdlength,cmdto);
	down(&ipc_sem);

	timeout = 0;
	ioremap_write(u32_IPC_CMD_Offset, m_command);

	while ((((ioremap_read(u32_IPC_CMD_Offset))&0xFF) != 0)) {
		if (m_u32cnt < CPE_TIME_OUT) {
			m_u32cnt++;
			udelay(1000);
		} else {
			CPE_LOG("[CPE_ERR] m_u8cnt = %d\n", m_u32cnt);
			timeout = 1;
			break;
		}

	}

	if ((cmdid == READ_OTP)&&(timeout==0)) {
		for (m_u32cnt = 0; m_u32cnt < 4; m_u32cnt++) {
			m_u32tmp[m_u32cnt] =
			ioremap_read(u32_IPC_BUF_Addr + (m_u32cnt*4));
		}
		memcpy(pdata, m_u32tmp, cmdlength);
	}

	up(&ipc_sem);

	if (timeout == 0)
		return C_OK;

	return C_NOT_OK;
}
EXPORT_SYMBOL(NTCPE_IPC_Command);

int NTCPE_Send_Crypto(uint32_t bank, uint32_t offset, uint32_t xor_val) 
{
    return NTCPE_IPC_Command(COPY_MASTER_TO_CRYPT,offset,xor_val&0xF,DUMMY,NULL);
}
EXPORT_SYMBOL(NTCPE_Send_Crypto);

int NTCPE_Send_HDCP14(void)
{
    return NTCPE_IPC_Command(COPY_HDCPKEY_TO_HDCP,DUMMY,DUMMY,DUMMY,NULL);
}
EXPORT_SYMBOL(NTCPE_Send_HDCP14);

int NTCPE_Send_HDCP22(void)
{
    return NTCPE_IPC_Command(COPY_HDCPKEY_TO_HDCP,DUMMY,DUMMY,1,NULL);
}
EXPORT_SYMBOL(NTCPE_Send_HDCP22);

int NTCPE_Read_OTP(uint32_t offset, uint32_t num, void* otp_val)
{
    #define MAX_READ_OTP_BYTES 16
	if((num>4096)||(num == 0)||(offset>4095)||(offset+num)>4096) {
	    return C_NOT_OK;
	}
    while(1) {
        if(num<=MAX_READ_OTP_BYTES) {
            return NTCPE_IPC_Command(READ_OTP, offset, num, DUMMY, otp_val);
        }
        else {
            if(NTCPE_IPC_Command(READ_OTP, offset, MAX_READ_OTP_BYTES, DUMMY, otp_val) == C_NOT_OK ) {
                return C_NOT_OK;
            }
        }
        otp_val+=MAX_READ_OTP_BYTES;
        num-=MAX_READ_OTP_BYTES;
        offset+=MAX_READ_OTP_BYTES;
    }
	return C_NOT_OK;
}
EXPORT_SYMBOL(NTCPE_Read_OTP);

u8 NTCPE_GetU8FuseBuf(u32 m_u32Addr)
{
    u32 m_u32tmp = 0;
    NTCPE_Read_OTP(m_u32Addr,4,&m_u32tmp);
    return (u8)(m_u32tmp&0xFF);
}
EXPORT_SYMBOL(NTCPE_GetU8FuseBuf);


