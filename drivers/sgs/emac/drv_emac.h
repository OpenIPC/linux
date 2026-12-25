/*
 * drv_emac.h- Sgs
 *
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
 *
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License version 2 for more details.
 *
 */
#ifndef __DRV_EMAC_H_
#define __DRV_EMAC_H_

#define EMAC_DBG(fmt, args...)                          \
    {                                                   \
        printk(KERN_DEBUG "SGS_EMAC_DBG " fmt, ##args); \
    }
#define EMAC_ERR(fmt, args...)                        \
    {                                                 \
        printk(KERN_ERR "SGS_EMAC_ERR " fmt, ##args); \
    }
#define EMAC_INFO(fmt, args...)                         \
    {                                                   \
        printk(KERN_INFO "SGS_EMAC_INFO:" fmt, ##args); \
    }

#define MINOR_EMAC_NUM 1
#define MAJOR_EMAC_NUM 241

#define INT_PHY_MDIX_PATCH    0
#define INT_PHY_MDIX_TIMER_MS 3000

/////////////////////////////////
// to be refined
/////////////////////////////////

#define EMAC_SG           1
#define EMAC_SG_BUF_CACHE 1

#define EMAC_GSO 1

// #define DYNAMIC_INT_TX_TH       64
#define DYNAMIC_INT_TX          1
#define DYNAMIC_INT_TX_TIMER    0
#define DYNAMIC_INT_TX_TIMER_HR 0

#if RX_DELAY_INT_DEBUG
#define DYNAMIC_INT_RX      0
#define REDUCE_CPU_FOR_RBNA 0
#define SGS_EMAC_NAPI       0
#else
#define DYNAMIC_INT_RX      1
#define REDUCE_CPU_FOR_RBNA 1
#define SGS_EMAC_NAPI       1
#endif

#define EMAC_FLOW_CONTROL_RX      1
#define EMAC_FLOW_CONTROL_RX_TEST 0

#define EMAC_FLOW_CONTROL_TX           1
#define EMAC_FLOW_CONTROL_TX_TEST      0
#define EMAC_FLOW_CONTROL_TX_TEST_TIME 0x200

#define EMAC_LOOPBACK_DEBUG 0

//-------------------------------------------------------------------------------------------------
//  Define Enable or Compiler Switches
//-------------------------------------------------------------------------------------------------
#define EMAC_MTU (1524)

//--------------------------------------------------------------------------------------------------
//  Constant definition
//--------------------------------------------------------------------------------------------------
// #define DRV_EMAC_MAX_DEV                        0x1

//--------------------------------------------------------------------------------------------------
//  Global variable
//--------------------------------------------------------------------------------------------------
/*
phys_addr_t     RAM_VA_BASE;                      //= 0x00000000;     // After init, RAM_ADDR_BASE = EMAC_ABSO_MEM_BASE
phys_addr_t     RAM_PA_BASE;
phys_addr_t     RAM_VA_PA_OFFSET;
phys_addr_t     RBQP_BASE;                          //= RX_BUFFER_SIZE;//0x00004000;     // IMPORTANT: lowest 13 bits as
zero.
*/

#define ETHERNET_TEST_NO_LINK          0x00000000UL
#define ETHERNET_TEST_AUTO_NEGOTIATION 0x00000001UL
#define ETHERNET_TEST_LINK_SUCCESS     0x00000002UL
#define ETHERNET_TEST_RESET_STATE      0x00000003UL
#define ETHERNET_TEST_SPEED_100M       0x00000004UL
#define ETHERNET_TEST_DUPLEX_FULL      0x00000008UL
#define ETHERNET_TEST_INIT_FAIL        0x00000010UL

//-------------------------------------------------------------------------------------------------
//  Data structure
//-------------------------------------------------------------------------------------------------
struct rbf_t
{
    u32 addr;
    u32 size;
} __attribute__((packed));

#define EP_FLAG_OPEND      0X00000001UL
#define EP_FLAG_SUSPENDING 0X00000002UL

typedef struct
{
    // u8 used;
    struct sk_buff *skb;      /* holds skb until xmit interrupt completes */
    dma_addr_t      skb_phys; /* phys addr from pci_map_single */
    int             skb_len;
} skb_info;

typedef struct skb_queue_t
{
    skb_info *skb_info_arr;
    int       read;
    int       write;
    int       rw;
    int       size[2];
} skb_queue;

typedef struct
{
    // int off_va_pa;
    // skb_queue skb_queue_rx;
    struct rbf_t *   desc;
    dma_addr_t       desc_phys;
    struct sk_buff **skb_arr;
#if EXT_PHY_PATCH
    dma_addr_t skb_phys;
#endif
    int num_desc;
    int size_desc_queue;
    int idx;
} rx_desc_queue_t;

struct emac_handle
{
    struct net_device_stats stats;

    /* PHY */
    // unsigned long phy_type;             /* type of PHY (PHY_ID) */

    spinlock_t mutexNetIf;
    spinlock_t mutexTXQ;
    spinlock_t mutexPhy;

    /* Transmit */
    skb_queue skb_queue_tx;

    unsigned int irqcnt;
    unsigned int tx_irqcnt;

    /* Receive */
    // spinlock_t mutexRXD;
    rx_desc_queue_t rx_desc_queue;
#if EXT_PHY_PATCH
    char *pu8RXBuf;
#endif

    /* Suspend and resume */
    unsigned long ep_flag;

    struct net_device *netdev;

    struct device *sgs_class_emac_device;
#if SGS_EMAC_NAPI
    struct napi_struct napi;
#else
    spinlock_t mutexRXInt;
#endif
    MSYS_DMEM_INFO mem_info;

    u32 txd_num;
    u32 txq_num_sw;

    // mdix workqueue
    struct delayed_work mdix_work;
    // rx descramble status read
    struct delayed_work rx_descramble_status_work;

    // led gpio
    int led_orange;
    int led_green;
    int led_count;
    int led_flick_speed;
    int led_invert;
    int led_reverse;

    // 0:Not support select 1:MII 2:RMII
    int bus_mode;

    // mac address
    u8 sa[4][6];

    // BasicConfigEMAC ThisBCE;
    // UtilityVarsEMAC ThisUVE;

    //
    unsigned int irq_emac;
    unsigned int irq_lan;

    //
    unsigned long emacRIU;
    unsigned long emacX32;
    unsigned long phyRIU;

    //
    unsigned long pad_reg;
    unsigned long pad_msk;
    unsigned long pad_val;

    u32 phy_mode;

    // led
    unsigned long pad_led_reg;
    unsigned long pad_led_msk;
    unsigned long pad_led_val;

    // hal handle
    void *hal;

    ////////////////
    u32 gu32CheckLinkTime;
    u32 gu32CheckLinkTimeDis;
    u32 gu32intrEnable;
    u32 irq_count[16];

    u64               skb_tx_send;
    u64               skb_tx_free;
    u64               data_done;
    struct timespec64 data_time_last;
    spinlock_t        emac_data_done_lock;

    u32 txPkt;
    u32 txInt;
    u32 txIntDly;
    u32 txIntTo;
    u32 rxIntDly;
    u32 rxPkt;

    u32 phy_status_register;

    u32           initstate;
    u32           contiROVR;
    unsigned long oldTime;
    unsigned long PreLinkStatus;

    //
    const char *name;
    u8          bInit;
    u8          bEthCfg;

    u8 u8Minor;

#if KERNEL_PHY
    /// phy separation
    struct mii_bus *mii_bus;
    struct device * dev; // don't know its useness
#endif

#if EMAC_FLOW_CONTROL_TX
    // TX pause packet (TX flow control)
    spinlock_t        mutexFlowTX;
    struct timer_list timerFlowTX;
    // int                 isPauseTX;
#endif

#if EMAC_FLOW_CONTROL_RX
    // RX pause packet (TX flow control)
    u8 *pu8PausePkt;
    u8  u8PausePktSize;
    u8  isPausePkt;
#endif

#if REDUCE_CPU_FOR_RBNA
    spinlock_t        mutexIntRX;
    struct timer_list timerIntRX;
#endif

#if DYNAMIC_INT_RX
    struct timespec64 rx_stats_time;
    u32               rx_stats_packet;
    u8                rx_stats_enable;
#endif

#if DYNAMIC_INT_TX_TIMER
#if DYNAMIC_INT_TX_TIMER_HR
    struct hrtimer timerTxWdt;
#else
    struct timer_list timerTxWdt;
#endif
    int timerTxWdtPeriod;
#endif

#if EMAC_SG
    // char*               pTxBuf;
    // int                 TxBufIdx;
    int maxSG;
#endif // #if EMAC_SG
#ifdef CONFIG_CAM_CLK
    void **pvclk;
    int    EmacParentCnt;
#endif
    bool bEmacClkOn;
#ifdef CONFIG_SGS_EMAC_UT_AT
    void (*p_at_rx)(struct sk_buff *skb);
#endif

#ifdef EMAC_NUM
    u32 id;
#endif

    u32  cpu_affinity;
    bool resume_flag;
    bool reset_reverse;

#ifdef NETWORK_STORM_PROTECT
    u8  bcsp_enable;
    u8  mcsp_enable;
    u8  ucsp_enable;
    u8  bcsp_level;
    u8  mcsp_level;
    u8  ucsp_level;
    u32 bcsp_consume;
    u32 mcsp_consume;
    u32 ucsp_consume;
#endif

#ifdef RX_CHECKSUM
    u8 rx_hw_checksum;
#endif
    u8 max_speed;

#if EPHY_DTS_TURNDRV
    u32 ephy_drving[2];    /*the frist parameter: 0 indicates not work
                                                  1 indicates that increas driving
                                                  2 indiactes that reduce dring
                            the second parameter: indicates the dring adjust of the relative gear,not more than 32 */
    u32 ephy_rise_time[4]; /*the frist parameter: 0 Adjust the rise time unenabled
                                                  1 Adjust the rise time enabled
                            the second parameter: delay_time [0-7]
                            the third  parameter: duty_cycle [0-3]
                            the fourth parameter: phase      [0-3]*/
    u32 ephy_fall_time[4]; /*the frist parameter: 0 Adjust the fall time unenabled
                                                  1 Adjust the fall time enabled
                            the second parameter: delay_time [0-7]
                            the third  parameter: duty_cycle [0-3]
                            the fourth parameter: phase      [0-3]*/
#endif                     /*end #if EPHY_DTS_TURNDRV */
};

#ifdef CONFIG_SGS_EMAC_UT_AT
extern struct emac_handle *ghemac;
extern u64                 rx_packet_cnt;
extern unsigned int        max_rx_packet_count;
extern unsigned int        max_tx_packet_count;
extern u8                  _ethtool_tx_pause;
extern u8                  _ethtool_rx_pause;

#if TX_DELAY_INT
extern int tx_delay_debug;
extern int tx_delay_num;
extern int tx_delay_timeout;
extern int tx_delay_timeout_enable;
extern int tx_delay_enable;
#endif
#if RX_DELAY_INT_DEBUG
extern int rx_delay_debug;
extern int rx_delay_num;
extern int rx_delay_cyc;
#endif
#if EMAC_LOCAL_TEST
extern unsigned keep_link_up;
#endif
#endif

#endif
// -----------------------------------------------------------------------------
// Linux EMAC.h End
// -----------------------------------------------------------------------------
