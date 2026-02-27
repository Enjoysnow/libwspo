#ifndef LIBWSPO_SHA1_HPP
#define LIBWSPO_SHA1_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace libwspo {

/// Size of a SHA-1 digest in bytes.
inline constexpr std::size_t sha1_digest_size = 20;

// ── Incremental SHA-1 context ──────────────────────────────────────────────
//
// Lightweight, self-contained SHA-1 implementation conforming to
// FIPS 180-4 / RFC 3174.  No external dependencies.
//
// Usage:
//   sha1_context ctx;
//   sha1_init(ctx);
//   sha1_update(ctx, data1);
//   sha1_update(ctx, data2);
//   auto digest = sha1_final(ctx);

struct sha1_context {
    std::uint32_t state[5];
    std::uint64_t count;          // total bytes processed
    std::uint8_t  buffer[64];     // partial block buffer
};

void sha1_init(sha1_context& ctx) noexcept;

void sha1_update(sha1_context& ctx,
                 std::span<const std::byte> data) noexcept;

std::array<std::byte, sha1_digest_size>
sha1_final(sha1_context& ctx) noexcept;

// ── Convenience one-shot hash ──────────────────────────────────────────────

[[nodiscard]]
std::array<std::byte, sha1_digest_size>
sha1(std::span<const std::byte> data) noexcept;

} // namespace libwspo

#endif // LIBWSPO_SHA1_HPP
