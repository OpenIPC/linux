#ifdef __KERNEL__
#include <linux/minmax.h>
#include <linux/soc/nvt/rcw_macro.h>
#else
#include <rcw_macro.h>
#endif
#include "nvt_cc_int.h"
#include "nvt_cc_reg.h"
#include <plat/nvt_cc.h>

#define ALIGN_FLOOR(value, base) ((value) & ~((base) - 1))
#define ALIGN_CEIL(value, base) ALIGN_FLOOR((value) + ((base) - 1), base)

/* ======================================== Global Lock ======================================== */
static DEFINE_SPINLOCK(my_lock);
#define loc_cpu(flags) spin_lock_irqsave(&my_lock, flags)
#define unl_cpu(flags) spin_unlock_irqrestore(&my_lock, flags)
/* ============================================================================================= */

/* ============================================================================================= */
#define CC_SEND_TIMEOUT_CNT 1000000
#define CC_GRANT_TIMEOUT_CNT 1000000
#define ENABLE_CC_ACK_INTERRUPT_MODE 1

#define DBG_ERR(fmt, args...) printk("ERR:%s:" fmt, __func__, ##args);
#define DBG_WRN(fmt, args...) printk("WRN:%s:" fmt, __func__, ##args);
#define DBG_DUMP(fmt, args...) printk(fmt, ##args)
#define DBG_MSG(fmt, args...) // printk(fmt, ##args)
#define DBG_IND(fmt, args...) // printk(fmt, ##args)

static uintptr_t _REGIOBASE;
static uintptr_t g_cc_cmdbuf_addr = 0;
static CC_U32 g_cc_cmdbuf_len = 0;

static const int _REGGRPOFS = CC_WORD_SIZE;
static CC_U32 g_local_core_id = CC_CORE_CPU1;
static CC_HANDLER g_cc_cb_handler = NULL;
static CC_U32 g_cc_intsts;
/* ============================================================================================= */

static void cc_ack_core_cmd(CC_CORE_ID core_id);

#if defined(CONFIG_NVT_IVOT_PLAT_NS02201)
// because 690 cpu too fast to count timeout, so use timer0 to count timeout
static void __iomem *timer0_vaddr;
static unsigned int nvt_get_timer0(void)
{
    if (timer0_vaddr == NULL) {
        timer0_vaddr = ioremap(0x2F0100000UL, 0x200);
    }
    return readl_relaxed(timer0_vaddr + 0x108);
}
#endif

#if (ENABLE_CC_ACK_INTERRUPT_MODE == 0)
static CC_ER cc_ack_blocking_check()
{
    CC_I32 sts_grpidx = 0;
    CC_U32 timeout_cnt = nvt_get_timer0();
    RCW_DEF(CC_CPUXSTS_REG);

    sts_grpidx = cc_get_int_grpidx();
    if (sts_grpidx < 0) {
        return CC_ER_PARM;
    }

#if defined(CONFIG_NVT_IVOT_PLAT_NS02201)
    // because 690 cpu too fast to count timeout, so use timer0 to count timeout
    timeout_cnt = nvt_get_timer0();
    do {
        RCW_LD2(CC_CPUXSTS_REG, sts_grpidx);
        if (nvt_get_timer0() - timeout_cnt > CC_SEND_TIMEOUT_CNT) {
            DBG_ERR("cc_send_core3_cmd timeout\r\n");
            // SEM_SIGNAL(ccSemID);
            return CC_ER_TMOUT;
        }
    } while (!(RCW_OF(CC_CPUXSTS_REG).ack_from_cpux & (1 << (core_id - 1))));
#else
    do {
        RCW_LD2(CC_CPUXSTS_REG, sts_grpidx);
        if (timeout_cnt++ == CC_SEND_TIMEOUT_CNT) {
            DBG_ERR("cc_send_core3_cmd timeout\r\n");
            // SEM_SIGNAL(ccSemID);
            return CC_ER_TMOUT;
        }
    } while (!(RCW_OF(CC_CPUXSTS_REG).ack_from_cpux & (1 << (core_id - 1))));
#endif
    return CC_ER_OK;
}
#endif

/**
 * @brief Get CC buffer index offset
 *
 * @note In current, the supported CC product
 * +---------+-----------+-------------------------------------------+
 * | Product | CC Number |                 CC Order                  |
 * +---------+-----------+-------------------------------------------+
 * |  98331  |     0     |                    NA                     |
 * |  98520  |     0     |                    NA                     |
 * |  98528  |     0     |                    NA                     |
 * |  98530  |     4     |                4->1->2->3                 |
 * |  98533  |     3     |                  1->2->3                  |
 * |  98538  |     3     |                  1->2->3                  |
 * |  98539A |     3     |                  1->2->3                  |
 * |  98560  |     0     |                    NA                     |
 * |  98567  |     3     |                  1->2->3                  |
 * |  98635  |     8     |                4->1->2->3                 |
 * |  98636  |     4     |                4->1->2->3                 |
 * |  98690  |     8     |            4->1->2->3 5->6->7             |
 * |  98800  |    16     | 4->1->2->3 5->6->7 8->9->A->B->C->D->E->F |
 * +---------+-----------+-------------------------------------------+
 *
 * @note The CC_CORE_CPU4 is defined at the begining of CC reg, then Core1, Core2, Core3
 *       so the offset value may not match to the order of Core ID
 *       In additional, the Core 5(a.k.a DSP1) start from 0xA0, so grpidx is 10
 *
 * @todo support 16 cores CC for 98800
 *
 * @return CC_I32 offset index, the negative value is failure result
 */
