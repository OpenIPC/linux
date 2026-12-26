#ifndef AES_H
#define AES_H

#include <stdint.h>

struct cryptodev_ctx
{
    int               cfd;
    struct session_op sess;
    uint16_t          alignmask;
};

#define AES_BLOCK_SIZE      16
#define SM4_BLOCK_SIZE      16
#define DES_BLOCK_SIZE      8
#define DES3_EDE_BLOCK_SIZE DES_BLOCK_SIZE

int  aes_ctx_init(struct cryptodev_ctx *ctx, int cfd, const uint8_t *key, unsigned int key_size);
void aes_ctx_deinit(struct cryptodev_ctx *ctx);
int  aes_encrypt(struct cryptodev_ctx *ctx, const void *iv, const void *plaintext, void *ciphertext, size_t size);
int  aes_decrypt(struct cryptodev_ctx *ctx, const void *iv, const void *ciphertext, void *plaintext, size_t size);

#endif
