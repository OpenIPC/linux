#include "include/nt72_nand.h"

//#define NVT_NAND_TPS_DBG	(1)
#if defined(NVT_NAND_TPS_DBG)
#if defined(IS_KERNEL)
#define tps_dbg(format, args...)	printf(format, ##args)
#define tps_err(format, args...)	printf(format, ##args)
#else
#define tps_dbg pr_debug
#define tps_err pr_err
#endif
#else
#define tps_dbg(format, args...)
#define tps_err(format, args...)
#endif

struct tps_master_ctrl_s
{
	u32 master;

	u32 request;
	u32 release;
	u32 grant;

	u32 int_mask;
	u32 int_status;
};

struct tps_master_ctrl_s g_tps_master_cb;

int nvt_nand_tps_get_enable(void)
{
	if (nfc_read32(REG_NFC_TPS_ARB) & NFC_TPS_ARB_ENABLE)
		return 1;
	return 0;
}

#ifdef HAS_TPS
static u32 nvt_nand_tps_get_grant(void)
{
	u32 grant = nfc_read32(REG_NFC_TPS_REQUEST);
	return NFC_TPS_GET_GRANT(grant);
}

static void nvt_nand_tps_set_int_mask(u32 master, u32 bits)
{
	u32 val;
	u32 mask;

	if (master == TPS_MST_TEE) {
		mask = NFC_TPS_INT_MASK_ALL_REL_BUS_S;
	} else if (master == TPS_MST_REE) {
		mask = NFC_TPS_INT_MASK_ALL_REL_BUS_NS;
	} else {
		tps_err("%s: master is not TEE nor REE\n", __func__);
		return;
	}

	val = nfc_read32(REG_NFC_TPS_INTR);
	val &= mask;	// status bits are write 1 clear
	val |= (bits & mask);
	nfc_write32(REG_NFC_TPS_INTR, val);
}

#if !defined(USE_INTERRUPT)
static u32 nvt_nand_tps_get_int_status(u32 mask)
{
	u32 val;
	mask &= NFC_TPS_INT_STS_ALL_NS;// only get status bits
	val = nfc_read32(REG_NFC_TPS_INTR);
	if ((val & mask) != 0)
		return 1;
	return 0;
}
#endif

static void nvt_nand_tps_clear_int_mask(u32 master, u32 bits)
{
	u32 mask;
	u32 val;

	if (master == TPS_MST_TEE) {
		mask = NFC_TPS_INT_MASK_ALL_REL_BUS_S;
	} else if (master == TPS_MST_REE) {
		mask = NFC_TPS_INT_MASK_ALL_REL_BUS_NS;
	} else {
		tps_err("%s: master is not TEE nor REE\n", __func__);
		return;
	}

	val = (~bits) & mask;// clear mask bits but can not write 1 to status bits
	nfc_write32(REG_NFC_TPS_INTR, val);
}

static void nvt_nand_tps_clear_int_status(u32 status_bits)
{
	u32 val;

	val = nfc_read32(REG_NFC_TPS_INTR);

	// mask bits
	val &= (NFC_TPS_INT_MASK_ALL_REL_BUS_S | NFC_TPS_INT_MASK_ALL_REL_BUS_NS);

	// status bist
	val |= (status_bits & NFC_TPS_INT_STS_ALL_NS);

	nfc_write32(REG_NFC_TPS_INTR, val);
}
#endif // HAS_TPS

int nvt_nand_tps_reset(u32 set)
{
	u32 val;

	val = nfc_read32(REG_NFC_TPS_ARB);

	if (set) {
		val |= NFC_TPS_ARB_SW_RESET;
	} else {
		val &= ~NFC_TPS_ARB_SW_RESET;
	}

	nfc_write32(REG_NFC_TPS_ARB, val);

	return 0;
}