static inline CC_I32 cc_get_int_grpidx(void)
{
    // 0x14, 0x24, 0x34, 0x04, 0xA4, 0xB4, 0xC4
    CC_I32 grpidx = 0;

    switch (g_local_core_id) {
    case CC_CORE_CPU1:
        grpidx = 1;
        break;
    case CC_CORE_CPU2:
        grpidx = 2;
        break;
#if defined(CONFIG_NVT_IVOT_PLAT_NS02301) || defined(CONFIG_NVT_IVOT_PLAT_NS02302) || defined(CONFIG_NVT_IVOT_PLAT_NS02501)
    case CC_CORE_MCU:
        grpidx = 3;
        break;
#else
    case CC_CORE_CPU3:
        grpidx = 3;
        break;
    case CC_CORE_CPU4:
        grpidx = 0;
        break;
#ifdef CC_SUPPORT_7_CORES
    case CC_CORE_DSP1:
        grpidx = 10;
        break;
    case CC_CORE_DSP2:
        grpidx = 11;
        break;
    case CC_CORE_MCU:
        grpidx = 12;
        break;
#endif
#endif
    default:
        DBG_ERR("unknow core_id = %d\r\n", g_local_core_id);
        return CC_ER_PARM;
    }

    return (grpidx * 4);
}

/**
 * @brief Get CC hardware resource index offset
 * 
 * @param core_id target to grant
 * @return CC_I32 offset index, the negative value is failure result
 */
static inline CC_I32 cc_get_int_hwres_idx(const CC_CORE_ID core_id)
{
    // 0x40, 0x50, 0x60, 0x70, 0xD0, 0xE0, 0xF0
    CC_I32 grpidx;

    switch (core_id) {
    case CC_CORE_CPU1:
        grpidx = 0;
        break;
    case CC_CORE_CPU2:
        grpidx = 1;
        break;
#if defined(CONFIG_NVT_IVOT_PLAT_NS02301) || defined(CONFIG_NVT_IVOT_PLAT_NS02302) || defined(CONFIG_NVT_IVOT_PLAT_NS02501)
    case CC_CORE_MCU:
        grpidx = 2;
        break;
#else
    case CC_CORE_CPU3:
        grpidx = 2;
        break;
    case CC_CORE_CPU4:
        grpidx = 3;
        break;
#ifdef CC_SUPPORT_7_CORES
    case CC_CORE_DSP1:
        grpidx = 9;
        break;
    case CC_CORE_DSP2:
        grpidx = 10;
        break;
    case CC_CORE_MCU:
        grpidx = 11;
        break;
#endif
#endif
    default:
        DBG_ERR("unknow core_id = %d\r\n", core_id);
        return CC_ER_PARM;
    }

    return (grpidx * 4);
}

/**
 * @brief Calculate the offset index of command buffer
 *
 * @param src_core_id source core id
 * @param dst_core_id destination core id
 * @return CC_I32 offset index of command buffer
 */
static inline CC_I32 cc_get_cmd_grpidx(const CC_CORE_ID src_core_id, const CC_CORE_ID dst_core_id)
{
    CC_I32 cmd_grpidx = 0;

    cmd_grpidx = dst_core_id - CC_CORE_CPU1;
    if (dst_core_id > src_core_id) {
        cmd_grpidx -= 1;
    }
    cmd_grpidx *= 3;
    cmd_grpidx += ((src_core_id - CC_CORE_CPU1) * 3 * (CC_CORE_MAX - 1));
    return cmd_grpidx;
}

void nvt_cc_isr(void)
{
    CC_I32 grpidx = 0;
    CC_U32 cc_intsts;
    unsigned long flags;
    RCW_DEF(CC_CPUXSTS_REG);
    RCW_DEF(CC_CPUXINTEN_REG);

    DBG_IND("entry\n");

    grpidx = cc_get_int_grpidx();
    if (grpidx < 0) {
        DBG_ERR("incorrect offset index of grpidx[0x%x]\n", (int)grpidx);
        return;
    }

    RCW_LD2(CC_CPUXSTS_REG, grpidx);
    RCW_LD2(CC_CPUXINTEN_REG, grpidx);

    DBG_IND("stsreg = 0x%x, intreg = 0x%x\n", RCW_VAL(CC_CPUXSTS_REG), RCW_VAL(CC_CPUXINTEN_REG));

    // Filter bits witch INTEN are disabled
    RCW_VAL(CC_CPUXSTS_REG) &= RCW_VAL(CC_CPUXINTEN_REG);
    cc_intsts = RCW_VAL(CC_CPUXSTS_REG);
    // clear interrupt status
    RCW_ST2(CC_CPUXSTS_REG, grpidx);

    loc_cpu(flags);
    if (g_cc_intsts & cc_intsts) {
        DBG_ERR("cc losing event 0x%x\n", (int)(g_cc_intsts & cc_intsts));
    }
    g_cc_intsts |= cc_intsts;
    unl_cpu(flags);

    DBG_IND("cc_intsts=0x%x\n", (int)cc_intsts);
}

