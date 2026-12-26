#ifndef __MD_H
#define __MD_H
/* Exercise the ESP framing against an independent host HMAC provider. */
#include <openssl/hmac.h>
typedef EVP_MD mbedtls_md_info_t;
#define MBEDTLS_MD_SHA256 EVP_sha256()
#define mbedtls_md_info_from_type(type) (type)
static inline int mbedtls_md_hmac(const EVP_MD *md, const unsigned char *key, size_t keylen,
                                  const unsigned char *data, size_t size, unsigned char *out)
{
    unsigned len = 0;
    return HMAC(md, key, (int)keylen, data, size, out, &len) && len == 32 ? 0 : -1;
}
#endif
