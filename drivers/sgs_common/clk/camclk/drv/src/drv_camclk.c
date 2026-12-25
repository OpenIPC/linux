/*
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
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
 *
 */

#define DRV_CAMCLK_C
#if defined(CAM_OS_RTK)
#include <string.h>
#endif
#include "cam_os_wrapper.h"
#include "drv_camclk_st.h"
#include "drv_camclk.h"
#include "drv_camclk_Api.h"
#include "hal_camclk.h"
#ifdef CONFIG_SYSDESC_SUPPORT
#include <drv_sysdesc.h>
#endif
#if defined(CONFIG_POWER_MANAG_SUPPORT)
#include <initcall.h>
#include <drv_power_manag.h>
#endif

#define CID_HANDLER_MUGIC         0x28520000
#define CAMCLK_HANDLER_ENTRY_SIZE (sizeof(CAMCLK_Handler))
u16 gu16HandlerCnt;
#if defined(CONFIG_POWER_MANAG_SUPPORT)
CAM_OS_LIST_HEAD(ClkSTRListHead);
#endif
CAM_OS_LIST_HEAD(gstClkListHead);
#ifdef CONFIG_SGS_CLK_OS_MANAGE

CAM_OS_LIST_HEAD(ccfsyncListHead);
u32 gu32TotalSyncCnt = 0;
#endif
CamOsMemCache_t gstPoolCfg = NULL;
HalCamClkTopClk_t __attribute__((aligned(DATA_CACHE_ENTRY_SIZE))) gstCamClkTopCurrent[HAL_CAMCLK_SRC_Id_MAX];
HalCamClkTopClk_t *gCamClkTopCurrent = gstCamClkTopCurrent;
u32                gCamClkMaxRate[HAL_CAMCLK_SRC_Id_MAX];
u32                gstCamClkEnableCount[HAL_CAMCLK_SRC_Id_MAX] = {0};

u32                 ccf_init_flag;
extern CamOsMutex_t interos_clk_mutex;

void _DrvCamClkCheckUnregisterHandler(void)
{
    struct CamOsListHead_t *pos;
    CAMCLK_Handler *        pCfg;

    CAM_OS_LIST_FOR_EACH(pos, &gstClkListHead)
    {
        pCfg = CAM_OS_LIST_ENTRY(pos, CAMCLK_Handler, stList);
        CAMCLKERR("[%s @ %d] %s Clk_Id:%d bEn:%hhd\n", __FUNCTION__, __LINE__, pCfg->pDevName, pCfg->u32ClkId,
                  pCfg->bEnable);
        CamClkUnregister((void *)pCfg);
    }
}
CAMCLK_RET_e _CamClkCheckHandlerLegal(CAMCLK_Handler *pCheckp)
{
    struct CamOsListHead_t *pos;
    CAMCLK_Handler *        pCfg;

    CAM_OS_LIST_FOR_EACH(pos, &gstClkListHead)
    {
        pCfg = CAM_OS_LIST_ENTRY(pos, CAMCLK_Handler, stList);
        if (pCheckp == pCfg)
        {
            CAMCLKERR("[%s @ %d] ALLOCATE Handler pool is crash!!!. same as %s Clk_Id:%d bEn:%hhd\n", __FUNCTION__,
                      __LINE__, pCfg->pDevName, pCfg->u32ClkId, pCfg->bEnable);
            return CAMCLK_RET_FAIL;
        }
    }
    CAMCLKDBG("[%s @ %d] ALLOCATE Handler pool is ok. @:%p\n", __FUNCTION__, __LINE__, pCheckp);
    return CAMCLK_RET_OK;
}

