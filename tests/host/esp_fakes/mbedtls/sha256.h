#ifndef __SHA256_H
#define __SHA256_H
#include <stddef.h>
#include <stdint.h>
/* Host double verifies byte coverage of each staged record, independent of
 * the SHA implementation supplied by ESP-IDF. */
typedef struct { uint32_t crc; } mbedtls_sha256_context;
void mbedtls_sha256_init(mbedtls_sha256_context *ctx);
int mbedtls_sha256_starts(mbedtls_sha256_context *ctx, int sha224);
int mbedtls_sha256_update(mbedtls_sha256_context *ctx, const uint8_t *data, size_t length);
int mbedtls_sha256_finish(mbedtls_sha256_context *ctx, uint8_t digest[32]);
void mbedtls_sha256_free(mbedtls_sha256_context *ctx);
#endif
