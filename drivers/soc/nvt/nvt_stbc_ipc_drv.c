/*
 *  Author: Rich Lee	
 *  Created: Aug 22, 2018
 *  Copyright:	Novatek Inc.
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/sysctl.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/of_device.h>
#include <linux/of_irq.h>
#include <linux/atomic.h>
#include <linux/circ_buf.h>
#include <linux/wait.h>
#include <linux/sched.h>
#include <linux/rtc.h>
#include <nvt_stbc_regs.h>
#include <nvt_stbc_ipc_drv.h>


#define WAIT_STBC_TIMEOUT   1000
#define ACK_CMD_REPLY_ACK   (0xF1)
#define ACK_CMD_REPLY_NACK  (0xF2)

#define NVT_MC_HANDLER_RINGBUF_SIZE 16
//#define ACCESS_ONCE(x) (*(volatile typeof(x) *)&(x))
//#define CIRC_CNT(head,tail,size) (((head) - (tail)) & ((size)-1))
//#define CIRC_SPACE(head,tail,size) CIRC_CNT((tail),((head)+1),(size))

#ifdef CONFIG_NVT_PRINTK
#include <linux/nvt_printk.h>
static struct platform_device *pdev_stbc_ipc;
#define STBCIPC_ERR(...)       nvt_err(&pdev_stbc_ipc->dev, __VA_ARGS__)
#define STBCIPC_WRN(...)       nvt_warn(&pdev_stbc_ipc->dev, __VA_ARGS__)
#define STBCIPC_NTC(...)       nvt_notice(&pdev_stbc_ipc->dev, __VA_ARGS__)
#define STBCIPC_INFO(...)      nvt_info(&pdev_stbc_ipc->dev, __VA_ARGS__)
#define STBCIPC_DBG(...)       nvt_dbg(&pdev_stbc_ipc->dev, __VA_ARGS__)

#define STBCIPC_NTC_PROBE(...) \
			nvt_notice_probe(&pdev_stbc_ipc->dev, __VA_ARGS__)
#define STBCIPC_NTC_FREE(...) \
			nvt_notice_free(&pdev_stbc_ipc->dev, __VA_ARGS__)
#define STBCIPC_INFO_PROBE(...) \
			nvt_info_probe(&pdev_stbc_ipc->dev, __VA_ARGS__)
#define STBCIPC_INFO_FREE(...) \
			nvt_info_free(&pdev_stbc_ipc->dev, __VA_ARGS__)
#define STBCIPC_DBG_PROFILE(...) \
			nvt_dbg_profile(&pdev_stbc_ipc->dev, __VA_ARGS__)

#else
#define STBCIPC_ERR(...)   pr_err("[stbcipc]"__VA_ARGS__)
#define STBCIPC_WRN(...)   pr_warn("[stbcipc]"__VA_ARGS__)
#define STBCIPC_NTC(...)   pr_notice("[stbcipc]"__VA_ARGS__)
#define STBCIPC_INFO(...)  pr_info("[stbcipc]"__VA_ARGS__)
#define STBCIPC_DBG(...)   pr_debug("[stbcipc]"__VA_ARGS__)

#define STBCIPC_NTC_PROBE(...)		pr_notice("[stbcipc]"__VA_ARGS__)
#define STBCIPC_NTC_FREE(...)		pr_notice("[stbcipc]"__VA_ARGS__)
#define STBCIPC_INFO_PROBE(...)		pr_info("[stbcipc]"__VA_ARGS__)
#define STBCIPC_INFO_FREE(...)		pr_info("[stbcipc]"__VA_ARGS__)
#define STBCIPC_DBG_PROFILE(...)	pr_notice("[stbcipc]"__VA_ARGS__)
#endif

static int _nvt_stbc_drv_STBC_HW_Init(void);
extern int nvt_stbc_stay_in_sram(void);
extern void nvt_stbc_exit_idle(void);

struct nvt_mc_ringbuf_t {
	spinlock_t rx_lock;
	struct mutex tx_mutex;
	unsigned long head;
	unsigned long tail;
	//unsigned long __pading[1];
	//unsigned long long elapsed_max_time_ns; /*time from enqueue to dequeue*/
	//unsigned long long __padding2;

	wait_queue_head_t stKerStbcWait;
	struct {
		//unsigned long long enqueue_ns;
		//unsigned long long dequeue_ns;
		u32 buf[1];
	} data[NVT_MC_HANDLER_RINGBUF_SIZE];
};

