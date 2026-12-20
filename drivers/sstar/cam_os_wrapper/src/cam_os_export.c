/*
* cam_os_export.c- Sigmastar
*
* Copyright (c) [2019~2020] SigmaStar Technology.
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


///////////////////////////////////////////////////////////////////////////////
/// @file      cam_os_export.c
/// @brief     Cam OS Export Symbol Source File for Linux Kernel Space
///            Only Include This File in Linux Kernel
///////////////////////////////////////////////////////////////////////////////

#include <linux/module.h>
#include "cam_os_wrapper.h"

EXPORT_SYMBOL(CamOsVersion);
EXPORT_SYMBOL(CamOsPrintf);
EXPORT_SYMBOL(CamOsPrintString);
EXPORT_SYMBOL(CamOsScanf);
EXPORT_SYMBOL(CamOsGetChar);
EXPORT_SYMBOL(CamOsSnprintf);
EXPORT_SYMBOL(CamOsHexdump);
EXPORT_SYMBOL(CamOsMsSleep);
EXPORT_SYMBOL(CamOsUsSleep);
EXPORT_SYMBOL(CamOsMsDelay);
EXPORT_SYMBOL(CamOsUsDelay);
EXPORT_SYMBOL(CamOsGetTimeOfDay);
EXPORT_SYMBOL(CamOsSetTimeOfDay);
EXPORT_SYMBOL(CamOsGetMonotonicTime);
EXPORT_SYMBOL(CamOsTimeDiff);
EXPORT_SYMBOL(CamOsGetTimeInMs);
EXPORT_SYMBOL(CamOsGetJiffies);
EXPORT_SYMBOL(CamOsGetHz);
EXPORT_SYMBOL(CamOsJiffiesToMs);
EXPORT_SYMBOL(CamOsMsToJiffies);
EXPORT_SYMBOL(CamOsJiffiesDiff);
EXPORT_SYMBOL(CamOsThreadCreate);
EXPORT_SYMBOL(CamOsThreadChangePriority);
EXPORT_SYMBOL(CamOsThreadSchedule);
EXPORT_SYMBOL(CamOsThreadWakeUp);
EXPORT_SYMBOL(CamOsThreadJoin);
EXPORT_SYMBOL(CamOsThreadStop);
EXPORT_SYMBOL(CamOsThreadShouldStop);
EXPORT_SYMBOL(CamOsThreadSetName);
EXPORT_SYMBOL(CamOsThreadGetName);
EXPORT_SYMBOL(CamOsThreadGetID);
EXPORT_SYMBOL(CamOsMutexInit);
EXPORT_SYMBOL(CamOsMutexDestroy);
EXPORT_SYMBOL(CamOsMutexLock);
EXPORT_SYMBOL(CamOsMutexTryLock);
EXPORT_SYMBOL(CamOsMutexUnlock);
EXPORT_SYMBOL(CamOsTsemInit);
EXPORT_SYMBOL(CamOsTsemDeinit);
EXPORT_SYMBOL(CamOsTsemUp);
EXPORT_SYMBOL(CamOsTsemDown);
EXPORT_SYMBOL(CamOsTsemDownInterruptible);
EXPORT_SYMBOL(CamOsTsemTimedDown);
EXPORT_SYMBOL(CamOsTsemTryDown);
EXPORT_SYMBOL(CamOsRwsemInit);
EXPORT_SYMBOL(CamOsRwsemDeinit);
EXPORT_SYMBOL(CamOsRwsemUpRead);
EXPORT_SYMBOL(CamOsRwsemUpWrite);
EXPORT_SYMBOL(CamOsRwsemDownRead);
EXPORT_SYMBOL(CamOsRwsemDownWrite);
EXPORT_SYMBOL(CamOsRwsemTryDownRead);
EXPORT_SYMBOL(CamOsRwsemTryDownWrite);
EXPORT_SYMBOL(CamOsSpinInit);
EXPORT_SYMBOL(CamOsSpinLock);
EXPORT_SYMBOL(CamOsSpinUnlock);
EXPORT_SYMBOL(CamOsSpinLockIrqSave);
EXPORT_SYMBOL(CamOsSpinUnlockIrqRestore);
EXPORT_SYMBOL(CamOsWorkQueueCreate);
EXPORT_SYMBOL(CamOsWorkQueueDestroy);
EXPORT_SYMBOL(CamOsWorkQueueAdd);
EXPORT_SYMBOL(CamOsWorkQueueCancel);
EXPORT_SYMBOL(CamOsMemAlloc);
EXPORT_SYMBOL(CamOsMemAllocAtomic);
EXPORT_SYMBOL(CamOsMemCalloc);
EXPORT_SYMBOL(CamOsMemCallocAtomic);
EXPORT_SYMBOL(CamOsMemRealloc);
EXPORT_SYMBOL(CamOsMemReallocAtomic);
EXPORT_SYMBOL(CamOsMemRelease);
EXPORT_SYMBOL(CamOsMemFlush);
EXPORT_SYMBOL(CamOsMemFlushExt);
EXPORT_SYMBOL(CamOsMemInvalidate);
EXPORT_SYMBOL(CamOsMemIsUserSpace);
EXPORT_SYMBOL(CamOsMiuPipeFlush);
EXPORT_SYMBOL(CamOsDirectMemAlloc);
EXPORT_SYMBOL(CamOsDirectMemRelease);
EXPORT_SYMBOL(CamOsDirectMemStat);
EXPORT_SYMBOL(CamOsDirectMemPhysToMiu);
EXPORT_SYMBOL(CamOsDirectMemMiuToPhys);
EXPORT_SYMBOL(CamOsDirectMemPhysToVirt);
EXPORT_SYMBOL(CamOsDirectMemVirtToPhys);
EXPORT_SYMBOL(CamOsMemPhysToMiu);
EXPORT_SYMBOL(CamOsMemMiuToPhys);
EXPORT_SYMBOL(CamOsMemPhysToVirt);
EXPORT_SYMBOL(CamOsMemVirtToPhys);
EXPORT_SYMBOL(CamOsMemMap);
EXPORT_SYMBOL(CamOsMemUnmap);
EXPORT_SYMBOL(CamOsMemFromUserModeMap);
EXPORT_SYMBOL(CamOsMemFromUserModeUnmap);
EXPORT_SYMBOL(CamOsMemCacheCreate);
EXPORT_SYMBOL(CamOsMemCacheDestroy);
EXPORT_SYMBOL(CamOsMemCacheAlloc);
EXPORT_SYMBOL(CamOsMemCacheAllocAtomic);
EXPORT_SYMBOL(CamOsMemCacheFree);
EXPORT_SYMBOL(CamOsPropertySet);
EXPORT_SYMBOL(CamOsPropertyGet);
EXPORT_SYMBOL(CamOsMathDivU64);
EXPORT_SYMBOL(CamOsMathDivS64);
EXPORT_SYMBOL(CamOsCopyFromUpperLayer);
EXPORT_SYMBOL(CamOsCopyToUpperLayer);
EXPORT_SYMBOL(CamOsTimerInit);
EXPORT_SYMBOL(CamOsTimerDelete);
EXPORT_SYMBOL(CamOsTimerDeleteSync);
EXPORT_SYMBOL(CamOsTimerAdd);
EXPORT_SYMBOL(CamOsTimerModify);
EXPORT_SYMBOL(CamOsAtomicRead);
EXPORT_SYMBOL(CamOsAtomicSet);
EXPORT_SYMBOL(CamOsAtomicAddReturn);
EXPORT_SYMBOL(CamOsAtomicSubReturn);
EXPORT_SYMBOL(CamOsAtomicSubAndTest);
EXPORT_SYMBOL(CamOsAtomicIncReturn);
EXPORT_SYMBOL(CamOsAtomicDecReturn);
EXPORT_SYMBOL(CamOsAtomicIncAndTest);
EXPORT_SYMBOL(CamOsAtomicDecAndTest);
EXPORT_SYMBOL(CamOsAtomicAddNegative);
EXPORT_SYMBOL(CamOsAtomicCompareAndSwap);
EXPORT_SYMBOL(CamOsAtomicAndFetch);
EXPORT_SYMBOL(CamOsAtomicFetchAnd);
EXPORT_SYMBOL(CamOsAtomicNandFetch);
EXPORT_SYMBOL(CamOsAtomicFetchNand);
EXPORT_SYMBOL(CamOsAtomicOrFetch);
EXPORT_SYMBOL(CamOsAtomicFetchOr);
EXPORT_SYMBOL(CamOsAtomicXorFetch);
EXPORT_SYMBOL(CamOsAtomicFetchXor);
EXPORT_SYMBOL(CamOsIdrInit);
EXPORT_SYMBOL(CamOsIdrInitEx);
EXPORT_SYMBOL(CamOsIdrDestroy);
EXPORT_SYMBOL(CamOsIdrAlloc);
EXPORT_SYMBOL(CamOsIdrRemove);
EXPORT_SYMBOL(CamOsIdrFind);
EXPORT_SYMBOL(CamOsPhysMemSize);
EXPORT_SYMBOL(CamOsDramInfo);
EXPORT_SYMBOL(CamOsChipId);
EXPORT_SYMBOL(CamOsChipRevision);
EXPORT_SYMBOL(CamOsGetCpuOnline);
EXPORT_SYMBOL(CamOsIrqRequest);
EXPORT_SYMBOL(CamOsIrqSetAffinityHint);
EXPORT_SYMBOL(CamOsIrqFree);
EXPORT_SYMBOL(CamOsIrqEnable);
EXPORT_SYMBOL(CamOsIrqDisable);
EXPORT_SYMBOL(CamOsInInterrupt);
EXPORT_SYMBOL(CamOsMemoryBarrier);
EXPORT_SYMBOL(CamOsSmpMemoryBarrier);
EXPORT_SYMBOL(CamOsStrError);
EXPORT_SYMBOL(CamOsPanic);
EXPORT_SYMBOL(CamOsCallStack);
EXPORT_SYMBOL(CamOsStrtol);
EXPORT_SYMBOL(CamOsStrtoul);
EXPORT_SYMBOL(CamOsStrtoull);
EXPORT_SYMBOL(CamOsListSort);
