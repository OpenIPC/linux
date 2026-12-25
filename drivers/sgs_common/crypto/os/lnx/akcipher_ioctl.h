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

#ifndef _AKCIPHER_IOCTL_H_
#define _AKCIPHER_IOCTL_H_

#include <linux/ioctl.h>
#include "drv_aesdma_types.h"

#define RSA_IOC_MAGIC      ('\x66')
#define MDrv_RSA_Calculate _IOWR(RSA_IOC_MAGIC, 0x94, struct rsa_config)

#define SM2_IOC_MAGIC   ('\x66')
#define SM2_IOCTL_CRYPT _IOWR(SM2_IOC_MAGIC, 0x95, drv_sm2_config_t)

struct rsa_config
{
    unsigned int *pu32RSA_Sig;
    unsigned int *pu32RSA_KeyN;
    unsigned int *pu32RSA_KeyE;
    unsigned int *pu32RSA_Output;
    unsigned int  u32RSA_KeyNLen;
    unsigned int  u32RSA_KeyELen;
    unsigned int  u32RSA_SigLen;
    unsigned char u8RSA_pub_ekey;
};

typedef struct drv_sm2_config_s
{
    unsigned char * pu8PrivKey;
    unsigned char * pu8PubKeyX;
    unsigned char * pu8PubKeyY;
    unsigned int    u32KeyLen; // unit: byte
    unsigned char   u8Mode;
    unsigned char * pu8Input;
    unsigned int    u32InputLen;
    unsigned char * pu8Output;
    unsigned char * pu8Sign;
    drv_sm2_curve_e ecurve;
} drv_sm2_config_t;

int  drv_akcipher_misc_register(void);
void drv_akcipher_misc_deregister(void);

#endif