void nvt_cc_ist(void)
{
    CC_CORE_ID core_id;
    CC_U32 ack_core;
    CC_U32 cc_intsts;
    unsigned long flags;

    loc_cpu(flags);
    cc_intsts = g_cc_intsts;
    g_cc_intsts = 0;
    unl_cpu(flags);

    DBG_IND("entry\n");
    if (g_cc_cb_handler) {
        g_cc_cb_handler(cc_intsts);
    }

    /* determin the ack_core by CC_CORE_MAX index (the cc_intsts is one-hot encoding by core id) */
    ack_core = (cc_intsts & ((1U << CC_CORE_MAX) - 1)); /* Filter with ack core mask */
    for (core_id = 0; (ack_core > 0 && core_id < CC_CORE_MAX); core_id++) {
        if (ack_core & (1U << core_id)) {
            /* from the base CC_CORE_CPU_1 index plus core_id is the valid core id, ex Core3 = Core1 + 2 */
            cc_ack_core_cmd((core_id + CC_CORE_CPU1));
            ack_core &= (~(1U << core_id));
        }
    }

    DBG_IND("%u ack done\n", core_id);
}

/**
 * @brief CC enable interrupt
 *
 * @return CC_ER CC_ER_OK is success, other is failure
 */
static CC_ER cc_en_int(void)
{
    CC_I32 grpidx = 0;
    RCW_DEF(CC_CPUXINTEN_REG);
    unsigned int int_en_bits = 1;

#ifdef CC_SUPPORT_7_CORES
    int_en_bits = (0x7F & (~int_en_bits));
#else
    int_en_bits = (0x0F & (~int_en_bits));
#endif

    grpidx = cc_get_int_grpidx();
    if (grpidx < 0) {
        DBG_ERR("incorrect offset index of grpidx[0x%x]\n", (int)grpidx);
        return CC_ER_PARM;
    }

    RCW_LD2(CC_CPUXINTEN_REG, grpidx);
    RCW_OF(CC_CPUXINTEN_REG).event_from_cpux_int_en = int_en_bits;
#if ENABLE_CC_ACK_INTERRUPT_MODE
    RCW_OF(CC_CPUXINTEN_REG).ack_from_cpux_int_en = int_en_bits;
#endif
    RCW_ST2(CC_CPUXINTEN_REG, grpidx);

    return CC_ER_OK;
}

/**
 * @brief CC disable interrupt
 *
 * @return CC_ER CC_ER_OK is success, other is failure
 */
static CC_ER cc_dis_int(void)
{
    CC_I32 grpidx = 0;
    RCW_DEF(CC_CPUXINTEN_REG);

    grpidx = cc_get_int_grpidx();
    if (grpidx < 0) {
        DBG_ERR("incorrect offset index of grpidx[0x%x]\n", (int)grpidx);
        return CC_ER_PARM;
    }

    RCW_LD2(CC_CPUXINTEN_REG, grpidx);
    RCW_OF(CC_CPUXINTEN_REG).event_from_cpux_int_en = 0;
#if ENABLE_CC_ACK_INTERRUPT_MODE
    RCW_OF(CC_CPUXINTEN_REG).ack_from_cpux_int_en = 0;
#endif
    RCW_ST2(CC_CPUXINTEN_REG, grpidx);

    return CC_ER_OK;
}

static void cc_reg_set(CC_ULONG reg_addr, CC_U32 value)
{
    DBG_MSG("reg_addr = 0x%x, value = 0x%x\n", reg_addr, value);
    OUTW(reg_addr, value);
}

static CC_U32 cc_reg_get(CC_ULONG reg_addr)
{
    DBG_MSG("reg_addr = 0x%x\n", reg_addr);
    return INW(reg_addr);
}

void cc_register_cb_handler(CC_HANDLER hdl)
{
    g_cc_cb_handler = hdl;
}

void nvt_cc_config(CC_DEV *cc_device)
{
    if (NULL == cc_device) {
        return;
    }

    _REGIOBASE = (uintptr_t)cc_device->reg_base;
    g_cc_cmdbuf_addr = (uintptr_t)cc_device->cmdbuf_base;
    g_cc_cmdbuf_len = cc_device->cmdbuf_size;

    printk("[%s] reg_base = 0x%lx\n", __func__, (CC_ULONG)cc_device->reg_base);
}

CC_ER nvt_cc_open(void)
{
    CC_ER ret = CC_ER_OK;
    DBG_IND("cc_open\n");
#if defined(CONFIG_NVT_IVOT_PLAT_NS02201)
    // call once nvt_get_timer0 for init timer0_vaddr to prevent ioremap fail on isr
    nvt_get_timer0();
#endif
    // Enable cc interrupt
    ret = cc_en_int();
    return ret;
}

CC_ER nvt_cc_close(void)
{
    CC_ER ret = CC_ER_OK;
    DBG_IND("cc_close\n");
    // Disable cc interrupt
    ret = cc_dis_int();
    return ret;
}

