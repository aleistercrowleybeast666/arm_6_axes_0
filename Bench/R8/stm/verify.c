#include "platform.h"
#include "monocypher-ed25519.h"
#include "trusted.h"
// A 64-byte Ed25519 signature covers the descriptor and entire payload.
int image_verify(const uint8_t *p,uint32_t bytes,uint32_t target,uint32_t current){
    if(bytes<104||bytes>65536||memcmp(p+64,"LQR8G474",8)||
       read32(p+76)!=target||read32(p+80)!=bytes-96||
       memcmp(p+84,(const void*)UID_BASE,12))return 1;
    if(read32(p+72)<=current)return 2;
    if(crypto_ed25519_check(p,trust_key,p+64,bytes-64)!=0)return 3;
    return 0;
}
