#ifndef LIBWSPO_MASKING_HPP
#define LIBWSPO_MASKING_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>   // std::memcpy
#include <random>
#include <span>

namespace libwspo {

// ── apply_mask ─────────────────────────────────────────────────────────────
//
// XOR-masks |data| in place using |key|.  |payload_offset| is the byte
// offset within the logical payload (used when masking partial chunks so
// that the key rotation stays consistent).
//
// The operation is self-inverse: applying the same mask twice restores the
// original data.
//
// The implementation processes 8 bytes at a time for auto-vectorisation
// friendliness, then falls back to 4-byte and single-byte passes.

inline void apply_mask(std::span<std::byte>            data,
                       const std::array<std::byte, 4>& key,
                       std::size_t                     payload_offset = 0) noexcept
{
    if (data.empty()) return;

    // Rotate key so that rk[0] corresponds to data[0]
    std::size_t ko = payload_offset & 3;
    std::uint8_t rk[4];
    for (std::size_t i = 0; i < 4; ++i)
        rk[i] = std::to_integer<std::uint8_t>(key[(ko + i) & 3]);

    auto* p   = data.data();
    auto  len = data.size();

    // Build widened key patterns
    std::uint32_t key32;
    std::memcpy(&key32, rk, 4);
    std::uint64_t key64 = static_cast<std::uint64_t>(key32)
                        | (static_cast<std::uint64_t>(key32) << 32);

    std::size_t i = 0;

    // ── 8-byte blocks ──────────────────────────────────────────────────
    for (; i + 8 <= len; i += 8) {
        std::uint64_t chunk;
        std::memcpy(&chunk, p + i, 8);
        chunk ^= key64;
        std::memcpy(p + i, &chunk, 8);
    }

    // ── 4-byte block (0 or 1) ──────────────────────────────────────────
    if (i + 4 <= len) {
        std::uint32_t chunk;
        std::memcpy(&chunk, p + i, 4);
        chunk ^= key32;
        std::memcpy(p + i, &chunk, 4);
        i += 4;
    }

    // ── remaining 1-3 bytes ────────────────────────────────────────────
    for (; i < len; ++i)
        p[i] ^= static_cast<std::byte>(rk[i & 3]);
}

// ── generate_masking_key ───────────────────────────────────────────────────
//
// Generates a random 4-byte masking key using a thread-local PRNG (seeded once
// per thread with std::random_device). RFC 6455 requires unpredictability to
// avoid proxy/cache issues; a fast PRNG is sufficient (no cryptographic strength).

inline std::array<std::byte, 4> generate_masking_key() {
    thread_local std::mt19937 prng(static_cast<std::mt19937::result_type>(
        std::random_device{}()));
    auto u = prng();
    std::array<std::byte, 4> key;
    std::memcpy(key.data(), &u, 4);
    return key;
}

} // namespace libwspo

#endif // LIBWSPO_MASKING_HPP
