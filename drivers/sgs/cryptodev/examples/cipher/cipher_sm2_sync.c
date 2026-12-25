/*
 * cipher_sm2_sync.c - Sgs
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

/*
 * Demo on how to use /dev/crypto device for ciphering.
 *
 * Placed under public domain.
 *
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <cryptodev.h>
#include <stdlib.h>
#include <time.h>
#include "akcipher_ioctl.h"
#include <stdint.h>

#define UT_SM2_PRECISION    (8)
#define UT_SM3_DIGEST_LEN   (32)
#define UT_SM2_LONG_STR_LEN (300)

static uint8_t g_u8PrivKey[UT_SM2_PRECISION * 4] = {
    0x16, 0x49, 0xAB, 0x77, 0xA0, 0x06, 0x37, 0xBD, 0x5E, 0x2E, 0xFE, 0x28, 0x3F, 0xBF, 0x35, 0x35,
    0x34, 0xAA, 0x7F, 0x7C, 0xB8, 0x94, 0x63, 0xF2, 0x08, 0xDD, 0xBC, 0x29, 0x20, 0xBB, 0x0D, 0xA0,
};

static uint8_t g_u8PubKeyX[UT_SM2_PRECISION * 4] = {
    0x19, 0x1B, 0xFF, 0x81, 0x48, 0x00, 0x6E, 0xEA, 0x72, 0xD8, 0x57, 0xCB, 0x97, 0x4D, 0xB9, 0xF4,
    0x90, 0x3B, 0x3C, 0xA3, 0x65, 0x5D, 0x8D, 0x59, 0x7A, 0xD4, 0x66, 0x3F, 0x50, 0x44, 0xDC, 0xB1,
};

static uint8_t g_u8PubKeyY[UT_SM2_PRECISION * 4] = {
    0xE2, 0xF7, 0x88, 0x8A, 0xF1, 0xFC, 0xD8, 0xC6, 0x53, 0xA8, 0x05, 0x9C, 0xD2, 0xF3, 0x79, 0x85,
    0x53, 0x89, 0xF7, 0x1A, 0x77, 0x09, 0xE2, 0xC1, 0xEE, 0x1E, 0x91, 0x4C, 0x85, 0x5E, 0xF1, 0x19,
};

int UtSm2Encrypt(int s32Fd, void *pInput, void *pOutput, unsigned int u32Len)
{
    drv_sm2_config_t stCfg;

    stCfg.u8Mode      = 0;
    stCfg.ecurve      = E_DRV_SM2_CURVE_DEFAULT;
    stCfg.pu8PubKeyX  = g_u8PubKeyX;
    stCfg.pu8PubKeyY  = g_u8PubKeyY;
    stCfg.u32KeyLen   = UT_SM2_PRECISION * 4;
    stCfg.pu8Input    = pInput;
    stCfg.u32InputLen = u32Len;
    stCfg.pu8Output   = pOutput;

    if (ioctl(s32Fd, SM2_IOCTL_CRYPT, &stCfg))
    {
        fprintf(stderr, "ioctl(SM2_IOCTL_CRYPT) failed\n");
        return -1;
    }

    return 0;
}

int UtSm2Decrypt(int s32Fd, void *pInput, void *pOutput, unsigned int u32Len)
{
    drv_sm2_config_t stCfg;

    stCfg.u8Mode      = 1;
    stCfg.ecurve      = E_DRV_SM2_CURVE_DEFAULT;
    stCfg.pu8PrivKey  = g_u8PrivKey;
    stCfg.u32KeyLen   = UT_SM2_PRECISION * 4;
    stCfg.pu8Input    = pInput;
    stCfg.u32InputLen = u32Len;
    stCfg.pu8Output   = pOutput;

    if (ioctl(s32Fd, SM2_IOCTL_CRYPT, &stCfg))
    {
        fprintf(stderr, "ioctl(SM2_IOCTL_CRYPT) failed\n");
        return -1;
    }

    return 0;
}

static int UtTestSm2Crypt(int s32Fd, char *pu8Text, char *pu8OutText, unsigned int u32TextLen)
{
    int      s32Ret = 0;
    int      i      = 0;
    uint32_t u32OutputSize;

    u32OutputSize = u32TextLen + UT_SM2_PRECISION * 4 * 2 + UT_SM3_DIGEST_LEN;

    s32Ret = UtSm2Encrypt(s32Fd, pu8Text, pu8OutText, u32TextLen);
    if (s32Ret)
    {
        fprintf(stderr, "sm2 encrypt failed\n");
        return s32Ret;
    }
    if (memcmp(pu8OutText + UT_SM2_PRECISION * 4 * 2, pu8Text, u32TextLen) == 0)
    {
        fprintf(stderr, "FAIL: encrypt data is same with the input data.\n");
        s32Ret = -1;
        return s32Ret;
    }
    s32Ret = UtSm2Decrypt(s32Fd, pu8OutText, pu8OutText, u32OutputSize);
    if (s32Ret)
    {
        fprintf(stderr, "sm2 decrypt failed\n");
        return s32Ret;
    }
    if (memcmp(pu8OutText, pu8Text, u32TextLen) != 0)
    {
        fprintf(stderr, "FAIL: Decrypted data are different from the input data.\n");
        printf("pu8OutText:");
        for (i = 0; i < u32TextLen; i++)
        {
            printf("%02x ", pu8OutText[i]);
        }
        printf("\n:");
        printf("pu8Text: %d", __LINE__);
        for (i = 0; i < u32TextLen; i++)
        {
            printf("%02x ", pu8Text[i]);
        }
        printf("\n:");
        s32Ret = -1;
    }

    return s32Ret;
}

static int UtTestSm2FixedStr(int s32Cfd)
{
    char pu8Text[] = "!!!sm2 encryption test!!!";
    int  s32Ret    = 0;
    char pu8CipherText[sizeof(pu8Text) - 1 + UT_SM2_PRECISION * 4 * 2 + UT_SM3_DIGEST_LEN] = {0};

    // test fixed string
    s32Ret = UtTestSm2Crypt(s32Cfd, pu8Text, pu8CipherText, strlen(pu8Text));
    if (s32Ret)
    {
        fprintf(stderr, "test sm2 with fixed string failed\n");
        return s32Ret;
    }

    return s32Ret;
}

static int UtTestSm2RandStr(int s32Cfd)
{
    char pu8LongStr[UT_SM2_LONG_STR_LEN] = {0};
    int  i;
    int  s32Ret                                                                            = 0;
    char pu8CipherText[UT_SM2_LONG_STR_LEN + UT_SM2_PRECISION * 4 * 2 + UT_SM3_DIGEST_LEN] = {0};

    do
    {
        for (i = 0; i < UT_SM2_LONG_STR_LEN; i++)
        {
            pu8LongStr[i] = rand() % 256;
        }

        s32Ret = UtTestSm2Crypt(s32Cfd, pu8LongStr, pu8CipherText, UT_SM2_LONG_STR_LEN);
        if (s32Ret)
        {
            fprintf(stderr, "test sm2 with random string failed\n");
            return s32Ret;
        }
    } while (0);

    return s32Ret;
}

int main(void)
{
    int s32Cfd = -1, s32Ret = 0;

    do
    {
        s32Cfd = open("/dev/sm2", O_RDWR, 0);
        if (s32Cfd < 0)
        {
            fprintf(stderr, "open /dev/sm2 failed\n");
            s32Ret = -1;
            break;
        }

        s32Ret = UtTestSm2FixedStr(s32Cfd);
        if (s32Ret)
        {
            break;
        }

        s32Ret = UtTestSm2RandStr(s32Cfd);
        if (s32Ret)
        {
            break;
        }
    } while (0);

    if (s32Ret)
    {
        fprintf(stderr, "SM2 Test: [FAIL]\n");
    }
    else
    {
        fprintf(stdout, "SM2 Test: [PASS]\n");
    }

    if (s32Cfd >= 0)
    {
        close(s32Cfd);
    }

    return 0;
}
