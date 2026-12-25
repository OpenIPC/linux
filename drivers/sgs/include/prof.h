/*
 * prof.h- Sgs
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
#ifndef __PROF_H
#define __PROF_H

#define MAX_RECORD 100 /*max:(0xF800-0xF400) or (0xF400-0xF000)/40~=25*/
#define MAX_LANGTH 32

struct timestamp
{
    unsigned int  timestamp_us;     /* 4                 */
    unsigned int  mark;             /* 4, ex:__line__    */
    unsigned char name[MAX_LANGTH]; /*32, ex:__function__*/
};

struct timecrecord
{
    unsigned int     count;
    struct timestamp tt[MAX_RECORD];
};

void recode_timestamp_init(void);
void recode_timestamp(int mark, const char *name);
int  recode_show(char *buf);

#endif //__PROF_H
