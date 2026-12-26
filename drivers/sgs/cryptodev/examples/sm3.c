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
#include <stdlib.h>
#include <crypto/cryptodev.h>
#include <stdint.h>

#define UT_SM3_LONG_STR_LEN (36 * 1024)

//#include "sm3.h"

struct cryptodev_ctx
{
    int               cfd;
    struct session_op sess;
    uint16_t          alignmask;
};

int UtSm3CtxInit(struct cryptodev_ctx *ctx, int cfd, const uint8_t *key, unsigned int key_size)
{
#ifdef CIOCGSESSINFO
    struct session_info_op siop;
#endif

    memset(ctx, 0, sizeof(*ctx));
    ctx->cfd = cfd;

    ctx->sess.mac = CRYPTO_SM3;

    if (ioctl(ctx->cfd, CIOCGSESSION, &ctx->sess))
    {
        perror("ioctl(CIOCGSESSION)");
        return -1;
    }

#ifdef CIOCGSESSINFO
    siop.ses = ctx->sess.ses;
    if (ioctl(ctx->cfd, CIOCGSESSINFO, &siop))
    {
        perror("ioctl(CIOCGSESSINFO)");
        return -1;
    }
    printf("Got %s with driver %s\n", siop.hash_info.cra_name, siop.hash_info.cra_driver_name);
    /*printf("Alignmask is %x\n", (unsigned int)siop.alignmask);*/
    ctx->alignmask = siop.alignmask;
#endif
    return 0;
}

void UtSm3CtxDeinit(struct cryptodev_ctx *ctx)
{
    if (ioctl(ctx->cfd, CIOCFSESSION, &ctx->sess.ses))
    {
        perror("ioctl(CIOCFSESSION)");
    }
}

int UtSm3Hash(struct cryptodev_ctx *ctx, const void *text, size_t size, void *digest)
{
    struct crypt_op cryp;
    void *          p;

    /* check text and ciphertext alignment */
    if (ctx->alignmask)
    {
        p = (void *)(((unsigned long)text + ctx->alignmask) & ~ctx->alignmask);
        if (text != p)
        {
            fprintf(stderr, "text is not aligned\n");
            return -1;
        }
    }

    memset(&cryp, 0, sizeof(cryp));

    /* Encrypt data.in to data.encrypted */
    cryp.ses = ctx->sess.ses;
    cryp.len = size;
    cryp.src = (void *)text;
    cryp.mac = digest;
    if (ioctl(ctx->cfd, CIOCCRYPT, &cryp))
    {
        perror("ioctl(CIOCCRYPT)");
        return -1;
    }

    return 0;
}

int UtTestLongStrHash(int s32Cfd, struct cryptodev_ctx *pstCtx)
{
    char *  pu8LongStr = NULL;
    int     i;
    uint8_t u8Digest[32];
    uint8_t u8Expected[] = {
        0x08, 0xa2, 0x55, 0xa4, 0x5c, 0x52, 0xb4, 0x9a, 0x36, 0x0d, 0x37, 0xf8, 0xf2, 0x31, 0x22, 0xb7,
        0x0c, 0xff, 0xa5, 0x1c, 0x2c, 0xd7, 0x3d, 0x58, 0xc9, 0x68, 0xb4, 0x45, 0x8e, 0x8d, 0x95, 0x84,
    };

    pu8LongStr = (char *)malloc(UT_SM3_LONG_STR_LEN);
    if (pu8LongStr == NULL)
    {
        fprintf(stderr, "alloc long string failed\n");
        return -1;
    }

    for (i = 0; i < UT_SM3_LONG_STR_LEN; i++)
    {
        pu8LongStr[i] = i % 256;
    }

    UtSm3CtxInit(pstCtx, s32Cfd, NULL, 0);
    UtSm3Hash(pstCtx, pu8LongStr, UT_SM3_LONG_STR_LEN, u8Digest);
    UtSm3CtxDeinit(pstCtx);

    if (pu8LongStr)
    {
        free(pu8LongStr);
    }

    if (memcmp(u8Digest, u8Expected, 32) != 0)
    {
        fprintf(stderr, "SM3 check long string hash result failed\n");
        return -1;
    }

    return 0;
}

int UtTestShortStrHash(int s32Cfd, struct cryptodev_ctx *pstCtx)
{
    char *  pu8Str = "The quick brown fox jumps over the lazy dog";
    int     i;
    uint8_t u8Digest[32];
    uint8_t u8Expected[] = {
        0x5f, 0xdf, 0xe8, 0x14, 0xb8, 0x57, 0x3c, 0xa0, 0x21, 0x98, 0x39, 0x70, 0xfc, 0x79, 0xb2, 0x21,
        0x8c, 0x95, 0x70, 0x36, 0x9b, 0x48, 0x59, 0x68, 0x4e, 0x2e, 0x4c, 0x3f, 0xc7, 0x6c, 0xb8, 0xea,
    };

    UtSm3CtxInit(pstCtx, s32Cfd, NULL, 0);
    UtSm3Hash(pstCtx, pu8Str, strlen(pu8Str), u8Digest);
    UtSm3CtxDeinit(pstCtx);

    if (memcmp(u8Digest, u8Expected, 32) != 0)
    {
        fprintf(stderr, "SM3 check short string hash result failed\n");
        return -1;
    }

    return 0;
}

int main(void)
{
    int                  s32Cfd = -1, s32Ret = 0;
    struct cryptodev_ctx ctx;

    do
    {
        s32Cfd = open("/dev/crypto", O_RDWR, 0);
        if (s32Cfd < 0)
        {
            fprintf(stderr, "open /dev/crypto failed\n");
            s32Ret = -1;
            break;
        }

        s32Ret = UtTestShortStrHash(s32Cfd, &ctx);
        if (s32Ret)
        {
            break;
        }

        s32Ret = UtTestLongStrHash(s32Cfd, &ctx);
        if (s32Ret)
        {
            break;
        }
    } while (0);

    if (s32Ret)
    {
        fprintf(stderr, "SM3 Test: [FAIL]\n");
    }
    else
    {
        fprintf(stdout, "SM3 Test: [PASS]\n");
    }

    if (s32Cfd >= 0)
    {
        close(s32Cfd);
    }

    return s32Ret;
}
