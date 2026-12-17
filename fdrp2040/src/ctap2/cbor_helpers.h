#ifndef FDRP2040_CTAP2_CBOR_HELPERS_H_
#define FDRP2040_CTAP2_CBOR_HELPERS_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "qcbor/qcbor_decode.h"
#include "qcbor/qcbor_encode.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    CBOR_HELPER_OK = 0,
    CBOR_HELPER_ERR = -1,
};

typedef struct {
    QCBOREncodeContext ctx;
} cbor_encoder_t;

typedef struct {
    QCBORDecodeContext ctx;
} cbor_decoder_t;

int cbor_encoder_init(cbor_encoder_t *enc, uint8_t *buf, size_t cap);
void cbor_encoder_open_map(cbor_encoder_t *enc);
void cbor_encoder_close_map(cbor_encoder_t *enc);
void cbor_encoder_open_array_in_map(cbor_encoder_t *enc, int64_t label);
void cbor_encoder_close_array(cbor_encoder_t *enc);
void cbor_encoder_open_map_in_map(cbor_encoder_t *enc, int64_t label);
void cbor_encoder_add_text(cbor_encoder_t *enc, const char *text);
void cbor_encoder_add_uint(cbor_encoder_t *enc, uint64_t value);
void cbor_encoder_add_int(cbor_encoder_t *enc, int64_t value);
void cbor_encoder_add_uint_to_map(cbor_encoder_t *enc, int64_t label, uint64_t value);
void cbor_encoder_add_int_to_map(cbor_encoder_t *enc, int64_t label, int64_t value);
void cbor_encoder_add_int_to_map_sz(cbor_encoder_t *enc, const char *label, int64_t value);
void cbor_encoder_add_text_to_map(cbor_encoder_t *enc, int64_t label, const char *text);
void cbor_encoder_add_text_to_map_sz(cbor_encoder_t *enc, const char *label, const char *text);
void cbor_encoder_add_bytes_to_map(cbor_encoder_t *enc, int64_t label, const uint8_t *bytes,
                                   size_t len);
void cbor_encoder_add_bytes_to_map_sz(cbor_encoder_t *enc, const char *label, const uint8_t *bytes,
                                      size_t len);
void cbor_encoder_add_bool_to_map_sz(cbor_encoder_t *enc, const char *label, bool value);
int cbor_encoder_finish(cbor_encoder_t *enc, size_t *out_len);

int cbor_decoder_init(cbor_decoder_t *dec, const uint8_t *buf, size_t len);
int cbor_decoder_enter_map(cbor_decoder_t *dec);
int cbor_decoder_exit_map(cbor_decoder_t *dec);
int cbor_decoder_get_uint_in_map(cbor_decoder_t *dec, int64_t label, uint64_t *out);
int cbor_decoder_get_bytes_in_map(cbor_decoder_t *dec, int64_t label, const uint8_t **ptr,
                                  size_t *len);
int cbor_decoder_enter_array_in_map(cbor_decoder_t *dec, int64_t label);
int cbor_decoder_exit_array(cbor_decoder_t *dec);
int cbor_decoder_get_text(cbor_decoder_t *dec, const char **ptr, size_t *len);
int cbor_decoder_get_uint(cbor_decoder_t *dec, uint64_t *out);
int cbor_decoder_enter_map_in_map(cbor_decoder_t *dec, int64_t label);
int cbor_decoder_get_bool_in_map_sz(cbor_decoder_t *dec, const char *label, bool *out);
int cbor_decoder_finish(cbor_decoder_t *dec);

#ifdef __cplusplus
}
#endif

#endif /* FDRP2040_CTAP2_CBOR_HELPERS_H_ */