CC_ER cc_send_core_cmd(const CC_CORE_ID core_id, PCC_CMD p_cmd)
{
    CC_ER ret = CC_ER_OK;
    CC_U32 idx;
    unsigned long flags;
    CC_I32 sts_grpidx = 0, cmd_grpidx = 0;
#if (ENABLE_CC_ACK_INTERRUPT_MODE == 0)
    CC_U32 timeout_cnt = 0;

    RCW_DEF(CC_CPUXSTS_REG);
#endif

    RCW_DEF(CC_CPUXACT_REG);

    if (NULL == p_cmd) {
        return CC_ER_PARM;
    }

    /* early error check */
    if (g_local_core_id == core_id) {
        DBG_ERR("local_core_id %d, send to core_id = %d\n", g_local_core_id, core_id);
        return CC_ER_PARM;
    }
    /* early error check */
    if (core_id < CC_CORE_CPU1 || core_id > CC_CORE_MAX) {
        DBG_ERR("send to core_id = %d\n", core_id);
        return CC_ER_PARM;
    }

    sts_grpidx = cc_get_int_grpidx();
    if (sts_grpidx < 0) {
        return CC_ER_PARM;
    }
    cmd_grpidx = cc_get_cmd_grpidx(g_local_core_id, core_id);

    /* check cmdbuf size in valid range */
    if ((cmd_grpidx + CC_CMD_WORD) * CC_WORD_SIZE > g_cc_cmdbuf_len) {
        DBG_ERR("exceed valid cmdbuf range\n");
        return CC_ER_PARM;
    }

    DBG_IND("cmd_grpidx = %d\n", cmd_grpidx);

    // wait for status bit ready
#if (ENABLE_CC_ACK_INTERRUPT_MODE == 0)
    ret = cc_ack_blocking_check();
    if (CC_ER_OK != ret) {
        return ret;
    }
#endif

    // Enter critical section
    loc_cpu(flags);

#if (ENABLE_CC_ACK_INTERRUPT_MODE == 0)
    // clear status bit
    RCW_VA(CC_CPUXSTS_REG) = 0;
    RCW_OF(CC_CPUXSTS_REG).ack_from_cpux = (1 << (core_id - 1));
    RCW_ST2(CC_CPUXSTS_REG, sts_grpidx);
#endif

    DBG_IND("cmd_buf[0]=0x%x,cmd_buf[1]=0x%x,cmd_buf[2]=0x%x\n", (int)p_cmd->cmd_buf[0], (int)p_cmd->cmd_buf[1], (int)p_cmd->cmd_buf[2]);

    // set register data
    for (idx = 0; idx < CC_CMD_WORD; idx++) {
        cc_reg_set((g_cc_cmdbuf_addr + (cmd_grpidx + idx) * CC_WORD_SIZE), p_cmd->cmd_buf[idx]);
    }

    // trigger command
    RCW_VAL(CC_CPUXACT_REG) = 0;
    RCW_OF(CC_CPUXACT_REG).trigger_cpux = (1 << (core_id - 1));
    RCW_ST2(CC_CPUXACT_REG, sts_grpidx);

    // Leave critical section
    unl_cpu(flags);
    return ret;
}

void cc_get_core_cmd(const CC_CORE_ID core_id, PCC_CMD p_cmd)
{
    CC_I32 cmd_grpidx = 0;
    CC_U32 idx;

    DBG_IND("core_id = %d\n", core_id);

    if (NULL == p_cmd) {
        return;
    }

    /* early error check */
    if (g_local_core_id == core_id) {
        DBG_ERR("local_core_id %d, get from core_id = %d\n", g_local_core_id, core_id);
        memset((void *)p_cmd, 0, sizeof(CC_CMD));
        return;
    }
    /* early error check */
    if (core_id < CC_CORE_CPU1 || core_id > CC_CORE_MAX) {
        DBG_ERR("send to core_id = %d\n", core_id);
        memset((void *)p_cmd, 0, sizeof(CC_CMD));
        return;
    }

    cmd_grpidx = cc_get_cmd_grpidx(core_id, g_local_core_id);

    /* check cmdbuf size in valid range */
    if ((cmd_grpidx + CC_CMD_WORD) * CC_WORD_SIZE > g_cc_cmdbuf_len) {
        DBG_ERR("exceed valid cmdbuf range\n");
        return;
    }

    for (idx = 0; idx < CC_CMD_WORD; idx++) {
        p_cmd->cmd_buf[idx] = cc_reg_get((g_cc_cmdbuf_addr + (cmd_grpidx + idx) * CC_WORD_SIZE));
    }
}

static void cc_ack_core_cmd(const CC_CORE_ID core_id)
{
    unsigned long flags;
    CC_I32 act_grpidx = 0;
    RCW_DEF(CC_CPUXACT_REG);

    DBG_IND("entry\n");

    /* early error check */
    if (g_local_core_id == core_id) {
        DBG_ERR("local_core_id %d, ack to core_id = %d\n", g_local_core_id, core_id);
        return;
    }
    /* early error check */
    if (core_id < CC_CORE_CPU1 || core_id > CC_CORE_MAX) {
        DBG_ERR("send to core_id = %d\n", core_id);
        return;
    }

    act_grpidx = cc_get_int_grpidx();
    if (act_grpidx < 0) {
        DBG_ERR("incorrect offset index of grpidx[0x%x]\n", (int)act_grpidx);
        return;
    }

    // Enter critical section
    loc_cpu(flags);

    RCW_VAL(CC_CPUXACT_REG) = 0;
    RCW_OF(CC_CPUXACT_REG).ack_cpux = (1 << (core_id - 1));
    RCW_ST2(CC_CPUXACT_REG, act_grpidx);

    // Leave critical section
    unl_cpu(flags);
}

void cc_corex_ack_cmd(const CC_CORE_ID core_id)
{
    unsigned long flags;
    CC_I32 act_grpidx = 0, sts_grpidx = 0;
    RCW_DEF(CC_CPUXACT_REG);
    RCW_DEF(CC_CPUXSTS_REG);

    /* early error check */
    if (core_id < CC_CORE_CPU1 || core_id > CC_CORE_MAX) {
        DBG_ERR("send to core_id = %d\n", core_id);
        return;
    }

    DBG_IND("entry\n");

    act_grpidx = cc_get_int_grpidx();
    if (act_grpidx < 0) {
        DBG_ERR("incorrect offset index of grpidx[0x%x]\n", (int)act_grpidx);
        return;
    }
    sts_grpidx = act_grpidx;

    // Enter critical section
    loc_cpu(flags);

    RCW_VAL(CC_CPUXACT_REG) = 0;
    RCW_OF(CC_CPUXACT_REG).ack_cpux = (1 << (g_local_core_id - 1));
    RCW_ST2(CC_CPUXACT_REG, act_grpidx);

    RCW_LD2(CC_CPUXSTS_REG, sts_grpidx);
    // clear interrupt status
    RCW_ST2(CC_CPUXSTS_REG, sts_grpidx);

    // Leave critical section
    unl_cpu(flags);
}

