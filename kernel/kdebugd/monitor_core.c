#include <linux/poll.h>
#include <linux/kthread.h>
#include <linux/ktime.h>
#include <linux/proc_fs.h>
#include <kdebugd.h>

#define MAX_COUNTER_MONITOR	10

wait_queue_head_t monitor_wq;

/* Queue used to keep counter Monitor functions*/
static c_monitor_func_t monitor_funcs_p[MAX_COUNTER_MONITOR] = {NULL};

/* Function and Veriable Used for Inittilization */
static int kdbg_core_init_flag;

/*
 * Name: register_nvt_monitor_func
 * Desc: Counter Monitor
 * the Function regiter the counter monitor functions and call in
 * each on second duration.
 */
int register_nvt_monitor_func(c_monitor_func_t func)
{
	int i;

	if (func == NULL) {
		PRINT_KD("No Function Pointer specified\n");
		return -1;
	}

	/* Check flag for Initialization */
	if (!kdbg_core_init_flag) {
		/* This is the first function to register.
		 * Usage core should Initialized first,
		 * no need to initialize it at boot time, initialize at
		 * time the of use*/
		nvt_monitor_core_init();
		kdbg_core_init_flag = 1;
	}

	for (i = 0; i < MAX_COUNTER_MONITOR; ++i) {
		if (monitor_funcs_p[i] == NULL) {
			monitor_funcs_p[i] = func;
			return 0;
		}
	}

	PRINT_KD("full of monitor_funcs_p\n");
	return -1;
}

/* This function will unregister the registered Counter Monitor
 * Function. And return error if function is registered.
 * */
int unregister_nvt_monitor_func(c_monitor_func_t func)
{
	int i;

	/* Check for Initialization */
	if (!kdbg_core_init_flag) {
		PRINT_KD("Not Initilized\n");
		return -1;
	}

	/* Check function in Counter Monitor Array and deregister it.*/
	for (i = 0; i < MAX_COUNTER_MONITOR; ++i) {
		if (monitor_funcs_p[i] == func) {
			monitor_funcs_p[i] = NULL;
			return 0;
		}
	}

	/* Return Error if Counter Monitor is not registered.*/
	PRINT_KD("Counter Monitor Func is Not Registered\n");
	return -1;
}


/*
 * Name: monitor_cored
 * Desc: Counter Monitor
 */
static int monitor_cored(void *p)
{
	int i = 0;

	while (1) {

		c_monitor_func_t *funcp = &monitor_funcs_p[0];
		/* Check complete queue, can not break in between.*/
		for (i = 0; i < MAX_COUNTER_MONITOR; ++i, funcp++) {

			if (*funcp != NULL)
				(*funcp)();
		}
		/* sleep 1 sec */
		wait_event_interruptible_timeout(monitor_wq, 0, 1 * HZ);
	}

	BUG();

	return 0;
}

/*
 * Name: nvt_monitor_core_init
 * Desc: kmonitor core init
 */
int nvt_monitor_core_init(void)
{
	static int init_flag;
	pid_t pid;
	struct task_struct *m_core_tsk = NULL;

	BUG_ON(init_flag);
	init_waitqueue_head(&monitor_wq);

	/* changing state to running is done by thread function, if
	 * success in creating thread */
	m_core_tsk = kthread_create(monitor_cored, NULL, "nvt_monitor_thread");
	if (IS_ERR(m_core_tsk)) {
		m_core_tsk = NULL;
		pr_cont("nvt_monitor_thread: Thread Creation\n");
		return -1;
	}

	/* update task flag and wakeup process */
	m_core_tsk->flags |= PF_NOFREEZE;
	wake_up_process(m_core_tsk);

	pid = m_core_tsk->pid;
	BUG_ON(pid < 0);

	init_flag = 1;

	return 0;
}
