#ifndef FDRP2040_MBEDTLS_CONFIG_HOST_H_
#define FDRP2040_MBEDTLS_CONFIG_HOST_H_

/* Minimal MbedTLS config for host Catch2 vectors (SHA-256 + HMAC). */
#define MBEDTLS_HAVE_ASM
#define MBEDTLS_PLATFORM_C
#define MBEDTLS_SHA224_C
#define MBEDTLS_SHA256_C
#define MBEDTLS_MD_C

#include "mbedtls/check_config.h"

#endif /* FDRP2040_MBEDTLS_CONFIG_HOST_H_ */