void CamClkMaxRateInit(void)
{
    u32 u32Index;

    for (u32Index = 0; u32Index < HAL_CAMCLK_SRC_Id_MAX; u32Index++)
    {
        gCamClkMaxRate[u32Index] = (~0UL);
    }

    for (u32Index = 0; u32Index < (sizeof(gCamClkOdInfo) / sizeof(HalCamClkOdInfo_t)); u32Index++)
    {
        gCamClkMaxRate[gCamClkOdInfo[u32Index].u16Id] = gCamClkOdInfo[u32Index].u32NonOdRate;
    }
}
//================================================================================
CAMCLK_RET_e CamClkInit(void)
{
    CAMCLK_RET_e enRet = CAMCLK_RET_OK;

    CAMCLKINFO("[%s @ %d]\n", __FUNCTION__, __LINE__);
    // coverity[array_free]
    if (CamOsMemCacheCreate(&gstPoolCfg, "CAMCLK_POOL", CAMCLK_HANDLER_ENTRY_SIZE, 0))
    {
        CAMCLKERR("[%s @ %d] ALLOCATE Handler pool fail.\n", __FUNCTION__, __LINE__);
        return CAMCLK_RET_FAIL;
    }
    DrvCamClkImplInit();
    gu16HandlerCnt = 0;
    CamClkMaxRateInit();
    return enRet;
}
CAMCLK_RET_e CamClkDeinit(void)
{
    CAMCLK_RET_e enRet = CAMCLK_RET_OK;
    CAMCLKINFO("[%s @ %d]\n", __FUNCTION__, __LINE__);
    DrvCamClkImplDeinit();
    if (gu16HandlerCnt != 0)
    {
        CAMCLKERR("[%s @ %d] There are ctx w/o Unregister!!. Maybe Memory leak.\n", __FUNCTION__, __LINE__);
        _DrvCamClkCheckUnregisterHandler();
    }
    CamOsMemCacheDestroy(&gstPoolCfg);

    return enRet;
}
u32 CamClkParentGet(u32 u32ClkId)
{
    DrvCamClkGetParent_t stParentCfg;

    stParentCfg.u32Id = u32ClkId;
    DrvCamClkImplGetParent((void *)&stParentCfg);
    CAMCLKINFO("[%s]Camclk%d get parent:%d\n", __FUNCTION__, u32ClkId, (u32)stParentCfg.u32ParentId);
    return (u32)stParentCfg.u32ParentId;
}
CAMCLK_RET_e DrvCamClkResume(void)
{
    CAMCLK_RET_e               enRet = CAMCLK_RET_OK;
    struct CamOsListHead_t *   pos;
    CAMCLK_Handler *           pCfg;
    DrvCamClkSetParent_t       stCfg;
    DrvCamClkSetAdjRoundRate_t stAdjCfg;

    CAM_OS_LIST_FOR_EACH(pos, &gstClkListHead)
    {
        pCfg = CAM_OS_LIST_ENTRY(pos, CAMCLK_Handler, stList);
        if (gCamClkSrcNode[pCfg->u32ClkId].u8ClkType == HAL_CAMCLK_TYPE_COMPLEX)
        {
            stAdjCfg.u32Id       = pCfg->u32ClkId;
            stAdjCfg.u32Freq     = pCfg->u32RoundRate;
            stAdjCfg.u32ParentId = pCfg->u32CurrentParent;
            enRet                = DrvCamClkImplSetAdjustRate(&stAdjCfg);
        }
        else if (gCamClkSrcNode[pCfg->u32ClkId].u8ClkType == HAL_CAMCLK_TYPE_COMPOSITE)
        {
            stCfg.u32Id         = pCfg->u32ClkId;
            stCfg.u32ParentId   = pCfg->u32CurrentParent;
            stCfg.u32ParentFreq = 0;
            enRet               = DrvCamClkImplSetParent(&stCfg);
        }
    }
    DrvCamClkImplRestoreClk();
    return enRet;
}
CAMCLK_RET_e CamClkRegister(u8 *pDevName, u32 u32ClkId, void **pvHandlerId)
{
    CAMCLK_RET_e            enRet     = CAMCLK_RET_OK;
    static u8               u8RollNum = 0;
    CAMCLK_Handler *        pCfg      = NULL;
    CAMCLK_Handler *        pCfg_l    = NULL;
    struct CamOsListHead_t *pos;
    DrvCamClkGetAllParent_t stParent;
    void *                  pvHandlerId_Parent;
    u16                     index;
    u8                      bEnable;
#ifdef CONFIG_SGS_CLK_OS_MANAGE
    CAMCLK_Sync *pSync = NULL;
#endif

    CAMCLKINFO("[%s @ %d] Dev:%s CID:%d\n", __FUNCTION__, __LINE__, pDevName, u32ClkId);
    if (gCamClkTopCurrent)
    {
        pCfg = CamOsMemCacheAlloc(&gstPoolCfg);
        if (pCfg)
        {
            pCfg->u32ClkId = u32ClkId;
            CAM_OS_LIST_FOR_EACH(pos, &gstClkListHead)
            {
                pCfg_l = CAM_OS_LIST_ENTRY(pos, CAMCLK_Handler, stList);
                if (pCfg == pCfg_l)
                {
                    CAMCLKERR("[%s @ %d] ALLOCATE Handler pool is crash!!!. same as %s Clk_Id:%d bEn:%hhd\n",
                              __FUNCTION__, __LINE__, pCfg->pDevName, pCfg->u32ClkId, pCfg->bEnable);
                    enRet        = CAMCLK_RET_FAIL;
                    *pvHandlerId = 0;
                    return enRet;
                }
                if (pCfg->u32ClkId == pCfg_l->u32ClkId)
                {
                    CAMCLKINFO("[%s @ %d] %s Clk_Id:%d Handler is already register!!!\n", __FUNCTION__, __LINE__,
                               pCfg->pDevName, pCfg->u32ClkId);
                    pCfg_l->u32RegisterCount++;
                    CamOsMemCacheFree(&gstPoolCfg, (void *)pCfg);
                    *pvHandlerId = (void *)pCfg_l;
                    CAMCLKINFO("[%s @ %d] register count:%d\n", __FUNCTION__, __LINE__, pCfg_l->u32RegisterCount);
                    return enRet;
                }
            }
            pCfg->u32RegisterCount++;
            CAMCLKINFO("[%s @ %d] register count:%d\n", __FUNCTION__, __LINE__, pCfg->u32RegisterCount);
            gu16HandlerCnt++;
            *pvHandlerId       = (void *)pCfg;
            pCfg->u32HandlerId = (CID_HANDLER_MUGIC | u8RollNum | (pCfg->u32ClkId << 8));
            u8RollNum++;
            pCfg->u32ClkId = u32ClkId;
#ifdef CONFIG_SGS_CLK_OS_MANAGE
            if (!ccf_init_flag)
            {
                pSync = CamOsMemCacheAlloc(&gstPoolCfg);
                if (!pSync)
                {
                    CAMCLKERR("[%s @ %d] ALLOCATE FAIL!!!. same as %s Clk_Id:%d\n", __FUNCTION__, __LINE__,
                              pCfg->pDevName, pCfg->u32ClkId);
                    enRet = CAMCLK_RET_FAIL;
                    return enRet;
                }
                pSync->u32ClkId = u32ClkId;
            }
#endif
            strcpy((char *)pCfg->pDevName, (char *)pDevName);
            DrvCamClkImplGetHwOnOff(pCfg->u32ClkId, &bEnable);
            pCfg->bEnable             = bEnable;
            pCfg->u32RoundRate        = CamClkRateGet(u32ClkId);
            pCfg->u32CurrentParent    = CamClkParentGet(u32ClkId);
            pCfg->u32CurrentShift     = 0;
            pCfg->attribute.u32Parent = 0;
            CAM_CLK_LOCK_SEM();
#ifdef CONFIG_SGS_CLK_OS_MANAGE
            if (!ccf_init_flag)
            {
                if (strncmp((char *)pDevName, "parent", 6))
                {
                    CAM_OS_LIST_ADD_TAIL(&(pSync->stList), &ccfsyncListHead);
                    gu32TotalSyncCnt++;
                }
            }
#endif
            CAM_OS_LIST_ADD_TAIL(&(pCfg->stList), &gstClkListHead);
            CAM_CLK_UNLOCK_SEM();
        }
        else
        {
            enRet        = CAMCLK_RET_FAIL;
            *pvHandlerId = 0;
            CAMCLKERR("[%s @ %d] ALLOCATE Handler pool fail.\n", __FUNCTION__, __LINE__);
        }
        stParent.u32Id = u32ClkId;
        DrvCamClkImplGetIdAllParent(&stParent);
        for (index = 0; index < stParent.u32ParentCount; index++)
        {
            CamClkRegister((u8 *)"parent", stParent.u32ParentId[index], &pvHandlerId_Parent);
            pCfg->Parent_handler[index] = pvHandlerId_Parent;
        }
    }
    else
    {
        enRet        = CAMCLK_RET_FAIL;
        *pvHandlerId = 0;
        CAMCLKERR("[%s @ %d] W/O Init!!.\n", __FUNCTION__, __LINE__);
    }
    // coverity[leaked_storage]
    CAMCLKINFO("[%s]Camclk%d register done!\n", __FUNCTION__, u32ClkId);
    return enRet;
}
CAMCLK_RET_e CamClkUnregister(void *pvHandlerId)
{
    CAMCLK_RET_e            enRet = CAMCLK_RET_OK;
    CAMCLK_Handler *        pCtx  = (CAMCLK_Handler *)pvHandlerId;
    DrvCamClkGetAllParent_t stParent;
    u16                     index;

    CAMCLKINFO("[%s]Camclk%d unregister\n", __FUNCTION__, pCtx->u32ClkId);

    if (pCtx->u32RegisterCount == 0)
    {
        enRet = CAMCLK_RET_FAIL;
        CAMCLKERR("[%s @ %d] Clk_Id: %d already free.\n", __FUNCTION__, __LINE__, pCtx->u32ClkId);
        return enRet;
    }
    if (pCtx->u32RegisterCount == 1)
    {
        if (pCtx && ((pCtx->u32HandlerId & CID_HANDLER_MUGIC) == CID_HANDLER_MUGIC))
        {
            pCtx->u32HandlerId = 0;
            if (pCtx->bEnable)
            {
                CAMCLKWARN("[%s @ %d] W/O Disable Dev:%s CID:%d\n", __FUNCTION__, __LINE__, pCtx->pDevName,
                           pCtx->u32ClkId);
            }
            else
            {
                CAMCLKINFO("[%s @ %d] Dev:%s CID:%d\n", __FUNCTION__, __LINE__, pCtx->pDevName, pCtx->u32ClkId);
            }

            stParent.u32Id = pCtx->u32ClkId;
            DrvCamClkImplGetIdAllParent(&stParent);
            for (index = 0; index < stParent.u32ParentCount; index++)
            {
                CamClkUnregister(pCtx->Parent_handler[index]);
            }

            CAM_CLK_LOCK_SEM();
            CAM_OS_LIST_DEL(&(pCtx->stList));
            CAM_CLK_UNLOCK_SEM();
            CAMCLKINFO("[%s @ %d] free Clk_Id: %d!\n", __FUNCTION__, __LINE__, pCtx->u32ClkId);
            pCtx->u32RegisterCount--;
            CamOsMemCacheFree(&gstPoolCfg, pCtx);
            if (gu16HandlerCnt)
            {
                gu16HandlerCnt--;
            }
            return enRet;
        }
        else
        {
            enRet = CAMCLK_RET_FAIL;
            CAMCLKERR("[%s @ %d] Handler Not exist.\n", __FUNCTION__, __LINE__);
            return enRet;
        }
    }
    CAMCLKDBG("[%s @ %d] register count:%d\n", __FUNCTION__, __LINE__, pCtx->u32RegisterCount);
    pCtx->u32RegisterCount--;
    return enRet;
}

