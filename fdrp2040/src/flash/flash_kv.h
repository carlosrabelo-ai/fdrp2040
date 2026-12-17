#ifndef FDRP2040_FLASH_KV_H_
#define FDRP2040_FLASH_KV_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FLASH_KV_REGION_SIZE 0x10000u
#define FLASH_KV_KEY_MAX     16
#define FLASH_KV_VALUE_MAX   256

typedef enum {
    FLASH_KV_OK = 0,
    FLASH_KV_ERR_NOT_FOUND = 1,
    FLASH_KV_ERR_NOSPC = 2,
    FLASH_KV_ERR_CORRUPT = 3,
    FLASH_KV_ERR_PARAM = 4
} flash_kv_status_t;

void flash_kv_init(void);
flash_kv_status_t flash_kv_get(const char *key, uint8_t *val, size_t *val_len);
flash_kv_status_t flash_kv_set(const char *key, const uint8_t *val, size_t val_len);
flash_kv_status_t flash_kv_delete(const char *key);
flash_kv_status_t flash_kv_format(void);

#ifdef __cplusplus
}
#endif

#endif /* FDRP2040_FLASH_KV_H_ */
