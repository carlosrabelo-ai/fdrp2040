#include "ctap2/cbor_helpers.h"

#include "qcbor/qcbor_spiffy_decode.h"

static int decoder_ok(cbor_decoder_t *dec)
{
    return QCBORDecode_GetError(&dec->ctx) == QCBOR_SUCCESS ? CBOR_HELPER_OK : CBOR_HELPER_ERR;
}

int cbor_encoder_init(cbor_encoder_t *enc, uint8_t *buf, size_t cap)
{
    if (enc == NULL || buf == NULL || cap == 0) {
        return CBOR_HELPER_ERR;
    }
    UsefulBuf storage = {buf, cap};
    QCBOREncode_Init(&enc->ctx, storage);
    return CBOR_HELPER_OK;
}

void cbor_encoder_open_map(cbor_encoder_t *enc)
{
    QCBOREncode_OpenMap(&enc->ctx);
}

void cbor_encoder_close_map(cbor_encoder_t *enc)
{
    QCBOREncode_CloseMap(&enc->ctx);
}

void cbor_encoder_open_array_in_map(cbor_encoder_t *enc, int64_t label)
{
    QCBOREncode_OpenArrayInMapN(&enc->ctx, label);
}

void cbor_encoder_close_array(cbor_encoder_t *enc)
{
    QCBOREncode_CloseArray(&enc->ctx);
}

void cbor_encoder_open_map_in_map(cbor_encoder_t *enc, int64_t label)
{
    QCBOREncode_OpenMapInMapN(&enc->ctx, label);
}

void cbor_encoder_add_text(cbor_encoder_t *enc, const char *text)
{
    QCBOREncode_AddText(&enc->ctx, UsefulBuf_FromSZ(text));
}

void cbor_encoder_add_uint(cbor_encoder_t *enc, uint64_t value)
{
    QCBOREncode_AddUInt64(&enc->ctx, value);
}

void cbor_encoder_add_int(cbor_encoder_t *enc, int64_t value)
{
    QCBOREncode_AddInt64(&enc->ctx, value);
}

void cbor_encoder_add_uint_to_map(cbor_encoder_t *enc, int64_t label, uint64_t value)
{
    QCBOREncode_AddUInt64ToMapN(&enc->ctx, label, value);
}

void cbor_encoder_add_int_to_map(cbor_encoder_t *enc, int64_t label, int64_t value)
{
    QCBOREncode_AddInt64ToMapN(&enc->ctx, label, value);
}

void cbor_encoder_add_int_to_map_sz(cbor_encoder_t *enc, const char *label, int64_t value)
{
    QCBOREncode_AddInt64ToMapSZ(&enc->ctx, label, value);
}

void cbor_encoder_add_text_to_map(cbor_encoder_t *enc, int64_t label, const char *text)
{
    QCBOREncode_AddTextToMapN(&enc->ctx, label, UsefulBuf_FromSZ(text));
}

void cbor_encoder_add_text_to_map_sz(cbor_encoder_t *enc, const char *label, const char *text)
{
    QCBOREncode_AddTextToMapSZ(&enc->ctx, label, UsefulBuf_FromSZ(text));
}

void cbor_encoder_add_bytes_to_map(cbor_encoder_t *enc, int64_t label, const uint8_t *bytes,
                                   size_t len)
{
    UsefulBufC b = {bytes, len};
    QCBOREncode_AddBytesToMapN(&enc->ctx, label, b);
}

void cbor_encoder_add_bytes_to_map_sz(cbor_encoder_t *enc, const char *label, const uint8_t *bytes,
                                      size_t len)
{
    UsefulBufC b = {bytes, len};
    QCBOREncode_AddBytesToMapSZ(&enc->ctx, label, b);
}

void cbor_encoder_add_bool_to_map_sz(cbor_encoder_t *enc, const char *label, bool value)
{
    QCBOREncode_AddBoolToMapSZ(&enc->ctx, label, value);
}

