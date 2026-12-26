#ifndef __CONSTANT_TIME_H
#define __CONSTANT_TIME_H
#include <openssl/crypto.h>
#define mbedtls_ct_memcmp CRYPTO_memcmp
#endif
