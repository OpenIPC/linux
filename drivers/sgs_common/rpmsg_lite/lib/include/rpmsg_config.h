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

#ifndef _RPMSG_CONFIG_H
#define _RPMSG_CONFIG_H

/* RPMsg config values */
/* START { */
#define RL_MS_PER_INTERVAL (1)

#define RL_BUFFER_COUNT (256)

#define RL_BUFFER_PAYLOAD_SIZE (496)

#define RL_API_HAS_ZEROCOPY (1)

#define RL_USE_STATIC_API (0)

#define RL_ASSERT(x)  \
    do                \
    {                 \
        if (!(x))     \
            while (1) \
                ;     \
    } while (0);
/* } END */

#endif /* _RPMSG_CONFIG_H */