CAMCLK_RET_e CamClkAttrGet(void *pvHandlerId, CAMCLK_Get_Attribute *pCfg)
{
    CAMCLK_RET_e            enRet = CAMCLK_RET_OK;
    DrvCamClkGetAllParent_t stParent;
    DrvCamClkSetParent_t    stCfg;
    u16                     stShift;
    CAMCLK_Handler *        pCtx = (CAMCLK_Handler *)pvHandlerId;

    if (pCtx && ((pCtx->u32HandlerId & CID_HANDLER_MUGIC) == CID_HANDLER_MUGIC))
    {
        pCfg->u32Rate          = CamClkRateGet(pCtx->u32ClkId);
        pCfg->u32CurrentParent = CamClkParentGet(pCtx->u32ClkId);
        stCfg.u32Id            = pCtx->u32ClkId;
        stCfg.u32ParentId      = pCfg->u32CurrentParent;
        DrvCamClkImplGetShift(&stCfg, &stShift);
        pCfg->u32CurrentShift = stShift;

        CAMCLKINFO("[%s @ %d] ClkId = %d Rate:%u\n", __FUNCTION__, __LINE__, (u32)pvHandlerId, pCfg->u32Rate);
        stParent.u32Id = pCtx->u32ClkId;
        DrvCamClkImplGetIdAllParent(&stParent);
        pCfg->u32NodeCount = stParent.u32ParentCount;
        memcpy(pCfg->u32Parent, stParent.u32ParentId, pCfg->u32NodeCount * sizeof(HalCamClkSrcId_e));
    }
    else
    {
        enRet = CAMCLK_RET_FAIL;
        CAMCLKERR("[%s @ %d] Handler Not exist.\n", __FUNCTION__, __LINE__);
    }
    CAMCLKINFO("[%s]Camclk%d Rate:%u, Current Parent:%d, Node Count:%d\n", __FUNCTION__, pCtx->u32ClkId, pCfg->u32Rate,
               pCfg->u32CurrentParent, pCfg->u32NodeCount);
    return enRet;
}
CAMCLK_RET_e CamClkGetOnOff(void *pvHandlerId, u8 *pbEn)
{
    CAMCLK_RET_e    enRet   = CAMCLK_RET_OK;
    CAMCLK_Handler *pCtx    = (CAMCLK_Handler *)pvHandlerId;
    u8              bEnable = 0;

    if (pCtx && ((pCtx->u32HandlerId & CID_HANDLER_MUGIC) == CID_HANDLER_MUGIC))
    {
        DrvCamClkImplGetHwOnOff(pCtx->u32ClkId, &bEnable);
        *pbEn = bEnable;
        CAMCLKINFO("[%s @ %d] ClkId = %d OnOff:%hhu\n", __FUNCTION__, __LINE__, (u32)pvHandlerId, *pbEn);
    }
    else
    {
        enRet = CAMCLK_RET_FAIL;
        CAMCLKERR("[%s @ %d] Handler Not exist.\n", __FUNCTION__, __LINE__);
    }
    CAMCLKINFO("[%s]Camclk%d Enable State:%d\n", __FUNCTION__, pCtx->u32ClkId, bEnable);
    return enRet;
}

