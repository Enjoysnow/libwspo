#include "libwspo/base64.hpp"

#include <cstdint>
#include <cstring>

namespace libwspo {

namespace {

// clang-format off
constexpr char encode_table[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

constexpr std::uint8_t decode_table[] = {
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,  // 00-0F
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,  // 10-1F
    255,255,255,255,255,255,255,255,255,255,255, 62,255,255,255, 63,  // 20-2F  (+, /)
     52, 53, 54, 55, 56, 57, 58, 59, 60, 61,255,255,255,  0,255,255, // 30-3F  (0-9, =)
    255,  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, // 40-4F  (A-O)
     15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25,255,255,255,255,255, // 50-5F  (P-Z)
    255, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, // 60-6F  (a-o)
     41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51,255,255,255,255,255, // 70-7F  (p-z)
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
    255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,
};
// clang-format on

} // anonymous namespace

// ── Encoding ───────────────────────────────────────────────────────────────

expected<std::size_t, errc> base64_encode(
        std::span<const std::byte> input,
        std::span<char>            output) noexcept
{
    std::size_t needed = base64_encoded_size(input.size());
    if (output.size() < needed)
        return unexpected(errc::buffer_too_small);

    const auto* src = reinterpret_cast<const std::uint8_t*>(input.data());
    auto        len = input.size();
    std::size_t o   = 0;

    std::size_t i = 0;
    for (; i + 2 < len; i += 3) {
        std::uint32_t triple =
            (static_cast<std::uint32_t>(src[i])     << 16) |
            (static_cast<std::uint32_t>(src[i + 1]) <<  8) |
             static_cast<std::uint32_t>(src[i + 2]);
        output[o++] = encode_table[(triple >> 18) & 0x3F];
        output[o++] = encode_table[(triple >> 12) & 0x3F];
        output[o++] = encode_table[(triple >>  6) & 0x3F];
        output[o++] = encode_table[ triple        & 0x3F];
    }

    if (i < len) {
        std::uint32_t triple = static_cast<std::uint32_t>(src[i]) << 16;
        if (i + 1 < len)
            triple |= static_cast<std::uint32_t>(src[i + 1]) << 8;

        output[o++] = encode_table[(triple >> 18) & 0x3F];
        output[o++] = encode_table[(triple >> 12) & 0x3F];
        output[o++] = (i + 1 < len)
                    ? encode_table[(triple >> 6) & 0x3F]
                    : '=';
        output[o++] = '=';
    }

    return o;
}

std::string base64_encode(std::span<const std::byte> input) {
    std::string out(base64_encoded_size(input.size()), '\0');
    auto r = base64_encode(input, std::span<char>(out.data(), out.size()));
    if (r) out.resize(*r);
    return out;
}

// ── Decoding ───────────────────────────────────────────────────────────────

expected<std::size_t, errc> base64_decode(
        std::string_view         input,
        std::span<std::byte>     output) noexcept
{
    // Strip trailing padding to count actual data
    auto len = input.size();
    if (len == 0) return std::size_t{0};
    if (len % 4 != 0)
        return unexpected(errc::invalid_encoding);  // malformed base64

    std::size_t pad = 0;
    if (input[len - 1] == '=') ++pad;
    if (len >= 2 && input[len - 2] == '=') ++pad;

    std::size_t out_len = (len / 4) * 3 - pad;
    if (output.size() < out_len)
        return unexpected(errc::buffer_too_small);

    const auto* src = reinterpret_cast<const std::uint8_t*>(input.data());
    auto*       dst = reinterpret_cast<std::uint8_t*>(output.data());
    std::size_t o   = 0;

    for (std::size_t i = 0; i < len; i += 4) {
        std::uint8_t a = decode_table[src[i]];
        std::uint8_t b = decode_table[src[i + 1]];
        std::uint8_t c = decode_table[src[i + 2]];
        std::uint8_t d = decode_table[src[i + 3]];

        if (a == 255 || b == 255)
            return unexpected(errc::invalid_encoding);

        // Validate 3rd and 4th characters (unless padding)
        if (src[i + 2] != '=' && c == 255)
            return unexpected(errc::invalid_encoding);
        if (src[i + 3] != '=' && d == 255)
            return unexpected(errc::invalid_encoding);

        std::uint32_t triple =
            (static_cast<std::uint32_t>(a) << 18) |
            (static_cast<std::uint32_t>(b) << 12) |
            (static_cast<std::uint32_t>(c) <<  6) |
             static_cast<std::uint32_t>(d);

        if (o < out_len) dst[o++] = static_cast<std::uint8_t>((triple >> 16) & 0xFF);
        if (o < out_len) dst[o++] = static_cast<std::uint8_t>((triple >>  8) & 0xFF);
        if (o < out_len) dst[o++] = static_cast<std::uint8_t>( triple        & 0xFF);
    }

    return out_len;
}

} // namespace libwspo