CC_ER cc_corex_send_cmd(const CC_CORE_ID core_id, PCC_CMD p_cmd)
{
    return cc_send_core_cmd(core_id, p_cmd);
}

static CC_I32 cc_get_hw_res_grant(const CC_CORE_ID core_id)
{
    CC_I32 result;
    CC_I32 grpidx = 0;

    RCW_DEF(CC_CPUXGRANT_REG);

    grpidx = cc_get_int_hwres_idx(core_id);
    if (grpidx < 0) {
        DBG_ERR("incorrect offset index of hwres_idx[0x%x]\n", (int)grpidx);
        return CC_ER_PARM;
    }

    if (core_id == g_local_core_id) {
        result = RCW_LD2(CC_CPUXGRANT_REG, grpidx);
    } else {
        DBG_ERR("unknow core_id %d\n", core_id);
        result = CC_ER_PARM;
    }

    return result;
}

CC_ER cc_hwlock_resource(const CC_CORE_ID core_id, const CC_RES_ID res_id)
{
    unsigned long flags;
    CC_U32 timeout_cnt = 0;
    CC_I32 grpidx = 0;
    RCW_DEF(CC_CPUXREQ_REG);

    /* early error check */
    if (res_id >= CC_RES_ID_NUM) {
        DBG_ERR("Unknow res_id = %d\n", res_id);
        return CC_ER_PARM;
    }

    /* early error check */
    if (g_local_core_id != core_id) {
        DBG_ERR("Unknow coreID %d\n", core_id);
        return CC_ER_PARM;
    }

    grpidx = cc_get_int_hwres_idx(core_id);
    if (grpidx < 0) {
        DBG_ERR("incorrect offset index of hwres_idx[0x%x]\n", (int)grpidx);
        return CC_ER_PARM;
    }

    loc_cpu(flags);
    RCW_OF(CC_CPUXREQ_REG).request = (1 << res_id);
    RCW_ST2(CC_CPUXREQ_REG, grpidx);
    unl_cpu(flags);

#if defined(CONFIG_NVT_IVOT_PLAT_NS02201)
    // Polling until relative grant bit assert to 1
    // because 690 cpu too fast to count timeout, so use timer0 to count timeout
    timeout_cnt = nvt_get_timer0();
    while (!(cc_get_hw_res_grant(core_id) & (1 << res_id))) {
        if (nvt_get_timer0() - timeout_cnt > CC_GRANT_TIMEOUT_CNT) {
            DBG_ERR("timeout, res_id=%d\n", res_id);
            return E_TMOUT;
        }
    }
#else
    // Polling until relative grant bit assert to 1
    while (!(cc_get_hw_res_grant(core_id) & (1 << res_id))) {
        if (timeout_cnt++ == CC_GRANT_TIMEOUT_CNT) {
            DBG_ERR("timeout, res_id=%d\n", res_id);
            return E_TMOUT;
        }
    }
#endif
    return CC_ER_OK;
}

CC_ER cc_hwunlock_resource(const CC_CORE_ID core_id, const CC_RES_ID res_id)
{
    unsigned long flags;
    CC_I32 grpidx = 0;
    RCW_DEF(CC_CPUXREL_REG);

    /* early error check */
    if (res_id >= CC_RES_ID_NUM) {
        DBG_ERR("Unknow res_id = %d\n", res_id);
        return CC_ER_PARM;
    }

    /* early error check */
    if (g_local_core_id != core_id) {
        DBG_ERR("Unknow coreID %d\n", core_id);
        return CC_ER_PARM;
    }

    grpidx = cc_get_int_hwres_idx(core_id);
    if (grpidx < 0) {
        DBG_ERR("incorrect offset index of hwres_idx[0x%x]\n", (int)grpidx);
        return CC_ER_PARM;
    }

    loc_cpu(flags);
    RCW_OF(CC_CPUXREL_REG).release = (1 << res_id);
    RCW_ST2(CC_CPUXREL_REG, grpidx);
    unl_cpu(flags);

    return CC_ER_OK;
}

void cc_set_reg(CC_U32 reg_offset, CC_U32 value)
{
    DBG_MSG("_REGIOBASE = 0x%lx, reg_offset = 0x%x\n", (CC_ULONG)_REGIOBASE, reg_offset);
    OUTW(_REGIOBASE + reg_offset, value);
}

void cc_set_cmdbuf_addr(CC_ULONG value)
{
    DBG_MSG("cmdbuf_addr = 0x%lx\n", value);
    g_cc_cmdbuf_addr = value;
}

#ifdef CONFIG_NVT_CC_EXT
#define CC_EXT_USAGE_FLG_SIZE (4U)
#define CC_EXT_CMDBUF_OFS(x) ((CC_CORE_MAX * (CC_CORE_MAX - 1) * CC_CMD_WORD * CC_WORD_SIZE) + x)

