#ifndef FDRP2040_CTAP2_MAKE_CREDENTIAL_H_
#define FDRP2040_CTAP2_MAKE_CREDENTIAL_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int ctap2_make_credential(const uint8_t *params, size_t params_len, uint8_t *resp,
                          size_t *resp_len);

#ifdef __cplusplus
}
#endif

#endif /* FDRP2040_CTAP2_MAKE_CREDENTIAL_H_ */
