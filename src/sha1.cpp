#include "libwspo/sha1.hpp"

#include <bit>
#include <cstring>

namespace libwspo {

namespace {

void sha1_transform(std::uint32_t state[5],
                    const std::uint8_t block[64]) noexcept
{
    std::uint32_t w[80];

    // Load 16 words (big-endian)
    for (int i = 0; i < 16; ++i) {
        w[i] = (static_cast<std::uint32_t>(block[i*4  ]) << 24)
             | (static_cast<std::uint32_t>(block[i*4+1]) << 16)
             | (static_cast<std::uint32_t>(block[i*4+2]) <<  8)
             | (static_cast<std::uint32_t>(block[i*4+3])      );
    }

    // Extend to 80 words
    for (int i = 16; i < 80; ++i)
        w[i] = std::rotl(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);

    std::uint32_t a = state[0];
    std::uint32_t b = state[1];
    std::uint32_t c = state[2];
    std::uint32_t d = state[3];
    std::uint32_t e = state[4];

    for (int i = 0; i < 80; ++i) {
        std::uint32_t f, k;
        if (i < 20) {
            f = (b & c) | (~b & d);
            k = 0x5A827999u;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1u;
        } else if (i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDCu;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6u;
        }

        std::uint32_t t = std::rotl(a, 5) + f + e + k + w[i];
        e = d;
        d = c;
        c = std::rotl(b, 30);
        b = a;
        a = t;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
}

} // anonymous namespace

// ── Public API ─────────────────────────────────────────────────────────────

void sha1_init(sha1_context& ctx) noexcept {
    ctx.state[0] = 0x67452301u;
    ctx.state[1] = 0xEFCDAB89u;
    ctx.state[2] = 0x98BADCFEu;
    ctx.state[3] = 0x10325476u;
    ctx.state[4] = 0xC3D2E1F0u;
    ctx.count = 0;
    std::memset(ctx.buffer, 0, 64);
}

void sha1_update(sha1_context& ctx,
                 std::span<const std::byte> data) noexcept
{
    const auto* src = reinterpret_cast<const std::uint8_t*>(data.data());
    auto        len = data.size();

    std::size_t buf_used = static_cast<std::size_t>(ctx.count & 63u);
    ctx.count += len;

    // If we have buffered data, try to complete a block
    if (buf_used > 0) {
        std::size_t space = 64 - buf_used;
        std::size_t copy  = (len < space) ? len : space;
        std::memcpy(ctx.buffer + buf_used, src, copy);
        src += copy;
        len -= copy;
        buf_used += copy;
        if (buf_used == 64) {
            sha1_transform(ctx.state, ctx.buffer);
            buf_used = 0;
        }
    }

    // Process full blocks directly
    while (len >= 64) {
        sha1_transform(ctx.state, src);
        src += 64;
        len -= 64;
    }

    // Buffer remaining bytes
    if (len > 0)
        std::memcpy(ctx.buffer, src, len);
}

std::array<std::byte, sha1_digest_size>
sha1_final(sha1_context& ctx) noexcept
{
    std::uint64_t total_bits = ctx.count * 8;
    std::size_t   buf_used   = static_cast<std::size_t>(ctx.count & 63u);

    // Append padding byte 0x80
    ctx.buffer[buf_used++] = 0x80u;

    // If not enough room for the 8-byte length, pad to 64 and process
    if (buf_used > 56) {
        std::memset(ctx.buffer + buf_used, 0, 64 - buf_used);
        sha1_transform(ctx.state, ctx.buffer);
        buf_used = 0;
    }

    // Pad remaining with zeros and append length (big-endian)
    std::memset(ctx.buffer + buf_used, 0, 56 - buf_used);
    for (int i = 0; i < 8; ++i)
        ctx.buffer[56 + i] = static_cast<std::uint8_t>(
            total_bits >> (56 - i * 8));

    sha1_transform(ctx.state, ctx.buffer);

    // Produce digest (big-endian)
    std::array<std::byte, sha1_digest_size> digest;
    for (std::size_t i = 0; i < 5; ++i) {
        digest[i*4  ] = static_cast<std::byte>((ctx.state[i] >> 24) & 0xFF);
        digest[i*4+1] = static_cast<std::byte>((ctx.state[i] >> 16) & 0xFF);
        digest[i*4+2] = static_cast<std::byte>((ctx.state[i] >>  8) & 0xFF);
        digest[i*4+3] = static_cast<std::byte>( ctx.state[i]        & 0xFF);
    }
    return digest;
}

std::array<std::byte, sha1_digest_size>
sha1(std::span<const std::byte> data) noexcept
{
    sha1_context ctx;
    sha1_init(ctx);
    sha1_update(ctx, data);
    return sha1_final(ctx);
}

} // namespace libwspo