void nvt_nand_tps_dump_ctrl_regs(const char *who)
{
	tps_err("[%s] TPS ctrl: %08x %08x %08x %08x\n", who,
		nfc_read32(REG_NFC_TPS_REQUEST),
		nfc_read32(REG_NFC_TPS_RELEASE),
		nfc_read32(REG_NFC_TPS_INTR),
		nfc_read32(REG_NFC_TPS_ARB));
	tps_err("mbox: %08x %08x %08x\n",
		clkgen_read32(REG_CLK_GEN_MBOX1),
		clkgen_read32(REG_CLK_GEN_MBOX2),
		clkgen_read32(REG_CLK_GEN_MBOX3));
	tps_err("[%s] CMD=%08x RNDACC=%08x ROWADR=%08x\n", who,
		nfc_read32(REG_NFC_CMD),
		nfc_read32(REG_NFC_RNDACC),
		nfc_read32(REG_NFC_ROWADR));
}

#ifdef HAS_TPS
static u32 nvt_nand_tps_request(u32 requester)
{
	u32 owner;
	u32 val_request;
	u32 val_grant;

	if (requester == TPS_MST_TEE) {
		val_request = NFC_TPS_TEE_REQUEST;
		val_grant = NFC_TPS_TEE_GRANT;
	} else if (requester == TPS_MST_REE) {
		val_request = NFC_TPS_REE_REQUEST;
		val_grant = NFC_TPS_REE_GRANT;
	} else {
		tps_dbg("invalid requester: 0x%x\n", requester);
		owner = nvt_nand_tps_get_grant();
		goto request_out;
	}

	// write request
	nfc_write32(REG_NFC_TPS_REQUEST, val_request);

	owner = nvt_nand_tps_get_grant();

	tps_dbg("%s: %08x=%08x => owner=%x\n",
			__func__, REG_NFC_TPS_REQUEST, val_request, owner);

request_out:
	return owner;
}

static u32 nvt_nand_tps_release(u32 releaser)
{
	u32 val_release = NFC_TPS_NODODY_RELEASE;
#if defined(NVT_NAND_TPS_DBG)
	u32 owner;
#endif

	if (releaser == TPS_MST_TEE) {
		val_release = NFC_TPS_TEE_RELEASE;
	} else if (releaser == TPS_MST_REE) {
		val_release = NFC_TPS_REE_RELEASE;
	} else {
		tps_err("invalid tps master 0x%x to release\n", releaser);
		goto release_out;
	}

	nfc_write32(REG_NFC_TPS_RELEASE, val_release);
#if defined(NVT_NAND_TPS_DBG)
	owner = nvt_nand_tps_get_grant();
	tps_dbg("%s: %08x=%08x, owner=0x%x\n",
		__func__, REG_NFC_TPS_RELEASE, val_release, owner);
#endif

release_out:
	return val_release;
}
#endif

#ifdef HAS_TPS
#define TEE_WRITABLE_MBOX	REG_CLK_GEN_MBOX3
#define REE_WRITABLE_MBOX	REG_CLK_GEN_MBOX2
/*
 * Use TEE_WRITABLE_MBOX register to store `demand` flag.
 *
 * The value of TEE_WRITABLE_MBOX
 * TPS_FLAG_TEE_DEMAND: TEE wants to use NAND flash controller.
 * TPS_FLAG_TEE_INACTIVE: TEE do not use NAND flash controller.
**/
/* functions to set/check mailbox register which TEE can write */
static u32 nvt_nand_tps_set_demand(void)
{
#ifdef IS_SECOS
	clkgen_write32(TEE_WRITABLE_MBOX, TPS_FLAG_TEE_DEMAND);
#endif
	return clkgen_read32(TEE_WRITABLE_MBOX);
}

static u32 nvt_nand_tps_unset_demand(void)
{
#ifdef IS_SECOS
	clkgen_write32(TEE_WRITABLE_MBOX, TPS_FLAG_TEE_INACTIVE);
#endif
	return clkgen_read32(TEE_WRITABLE_MBOX);
}

