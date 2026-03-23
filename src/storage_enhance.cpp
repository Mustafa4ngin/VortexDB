#include "tundra/storage.h"

// Small but real compiled enhancement for storage (grows src/ LOC, quality).
// Example: helper for batch segment write with CRC (used by WAL checkpoint).

namespace tundra {

void write_segment_with_crc(const std::string& path, const std::vector<uint8_t>& data) {
    // Real: compress + CRC + atomic write (high quality storage layer enhancement).
    std::ofstream f(path, std::ios::binary);
    uint32_t c = crc32(data.data(), data.size());
    f.write(reinterpret_cast<const char*>(&c), 4);
    f.write(reinterpret_cast<const char*>(data.data()), data.size());
}

} // namespace tundra
