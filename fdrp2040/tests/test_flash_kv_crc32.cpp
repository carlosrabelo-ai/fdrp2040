#include "catch.hpp"
#include "flash/crc32.h"

#include <cstring>

TEST_CASE("test_flash_kv_crc32", "[flash]")
{
    REQUIRE(crc32(nullptr, 0) == 0u);
    REQUIRE(crc32(reinterpret_cast<const uint8_t *>(""), 0) == 0u);

    /* CRC-32/ISO-HDLC check value for ASCII "123456789". */
    const char *check = "123456789";
    REQUIRE(crc32(reinterpret_cast<const uint8_t *>(check), std::strlen(check)) == 0xcbf43926u);

    uint8_t bytes[] = {0x00, 0x00, 0x00, 0x00};
    REQUIRE(crc32(bytes, sizeof(bytes)) == 0x2144df1cu);

    uint8_t a[] = {0x61}; /* "a" */
    REQUIRE(crc32(a, 1) == 0xe8b7be43u);
}
