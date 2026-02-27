#include "libwspo/utf8.hpp"

#include <cstdint>
#include <cstring>

namespace libwspo {

// ── Björn Höhrmann's UTF-8 DFA tables ──────────────────────────────────────
//
// See http://bjoern.hoehrmann.de/utf-8/decoder/dfa/
//
// State 0 = UTF8_ACCEPT, State 1 = UTF8_REJECT

namespace {

// clang-format off
constexpr std::uint8_t utf8d[] = {
    // Byte → character class mapping (256 entries)
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,  // 00..1F
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,  // 20..3F
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,  // 40..5F
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,  // 60..7F
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,  9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,  // 80..9F
    7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,  7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,  // A0..BF
    8,8,2,2,2,2,2,2,2,2,2,2,2,2,2,2,  2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,  // C0..DF
    0xa,0x3,0x3,0x3,0x3,0x3,0x3,0x3,0x3,0x3,0x3,0x3,0x3,0x4,0x3,0x3,      // E0..EF
    0xb,0x6,0x6,0x6,0x5,0x8,0x8,0x8,0x8,0x8,0x8,0x8,0x8,0x8,0x8,0x8,      // F0..FF

    // State transition table (state × 16 + class → new state)
    0x0,0x1,0x2,0x3,0x5,0x8,0x7,0x1,0x1,0x1,0x4,0x6,0x1,0x1,0x1,0x1,  // s0 (accept)
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,                                    // s1 (reject)
    1,0,1,1,1,1,1,0,1,0,1,1,1,1,1,1,                                    // s2
    1,2,1,1,1,1,1,2,1,2,1,1,1,1,1,1,                                    // s3
    1,1,1,1,1,1,1,2,1,1,1,1,1,1,1,1,                                    // s4
    1,2,1,1,1,1,1,1,1,2,1,1,1,1,1,1,                                    // s5
    1,1,1,1,1,1,1,3,1,3,1,1,1,1,1,1,                                    // s6
    1,3,1,1,1,1,1,3,1,3,1,1,1,1,1,1,                                    // s7
    1,3,1,1,1,1,1,1,1,1,1,1,1,1,1,1,                                    // s8
};
// clang-format on

constexpr std::uint32_t utf8_accept = 0;
constexpr std::uint32_t utf8_reject = 1;

} // anonymous namespace

// ── utf8_validator::validate ───────────────────────────────────────────────

bool utf8_validator::validate(std::span<const std::byte> data) noexcept {
    auto state = state_;
    auto* p    = reinterpret_cast<const std::uint8_t*>(data.data());
    auto  len  = data.size();

    // Fast path: skip runs of pure ASCII (high bit clear in all 8 bytes)
    std::size_t i = 0;
    if (state == utf8_accept) {
        for (; i + 8 <= len; i += 8) {
            std::uint64_t chunk;
            std::memcpy(&chunk, p + i, 8);
            if (chunk & 0x8080808080808080ull)
                break;
        }
    }

    // DFA path
    for (; i < len; ++i) {
        std::uint32_t type = utf8d[p[i]];
        state = utf8d[256 + state * 16 + type];
        if (state == utf8_reject) {
            state_ = state;
            return false;
        }
    }

    state_ = state;
    return true;
}

// ── One-shot helpers ───────────────────────────────────────────────────────

bool is_valid_utf8(std::span<const std::byte> data) noexcept {
    utf8_validator v;
    return v.validate(data) && v.finish();
}

bool is_valid_utf8(std::string_view s) noexcept {
    return is_valid_utf8(std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(s.data()), s.size()));
}

} // namespace libwspo