struct nvt_mc_ringbuf_t ibuff;
static struct nvt_stbc_hwplat stbc_hwplat;

static void nvt_soc_stbc_clear_intr(void)
{
	writel((readl(stbc_hwplat.stbc_int_stat) |
	STBC_IPC_INT_STATUS), stbc_hwplat.stbc_int_stat);
}

static void nvt_soc_stbc_unlock_reg(void)
{
	if (!(readl(stbc_hwplat.stbc_keypass) & STBC_KEY_PASS_EN)) {
		writel(STBC_PATT_START, stbc_hwplat.stbc_pattern);
		writel(STBC_PATT_END, stbc_hwplat.stbc_pattern);
		writel(STBC_KEY_PASS_EN, stbc_hwplat.stbc_keypass);
	}
}

static const struct of_device_id nvt_stbc_ipc_of_match[] = {
	{ .compatible = "nvt,nvt-stbc-ipc", },
	{ /* DO NOT REMOVE */ },
};


static int nvt_stbc_ipc_probe(struct platform_device *pdev)
{
	const struct of_device_id *of_id;
	int ret = 0;
	struct resource *r;

#ifdef CONFIG_NVT_PRINTK
	pdev_stbc_ipc = pdev;
	nvt_printk_register(&pdev_stbc_ipc->dev);
#endif


	of_id = of_match_device(nvt_stbc_ipc_of_match, &pdev->dev);

	if (!of_id) {
		ret = -EINVAL;
		goto out;
	}

	r = platform_get_resource(pdev, IORESOURCE_MEM, 0);

	if (!r) {
		STBCIPC_ERR("%s get io resource fail !\n", __func__);
		ret = -ENXIO;
		goto out;
	}

	stbc_hwplat.stbc_vbase = ioremap_nocache(r->start, resource_size(r));
	if (!stbc_hwplat.stbc_vbase) {
		STBCIPC_ERR("%s remap stbc memory fail!\n", __func__);
		ret = -ENOMEM;
		goto out;
	}

	stbc_hwplat.stbc_download = stbc_hwplat.stbc_vbase + STBCREG_IPC_DOWNLOAD;
	stbc_hwplat.stbc_upload = stbc_hwplat.stbc_vbase + STBCREG_IPC_UPLOAD;
	stbc_hwplat.stbc_int_stat = stbc_hwplat.stbc_vbase + STBCREG_IPC_IRQ_ST;
	stbc_hwplat.stbc_pattern = stbc_hwplat.stbc_vbase + STBCREG_KEYPASS1;
	stbc_hwplat.stbc_keypass = stbc_hwplat.stbc_vbase + STBCREG_KEYPASS2;
	stbc_hwplat.stbc_bootstrap_reg = stbc_hwplat.stbc_vbase + STBCREG_MAILBOX;

	_nvt_stbc_drv_STBC_HW_Init();

out:
	return ret;

}

static int nvt_stbc_ipc_remove(struct platform_device *pdev)
{
	struct resource *r;

	r = platform_get_resource(pdev, IORESOURCE_MEM, 0);

	if (r)
		iounmap(stbc_hwplat.stbc_vbase);

	return 0;
}

static struct platform_driver nvt_stbc_ipc_driver = {
	.driver = {
		.name = "nvt-stbc-ipc",
		.of_match_table = of_match_ptr(nvt_stbc_ipc_of_match),
	},
	.probe = nvt_stbc_ipc_probe,
	.remove = nvt_stbc_ipc_remove,
};