typedef enum _CC_EXT_USAGE_TYPE {
    CC_EXT_NOT_USE = 0,
    CC_EXT_IN_USE = 1,
} CC_EXT_USAGE_TYPE;
/**
 *  0                   1                   2                   3
 *  0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+--
 * |      Extended Buffer 1 Usage Bit (In Extended Buffer)         |  |
 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+  |
 * |                                                               |  12 words
 * |                       Extended Buffer 1                       |  |
 * |                                                               |  |
 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+--
 * |       Extended Buffer 2 Usage Bit (In Extended Buffer)        |  |
 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+  |
 * |                                                               |  12 words
 * |                       Extended Buffer 2                       |  |
 * |                                                               |  |
 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+--
 * |       Extended Buffer 3 Usage Bit (In Extended Buffer)        |  |
 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+  |
 * |                                                               |  12 words
 * |                       Extended Buffer 3                       |  |
 * |                                                               |  |
 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+--
 *
 * @note Extended Buffer are fully shared between core, so cc_hwlock_resource/cc_hwunlock_resource are necessary for them
 */

static CC_ER cc_extbuf_range(CC_ULONG *extbuf_addrx, CC_U32 extbuf_addr_nr, CC_U32 *extbuf_size_p_core)
{
    CC_U32 extbuf_total_size = 0;
    CC_U32 idx;
    unsigned long flags;

    if (NULL == extbuf_addrx || 0 == extbuf_addr_nr || NULL == extbuf_size_p_core) {
        return CC_ER_PARM;
    }

    if ((CC_CORE_MAX * (CC_CORE_MAX - 1) * CC_CMD_WORD * CC_WORD_SIZE) > g_cc_cmdbuf_len) {
        DBG_ERR("not available cmdbuf for extended buffer\n");
        return CC_ER_PARM;
    }

    loc_cpu(flags);

    /**
     * Calculate the extended buffer address and range, and calculate everything for g_cc_cmdbuf_len and g_cc_cmdbuf_addr may be changed by user
     * The extended buffer will follow the normal cmd buffer address, so we calculate the extended buffer total size vis g_cc_cmdbuf_len and core number
     *     and also calculate the extended buffer size per core, and make sure 4 alignment
     */
    extbuf_total_size = g_cc_cmdbuf_len - (CC_CORE_MAX * (CC_CORE_MAX - 1) * CC_CMD_WORD * CC_WORD_SIZE);
    *extbuf_size_p_core = ALIGN_FLOOR((extbuf_total_size / CC_CORE_MAX), CC_WORD_SIZE); // find from the end of the normal cmd buffer and make sure 4 alignment
    for (idx = 0; idx < CC_CORE_MAX && idx < extbuf_addr_nr; idx++) {
        extbuf_addrx[idx] = g_cc_cmdbuf_addr + CC_EXT_CMDBUF_OFS((*extbuf_size_p_core) * idx);
    }

    unl_cpu(flags);

    return CC_ER_OK;
}

/**
 * @brief An simple algorithm to find available extended buffer
 *
 * @param[out] avail_addr available buffer address to return to caller
 * @param[out] avail_len available buffer size to return to caller
 * @return CC_ER CC_ER_OK is success, other is failure
 */
static CC_ER cc_extbuf_grant(uintptr_t *avail_addr, CC_U32 *avail_len)
{
    CC_ER ret = CC_ER_OK;
    CC_ULONG extbuf_addrx[CC_CORE_MAX];
    CC_U32 extbuf_size_p_core;
    CC_U32 idx;

    ret = cc_extbuf_range(extbuf_addrx, CC_CORE_MAX, &extbuf_size_p_core);
    if (CC_ER_OK != ret) {
        DBG_ERR("extended buffer find range failed\n");
        return ret;
    }

    ret = cc_hwlock_resource(g_local_core_id, CC_RESOURCE_IPC);
    if (CC_ER_OK != ret) {
        DBG_WRN("loc resource failed");
        return ret;
    }

    /** find available */
    for (idx = 0; idx < CC_CORE_MAX; idx++) {
        if (CC_EXT_NOT_USE == cc_reg_get(extbuf_addrx[idx])) {
            cc_reg_set(extbuf_addrx[idx], CC_EXT_IN_USE);
            break;
        }
    }

    ret = cc_hwunlock_resource(g_local_core_id, CC_RESOURCE_IPC);
    if (CC_ER_OK != ret) {
        DBG_ERR("unloc resource failed");
    }

    if (idx == CC_CORE_MAX) {
        DBG_IND("extended buffer resource not found\n");
        *avail_addr = (uintptr_t)NULL;
        *avail_len = 0;
        return CC_ER_TMOUT;
    }

    DBG_IND("0x%x as avail extended buffer\n", extbuf_addrx[idx] + CC_EXT_USAGE_FLG_SIZE);

    /** 
     * +-------------------------------------------------------------------+
     * | Usage Flg (1 word) |          Extend Buffer (n words)             |
     * +-------------------------------------------------------------------+
     *                      ^                                              ^
     *                      +---- avail_addr start|avail_addr end ---------+
     */
    *avail_addr = extbuf_addrx[idx] + CC_EXT_USAGE_FLG_SIZE;
    *avail_len = extbuf_size_p_core - CC_EXT_USAGE_FLG_SIZE;

    return ret;
}