CAMCLK_RET_e CamClkAttrSet(void *pvHandlerId, CAMCLK_Set_Attribute *pCfg)
{
    CAMCLK_RET_e                  enRet = CAMCLK_RET_OK;
    DrvCamClkSetParent_t          stCfg;
    DrvCamClkGetRoundRateParent_t stRoundCfg;
    DrvCamClkSetAdjRoundRate_t    stAdjCfg;
    CAMCLK_Handler *              pCtx  = (CAMCLK_Handler *)pvHandlerId;
    u16                           shift = 0;

#ifdef CONFIG_SGS_CLK_OS_MANAGE
    if (ccf_init_flag)
    {
        if (pCfg->eSetType == CAMCLK_SET_ATTR_RATE)
        {
            CAMCLKINFO("[%s]Camclk%d set rate: %d Hz\n", __FUNCTION__, pCtx->u32ClkId, pCfg->attribute.u32Rate);

            CamOsMutexLock(&interos_clk_mutex);
            CamInterOsSignal(INTEROS_R2L_CLK_SET_RATE, pCtx->u32ClkId, pCfg->attribute.u32Rate, 0, NULL);
            CamOsMutexUnlock(&interos_clk_mutex);
        }
        else if (pCfg->eSetType == CAMCLK_SET_ATTR_PARENT)
        {
            stCfg.u32Id       = pCtx->u32ClkId;
            stCfg.u32ParentId = pCfg->attribute.u32Parent;
            CAMCLKINFO("[%s]Camclk%d stCfg.u32ParentId is %d\n", __FUNCTION__, pCtx->u32ClkId, stCfg.u32ParentId);
            DrvCamClkImplGetShift(&stCfg, &shift);
            CAMCLKINFO("[%s]Camclk%d set parent[%d]\n", __FUNCTION__, pCtx->u32ClkId, shift);

            CamOsMutexLock(&interos_clk_mutex);
            CamInterOsSignal(INTEROS_R2L_CLK_SET_PARENT, pCtx->u32ClkId, shift, 0, NULL);
            CamOsMutexUnlock(&interos_clk_mutex);
        }
        return enRet;
    }
    else
    {
        CAMCLKOSDBG("[%s]Camclk%d\n", __FUNCTION__, pCtx->u32ClkId);
    }
#endif

    if (pCtx && ((pCtx->u32HandlerId & CID_HANDLER_MUGIC) == CID_HANDLER_MUGIC))
    {
        CAM_CLK_LOCK_SEM();
        CAM_OS_LIST_DEL(&(pCtx->stList));
        CAM_OS_LIST_ADD_TAIL(&(pCtx->stList), &gstClkListHead);
        CAM_CLK_UNLOCK_SEM();
        if (pCfg->eSetType == CAMCLK_SET_ATTR_RATE)
        {
            CAMCLKINFO("[%s @ %d] HandlerId = %p RoundType:%d Rate=%u\n", __FUNCTION__, __LINE__, pvHandlerId,
                       pCfg->eRoundType, pCfg->attribute.u32Rate);
            stRoundCfg.u32Freq = pCfg->attribute.u32Rate;
            stRoundCfg.u32Id   = pCtx->u32ClkId;
            stRoundCfg.enType  = pCfg->eRoundType;
            if (gCamClkSrcNode[pCtx->u32ClkId].u8ClkType == HAL_CAMCLK_TYPE_COMPLEX)
            {
                DrvCamClkImplGetAdjustRoundRate(&stRoundCfg);
            }
            else
            {
                enRet = DrvCamClkImplGetRoundRateParent(&stRoundCfg);
            }

            if (enRet)
            {
                CAMCLKERR("[%s @ %d] GetRoundRate FAIL.\n", __FUNCTION__, __LINE__);
                goto ReturnBack;
            }
        }
        stCfg.u32Id = pCtx->u32ClkId;
        if (pCfg->eSetType == CAMCLK_SET_ATTR_RATE)
        {
            if (gCamClkSrcNode[pCtx->u32ClkId].u8ClkType == HAL_CAMCLK_TYPE_COMPLEX)
            {
                stAdjCfg.u32Id     = pCtx->u32ClkId;
                pCtx->u32RoundRate = stAdjCfg.u32Freq = stRoundCfg.u32RetFreq;
                pCtx->u32CurrentParent = stAdjCfg.u32ParentId = stRoundCfg.u32ParentId;
                enRet                                         = DrvCamClkImplSetAdjustRate(&stAdjCfg);
                goto ReturnBack;
            }
            else
            {
                pCtx->u32CurrentParent = stCfg.u32ParentId = stRoundCfg.u32ParentId;
                pCtx->attribute.u32Rate                    = pCfg->attribute.u32Rate;
                pCtx->u32RoundRate = stCfg.u32ParentFreq = stRoundCfg.u32RetFreq;
                if (pCtx->u32RoundRate > gCamClkMaxRate[pCtx->u32ClkId])
                {
                    CAMCLKERR("[%s @ %d] Exceeding MaxRate: %u\n", __FUNCTION__, __LINE__,
                              gCamClkMaxRate[pCtx->u32ClkId]);
                    goto ReturnBack;
                }
                stCfg.u8Denominator = stRoundCfg.u8Denominator;
                stCfg.u8Numerator   = stRoundCfg.u8Numerator;
                CAMCLKINFO("[%s @ %d] ClkId = %d New Parent:%d\n", __FUNCTION__, __LINE__, pCtx->u32ClkId,
                           stCfg.u32ParentId);
            }
        }
        else
        {
            CAMCLKINFO("[%s @ %d] ClkId = %d Parent:%d\n", __FUNCTION__, __LINE__, pCtx->u32ClkId,
                       pCfg->attribute.u32Parent);
            pCtx->attribute.u32Parent = stCfg.u32ParentId = pCfg->attribute.u32Parent;
            if (CamClkRateGet(stCfg.u32ParentId) > gCamClkMaxRate[pCtx->u32ClkId])
            {
                CAMCLKERR("[%s @ %d] Exceeding MaxRate: %u\n", __FUNCTION__, __LINE__, gCamClkMaxRate[pCtx->u32ClkId]);
                goto ReturnBack;
            }
            stCfg.u32ParentFreq = 0;
            stCfg.u8Denominator = 0;
        }
        enRet = DrvCamClkImplSetParent(&stCfg);
        if (enRet == CAMCLK_RET_OK && pCfg->eSetType == CAMCLK_SET_ATTR_PARENT)
        {
            pCtx->u32RoundRate     = CamClkRateGet(pCtx->u32ClkId);
            pCtx->u32CurrentParent = stCfg.u32ParentId = CamClkParentGet(pCtx->u32ClkId);
        }
        DrvCamClkImplGetShift(&stCfg, &shift);
        pCtx->u32CurrentShift = shift;
        CAMCLKINFO("[%s]Camclk%d ATTRSET, roundrate:%d, currentparent:%d, currentshift:%d\n", __FUNCTION__,
                   pCtx->u32ClkId, pCtx->u32RoundRate, pCtx->u32CurrentParent, pCtx->u32CurrentShift);
    }
    else
    {
        enRet = CAMCLK_RET_FAIL;
        CAMCLKERR("[%s @ %d] Handler Not exist.\n", __FUNCTION__, __LINE__);
    }
ReturnBack:
    return enRet;
}

