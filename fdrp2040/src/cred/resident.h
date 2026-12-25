#ifndef FDRP2040_CRED_RESIDENT_H_
#define FDRP2040_CRED_RESIDENT_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RESIDENT_MAX_SLOTS       8u
#define RESIDENT_CRED_ID_LEN     32u
#define RESIDENT_USER_ID_MAX     32u
#define RESIDENT_USER_NAME_MAX   16u
#define RESIDENT_USER_DISPLAY_MAX 16u
#define RESIDENT_RECORD_LEN      247u

enum {
    RESIDENT_OK = 0,
    RESIDENT_ERR = -1,
    RESIDENT_ERR_FULL = -2,
    RESIDENT_ERR_NOT_FOUND = -3,
    RESIDENT_ERR_CORRUPT = -4,
};

typedef struct {
    uint8_t rp_id_hash[32];
    uint8_t cred_id[RESIDENT_CRED_ID_LEN];
    uint8_t user_id[RESIDENT_USER_ID_MAX];
    size_t user_id_len;
    char user_name[RESIDENT_USER_NAME_MAX + 1];
    size_t user_name_len;
    char user_display_name[RESIDENT_USER_DISPLAY_MAX + 1];
    size_t user_display_len;
    uint8_t public_key[64];
    uint32_t sign_count;
} resident_credential_t;

int resident_store_new(const uint8_t master_key[32], const uint8_t rp_id_hash[32],
                       const uint8_t *user_id, size_t user_id_len, const uint8_t *user_name,
                       size_t user_name_len, const uint8_t *user_display_name,
                       size_t user_display_name_len, uint8_t cred_id_out[RESIDENT_CRED_ID_LEN],
                       uint8_t pub_out[64], uint8_t priv_out[32]);

int resident_find_by_cred_id(const uint8_t master_key[32], const uint8_t rp_id_hash[32],
                             const uint8_t *cred_id, size_t cred_id_len, int *slot_out,
                             resident_credential_t *entry_out, uint8_t priv_out[32]);

int resident_find_by_rp(const uint8_t master_key[32], const uint8_t rp_id_hash[32], int start_slot,
                        int *slot_out, resident_credential_t *entry_out, uint8_t priv_out[32]);

int resident_count_by_rp(const uint8_t rp_id_hash[32]);

int resident_increment_counter(int slot, uint32_t *new_count_out);

#ifdef __cplusplus
}
#endif

#endif /* FDRP2040_CRED_RESIDENT_H_ */
