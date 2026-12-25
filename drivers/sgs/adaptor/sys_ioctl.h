/*
 * sys_ioctl.h- Sgs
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

#ifndef _SYS_IOCTL_H_
#define _SYS_IOCTL_H_

typedef enum
{
    E_MI_SYS_CMD_INIT,
    E_MI_SYS_CMD_EXIT,
    E_MI_SYS_CMD_BIND_CHN_PORT,
    E_MI_SYS_CMD_BIND_CHN_PORT2,
    E_MI_SYS_CMD_UNBIND_CHN_PORT,
    E_MI_SYS_CMD_GET_BIND_BY_DEST,
    E_MI_SYS_CMD_GET_VERSION,
    E_MI_SYS_CMD_GET_CUR_PTS,
    E_MI_SYS_CMD_INIT_PTS_BASE,
    E_MI_SYS_CMD_SYNC_PTS,
    E_MI_SYS_CMD_MMAP,
    E_MI_SYS_CMD_MUNMAP,
    E_MI_SYS_CMD_VA2PA,
    E_MI_SYS_CMD_SET_REG,
    E_MI_SYS_CMD_GET_REG,
    E_MI_SYS_CMD_SET_CHN_MMA_CONF,
    E_MI_SYS_CMD_GET_CHN_MMA_CONF,
    E_MI_SYS_CMD_CHN_INPUT_PORT_GET_BUF,
    E_MI_SYS_CMD_CHN_INPUT_PORT_PUT_BUF,
    E_MI_SYS_CMD_CHN_OUTPUT_PORT_GET_BUF,
    E_MI_SYS_CMD_CHN_OUTPUT_PORT_PUT_BUF,
    E_MI_SYS_CMD_SET_CHN_OUTPUT_PORT_DEPTH,
    E_MI_SYS_CMD_GET_CHN_OUTPUT_PORT_DEPTH,
    E_MI_SYS_CMD_GET_POLL_PRIVATE_DATA,
    E_MI_SYS_CMD_CHN_PORT_INJECT_BUF,
    E_MI_SYS_MMA_ALLOC,
    E_MI_SYS_MMA_FREE,
    E_MI_SYS_FLUSH_INV_CACHE,
    E_MI_SYS_CMD_READ_UUID,
    E_MI_SYS_CONFIG_PRIVATE_MMA_HEAP,
    E_MI_SYS_MEMSET_PA,
    E_MI_SYS_MEMCPY_PA,
    E_MI_SYS_DMAMEMCPY,
    E_MI_SYS_BUF_FILL_PA,
    E_MI_SYS_BUF_BLIT_PA,
    E_MI_SYS_CMD_PRIV_DEV_CHN_HEAP_ALLOC,
    E_MI_SYS_CMD_PRIV_DEV_CHN_HEAP_FREE,
    E_MI_SYS_CMD_CHN_OUTPUTPORT_LOWLATENCY,
    E_MI_SYS_CMD_CHN_DUP_BUF,
    E_MI_SYS_CMD_CHN_SET_USER_PICTURE,
    E_MI_SYS_CMD_CHN_ENABLE_USER_PICTURE,
    E_MI_SYS_CMD_CHN_DISABLE_USER_PICTURE,
    E_MI_SYS_CMD_SET_CHN_OUTPUT_PORT_USER_FRC,
    E_MI_SYS_CMD_SET_OUTPUT_PORT_BUF_EXT_CONF,
    E_MI_SYS_CMD_SET_INPUT_PORT_FRC,
    E_MI_SYS_CMD_CREATE_CHN_INPUT_DMABUF_ALLOCATOR,
    E_MI_SYS_CMD_DESTROY_CHN_INPUT_DMABUF_ALLOCATOR,
    E_MI_SYS_CMD_CHN_INPUT_PORT_ENQUEUE_DMABUF,
    E_MI_SYS_CMD_CHN_INPUT_PORT_DEQUEUE_DMABUF,
    E_MI_SYS_CMD_CHN_INPUT_PORT_DROP_DMABUF,
    E_MI_SYS_CMD_CREATE_CHN_OUTPUT_DMABUF_ALLOCATOR,
    E_MI_SYS_CMD_DESTROY_CHN_OUTPUT_DMABUF_ALLOCATOR,
    E_MI_SYS_CMD_CHN_OUTPUT_PORT_ENQUEUE_DMABUF,
    E_MI_SYS_CMD_CHN_OUTPUT_PORT_DEQUEUE_DMABUF,
    E_MI_SYS_CMD_CHN_OUTPUT_PORT_DROP_DMABUF,
    E_MI_SYS_CMD_MBX_INIT,
    E_MI_SYS_CMD_MBX_DEINIT,
    E_MI_SYS_CMD_MBX_ENABLE,
    E_MI_SYS_CMD_MBX_DISABLE,
    E_MI_SYS_CMD_MBX_SENDMSG,
    E_MI_SYS_CMD_MBX_RECVMSG,
    E_MI_SYS_CMD_MAX,
} MI_SYS_Cmd_e;

typedef struct MI_SYS_Mmap_s
{
    MI_BOOL  bCache;
    MI_U32   u32Size;
    MI_PTR64 p64VirtualAddress;
    MI_PHY   phyAddr;
} MI_SYS_Mmap_t;

typedef struct MI_SYS_ChnInputPortGetBuf_s
{
    MI_SYS_ChnPort_t  stChnPort;
    MI_SYS_BufConf_t  stBufConf;
    MI_SYS_BufInfo_t  stBufInfo;
    MI_SYS_BUF_HANDLE BufHandle;
    MI_S32            s32TimeOutMs;
    MI_U32            u32ExtraFlags;
} MI_SYS_ChnInputPortGetBuf_t;

typedef struct MI_SYS_ChnInputPortPutBuf_s
{
    MI_SYS_BUF_HANDLE BufHandle;
    MI_SYS_BufInfo_t  stBufInfo;
    MI_BOOL           bDropBuf;
} MI_SYS_ChnInputPortPutBuf_t;

typedef struct MI_SYS_ChnOutputPortGetBuf_s
{
    MI_SYS_ChnPort_t  stChnPort;
    MI_SYS_BufInfo_t  stBufInfo;
    MI_SYS_BUF_HANDLE BufHandle;
    MI_U32            u32TimeoutMs;
    MI_U32            u32ExtraFlags;
} MI_SYS_ChnOutputPortGetBuf_t;

typedef struct MI_SYS_SetChnOutputPortDepth_s
{
    MI_SYS_ChnPort_t stChnPort;
    MI_U32           u32UserFrameDepth;
    MI_U32           u32BufQueueDepth;
} MI_SYS_SetChnOutputPortDepth_t;

typedef struct MI_SYS_GetChnOutputPortDepth_s
{
    MI_SYS_ChnPort_t stChnPort;
    MI_U32           u32UserFrameDepth;
    MI_U32           u32BufQueueDepth;
} MI_SYS_GetChnOutputPortDepth_t;

typedef struct MI_SYS_ChnPortInjectBuf_s
{
    MI_SYS_BUF_HANDLE BufHandle;
    MI_SYS_ChnPort_t  stChnPort;
} MI_SYS_ChnPortInjectBuf_t;

typedef struct MI_SYS_FlushInvCache_s
{
    MI_PTR64 p64VirtualAddress;
    MI_U64   length;
} MI_SYS_FlushInvCache_t;

typedef struct MI_SYS_ChnDupBufHandle_s
{
    MI_SYS_BUF_HANDLE srcBufHandle;
    MI_SYS_BUF_HANDLE dupTargetBufHandle;
} MI_SYS_ChnDupBufHandle_t;

#endif ///_SYS_IOCTL_H_