static CC_ER cc_extbuf_release(uintptr_t release_addr)
{
    CC_ER ret;
    CC_ULONG extbuf_addrx[CC_CORE_MAX];
    CC_U32 extbuf_size_p_core;
    CC_U32 idx;

    ret = cc_extbuf_range(extbuf_addrx, CC_CORE_MAX, &extbuf_size_p_core);
    if (CC_ER_OK != ret) {
        DBG_ERR("extended buffer find range failed\n");
        return ret;
    }

    ret = cc_hwlock_resource(g_local_core_id, CC_RESOURCE_IPC);
    if (CC_ER_OK != ret) {
        DBG_WRN("loc resource failed");
        return ret;
    }

    for (idx = 0; idx < CC_CORE_MAX; idx++) {
        if (extbuf_addrx[idx] == (release_addr - CC_EXT_USAGE_FLG_SIZE)) {
            break;
        }
    }
    if (idx == CC_CORE_MAX) { /* not found */
        ret = CC_ER_PARM;
    } else {
        cc_reg_set(extbuf_addrx[idx], CC_EXT_NOT_USE);
        ret = CC_ER_OK;
    }

    ret = cc_hwunlock_resource(g_local_core_id, CC_RESOURCE_IPC);
    if (CC_ER_OK != ret) {
        DBG_ERR("unloc resource failed");
    }

    return CC_ER_OK;
}

CC_ER cc_extbuf_set_data(CC_ULONG *reg_ofs, CC_U32 *value, CC_U32 *length)
{
    CC_ER ret = CC_ER_OK;
    CC_U32 idx;
    uintptr_t avail_addr;
    CC_U32 avail_len;
    CC_U32 byte_length;

    if (NULL == reg_ofs || NULL == value || NULL == length) {
        return CC_ER_PARM;
    }

    ret = cc_extbuf_grant(&avail_addr, &avail_len);
    if (CC_ER_OK != ret || (uintptr_t)NULL == avail_addr) {
        DBG_WRN("extbuf grant failed\n");
        *length = 0;
        *reg_ofs = 0;
        return ret;
    }

    /* length is the number of value which size is sizeof(CC_U32) */
    byte_length = (*(length)*CC_WORD_SIZE);
    for (idx = 0; idx < avail_len && idx < byte_length; idx += CC_WORD_SIZE) {
        cc_reg_set(avail_addr + idx, *(value++));
    }

    *length = (min(avail_len, byte_length) / CC_WORD_SIZE);
    *reg_ofs = avail_addr - CC_EXT_USAGE_FLG_SIZE - g_cc_cmdbuf_addr;

    return CC_ER_OK;
}

CC_ER cc_extbuf_get_data(CC_ULONG reg_ofs, CC_U32 *value, CC_U32 length)
{
    CC_ER ret = CC_ER_OK;
    CC_U32 idx;
    uintptr_t avail_addr;

    if (NULL == value || 0 == length) {
        return CC_ER_PARM;
    }

    avail_addr = g_cc_cmdbuf_addr + reg_ofs + CC_EXT_USAGE_FLG_SIZE;

    for (idx = 0; idx < (length * CC_WORD_SIZE); idx += CC_WORD_SIZE) {
        *(value++) = cc_reg_get(avail_addr + idx);
    }

    ret = cc_extbuf_release(avail_addr);
    if (CC_ER_OK != ret) {
        DBG_ERR("extbuf release failed\n");
        return ret;
    }

    return CC_ER_OK;
}
#else
CC_ER cc_extbuf_set_data(CC_ULONG *reg_ofs, CC_U32 *value, CC_U32 *length)
{
    (void)reg_ofs;
    (void)value;
    (void)length;
    DBG_ERR("CONFIG_NVT_CC_EXT is not enabled\n");
    return E_NOSPT;
}

CC_ER cc_extbuf_get_data(CC_ULONG reg_ofs, CC_U32 *value, CC_U32 length)
{
    (void)reg_ofs;
    (void)value;
    (void)length;
    DBG_ERR("CONFIG_NVT_CC_EXT is not enabled\n");
    return E_NOSPT;
}
#endif