static void DRV_STBC_MakeIPCData(u8 u8Byte1, u8 u8Byte2, u8 u8Byte3, u8 u8Byte4)
{
    u32 u32Data;

    u32Data = u8Byte1;

    u32Data<<=8;
    u32Data |= u8Byte2;

    u32Data<<=8;
    u32Data |= u8Byte3;

    u32Data<<=8;
    u32Data |= u8Byte4;

	STBCIPC_DBG("ipc_send 0x%08X\n", u32Data);
	writel(u32Data, stbc_hwplat.stbc_download);
}

static void nvt_mc_ringbuf_init(struct nvt_mc_ringbuf_t *ringbuf)
{
	spin_lock_init(&ringbuf->rx_lock);
	mutex_init(&ringbuf->tx_mutex);
	ringbuf->head = 0;
	ringbuf->tail = 0;
	//ringbuf->elapsed_max_time_ns = 0;

	init_waitqueue_head(&ibuff.stKerStbcWait);

	return;
}

static u32 nvt_mc_ringbuf_count(struct nvt_mc_ringbuf_t *ringbuf)
{
	int ret = 0;
	unsigned long flags;
	unsigned long tail;
	unsigned long head;

	spin_lock_irqsave(&ringbuf->rx_lock, flags);

	head = ACCESS_ONCE(ringbuf->head);
	tail = ACCESS_ONCE(ringbuf->tail);
	ret = CIRC_CNT(head, tail, NVT_MC_HANDLER_RINGBUF_SIZE);

	spin_unlock_irqrestore(&ringbuf->rx_lock, flags);

	return ret;
}

static int nvt_mc_ringbuf_enqueue(struct nvt_mc_ringbuf_t *ringbuf, unsigned int *in_data)
{
	int ret = 0;
	unsigned long flags;
	unsigned long tail;

	spin_lock_irqsave(&ringbuf->rx_lock, flags);

	tail = ACCESS_ONCE(ringbuf->tail);
	if(CIRC_SPACE(ringbuf->head, tail, NVT_MC_HANDLER_RINGBUF_SIZE) >= 1) {
		//ringbuf->data[ringbuf->head].enqueue_ns = nvt_mc_handler_get_nsecs();
		//ringbuf->data[ringbuf->head].dequeue_ns = 0;
		memcpy(ringbuf->data[ringbuf->head].buf, in_data, 4*1);
		ringbuf->head = (ringbuf->head + 1) & (NVT_MC_HANDLER_RINGBUF_SIZE-1);
	} else {
		STBCIPC_ERR("enqueue without buffer. ignore 0x%08X\n\n", *in_data);
		ret = -1;
		goto unlock;
	}

unlock:
	spin_unlock_irqrestore(&ringbuf->rx_lock, flags);
	return ret;
}

static int nvt_mc_ringbuf_dequeue(struct nvt_mc_ringbuf_t *ringbuf, unsigned int *out_data)
{
	int ret = 0;
	unsigned long flags;
	unsigned long head;

	spin_lock_irqsave(&ringbuf->rx_lock, flags);

	head = ACCESS_ONCE(ringbuf->head);
	if(CIRC_CNT(head, ringbuf->tail, NVT_MC_HANDLER_RINGBUF_SIZE) >= 1) {
		memcpy(out_data, ringbuf->data[ringbuf->tail].buf, 4*1);
		#if 0
		ringbuf->data[ringbuf->tail].dequeue_ns = nvt_mc_handler_get_nsecs();
		if(ringbuf->elapsed_max_time_ns < (ringbuf->data[ringbuf->tail].dequeue_ns - ringbuf->data[ringbuf->tail].enqueue_ns)) {
			ringbuf->elapsed_max_time_ns = (ringbuf->data[ringbuf->tail].dequeue_ns - ringbuf->data[ringbuf->tail].enqueue_ns);
		}
		#endif
		ringbuf->tail = (ringbuf->tail + 1) & (NVT_MC_HANDLER_RINGBUF_SIZE-1);
	} else {
		//STBCIPC_DBG("Nothing in the buffer\n\n");
		ret = -1;
		goto unlock;
	}

unlock:
	spin_unlock_irqrestore(&ringbuf->rx_lock, flags);
	return ret;
}