CAMCLK_RET_e CamClkSetOnOff(void *pvHandlerId, u8 bEn)
{
    CAMCLK_RET_e        enRet = CAMCLK_RET_OK;
    DrvCamClkSetOnOff_t stCfg;
    CAMCLK_Handler *    pCtx = (CAMCLK_Handler *)pvHandlerId;

#ifdef CONFIG_SGS_CLK_OS_MANAGE
    if (ccf_init_flag)
    {
        CAMCLKINFO("[%s]Camclk%d enable state is %d\n", __FUNCTION__, pCtx->u32ClkId, bEn);
        CamOsMutexLock(&interos_clk_mutex);
        CamInterOsSignal(INTEROS_R2L_CLK_SET_EN, pCtx->u32ClkId, bEn, 0, NULL);
        CamOsMutexUnlock(&interos_clk_mutex);

        return enRet;
    }
    else
    {
        CAMCLKOSDBG("[%s]Camclk%d\n", __FUNCTION__, pCtx->u32ClkId);
    }
#endif

    CAMCLKINFO("[%s @ %d] Handler = %p bEn = %hhd\n", __FUNCTION__, __LINE__, pvHandlerId, bEn);
    if (pCtx && ((pCtx->u32HandlerId & CID_HANDLER_MUGIC) == CID_HANDLER_MUGIC))
    {
        if (bEn == 0 && gstCamClkEnableCount[pCtx->u32ClkId] == 0)
        {
            if (bEn == 0)
            {
                enRet = CAMCLK_RET_FAIL;
                CAMCLKERR("[%s @ %d] %s Handler not enable once.\n", __FUNCTION__, __LINE__, pCtx->pDevName);
                return enRet;
            }
        }
        else if ((bEn == 1 && gstCamClkEnableCount[pCtx->u32ClkId] == 0)
                 || (bEn == 0 && gstCamClkEnableCount[pCtx->u32ClkId] == 1))
        {
            CAM_CLK_LOCK_SEM();
            CAM_OS_LIST_DEL(&(pCtx->stList));
            CAM_OS_LIST_ADD_TAIL(&(pCtx->stList), &gstClkListHead);
            CAM_CLK_UNLOCK_SEM();
            pCtx->bEnable = stCfg.bEn = bEn;
            stCfg.u32Id               = pCtx->u32ClkId;
            enRet                     = DrvCamClkImplSetOnOff(&stCfg);
        }
        if (bEn)
        {
            gstCamClkEnableCount[pCtx->u32ClkId]++;
        }
        else
        {
            gstCamClkEnableCount[pCtx->u32ClkId]--;
        }
    }
    else
    {
        enRet = CAMCLK_RET_FAIL;
        CAMCLKERR("[%s @ %d] Handler Not exist.\n", __FUNCTION__, __LINE__);
    }

    return enRet;
}
u32 CamClkRateGet(u32 u32ClkId)
{
    DrvCamClkGetRate_t stCfg;

    stCfg.u32Id = u32ClkId;
    DrvCamClkImplGetRate(&stCfg);
    CAMCLKINFO("[%s @ %d] ClkId = %d Rate:%u\n", __FUNCTION__, __LINE__, u32ClkId, stCfg.u32Freq);

    return stCfg.u32Freq;
}

