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
#include <crypto/cryptodev.h>
#include <stdlib.h>
#include <time.h>
#include <stdint.h>

#define SM4_BLOCK_SIZE      (16)
#define SM4_KEY_SIZE        (16)
#define UT_SM4_LONG_STR_LEN (36 * 1024)

struct cryptodev_ctx
{
    int               cfd;
    struct session_op sess;
    uint16_t          alignmask;
};

static char g_u8Text[SM4_BLOCK_SIZE * 2] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x00,
    0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF, 0x01,
};

static uint8_t g_u8Key[SM4_KEY_SIZE] = {
    0x2B, 0x7E, 0x15, 0x16, 0x28, 0xAE, 0xD2, 0xA6, 0xAB, 0xF7, 0x15, 0x88, 0x09, 0xCF, 0x4F, 0x3C,
};

static char g_u8Iv[SM4_BLOCK_SIZE] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
};

int UtSm4CtxInit(struct cryptodev_ctx *ctx, int cfd, unsigned int u32Cipher, const uint8_t *key, unsigned int key_size)
{
#ifdef CIOCGSESSINFO
    struct session_info_op siop;
#endif

    memset(ctx, 0, sizeof(*ctx));
    ctx->cfd = cfd;

    ctx->sess.cipher = u32Cipher;
    ctx->sess.keylen = key_size;
    ctx->sess.key    = (void *)key;
    if (ioctl(ctx->cfd, CIOCGSESSION, &ctx->sess))
    {
        perror("ioctl(CIOCGSESSION)");
        return -1;
    }

#ifdef CIOCGSESSINFO
    memset(&siop, 0, sizeof(siop));

    siop.ses = ctx->sess.ses;
    if (ioctl(ctx->cfd, CIOCGSESSINFO, &siop))
    {
        perror("ioctl(CIOCGSESSINFO)");
        return -1;
    }
    printf("Got %s with driver %s\n", siop.cipher_info.cra_name, siop.cipher_info.cra_driver_name);
    /*printf("Alignmask is %x\n", (unsigned int)siop.alignmask); */
    ctx->alignmask = siop.alignmask;
#endif
    return 0;
}

void UtSm4CtxDeinit(struct cryptodev_ctx *ctx)
{
    if (ioctl(ctx->cfd, CIOCFSESSION, &ctx->sess.ses))
    {
        perror("ioctl(CIOCFSESSION)");
    }
}

int UtSm4Encrypt(struct cryptodev_ctx *ctx, const void *iv, const void *plaintext, void *ciphertext, size_t size)
{
    struct crypt_op cryp;
    void *          p;

    /* check plaintext and ciphertext alignment */
    if (ctx->alignmask)
    {
        p = (void *)(((unsigned long)plaintext + ctx->alignmask) & ~ctx->alignmask);
        if (plaintext != p)
        {
            fprintf(stderr, "plaintext is not aligned\n");
            return -1;
        }

        p = (void *)(((unsigned long)ciphertext + ctx->alignmask) & ~ctx->alignmask);
        if (ciphertext != p)
        {
            fprintf(stderr, "ciphertext is not aligned\n");
            return -1;
        }
    }

    memset(&cryp, 0, sizeof(cryp));

    /* Encrypt data.in to data.encrypted */
    cryp.ses = ctx->sess.ses;
    cryp.len = size;
    cryp.src = (void *)plaintext;
    cryp.dst = ciphertext;
    if (ctx->sess.cipher != CRYPTO_SM4_ECB)
    {
        cryp.iv = (void *)iv;
    }
    cryp.op = COP_ENCRYPT;
    if (ioctl(ctx->cfd, CIOCCRYPT, &cryp))
    {
        perror("ioctl(CIOCCRYPT)");
        return -1;
    }

    return 0;
}

int UtSm4Decrypt(struct cryptodev_ctx *ctx, const void *iv, const void *ciphertext, void *plaintext, size_t size)
{
    struct crypt_op cryp;
    void *          p;

    /* check plaintext and ciphertext alignment */
    if (ctx->alignmask)
    {
        p = (void *)(((unsigned long)plaintext + ctx->alignmask) & ~ctx->alignmask);
        if (plaintext != p)
        {
            fprintf(stderr, "plaintext is not aligned\n");
            return -1;
        }

        p = (void *)(((unsigned long)ciphertext + ctx->alignmask) & ~ctx->alignmask);
        if (ciphertext != p)
        {
            fprintf(stderr, "ciphertext is not aligned\n");
            return -1;
        }
    }

    memset(&cryp, 0, sizeof(cryp));

    /* Encrypt data.in to data.encrypted */
    cryp.ses = ctx->sess.ses;
    cryp.len = size;
    cryp.src = (void *)ciphertext;
    cryp.dst = plaintext;
    if (ctx->sess.cipher != CRYPTO_SM4_ECB)
    {
        cryp.iv = (void *)iv;
    }
    cryp.op = COP_DECRYPT;
    if (ioctl(ctx->cfd, CIOCCRYPT, &cryp))
    {
        perror("ioctl(CIOCCRYPT)");
        return -1;
    }

    return 0;
}

