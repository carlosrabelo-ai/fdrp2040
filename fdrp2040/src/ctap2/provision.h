#ifndef FDRP2040_CTAP2_PROVISION_H_
#define FDRP2040_CTAP2_PROVISION_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PROVISION_MASTER_KEY_LEN 32
#define PROVISION_AAGUID_LEN     16

enum {
    PROVISION_OK = 0,
    PROVISION_ERR = -1,
};

/** Create master_key, aaguid, and sign_count on first boot; load on later boots. */
int provision_ensure(void);

int provision_get_master_key(uint8_t out[PROVISION_MASTER_KEY_LEN]);
int provision_get_aaguid(uint8_t out[PROVISION_AAGUID_LEN]);
int provision_get_sign_count(uint32_t *out);
int provision_set_sign_count(uint32_t value);
int provision_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* FDRP2040_CTAP2_PROVISION_H_ */