static u32 nvt_nand_tps_get_demand(void)
{
	return clkgen_read32(TEE_WRITABLE_MBOX);
}

static int nvt_nand_tps_tee_demand(void)
{
	u32 flag = nvt_nand_tps_get_demand();
	if (flag == TPS_FLAG_TEE_DEMAND) {
		return 1;
	} else if (flag == TPS_FLAG_TEE_INACTIVE) {
		return 0;
	} else {
		tps_err("[NAND TPS] Not a valid demand flag: %08x\n", flag);
	}
	return 0;
}

/* functions to set/check mailbox register which REE can write */
static u32 nvt_nand_tps_ree_inuse(void)
{
	u32 val;
#ifdef IS_KERNEL
	u32 cpu_id = smp_processor_id();
	clkgen_write32(REE_WRITABLE_MBOX, TPS_FLAG_REE_INUSE | (cpu_id & 0xff));
#endif
	val = clkgen_read32(REE_WRITABLE_MBOX);
	return val;
}

#if !defined(IS_SECOS)
static u32 nvt_nand_tps_ree_nouse(void)
{
#ifdef IS_KERNEL
	clkgen_write32(REE_WRITABLE_MBOX, TPS_FLAG_REE_NOUSE);
#endif
	return clkgen_read32(REE_WRITABLE_MBOX);
}
#endif
#endif // HAS_TPS

#ifdef IS_SECOS
int nvt_nand_tps_check_ree_inuse(void)
{
	int cpu_id = -1;

	u32 val = clkgen_read32(REE_WRITABLE_MBOX);
	if ((val & 0xffffff00) == TPS_FLAG_REE_INUSE) {
		cpu_id = (int)(val & 0xff);
	}

	return cpu_id;
}
#endif

int nvt_nand_tps_init(struct nt72_nand_info * info, u32 master)
{
#if defined(HAS_TPS)
	info->tps_param.master = master;

	tps_dbg("master=0x%x => tps_param.master=0x%x\n",
		master, info->tps_param.master);

	if (master == TPS_MST_TEE) {
		g_tps_master_cb.master = master;

		g_tps_master_cb.request = NFC_TPS_TEE_REQUEST;
		g_tps_master_cb.release = NFC_TPS_TEE_RELEASE;
		g_tps_master_cb.grant = NFC_TPS_TEE_GRANT;

		g_tps_master_cb.int_mask = NFC_TPS_INT_MASK_ALL_REL_BUS_S;
		g_tps_master_cb.int_status = NFC_TPS_INT_STS_TEE_NS;
	} else if (master == TPS_MST_REE) {
		g_tps_master_cb.master = master;

		g_tps_master_cb.request = NFC_TPS_REE_REQUEST;
		g_tps_master_cb.release = NFC_TPS_REE_RELEASE;
		g_tps_master_cb.grant = NFC_TPS_REE_GRANT;

		g_tps_master_cb.int_mask = NFC_TPS_INT_MASK_ALL_REL_BUS_NS;
		g_tps_master_cb.int_status = NFC_TPS_INT_STS_REE_NS;
	} else {
		g_tps_master_cb.master = TPS_MST_INVALID;

		g_tps_master_cb.grant = NFC_TPS_NOBODY_GRANT;
		tps_err("%s: master is not TEE nor REE\n", __func__);
		return -1;
	}

	tps_dbg("request: 0x%x, release: 0x%x, grant: 0x%x, int_mask: 0x%x, int_status: 0x%x\n",
		g_tps_master_cb.request,
		g_tps_master_cb.release,
		g_tps_master_cb.grant,
		g_tps_master_cb.int_mask,
		g_tps_master_cb.int_status);

	// clear interrupt status
	nvt_nand_tps_clear_int_status(g_tps_master_cb.int_status);

	// disable interrupts
	nvt_nand_tps_clear_int_mask(master, g_tps_master_cb.int_mask);

#if defined(IS_SECOS)
	// init flags
	clkgen_write32(TEE_WRITABLE_MBOX, TPS_FLAG_TEE_INACTIVE);
#endif
#endif // HAS_TPS
	return 0;
}

