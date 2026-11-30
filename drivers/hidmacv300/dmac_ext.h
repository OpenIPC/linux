#ifndef __DMAC_EXT_H__
#define __DMAC_EXT_H__

/*the defination for the peripheral*/
#define UUID_HI_DMAC_V_1_0_0_0 "hi-dmac-1.0.0.0"

#define DMAC_UART_RX_REQ	12
#define DMAC_UART_TX_REQ	13
#define DMAC_SSP_RX_REQ		14
#define DMAC_SSP_TX_REQ		15

struct dmac_user_para {
	unsigned int src;
	unsigned int dst;
	unsigned int size;
	unsigned int num;
};

extern int dma_driver_init(void);
extern int dmac_m2m_transfer(unsigned int *psource, unsigned int *pdest,
		unsigned int  uwtransfersize);
extern int dmac_register_isr(unsigned int channel, void *pisr);
extern int dmac_channel_free(unsigned int channel);
extern int dmac_channelstart(unsigned int u32channel);
extern int  dmac_channel_allocate(void *pisr);
extern int dmac_start_m2m(unsigned int channel, unsigned int psource,
			unsigned int pdest, unsigned int uwnumtransfers);
extern int dmac_wait(unsigned int channel);

#endif

