#include <linux/sched.h>
#include <linux/atomic.h>
#include <linux/ctype.h>
#include <linux/fdtable.h>
#include <linux/slab.h>
#include <linux/vmalloc.h>
#include <linux/list.h>
#include <kdebugd/kdebugd.h>

#define DUMP_BUFFER_SZ		4096
#define STRING_SZ		128
char tmc_buff[DUMP_BUFFER_SZ];
char tmc_file[STRING_SZ] = "/tmp/tmc_file.bin";

static void kdbg_tmc_file_info(void);
/* debug status: file fd debug status (by deault disabled) */
static atomic_t g_etb_debug_status = ATOMIC_INIT(1);

int kdbg_etb_debug_status(void)
{
	return  atomic_read(&g_etb_debug_status);
}

static void kdbg_tmc_file_info(void)
{
	debugd_event_t event;

	PRINT_KD("Enter File Path and Name (ex: /tmp/tmc.bin):\n");
	PRINT_KD("==> ");
	debugd_get_event(&event);
	PRINT_KD("\n");
	PRINT_KD("Dump file: %s\n", event.input_string);

	strncpy(&tmc_file[0], event.input_string, STRING_SZ);
}

static void kdbg_trigger_tmc_dump(void)
{
	int ret = 0;
	struct file *filp = NULL;

	memset(tmc_buff, 0, sizeof(tmc_buff));
	coresight_save_tmc_buffer(tmc_buff);
#if 0 /* for debug */
	int i = 0;
	PRINT_KD("-------------TMC info--------------\n");
	for (i = 0; i < DUMP_BUFFER_SZ; i++) {
		if ((i&0xf) == 0xf)
			PRINT_KD("\n");
		PRINT_KD("%x ", tmc_buff[i]);

	}
	PRINT_KD("-------------TMC End---------------\n");
#endif

	filp = filp_open(tmc_file, O_RDWR | O_CREAT, 0644);
	if (IS_ERR(filp)) {
		pr_cont("Unable to open file: %s\n", tmc_file);
		return;
	}

	ret = vfs_write(filp, tmc_buff, DUMP_BUFFER_SZ, &filp->f_pos);

	if (ret != DUMP_BUFFER_SZ)
		pr_cont("Unable to write TMC info to file: %s\n", tmc_file);

	if (!IS_ERR(filp))
		filp_close(filp, NULL);
}

int kdbg_tmc_debug_handler(void)
{

	int operation = 0;

	while (1) {
		PRINT_KD("-----------------------------------\n");
		PRINT_KD("TMC dump file: %s\n", tmc_file);
		PRINT_KD("Current TMC Debug Status: %s\n",
				atomic_read(&g_etb_debug_status) ?
				"ENABLE" : "DISABLE");
		PRINT_KD("-------------------------------------\n");
		PRINT_KD("1.  Trigger TMC dump\n");
		PRINT_KD("2.  Configure file path\n");
		PRINT_KD("99. For Exit\n");
		PRINT_KD("--------------------------------------\n");
		PRINT_KD("Select Option==> ");
		operation = debugd_get_event_as_numeric(NULL, NULL);

		switch (operation) {
		case 1:
		/*	atomic_set(&g_etb_debug_status
					, !atomic_read(&g_etb_debug_status)); */
			kdbg_trigger_tmc_dump();
		break;
		case 2:
			kdbg_tmc_file_info();
		break;
		case 99:
			goto out;
		break;
		default:
			PRINT_KD("Invalid Option..\n");
		}
	}
out:

	return 1;
}

void kdbg_tmc_init(void)
{

	kdbg_register("ETB: Embedded Trace Buffer", kdbg_tmc_debug_handler,
						NULL, KDBG_MENU_TMC_DUMP);

}