unsigned int ndp_stbc_ipc_receive(unsigned int* rcvData) {
	int timeoutMS = WAIT_STBC_TIMEOUT;
	unsigned int num = 0;

	timeoutMS = wait_event_interruptible_timeout(ibuff.stKerStbcWait, nvt_mc_ringbuf_count(&ibuff), msecs_to_jiffies(WAIT_STBC_TIMEOUT));
	if(timeoutMS <=0) {
		STBCIPC_ERR("[%s]BIO Timeout or Interrupted", __func__);
		return num;
	}
	STBCIPC_DBG("SpendTime %d ms\n", (WAIT_STBC_TIMEOUT - (jiffies_to_msecs(timeoutMS))));

	while((nvt_mc_ringbuf_dequeue(&ibuff, rcvData) >= 0)){
		num ++;
		STBCIPC_DBG("Got [%dth],  value is 0x%08X\n", num, *rcvData);
	}

	return num;
}

int ipc_send_and_wait_reply(
		EN_DRV_STBC_CMD_TYPE only_ack_or_data,
		unsigned char send_cmdID,
		unsigned char send_data0,
		unsigned char send_data1,
		unsigned char send_data2,
		unsigned char expect_receive_cmdID,
		unsigned int *receive_data_result)
{
	int ret = STBC_CMD_OK;
	unsigned int u32RvNum;
	unsigned int u32RvData;

	if(receive_data_result == NULL) {
		STBCIPC_ERR("[%s] No *result input!\n", __func__);
		return STBC_ACK_DATA_NO_INPUT;
	}

	mutex_lock(&ibuff.tx_mutex);

	/*1. Make Tx command and Send*/
	DRV_STBC_MakeIPCData(send_cmdID, send_data0, send_data1, send_data2);

	/*2. Wait reply*/
	u32RvNum = ndp_stbc_ipc_receive(&u32RvData);
	*receive_data_result = u32RvData;
	
	if (!u32RvNum) {
		STBCIPC_ERR("[%s] STBC reply timeout!\n", __func__);
		ret=STBC_CMD_TIMEOUT;
		goto ipc_send_fail;
	}
	else {
		STBCIPC_DBG("ipc Get reply 0x%08X OK\n", u32RvData);
	}

	/*4. Analysis*/
	if (only_ack_or_data == IPC_CMD_REPLY_ACK)
	{
		if (((u32RvData >> 24) & 0xff) == ACK_CMD_REPLY_ACK) {
			if (((u32RvData >> 16) & 0xff) == expect_receive_cmdID) {
				ret=STBC_CMD_OK;
				goto ipc_send_end;
			}
			else {
				ret=STBC_ACK_CMD_NOMATCH;
				goto ipc_send_fail;
			}
		} else {
			STBCIPC_ERR("NACK (S cmd 0x%X)(R 0x%08X)\n", send_cmdID, u32RvData);
			ret=STBC_ACK_CMD_NACK;
			goto ipc_send_fail;
		}
	}
	else if (only_ack_or_data == IPC_CMD_REPLY_DATA)
	{
		if (((u32RvData >> 24) & 0xff) == expect_receive_cmdID) {
			ret=STBC_CMD_OK;
			goto ipc_send_end;
		}
		else {
			STBCIPC_ERR("RET_NOMATCH (S cmd 0x%X)(R 0x%08X)\n", send_cmdID, u32RvData);
			ret=STBC_DATA_CMD_NOMATCH;
			goto ipc_send_fail;
		}
	}
	else
	{
		STBCIPC_ERR("Invalid input(User's error) (S cmd 0x%X)\n", send_cmdID);
		ret=STBC_DATA_CMD_INVALID_INPUT;
		goto ipc_send_fail;
	}

ipc_send_fail:
	STBCIPC_ERR("\033[1;34mIPC (S 0x%08X), (R 0x%08X)\n", (send_cmdID << 24 | send_data0 << 16 | send_data1 << 8 | send_data2), u32RvData);
	STBCIPC_ERR("0xfc040000=0x%08X, 0xfc040004=0x%08X", readl(stbc_hwplat.stbc_download), readl(stbc_hwplat.stbc_upload));
	STBCIPC_ERR("Expect cmd=0x%X (%x[0:ack, 1:data])\033[0m", expect_receive_cmdID, only_ack_or_data);
	*receive_data_result = 0;

ipc_send_end:
	mutex_unlock(&ibuff.tx_mutex);
	return ret;
}