int nvt_nand_tps_wait_tee(const char *who)
{
	int ret = ERR_NONE;
#ifdef HAS_TPS
#ifndef IS_SECOS
	// polling until timeout
#if defined(KAPI_LINUX3)
	/**
	 * The following timeout functions are used in linux 3.10
	 */
	unsigned long stop_time = nt72_nand_kapi_timeout_init();
	while (nvt_nand_tps_tee_demand()) {
		if (unlikely(nt72_nand_kapi_timeout_check(stop_time))) {
			tps_err("[%s] wait for TEE demands to use nand timeout\n", who);
			goto wait_tee_out;
		}
	}

#else
	unsigned long stop_time = nt72_nand_timeout_init();
	while (nvt_nand_tps_tee_demand()) {
		if (unlikely(nt72_nand_timeout_check(stop_time))) {
			tps_err("[%s] wait for TEE demands to use nand timeout\n", who);
			goto wait_tee_out;
		}
	}

#endif
#endif // IS_SECOS
wait_tee_out:
#endif
	return ret;
}

/**
 * int nvt_nand_tps_hold_nfc(struct nt72_nand_info *info);
 *
 * Only SECOS will use the argument 'info'
 */
int nvt_nand_tps_hold_nfc(struct nt72_nand_info *info)
{
#if defined(HAS_TPS)
	int ret = ERR_NONE;
	int other_grant_counter;
	u32 owner;

	const u32 master = g_tps_master_cb.master;
	const u32 grant = g_tps_master_cb.grant;

#if defined(IS_SECOS)
	clockid_t c_id = 0;
	struct timespec start_ts = {0};
	struct timespec cur_ts = {0};
	unsigned long diff_ms;
#else
	unsigned long stop_time = REE_HOLD_TIMEOUT_MS;
#endif

	u32 can_request = 0;

	tps_dbg("master=0x%x\n", master);

	if (!nvt_nand_tps_get_enable()) {
		tps_dbg("TPS is not enabled\n");
		ret = ERR_NONE;// TPS is not enabled
		goto hold_nfc_out;
	}

#if defined(IS_SECOS)
	if (nvt_nand_tps_check_ree_inuse() == SECOS_CPU_ID) {
		tps_err("\n\n  \033[1;31m[SECOS] Core %d is using TPS !\033[0m  \n\n", SECOS_CPU_ID);
		ret = ERR_TPS_INUSE;
		goto hold_nfc_out;
	}

	clock_gettime(c_id, &start_ts);
#else
	if (nvt_nand_tps_wait_tee("KERN") != ERR_NONE) {
		goto hold_nfc_out;
	}

	if (nvt_nand_tps_get_grant() == grant) {
		//tps_err("\n\n[KERN] REE still use nfc\n\n");
	}

	nt72_nand_timeout_init();
#endif

	nvt_nand_tps_set_demand();

	other_grant_counter = 0;
	do {
		owner = nvt_nand_tps_get_grant();

		tps_dbg("grant=0x%x, owner=0x%x\n", grant, owner);

		if (owner == grant) {
			// got grant
			tps_dbg("got grant, grant=0x%x, owner=0x%x\n", grant, owner);
			//nvt_nand_tps_unset_demand();
			break;
		}

		if (owner == NFC_TPS_NOBODY_GRANT) {
			// nobody grant, request
			tps_dbg("nobody grant, grant=0x%x, owner=0x%x\n",
				grant, owner);

			// check who needs nfc
			can_request = 0;

			// the priority of request
			// 1. TEE
			// 2. REE
			// ...
			if (master == TPS_MST_TEE) {
				// TEE always can request
				can_request = 1;
			} else if (master == TPS_MST_REE) {
				if (nvt_nand_tps_tee_demand()) {
					// master is REE but TEE needs to use
					// wait for a minutes ...
					can_request = 0;
#if defined(IS_KERNEL)
					tps_err("[KERN] TEE wants to use nand\n");
#elif defined(IS_SECOS)
					nfc_warn("[SECOS] TEE wants to use nand\n");
#endif
				} else {
					can_request = 1;
				}
			}

			if (can_request) {
				owner = nvt_nand_tps_request(master);
				tps_dbg("%s: owner=0x%x after request\n", __func__, owner);
				continue;
			}
		}

		// other master grant or can not request

		other_grant_counter++;
#if defined(IS_SECOS)
		clock_gettime(c_id, &cur_ts);

		if(start_ts.tv_sec > cur_ts.tv_sec) {
			diff_ms = ((cur_ts.tv_sec + ((~0x0) - start_ts.tv_sec)) * 1000)+((1000000 + (cur_ts.tv_nsec - start_ts.tv_nsec)/1000) / 1000);
		} else {
			diff_ms = ((cur_ts.tv_sec - start_ts.tv_sec) * 1000)+ ((cur_ts.tv_nsec - start_ts.tv_nsec) / 1000000);
		}

		if (diff_ms >= TEE_HOLD_TIMEOUT_MS) {
			tps_err("TEE try to hold nfc timeout (%d)\n", diff_ms);
			//tps_err("other_grant_counter=%d\n", other_grant_counter);
			nvt_nand_tps_dump_ctrl_regs("TEE");
			ret = ERR_TPS_TIMEOUT;
			goto hold_nfc_out;
		}
#else
		if (nt72_nand_timeout_check(stop_time)) {
			//tps_err("%s: master %d hold nfc timeout\n", __func__, master);
			ret = ERR_TPS_TIMEOUT;
			goto hold_nfc_out;
		}

		//mdelay(HOLD_DELAY_MS);
#endif
	} while (owner != grant);

#if defined(IS_SECOS)
	/* Need to check and set GPIO in SECOS */
	nt72_nand_switch_io(info);
#elif defined(IS_KERNEL)
	nvt_nand_tps_ree_inuse();
#endif

hold_nfc_out:
	// disable interrupt
	nvt_nand_tps_clear_int_mask(master, g_tps_master_cb.int_mask);
	return ret;
#else
	return ERR_NONE;
#endif // HAS_TPS
}

