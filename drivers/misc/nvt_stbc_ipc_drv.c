#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/miscdevice.h>
#include <linux/ioctl.h>
#include <linux/sysctl.h>
#include <linux/uaccess.h>
#include "../soc/nvt/include/nvt_stbc_regs.h"
#include "../soc/nvt/include/nvt_stbc_ipc_drv.h"

#define KER_STBC_IOCTL_IPC_SEND_REPLY_K		(0x1)
typedef enum _EN_STBC_CMD_TYPE
{
	STBC_IPC_CMD_REPLY_ACK,
	STBC_IPC_CMD_REPLY_DATA,

	STBC_IPC_CMD_REPLY_TOTAL
} EN_STBC_CMD_TYPE;

typedef struct _ST_STBC_IPC_SEND_REPLY
{
	EN_STBC_CMD_TYPE only_ack_or_data;
	unsigned char send_cmdID;
	unsigned char send_data0;
	unsigned char send_data1;
	unsigned char send_data2;
	unsigned char expect_receive_cmdID;
	unsigned int receive_data_result;
} ST_STBC_IPC_SEND_REPLY;


long stbc_ioctl(struct file *file, unsigned int cmd,
		unsigned long arg)
{

	switch(cmd) {
		case KER_STBC_IOCTL_IPC_SEND_REPLY_K:
			{
				int ret=0;
				ST_STBC_IPC_SEND_REPLY _ipc_data;

				if(copy_from_user( &_ipc_data, (void*)arg, sizeof(ST_STBC_IPC_SEND_REPLY) ) )
					return -EFAULT;

				ret = ipc_send_and_wait_reply(
						_ipc_data.only_ack_or_data,
						_ipc_data.send_cmdID,
						_ipc_data.send_data0,
						_ipc_data.send_data1,
						_ipc_data.send_data2,
						_ipc_data.expect_receive_cmdID,
						&_ipc_data.receive_data_result);

				if(ret < 0) {
					pr_err("[%s]ipc ret error(%d)\n", __func__,  ret);
					return -EIO;
				}

				if(copy_to_user( (void*)arg, &_ipc_data,  sizeof(ST_STBC_IPC_SEND_REPLY) ) )
					return -EFAULT;

				break;
			}
	}
	return 0;
}

struct file_operations stbc_operations = {
	.owner          = THIS_MODULE,
	.unlocked_ioctl = stbc_ioctl,
	.llseek         = no_llseek,
};

struct miscdevice stbc_ctrl_cdev = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "stbc_ipc_ctrl",
	.fops = &stbc_operations,
};

static int stbc_ipc_drv_init(void)
{
	int ret = 0;

	ret = misc_register(&stbc_ctrl_cdev);
	if (ret)
		pr_err("%s misc_register ret %d\n", __func__, ret);

	return ret;
}

static void stbc_ipc_drv_exit(void)
{
	pr_info("%s called !\n", __func__);
}

module_init(stbc_ipc_drv_init);
module_exit(stbc_ipc_drv_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Novatek");
MODULE_DESCRIPTION("Novatek test driver");