u32 CamClkRoundRateGet(void *pvHandlerId, CAMCLK_Set_Attribute *pCfg)
{
    DrvCamClkGetRoundRateParent_t stRoundCfg;
    CAMCLK_Handler *              pCtx = (CAMCLK_Handler *)pvHandlerId;

    stRoundCfg.u32Freq = pCfg->attribute.u32Rate;
    stRoundCfg.u32Id   = pCtx->u32ClkId;
    stRoundCfg.enType  = pCfg->eRoundType;
    if (gCamClkSrcNode[pCtx->u32ClkId].u8ClkType == HAL_CAMCLK_TYPE_COMPLEX)
    {
        DrvCamClkImplGetAdjustRoundRate(&stRoundCfg);
    }
    else
    {
        DrvCamClkImplGetRoundRateParent(&stRoundCfg);
    }

    CAMCLKINFO("[%s @ %d] ClkId = %d Round Parent:%d Round Rate: %u\n", __FUNCTION__, __LINE__, pCtx->u32ClkId,
               stRoundCfg.u32ParentId, stRoundCfg.u32RetFreq);

    return stRoundCfg.u32RetFreq;
}

u32 CamClkDfsConfigSet(void *pvHandlerId)
{
    CAMCLK_RET_e enRet = CAMCLK_RET_OK;
    u8 p8Numerator;
    u8 p8Denominator;

    CAMCLK_Handler *pCtx = (CAMCLK_Handler *)pvHandlerId;
    p8Numerator = pCtx->u8Numerator;
    p8Denominator = pCtx->u8Denominator;
    p8Numerator = (32 * p8Numerator)/p8Denominator -1;
    p8Denominator = 32;
    DrvCamClkDfsSet(pCtx->u32ClkId, p8Numerator, p8Denominator);
    CAMCLKDBG("[%s @ %d] pCtx->u8Numerator = %d pCtx->u8Denominator = %d\n", __FUNCTION__, __LINE__, pCtx->u8Numerator, pCtx->u8Denominator);

    return enRet;
}

