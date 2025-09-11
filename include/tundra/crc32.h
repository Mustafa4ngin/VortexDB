#pragma once
#include <cstdint>
#include <cstddef>

namespace tundra {

class CRC32 {
public:
    CRC32() : crc_(0xFFFFFFFF) { init_table(); }

    void update(const void* data, size_t len) {
        const uint8_t* p = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < len; ++i) {
            crc_ = table_[(crc_ ^ p[i]) & 0xFF] ^ (crc_ >> 8);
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
    static uint32_t table_[256];
    static bool table_initialized_;

    static void init_table() {
        if (table_initialized_) return;
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t crc = i;
            for (int j = 0; j < 8; ++j) {
                if (crc & 1)
                    crc = (crc >> 1) ^ 0xEDB88320;
                else
                    crc >>= 1;
            }
            table_[i] = crc;
        }
        table_initialized_ = true;
    }
};

inline uint32_t CRC32::table_[256] = {};
inline bool CRC32::table_initialized_ = false;

} // namespace tundra
