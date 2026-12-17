#include "flash/flash_kv.h"

#include <string.h>

#define FAKE_KV_MAX_ENTRIES 32

typedef struct {
    int used;
    char key[FLASH_KV_KEY_MAX + 1];
    uint8_t val[FLASH_KV_VALUE_MAX];
    size_t val_len;
} fake_entry_t;

static fake_entry_t s_entries[FAKE_KV_MAX_ENTRIES];
static int s_ready;

static fake_entry_t *find_entry(const char *key)
{
    for (int i = 0; i < FAKE_KV_MAX_ENTRIES; i++) {
        if (s_entries[i].used && strcmp(s_entries[i].key, key) == 0) {
            return &s_entries[i];
        }
    }
    return NULL;
}

static fake_entry_t *alloc_entry(void)
{
    for (int i = 0; i < FAKE_KV_MAX_ENTRIES; i++) {
        if (!s_entries[i].used) {
            return &s_entries[i];
        }
    }
    return NULL;
}

void flash_kv_init(void)
{
    s_ready = 1;
}

flash_kv_status_t flash_kv_format(void)
{
    memset(s_entries, 0, sizeof(s_entries));
    s_ready = 1;
    return FLASH_KV_OK;
}

flash_kv_status_t flash_kv_get(const char *key, uint8_t *val, size_t *val_len)
{
    fake_entry_t *e;

    if (!s_ready || key == NULL || val == NULL || val_len == NULL) {
        return FLASH_KV_ERR_PARAM;
    }
    e = find_entry(key);
    if (e == NULL) {
        return FLASH_KV_ERR_NOT_FOUND;
    }
    if (*val_len < e->val_len) {
        return FLASH_KV_ERR_NOSPC;
    }
    memcpy(val, e->val, e->val_len);
    *val_len = e->val_len;
    return FLASH_KV_OK;
}

flash_kv_status_t flash_kv_set(const char *key, const uint8_t *val, size_t val_len)
{
    fake_entry_t *e;
    size_t key_len;

    if (!s_ready || key == NULL || (val == NULL && val_len > 0) || val_len > FLASH_KV_VALUE_MAX) {
        return FLASH_KV_ERR_PARAM;
    }
    key_len = strlen(key);
    if (key_len == 0 || key_len > FLASH_KV_KEY_MAX) {
        return FLASH_KV_ERR_PARAM;
    }

    e = find_entry(key);
    if (e == NULL) {
        e = alloc_entry();
        if (e == NULL) {
            return FLASH_KV_ERR_NOSPC;
        }
        memset(e, 0, sizeof(*e));
        memcpy(e->key, key, key_len + 1);
        e->used = 1;
    }
    memcpy(e->val, val, val_len);
    e->val_len = val_len;
    return FLASH_KV_OK;
}

flash_kv_status_t flash_kv_delete(const char *key)
{
    fake_entry_t *e;

    if (!s_ready || key == NULL) {
        return FLASH_KV_ERR_PARAM;
    }
    e = find_entry(key);
    if (e == NULL) {
        return FLASH_KV_ERR_NOT_FOUND;
    }
    memset(e, 0, sizeof(*e));
    return FLASH_KV_OK;
}