u32 CamClkDfsConfigGet(void *pvHandlerId)
{
    CAMCLK_RET_e enRet = CAMCLK_RET_OK;
    u8           p8Numerator;
    u8           p8Denominator;

    CAMCLK_Handler *pCtx = (CAMCLK_Handler *)pvHandlerId;
    enRet                = DrvCamClkDfsHwGet(pCtx->u32ClkId, &p8Numerator, &p8Denominator);
    pCtx->u8Numerator    = p8Numerator;
    pCtx->u8Denominator  = p8Denominator;
    CAMCLKDBG("[%s @ %d] pCtx->u8Numerator = %d pCtx->u8Denominator = %d\n", __FUNCTION__, __LINE__, pCtx->u8Numerator,
              pCtx->u8Denominator);

    return enRet;
}

u32 CamClkDfsConfigClr(void *pvHandlerId)
{
    CAMCLK_RET_e    enRet = CAMCLK_RET_OK;
    CAMCLK_Handler *pCtx  = (CAMCLK_Handler *)pvHandlerId;

    DrvCamClkDfsSet(pCtx->u32ClkId, 0, 0);

    return enRet;
}

CAMCLK_RET_e CamClkOdShiftGet(void *pvHandlerId)
{
    CAMCLK_RET_e    enRet = CAMCLK_RET_OK;
    u8              p8OdShift;
    CAMCLK_Handler *pCtx = (CAMCLK_Handler *)pvHandlerId;

    enRet           = DrvCamClkOdShiftGet(pCtx->u32ClkId, &p8OdShift);
    pCtx->u8OdShift = p8OdShift;

    return enRet;
}