static int UtTestSm4ByMode(int s32Cfd, struct cryptodev_ctx *pstCtx, unsigned int u32Mode, unsigned char *pu8Key,
                           unsigned char *pu8Iv, char *pu8Text, unsigned int u32TextLen, char *pu8CipherText)
{
    char *pu8EncryptOutput = NULL;
    char *pu8DecryptOutput = NULL;
    int   s32Ret           = 0;

    do
    {
        pu8EncryptOutput = (char *)malloc(u32TextLen);
        if (pu8EncryptOutput == NULL)
        {
            fprintf(stderr, "alloc EncryptOutput failed\n");
            s32Ret = -1;
            break;
        }
        pu8DecryptOutput = (char *)malloc(u32TextLen);
        if (pu8DecryptOutput == NULL)
        {
            fprintf(stderr, "alloc DecryptOutput failed\n");
            s32Ret = -1;
            break;
        }

        UtSm4CtxInit(pstCtx, s32Cfd, u32Mode, pu8Key, SM4_KEY_SIZE);

        UtSm4Encrypt(pstCtx, pu8Iv, pu8Text, pu8EncryptOutput, u32TextLen);

        if (pu8CipherText != NULL)
        {
            if (memcmp(pu8EncryptOutput, pu8CipherText, u32TextLen) != 0)
            {
                fprintf(stderr, "FAIL: ciphertext is different.\n");
                s32Ret = -1;
                break;
            }
        }

        UtSm4Decrypt(pstCtx, pu8Iv, pu8EncryptOutput, pu8DecryptOutput, u32TextLen);

        if (memcmp(pu8DecryptOutput, pu8Text, u32TextLen) != 0)
        {
            fprintf(stderr, "FAIL: Decrypted data are different from the input data.\n");
            s32Ret = -1;
            break;
        }

        UtSm4CtxDeinit(pstCtx);
    } while (0);

    if (pu8EncryptOutput)
    {
        free(pu8EncryptOutput);
    }
    if (pu8DecryptOutput)
    {
        free(pu8DecryptOutput);
    }

    return s32Ret;
}

static int UtTestSm4RandStr(int s32Cfd, struct cryptodev_ctx *pstCtx, unsigned int u32Mode, unsigned char *pu8Key,
                            unsigned char *pu8Iv)
{
    char *pu8LongStr = NULL;
    int   i;
    int   s32Ret = 0;

    do
    {
        pu8LongStr = (char *)malloc(UT_SM4_LONG_STR_LEN);
        if (pu8LongStr == NULL)
        {
            fprintf(stderr, "alloc pu8LongStr failed\n");
            s32Ret = -1;
            break;
        }

        for (i = 0; i < UT_SM4_LONG_STR_LEN; i++)
        {
            pu8LongStr[i] = rand() % 256;
        }

        s32Ret = UtTestSm4ByMode(s32Cfd, pstCtx, u32Mode, pu8Key, pu8Iv, pu8LongStr, UT_SM4_LONG_STR_LEN, NULL);
        if (s32Ret)
        {
            fprintf(stderr, "test ecb with random string failed\n");
            break;
        }
    } while (0);

    if (pu8LongStr)
    {
        free(pu8LongStr);
    }

    return s32Ret;
}

static int UtTestSm4Ecb(int s32Cfd, struct cryptodev_ctx *pstCtx)
{
    char u8CipherText[SM4_BLOCK_SIZE * 2] = {
        0xBE, 0xE8, 0xB4, 0x9F, 0xC1, 0x14, 0xC0, 0x40, 0x09, 0xE7, 0x3F, 0x60, 0x9D, 0x9B, 0x45, 0x39,
        0xC8, 0x86, 0x85, 0x5F, 0xE8, 0x42, 0x7E, 0xFD, 0xB8, 0xC1, 0x21, 0xB1, 0x94, 0xC9, 0x14, 0xDC,
    };
    int s32Ret = 0;

    // test fixed string
    s32Ret = UtTestSm4ByMode(s32Cfd, pstCtx, CRYPTO_SM4_ECB, g_u8Key, NULL, g_u8Text, SM4_BLOCK_SIZE * 2, u8CipherText);
    if (s32Ret)
    {
        fprintf(stderr, "test ecb with fixed string failed\n");
        return s32Ret;
    }

    // test random string
    s32Ret = UtTestSm4RandStr(s32Cfd, pstCtx, CRYPTO_SM4_ECB, g_u8Key, NULL);
    if (s32Ret)
    {
        fprintf(stderr, "test ecb with random string failed\n");
        return s32Ret;
    }

    return s32Ret;
}