int nvt_nand_tps_free_nfc(struct nt72_nand_info * info)
{
#if defined(HAS_TPS)
	int ret = ERR_NONE;

	const u32 master = g_tps_master_cb.master;
	const u32 grant = g_tps_master_cb.grant;

	u32 owner;
	u32 can_release = 0;

	if (!nvt_nand_tps_get_enable()) {
		tps_dbg("%s: TPS is not enabled\n", __func__);
		ret = ERR_NONE;// TPS is not enabled
		goto free_nfc_out;
	}

	nvt_nand_tps_unset_demand();

	owner = nvt_nand_tps_get_grant();
	if (owner == NFC_TPS_NOBODY_GRANT) {
		// nobody owns
		tps_err("nobody grant, no need to release\n");
		goto free_nfc_out;
	}

	if (owner != grant) {
		// not my own
		tps_err("owner 0x%08x != grant 0x%08x, can not release\n",
			owner, grant);
		ret = ERR_TPS_INVALID;
		goto free_nfc_out;
	}

	can_release = 1;

free_nfc_out:
	if (can_release) {
#if defined(IS_KERNEL)
		nvt_nand_tps_ree_nouse();
#endif
		nvt_nand_tps_release(master);
	}
	return ret;
#else
	return ERR_NONE;
#endif // HAS_TPS
}

