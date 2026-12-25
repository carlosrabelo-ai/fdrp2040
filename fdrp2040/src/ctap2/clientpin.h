#ifndef FDRP2040_CTAP2_CLIENTPIN_H_
#define FDRP2040_CTAP2_CLIENTPIN_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CLIENTPIN_PROTOCOL_1 1u

#define CLIENTPIN_SUB_GET_RETRIES       0x01u
#define CLIENTPIN_SUB_GET_KEY_AGREEMENT 0x02u
#define CLIENTPIN_SUB_SET_PIN           0x03u
#define CLIENTPIN_SUB_CHANGE_PIN        0x04u
#define CLIENTPIN_SUB_GET_PIN_TOKEN     0x05u

#define CLIENTPIN_SHARED_SECRET_LEN 32
#define CLIENTPIN_AES_KEY_LEN       32
#define CLIENTPIN_HMAC_KEY_LEN      32
#define CLIENTPIN_PIN_HASH_LEN      16
#define CLIENTPIN_PIN_RETRIES_MAX   8
#define CLIENTPIN_PIN_MIN_LEN       4
#define CLIENTPIN_PIN_MAX_LEN       63

enum {
    CLIENTPIN_OK = 0,
    CLIENTPIN_ERR = -1,
};

/** Generate (or refresh) the P-256 key-agreement keypair used by protocol 1. */
int clientpin_init(void);

/** True if a PIN has been persisted. */
int clientpin_is_pin_set(void);

/** Copy the current authenticator key-agreement public key (x||y, 64 bytes). */
int clientpin_get_agreement_public(uint8_t pub[64]);

/**
 * CTAP2 pinUvAuthProtocol 1: ECDH with peer public key, then KDF = SHA-256(Z)
 * where Z is the shared point x-coordinate. Protocol 1 uses the same 32-byte
 * sharedSecret as both AES-256-CBC and HMAC-SHA-256 keys.
 */
int clientpin_derive_shared_secret(const uint8_t peer_pub[64],
                                   uint8_t shared_secret[CLIENTPIN_SHARED_SECRET_LEN],
                                   uint8_t aes_key[CLIENTPIN_AES_KEY_LEN],
                                   uint8_t hmac_key[CLIENTPIN_HMAC_KEY_LEN]);

/**
 * Verify pinUvAuthParam/pinUvAuthProtocol for a CTAP2 command when a PIN is set.
 * The CBOR request map is parsed at param_label and protocol_label, and the HMAC
 * is checked over signed_msg. Returns CTAP2_OK when no PIN is configured or the
 * request is authorized, otherwise a CTAP2 error status.
 */
int clientpin_verify_cbor_request(const uint8_t *params, size_t params_len, int64_t param_label,
                                  int64_t protocol_label, const uint8_t *signed_msg,
                                  size_t signed_msg_len);

/**
 * Handle authenticatorClientPIN parameters (CBOR map after the command byte).
 * Writes CTAP2 status + optional CBOR into resp; *resp_len is capacity in / length out.
 */
int clientpin_handle(const uint8_t *params, size_t params_len, uint8_t *resp, size_t *resp_len);

#ifdef __cplusplus
}
#endif

#endif /* FDRP2040_CTAP2_CLIENTPIN_H_ */
