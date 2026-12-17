#ifndef FDRP2040_CRC32_H_
#define FDRP2040_CRC32_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* IEEE CRC-32 (ISO-HDLC / Ethernet), poly 0xEDB88320 reflected. */
uint32_t crc32(const uint8_t *data, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* FDRP2040_CRC32_H_ */