static int UtTestSm4Cbc(int s32Cfd, struct cryptodev_ctx *pstCtx)
{
    char u8CipherText[SM4_BLOCK_SIZE * 2] = {
        0x11, 0xC4, 0xAC, 0x50, 0x94, 0x65, 0x77, 0x95, 0xDD, 0x94, 0x58, 0x70, 0xD3, 0x78, 0x02, 0xA9,
        0x34, 0xC2, 0xE3, 0x19, 0x6F, 0xA0, 0x68, 0xB0, 0x15, 0x1D, 0xAC, 0xFE, 0xF7, 0xC2, 0x67, 0xA8,
    };
    int s32Ret = 0;

    // test fixed string
    s32Ret =
        UtTestSm4ByMode(s32Cfd, pstCtx, CRYPTO_SM4_CBC, g_u8Key, g_u8Iv, g_u8Text, SM4_BLOCK_SIZE * 2, u8CipherText);
    if (s32Ret)
    {
        fprintf(stderr, "test cbc with fixed string failed\n");
        return s32Ret;
    }

    // test random string
    s32Ret = UtTestSm4RandStr(s32Cfd, pstCtx, CRYPTO_SM4_CBC, g_u8Key, g_u8Iv);
    if (s32Ret)
    {
        fprintf(stderr, "test cbc with random string failed\n");
        return s32Ret;
    }

    return s32Ret;
}

static int UtTestSm4Ctr(int s32Cfd, struct cryptodev_ctx *pstCtx)
{
    char u8CipherText[SM4_BLOCK_SIZE * 2] = {
        0xD7, 0xB1, 0xB1, 0x97, 0x07, 0x42, 0x92, 0xB7, 0xD7, 0x29, 0xDC, 0x31, 0x2B, 0xC8, 0x47, 0x6C,
        0x0F, 0x24, 0x84, 0xAE, 0x96, 0x35, 0x0E, 0xA0, 0x5F, 0xB3, 0x18, 0xD2, 0xC5, 0xE0, 0x74, 0xB1,
    };
    int s32Ret = 0;

    // test fixed string
    s32Ret =
        UtTestSm4ByMode(s32Cfd, pstCtx, CRYPTO_SM4_CTR, g_u8Key, g_u8Iv, g_u8Text, SM4_BLOCK_SIZE * 2, u8CipherText);
    if (s32Ret)
    {
        fprintf(stderr, "test ctr with fixed string failed\n");
        return s32Ret;
    }

    // test random string
    s32Ret = UtTestSm4RandStr(s32Cfd, pstCtx, CRYPTO_SM4_CTR, g_u8Key, g_u8Iv);
    if (s32Ret)
    {
        fprintf(stderr, "test ctr with random string failed\n");
        return s32Ret;
    }

    return s32Ret;
}

static int UtTestSm4(int cfd)
{
    struct cryptodev_ctx ctx;
    int                  s32Ret = 0;

    // set random seed
    srand(time(NULL));

    s32Ret = UtTestSm4Ecb(cfd, &ctx);
    if (s32Ret)
    {
        return s32Ret;
    }

    s32Ret = UtTestSm4Cbc(cfd, &ctx);
    if (s32Ret)
    {
        return s32Ret;
    }

    s32Ret = UtTestSm4Ctr(cfd, &ctx);
    if (s32Ret)
    {
        return s32Ret;
    }

    return s32Ret;
}

int main(void)
{
    int s32Cfd = -1, s32Ret = 0;

    do
    {
        s32Cfd = open("/dev/crypto", O_RDWR, 0);
        if (s32Cfd < 0)
        {
            fprintf(stderr, "open /dev/crypto failed\n");
            s32Ret = -1;
            break;
        }

        s32Ret = UtTestSm4(s32Cfd);
        if (s32Ret)
        {
            break;
        }
    } while (0);

    if (s32Ret)
    {
        fprintf(stderr, "SM4 Test: [FAIL]\n");
    }
    else
    {
        fprintf(stdout, "SM4 Test: [PASS]\n");
    }

    if (s32Cfd >= 0)
    {
        close(s32Cfd);
    }

    return 0;
}
