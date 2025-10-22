#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <mutex>

namespace tundra {

class CRC32 {
public:
    CRC32() : crc_(0xFFFFFFFF) { init_table(); }

    void update(const void* data, size_t len) {
        const uint8_t* p = static_cast<const uint8_t*>(data);

        // Process 4 bytes at a time for ~3x speedup on large buffers
        while (len >= 4) {
            crc_ ^= read_u32(p);
            crc_ = table_[3][crc_ & 0xFF] ^
                   table_[2][(crc_ >> 8) & 0xFF] ^
                   table_[1][(crc_ >> 16) & 0xFF] ^
                   table_[0][(crc_ >> 24) & 0xFF];
            p += 4;
            len -= 4;
        }
        // Process remaining bytes
        while (len--) {
            crc_ = table_[0][(crc_ ^ *p++) & 0xFF] ^ (crc_ >> 8);
        }
    }

    uint32_t finalize() const {
        return crc_ ^ 0xFFFFFFFF;
    }

    void reset() { crc_ = 0xFFFFFFFF; }

    static uint32_t compute(const void* data, size_t len) {
        CRC32 c;
        c.update(data, len);
        return c.finalize();
    }

private:
    uint32_t crc_;
    static uint32_t table_[4][256];

    static uint32_t read_u32(const uint8_t* p) {
        uint32_t v;
        std::memcpy(&v, p, 4);
        return v;
    }

    // Thread-safe initialization using std::call_once
    static void init_table() {
        static std::once_flag flag;
        std::call_once(flag, [] {
            // Build standard CRC32 table (slice 0)
            for (uint32_t i = 0; i < 256; ++i) {
                uint32_t crc = i;
                for (int j = 0; j < 8; ++j) {
                    if (crc & 1)
                        crc = (crc >> 1) ^ 0xEDB88320;
                    else
                        crc >>= 1;
                }
                table_[0][i] = crc;
            }
            // Build slicing-by-4 tables
            for (uint32_t i = 0; i < 256; ++i) {
                uint32_t crc = table_[0][i];
                for (int s = 1; s < 4; ++s) {
                    crc = table_[0][crc & 0xFF] ^ (crc >> 8);
                    table_[s][i] = crc;
                }
            }
        });
    }
};

inline uint32_t CRC32::table_[4][256] = {};

} // namespace tundra