#ifdef CONFIG_NVT_CC_TEST
CC_ER nvt_cc_test(long test_times)
{
    CC_ER ret = CC_ER_OK;
    unsigned int idx;
    uintptr_t old_regiobase;
    uintptr_t old_cmdbuf_addr;
    CC_U32 old_cmdbuf_len;
    CC_U32 old_local_core_id;
    unsigned long flags;
    CC_CORE_ID core_1_id, core_2_id;

    /* disable interrupt to avoid data race on test flow and normal flow */
    ret = cc_dis_int();
    if (CC_ER_OK != ret) {
        DBG_ERR("%s: temporarily close cc failed (%d)\n", __func__, ret);
        goto resume;
    }

    /** @note save cc module current setting */ {
        loc_cpu(flags);
        old_regiobase = _REGIOBASE;
        old_cmdbuf_addr = g_cc_cmdbuf_addr;
        old_cmdbuf_len = g_cc_cmdbuf_len;
        old_local_core_id = g_local_core_id;
        unl_cpu(flags);
    }

    /* Basic test */
    for (idx = 0; idx < (unsigned int)test_times; idx++) {
        for (core_1_id = CC_CORE_CPU1; core_1_id <= CC_CORE_MAX; core_1_id++) {
            for (core_2_id = CC_CORE_CPU1; core_2_id <= CC_CORE_MAX; core_2_id++) {
                CC_CMD send_cmd = {.cmd_buf = {0x10101010, 0x0F0F0F0F, 0x50050550}};
                CC_CMD get_cmd = {0};

                if (core_1_id == core_2_id) {
                    continue;
                }

                /* simulate core 1 */
                g_local_core_id = core_1_id;
                ret = cc_send_core_cmd(core_2_id, &send_cmd);
                if (CC_ER_OK != ret) {
                    DBG_ERR("%s: send cmd C.%u to C.%u failed (%d)\n", __func__, core_1_id, core_2_id, ret);
                    goto resume;
                }

                /* simulate core 2 */
                g_local_core_id = core_2_id;
                cc_get_core_cmd(core_1_id, &get_cmd);

                /* check send / get command buffer should same */
                ret = memcmp(&send_cmd, &get_cmd, sizeof(CC_CMD));
                if (0 != ret) {
                    DBG_ERR("%s: ipc compare not match (%u:%u:%u) (%u:%u:%u)\n",
                            __func__, send_cmd.cmd_buf[0], send_cmd.cmd_buf[1], send_cmd.cmd_buf[2],
                                      get_cmd.cmd_buf[0], get_cmd.cmd_buf[1], get_cmd.cmd_buf[2]);
                    ret = CC_ER_PARM;
                    goto resume;
                }
            }
        }
    }


    /* Extended test */
#ifdef CONFIG_NVT_CC_EXT
    for (idx = 0; idx < (unsigned int)test_times; idx++) {
        CC_ULONG reg_ofs[CC_CORE_MAX] = {0};
        CC_U32 test_data[20];
        CC_U32 verify_data[20] = {0};
        CC_U32 test_len[CC_CORE_MAX];

        for (core_1_id = CC_CORE_CPU1; core_1_id <= CC_CORE_MAX; core_1_id++) {
            /* init data */
            g_local_core_id = core_1_id;
            test_len[core_1_id - 1] = sizeof(test_data) / sizeof(CC_U32);
            ret = cc_extbuf_set_data(&reg_ofs[core_1_id - 1], test_data, &test_len[core_1_id - 1]);
            if (CC_ER_OK != ret) {
                DBG_ERR("%s: send ext cmd C.%u failed (%d)\n", __func__, core_1_id, ret);
                goto resume;
            }
        }

        /* sanity check */
        for (core_1_id = CC_CORE_CPU1; core_1_id <= CC_CORE_MAX; core_1_id++) {
            if (test_len[core_1_id - 1] != sizeof(test_data) / sizeof(CC_U32)) {
                CC_ULONG extbuf_addrx[CC_CORE_MAX];
                CC_U32 extbuf_size_p_core;
                ret = cc_extbuf_range(extbuf_addrx, CC_CORE_MAX, &extbuf_size_p_core);
                if (CC_ER_OK != ret) {
                    DBG_ERR("extended buffer find range failed\n");
                    return ret;
                }
                if (((extbuf_size_p_core / sizeof(CC_U32)) - 1) != test_len[core_1_id - 1]) {
                    DBG_ERR("%s: extended buffer send data not match (%u:%u)\n", __func__, ((extbuf_size_p_core / sizeof(CC_U32)) - 1), test_len[core_1_id - 1]);
                    goto resume;
                }
            }
        }
        
        for (core_1_id = CC_CORE_CPU1; core_1_id <= CC_CORE_MAX; core_1_id++) {
            memset(verify_data, 0, sizeof(verify_data));
            g_local_core_id = core_1_id;
            ret = cc_extbuf_get_data(reg_ofs[core_1_id - 1], verify_data, test_len[core_1_id - 1]);
            if (CC_ER_OK != ret) {
                DBG_ERR("%s: recv ext cmd C.%u failed (%d)\n", __func__, core_1_id, ret);
                goto resume;
            }

            /* check send / get command buffer should same */
            ret = memcmp(&test_data, &verify_data, (sizeof(CC_U32) * test_len[core_1_id - 1]));
            if (0 != ret) {
                DBG_ERR("%s: ipc compare not match (%d)\n", __func__, ret);
                ret = CC_ER_PARM;
                goto resume;
            }
        }
    }
#endif

resume:
    /** @note restore CC_DEV setting */ {
        loc_cpu(flags);
        _REGIOBASE = old_regiobase;
        g_cc_cmdbuf_addr = old_cmdbuf_addr;
        g_cc_cmdbuf_len = old_cmdbuf_len;
        g_local_core_id = old_local_core_id;
        unl_cpu(flags);
    }

    /* enable interrupt to resume to normal flow*/
    if (CC_ER_OK != cc_en_int()) {
        DBG_ERR("%s: cc open failed\n", __func__);
    }

    return ret;
}
#else
CC_ER nvt_cc_test(long test_times)
{
    (void)test_times;
    DBG_ERR("CONFIG_NVT_CC_TEST is not enabled\n");
    return E_NOSPT;
}
#endif //CONFIG_NVT_CC_TEST

/*
EXPORT_SYMBOL(nvt_cc_config);
EXPORT_SYMBOL(nvt_cc_isr);
EXPORT_SYMBOL(nvt_cc_ist);
EXPORT_SYMBOL(nvt_cc_open);
EXPORT_SYMBOL(nvt_cc_close);
*/
EXPORT_SYMBOL(cc_register_cb_handler);
EXPORT_SYMBOL(cc_send_core_cmd);
EXPORT_SYMBOL(cc_get_core_cmd);
EXPORT_SYMBOL(cc_corex_ack_cmd);
EXPORT_SYMBOL(cc_corex_send_cmd);
EXPORT_SYMBOL(cc_hwlock_resource);
EXPORT_SYMBOL(cc_hwunlock_resource);
EXPORT_SYMBOL(cc_set_reg);
EXPORT_SYMBOL(cc_set_cmdbuf_addr);
EXPORT_SYMBOL(cc_extbuf_set_data);
EXPORT_SYMBOL(cc_extbuf_get_data);
