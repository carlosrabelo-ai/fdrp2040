#ifndef FDRP2040_CTAP2_GET_ASSERTION_H_
#define FDRP2040_CTAP2_GET_ASSERTION_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int ctap2_get_assertion(const uint8_t *params, size_t params_len, uint8_t *resp, size_t *resp_len);

#ifdef __cplusplus
}
#endif

#endif /* FDRP2040_CTAP2_GET_ASSERTION_H_ */
