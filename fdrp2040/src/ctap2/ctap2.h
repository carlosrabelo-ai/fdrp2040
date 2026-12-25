#ifndef FDRP2040_CTAP2_H_
#define FDRP2040_CTAP2_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CTAP2_OK                       0x00u
#define CTAP1_ERR_INVALID_COMMAND      0x01u
#define CTAP2_ERR_INVALID_CBOR         0x12u
#define CTAP2_ERR_MISSING_PARAMETER    0x14u
#define CTAP2_ERR_UNSUPPORTED_ALGORITHM 0x26u
#define CTAP2_ERR_OPERATION_DENIED     0x27u
#define CTAP2_ERR_KEY_STORE_FULL       0x28u
#define CTAP2_ERR_UNSUPPORTED_OPTION   0x2Bu
#define CTAP2_ERR_NO_CREDENTIALS       0x2Eu
#define CTAP2_ERR_USER_ACTION_TIMEOUT  0x2Fu
#define CTAP2_ERR_NOT_ALLOWED          0x30u
#define CTAP2_ERR_PIN_INVALID          0x31u
#define CTAP2_ERR_PIN_BLOCKED          0x32u
#define CTAP2_ERR_PIN_AUTH_INVALID     0x33u
#define CTAP2_ERR_PIN_REQUIRED         0x36u

#define CTAP2_CMD_MAKE_CREDENTIAL 0x01u
#define CTAP2_CMD_GET_ASSERTION   0x02u
#define CTAP2_CMD_GET_INFO        0x04u
#define CTAP2_CMD_CLIENT_PIN      0x06u
#define CTAP2_CMD_RESET           0x07u
#define CTAP2_CMD_GET_NEXT_ASSERTION 0x08u

/**
 * Handle a reassembled CTAPHID_CBOR payload.
 * On entry *resp_len is the capacity of resp; on exit it is the response length
 * (status byte + optional CBOR). Always writes at least the status byte when
 * capacity >= 1. Returns 0 on success, -1 if arguments are invalid.
 */
int ctap2_handle_cbor(const uint8_t *req, size_t req_len, uint8_t *resp, size_t *resp_len);

#ifdef __cplusplus
}
#endif

#endif /* FDRP2040_CTAP2_H_ */
