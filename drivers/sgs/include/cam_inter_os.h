/*
 * cam_inter_os.h- Sgs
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

#ifndef __CAM_INTER_OS_H__
#define __CAM_INTER_OS_H__

int          CamInterOsSignalReg(unsigned int id, void *func, const char *name);
int          CamInterOsSignalDereg(unsigned int id, void *func);
s64          CamInterOsSignal(u64 id, u64 arg0, u64 arg1, u64 arg2, u64 *remote_ret);
s64          CamInterOsSignalAsync(u64 id, u64 arg0, u64 arg1, u64 arg2);
unsigned int CamInterOsRequestLock(void);
void         CamInterOsFreeLock(unsigned int sem_id);
void         CamInterOsLock(unsigned int *lock, unsigned int sem_id);
void         CamInterOsUnlock(unsigned int *lock, unsigned int sem_id);

#endif //__CAM_INTER_OS_H__
