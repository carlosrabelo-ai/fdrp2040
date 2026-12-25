#include "ctap2/provision.h"

#include "crypto/crypto_hal.h"
#include "flash/flash_kv.h"

#include <string.h>

#define KEY_MASTER_KEY "master_key"
#define KEY_AAGUID     "aaguid"
#define KEY_SIGN_COUNT "sign_count"

static int store_u32_le(const char *key, uint32_t value)
{
    uint8_t buf[4];

    buf[0] = (uint8_t)(value & 0xffu);
    buf[1] = (uint8_t)((value >> 8) & 0xffu);
    buf[2] = (uint8_t)((value >> 16) & 0xffu);
    buf[3] = (uint8_t)((value >> 24) & 0xffu);
    return flash_kv_set(key, buf, sizeof(buf)) == FLASH_KV_OK ? PROVISION_OK : PROVISION_ERR;
}

static int load_u32_le(const char *key, uint32_t *out)
{
    uint8_t buf[4];
    size_t len = sizeof(buf);

    if (flash_kv_get(key, buf, &len) != FLASH_KV_OK || len != sizeof(buf)) {
        return PROVISION_ERR;
    }
    *out = (uint32_t)buf[0] | ((uint32_t)buf[1] << 8) | ((uint32_t)buf[2] << 16) |
           ((uint32_t)buf[3] << 24);
    return PROVISION_OK;
}

int provision_ensure(void)
{
    uint8_t master_key[PROVISION_MASTER_KEY_LEN];
    uint8_t aaguid[PROVISION_AAGUID_LEN];
    size_t len;
    uint32_t sign_count;
    int need_master = 0;
    int need_aaguid = 0;
    int need_sign = 0;

    len = sizeof(master_key);
    if (flash_kv_get(KEY_MASTER_KEY, master_key, &len) != FLASH_KV_OK ||
        len != PROVISION_MASTER_KEY_LEN) {
        need_master = 1;
    }

    len = sizeof(aaguid);
    if (flash_kv_get(KEY_AAGUID, aaguid, &len) != FLASH_KV_OK || len != PROVISION_AAGUID_LEN) {
        need_aaguid = 1;
    }

    if (load_u32_le(KEY_SIGN_COUNT, &sign_count) != PROVISION_OK) {
        need_sign = 1;
    }

    if (need_master) {
        if (crypto_random(master_key, sizeof(master_key)) != 0) {
            return PROVISION_ERR;
        }
        if (flash_kv_set(KEY_MASTER_KEY, master_key, sizeof(master_key)) != FLASH_KV_OK) {
            return PROVISION_ERR;
        }
    }

    if (need_aaguid) {
        if (crypto_random(aaguid, sizeof(aaguid)) != 0) {
            return PROVISION_ERR;
        }
        if (flash_kv_set(KEY_AAGUID, aaguid, sizeof(aaguid)) != FLASH_KV_OK) {
            return PROVISION_ERR;
        }
    }

    if (need_sign) {
        if (store_u32_le(KEY_SIGN_COUNT, 0) != PROVISION_OK) {
            return PROVISION_ERR;
        }
    }

    return PROVISION_OK;
}

int provision_get_master_key(uint8_t out[PROVISION_MASTER_KEY_LEN])
{
    size_t len = PROVISION_MASTER_KEY_LEN;

    if (out == NULL) {
        return PROVISION_ERR;
    }
    if (flash_kv_get(KEY_MASTER_KEY, out, &len) != FLASH_KV_OK ||
        len != PROVISION_MASTER_KEY_LEN) {
        return PROVISION_ERR;
    }
    return PROVISION_OK;
}

int provision_get_aaguid(uint8_t out[PROVISION_AAGUID_LEN])
{
    size_t len = PROVISION_AAGUID_LEN;

    if (out == NULL) {
        return PROVISION_ERR;
    }
    if (flash_kv_get(KEY_AAGUID, out, &len) != FLASH_KV_OK || len != PROVISION_AAGUID_LEN) {
        return PROVISION_ERR;
    }
    return PROVISION_OK;
}

int provision_get_sign_count(uint32_t *out)
{
    if (out == NULL) {
        return PROVISION_ERR;
    }
    return load_u32_le(KEY_SIGN_COUNT, out);
}

int provision_set_sign_count(uint32_t value)
{
    return store_u32_le(KEY_SIGN_COUNT, value);
}

int provision_reset(void)
{
    if (flash_kv_format() != FLASH_KV_OK) {
        return PROVISION_ERR;
    }
    return provision_ensure();
}
