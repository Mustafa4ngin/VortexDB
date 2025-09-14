#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <cstring>

namespace tundra {

// MurmurHash3 finalizer for 32-bit
inline uint32_t murmur3_fmix32(uint32_t h) {
    h ^= h >> 16;
    h *= 0x85ebca6b;
    h ^= h >> 13;
    h *= 0xc2b2ae35;
    h ^= h >> 16;
    return h;
}

// MurmurHash3 32-bit
inline uint32_t murmur3_32(const void* key, size_t len, uint32_t seed = 0) {
    const uint8_t* data = static_cast<const uint8_t*>(key);
    const int nblocks = static_cast<int>(len / 4);

    uint32_t h1 = seed;
    const uint32_t c1 = 0xcc9e2d51;
    const uint32_t c2 = 0x1b873593;

    const uint32_t* blocks = reinterpret_cast<const uint32_t*>(data);
    for (int i = 0; i < nblocks; i++) {
        uint32_t k1;
        std::memcpy(&k1, &blocks[i], sizeof(k1));
        k1 *= c1;
        k1 = (k1 << 15) | (k1 >> 17);
        k1 *= c2;
        h1 ^= k1;
        h1 = (h1 << 13) | (h1 >> 19);
        h1 = h1 * 5 + 0xe6546b64;
    }

    const uint8_t* tail = data + nblocks * 4;
    uint32_t k1 = 0;
    switch (len & 3) {
        case 3: k1 ^= static_cast<uint32_t>(tail[2]) << 16; [[fallthrough]];
        case 2: k1 ^= static_cast<uint32_t>(tail[1]) << 8;  [[fallthrough]];
        case 1: k1 ^= static_cast<uint32_t>(tail[0]);
                k1 *= c1; k1 = (k1 << 15) | (k1 >> 17); k1 *= c2; h1 ^= k1;
    }

    h1 ^= static_cast<uint32_t>(len);
    h1 = murmur3_fmix32(h1);
    return h1;
}

inline uint32_t hash_string(const std::string& s, uint32_t seed = 0) {
    return murmur3_32(s.data(), s.size(), seed);
}

inline uint32_t hash_i32(int32_t v, uint32_t seed = 0) {
    return murmur3_32(&v, sizeof(v), seed);
}

inline uint32_t hash_i64(int64_t v, uint32_t seed = 0) {
    return murmur3_32(&v, sizeof(v), seed);
}

inline uint32_t hash_f64(double v, uint32_t seed = 0) {
    return murmur3_32(&v, sizeof(v), seed);
}

// FNV-1a for simple hashing
inline uint64_t fnv1a_64(const void* data, size_t len) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    uint64_t hash = 14695981039346656037ULL;
    for (size_t i = 0; i < len; ++i) {
        hash ^= static_cast<uint64_t>(p[i]);
        hash *= 1099511628211ULL;
    }
    return hash;
}

} // namespace tundra