void CamClkMaxRateSet(void *pvHandlerId, u32 u32Rate)
{
    CAMCLK_Handler *pCtx = (CAMCLK_Handler *)pvHandlerId;

    gCamClkMaxRate[pCtx->u32ClkId] = u32Rate;
}

#if defined(CONFIG_POWER_MANAG_SUPPORT)
int drv_clk_suspend(void)
{
    u32                           index;
    u8                            bEnable;
    u8                            p8Numerator;
    u8                            p8Denominator;
    CAMCLK_Handler *              pCfg = NULL;
    DrvCamClkGetParent_t          pstCfg;
    DrvCamClkGetRoundRateParent_t stAdjCfg;
    DrvCamClkGetRate_t            pGetRate;

    for (index = 0; index < HAL_CAMCLK_SRC_Id_MAX; index++)
    {
        if (gCamClkSrcNode[index].u8ClkType == HAL_CAMCLK_TYPE_COMPOSITE
            || gCamClkSrcNode[index].u8ClkType == HAL_CAMCLK_TYPE_COMPLEX)
        {
            pCfg           = CamOsMemCacheAlloc(&gstPoolCfg);
            pCfg->u32ClkId = index;
            DrvCamClkImplGetHwOnOff(pCfg->u32ClkId, &bEnable);
            pCfg->bEnable = bEnable;
            if (gCamClkSrcNode[index].u8ClkType == HAL_CAMCLK_TYPE_COMPOSITE
                && !gCamClkSrcNode[index].attribute.stComposite.u8StrIgnore)
            {
                pstCfg.u32Id = pCfg->u32ClkId;
                DrvCamClkImplGetParent(&pstCfg);
                pCfg->u32CurrentParent = pstCfg.u32ParentId;
                DrvCamClkDfsHwGet(pCfg->u32ClkId, &p8Numerator, &p8Denominator);
                pCfg->u8Numerator   = p8Numerator;
                pCfg->u8Denominator = p8Denominator;
            }
            else if (gCamClkSrcNode[index].u8ClkType == HAL_CAMCLK_TYPE_COMPLEX
                     && !gCamClkSrcNode[index].attribute.stComplex.u8StrIgnore)
            {
                stAdjCfg.u32Id = pGetRate.u32Id = pCfg->u32ClkId;
                DrvCamClkImplGetRate(&pGetRate);
                stAdjCfg.u32Freq = pGetRate.u32Freq;
                DrvCamClkImplGetAdjustRoundRate(&stAdjCfg);
                pCfg->u32RoundRate = stAdjCfg.u32RetFreq;
            }
            else
            {
                CamOsMemCacheFree(&gstPoolCfg, (void *)pCfg);
                continue;
            }
            CAM_OS_LIST_ADD_TAIL(&(pCfg->stList), &ClkSTRListHead);
        }
    }

    return 0;
}

int drv_clk_resume(void)
{
    struct CamOsListHead_t *   pos, *q;
    CAMCLK_Handler *           pCfg = NULL;
    DrvCamClkSetParent_t       pSetParent;
    DrvCamClkSetAdjRoundRate_t pSetRate;

    CAM_OS_LIST_FOR_EACH_SAFE(pos, q, &ClkSTRListHead)
    {
        pCfg = CAM_OS_LIST_ENTRY(pos, CAMCLK_Handler, stList);
        _DrvCamClkImplSetGated(pCfg->u32ClkId, pCfg->bEnable);
        if (gCamClkSrcNode[pCfg->u32ClkId].u8ClkType == HAL_CAMCLK_TYPE_COMPOSITE)
        {
            pSetParent.u32Id         = pCfg->u32ClkId;
            pSetParent.u32ParentId   = pCfg->u32CurrentParent;
            pSetParent.u8Numerator   = pCfg->u8Numerator;
            pSetParent.u8Denominator = pCfg->u8Denominator;
            _DrvCamClkImplSetParent(&pSetParent);
        }
        else
        {
            pSetRate.u32Id   = pCfg->u32ClkId;
            pSetRate.u32Freq = pCfg->u32RoundRate;
            DrvCamClkImplSetAdjustRate(&pSetRate);
        }
        CAM_OS_LIST_DEL(&(pCfg->stList));
        CamOsMemCacheFree(&gstPoolCfg, (void *)pCfg);
    }

    return 0;
}
static power_manag_dev_handle_t g_ClkPowerManagHandle = {0};

static void drv_clk_pm_probe(void)
{
    g_ClkPowerManagHandle.name         = "CAMCLK";
    g_ClkPowerManagHandle.suspend_func = drv_clk_suspend;
    g_ClkPowerManagHandle.resume_func  = drv_clk_resume;
    g_ClkPowerManagHandle.prio         = 0;
    drv_power_manag_register_dev_handle(&g_ClkPowerManagHandle);
}
rtos_device_initcall(drv_clk_pm_probe)
#endif