irqreturn_t KER_STBC_IPC_InterruptHandler(int irq, void *dev_id ) 
{
	unsigned int data;
	irqreturn_t irqret = IRQ_NONE;

	/*fetch data*/
	data = readl(stbc_hwplat.stbc_upload);
	/*put to queue*/
	nvt_mc_ringbuf_enqueue(&ibuff, &data);
	/*clean interrupt*/
	nvt_soc_stbc_clear_intr();

	wake_up_interruptible(&ibuff.stKerStbcWait);
	irqret=IRQ_HANDLED;
	return irqret;
}

static int _nvt_stbc_drv_STBC_HW_Init(void)
{
	int retval = 0;
    struct device_node* np = NULL;
	u32 irq;

	/*print ipc is kernel or ntkdriver*/
#ifdef CONFIG_NVT_STBC_IPC_DRV_BUILD_IN
	STBCIPC_NTC_PROBE("\033[1;34m stbc ipc in kernel\033[0m\n");
#else
	STBCIPC_NTC_PROBE("\033[1;34m stbc ipc in ntkdriver\033[0m\n");
#endif


	/*Init ring buffer and seq buffer wait*/
	nvt_mc_ringbuf_init(&ibuff);

	/*keypass and IPC IRQ clear*/
	nvt_soc_stbc_unlock_reg();
	nvt_soc_stbc_clear_intr();

	/*register IRQ*/
    np = of_find_node_by_name(NULL, "nvt_stbc_ipc");
	if (np == NULL)
	{
		STBCIPC_ERR(">>> error node not found - IPC\n");
	}
	irq = irq_of_parse_and_map(np, 0);
	STBCIPC_NTC_PROBE("[%s]STBC IRQ = %d", __func__, irq);
	retval = request_irq(irq, KER_STBC_IPC_InterruptHandler, IRQF_TRIGGER_HIGH, "nvt_stbc_ipc", NULL);

	if (retval) {
		STBCIPC_ERR("FAILED!! the request_irq return value is %d!!\n", retval);
	}

	/*Enable IRQ*/
	writel((STBC_IPC_INT_STATUS | STBC_IPC_EN_INT), stbc_hwplat.stbc_int_stat);

	return retval;
}

int __init nvt_stbc_ipc_init(void)
{
	int ret = 0;

	ret = platform_driver_register(&nvt_stbc_ipc_driver);
	if (ret)
		STBCIPC_ERR("%s platform_driver_register ret %d\n", __func__, ret);

	return ret;
}

void __exit nvt_stbc_ipc_exit(void)
{
#ifdef CONFIG_NVT_PRINTK
	nvt_printk_unregister(&pdev_stbc_ipc->dev);
#endif
}

EXPORT_SYMBOL(ipc_send_and_wait_reply);

/*not support this in ntkdriver*/
#ifdef CONFIG_NVT_STBC_IPC_DRV_BUILD_IN
postcore_initcall(nvt_stbc_ipc_init);
module_exit(nvt_stbc_ipc_exit);
#endif