int cbor_encoder_finish(cbor_encoder_t *enc, size_t *out_len)
{
    UsefulBufC encoded;
    QCBORError err;

    if (enc == NULL || out_len == NULL) {
        return CBOR_HELPER_ERR;
    }
    err = QCBOREncode_Finish(&enc->ctx, &encoded);
    if (err != QCBOR_SUCCESS) {
        return CBOR_HELPER_ERR;
    }
    *out_len = encoded.len;
    return CBOR_HELPER_OK;
}

int cbor_decoder_init(cbor_decoder_t *dec, const uint8_t *buf, size_t len)
{
    if (dec == NULL || buf == NULL) {
        return CBOR_HELPER_ERR;
    }
    UsefulBufC encoded = {buf, len};
    QCBORDecode_Init(&dec->ctx, encoded, QCBOR_DECODE_MODE_NORMAL);
    return CBOR_HELPER_OK;
}

int cbor_decoder_enter_map(cbor_decoder_t *dec)
{
    QCBORDecode_EnterMap(&dec->ctx, NULL);
    return decoder_ok(dec);
}

int cbor_decoder_exit_map(cbor_decoder_t *dec)
{
    QCBORDecode_ExitMap(&dec->ctx);
    return decoder_ok(dec);
}

int cbor_decoder_get_uint_in_map(cbor_decoder_t *dec, int64_t label, uint64_t *out)
{
    QCBORDecode_GetUInt64InMapN(&dec->ctx, label, out);
    return decoder_ok(dec);
}

int cbor_decoder_get_bytes_in_map(cbor_decoder_t *dec, int64_t label, const uint8_t **ptr,
                                  size_t *len)
{
    UsefulBufC bytes;

    QCBORDecode_GetByteStringInMapN(&dec->ctx, label, &bytes);
    if (decoder_ok(dec) != CBOR_HELPER_OK) {
        return CBOR_HELPER_ERR;
    }
    *ptr = (const uint8_t *)bytes.ptr;
    *len = bytes.len;
    return CBOR_HELPER_OK;
}

int cbor_decoder_enter_array_in_map(cbor_decoder_t *dec, int64_t label)
{
    QCBORDecode_EnterArrayFromMapN(&dec->ctx, label);
    return decoder_ok(dec);
}

int cbor_decoder_exit_array(cbor_decoder_t *dec)
{
    QCBORDecode_ExitArray(&dec->ctx);
    return decoder_ok(dec);
}

int cbor_decoder_get_text(cbor_decoder_t *dec, const char **ptr, size_t *len)
{
    UsefulBufC text;

    QCBORDecode_GetTextString(&dec->ctx, &text);
    if (decoder_ok(dec) != CBOR_HELPER_OK) {
        return CBOR_HELPER_ERR;
    }
    *ptr = (const char *)text.ptr;
    *len = text.len;
    return CBOR_HELPER_OK;
}

int cbor_decoder_get_uint(cbor_decoder_t *dec, uint64_t *out)
{
    QCBORDecode_GetUInt64(&dec->ctx, out);
    return decoder_ok(dec);
}

int cbor_decoder_enter_map_in_map(cbor_decoder_t *dec, int64_t label)
{
    QCBORDecode_EnterMapFromMapN(&dec->ctx, label);
    return decoder_ok(dec);
}

int cbor_decoder_get_bool_in_map_sz(cbor_decoder_t *dec, const char *label, bool *out)
{
    QCBORDecode_GetBoolInMapSZ(&dec->ctx, label, out);
    return decoder_ok(dec);
}

int cbor_decoder_finish(cbor_decoder_t *dec)
{
    if (dec == NULL) {
        return CBOR_HELPER_ERR;
    }
    return QCBORDecode_Finish(&dec->ctx) == QCBOR_SUCCESS ? CBOR_HELPER_OK : CBOR_HELPER_ERR;
}
