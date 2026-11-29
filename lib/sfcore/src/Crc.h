#pragma once

#include <stddef.h>
#include <stdint.h>

namespace sf {

// CRC-32 (IEEE 802.3, as zlib), e.g. crc32("123456789") = 0xCBF43926.
// Pass the previous result as `crc` to continue a calculation.
uint32_t crc32(const void* data, size_t len, uint32_t crc = 0);

// CRC-16/CCITT-FALSE (poly 0x1021, start 0xFFFF), e.g. crc16("123456789") = 0x29B1.
uint16_t crc16(const void* data, size_t len, uint16_t crc = 0xFFFF);

}  // namespace sf
