/*
 * cipher_sm2_speed_sync.c - Sgs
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

#include <fcntl.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <sys/types.h>
#include <signal.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include "akcipher_ioctl.h"
#include "cryptodev.h"
#include <time.h>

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

#define SM2_CRYPT_MAX_LEN   (1024)
static int si = 1; /* SI by default */

static double udifftimeval(struct timeval start, struct timeval end)
{
    return (double)(end.tv_usec - start.tv_usec) + (double)(end.tv_sec - start.tv_sec) * 1000 * 1000;
}

static int must_finish = 0;

static void alarm_handler(int signo)
{
    must_finish = 1;
}

static char *units[]    = {"", "Ki", "Mi", "Gi", "Ti", 0};
static char *si_units[] = {"", "K", "M", "G", "T", 0};

static void value2human(int si, double bytes, double time, double *data, double *speed, char *metric)
{
    int unit = 0;

    *data = bytes;

    if (si)
    {
        while (*data > 1000 && si_units[unit + 1])
        {
            *data /= 1000;
            unit++;
        }
        *speed = *data / time;
        snprintf(metric, 16, "%sB", si_units[unit]);
    }
    else
    {
        while (*data > 1024 && units[unit + 1])
        {
            *data /= 1024;
            unit++;
        }
        *speed = *data / time;
        snprintf(metric, 16, "%sB", units[unit]);
    }
}

int encrypt_data(int fd, int chunksize)
{
    static int        val = 23;
    struct timeval    start, end;
    long long int     total = 0;
    double            secs, ddata, dspeed;
    char              metric[16];
    drv_sm2_config_t sm2Config;

    char *in  = NULL;
    char *out = NULL;

    in = malloc(chunksize);
    if (!in)
    {
        perror("malloc() failed");
        return 1;
    }

    out = malloc(chunksize);
    if (!out)
    {
        perror("malloc() failed");
        return 1;
    }

    printf("\tEncrypting in chunks of %d bytes: ", chunksize);
    fflush(stdout);

    memset(in, val++, chunksize);
    memset(out, 0, chunksize);

    must_finish = 0;
    alarm(5);

    gettimeofday(&start, NULL);
    do
    {
        sm2Config.u8Mode      = 0;
        sm2Config.ecurve      = E_DRV_SM2_CURVE_DEFAULT;
        sm2Config.pu8PubKeyX  = g_u8PubKeyX;
        sm2Config.pu8PubKeyY  = g_u8PubKeyY;
        sm2Config.u32KeyLen   = UT_SM2_PRECISION * 4;
        sm2Config.pu8Input    = in;
        sm2Config.u32InputLen = chunksize;
        sm2Config.pu8Output   = out;

        if (ioctl(fd, SM2_IOCTL_CRYPT, &sm2Config))
        {
            fprintf(stderr, "ioctl(SM2_IOCTL_CRYPT) failed\n");
            return -1;
        }

        total += chunksize;
    } while (must_finish == 0);
    gettimeofday(&end, NULL);

    secs = udifftimeval(start, end) / 1000000.0;

    value2human(si, total, secs, &ddata, &dspeed, metric);
    printf("done. %.2f %s in %.2f secs: ", ddata, metric, secs);
    printf("%.2f %s/sec\n", dspeed, metric);

    free(in);
    free(out);
    return 0;
}

int main(int argc, char **argv)
{
    int s32Cfd = -1, s32Ret = 0;
    int size = SM2_CRYPT_MAX_LEN;

    signal(SIGALRM, alarm_handler);

    if (argc > 1)
    {
        size = strtoul(argv[1], NULL, 10);
    }

    s32Cfd = open("/dev/sm2", O_RDWR, 0);
    if (s32Cfd < 0)
    {
        fprintf(stderr, "open /dev/sm2 failed\n");
        return -1;
    }

    fprintf(stderr, "\nTesting SM2 cipher: \n");

    if (encrypt_data(s32Cfd, size))
    {
        return -1;
    }
    /* Close the original descriptor */
    if (close(s32Cfd))
    {
        perror("close(s32Cfd) failed");
        return -1;
    }
}
