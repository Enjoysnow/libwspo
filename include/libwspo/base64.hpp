#ifndef LIBWSPO_BASE64_HPP
#define LIBWSPO_BASE64_HPP

#include "libwspo/error.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace libwspo {

// ── Base64 encoding ────────────────────────────────────────────────────────

/// Returns the number of characters needed to Base64-encode |input_size|
/// bytes (including padding, no line breaks).
[[nodiscard]] constexpr std::size_t base64_encoded_size(
        std::size_t input_size) noexcept {
    return ((input_size + 2) / 3) * 4;
}

/// Encode bytes to Base64.  Writes exactly base64_encoded_size(input.size())
/// characters to |output|.  Returns the number of characters written, or
/// errc::buffer_too_small if output is insufficient.
[[nodiscard]]
expected<std::size_t, errc> base64_encode(
    std::span<const std::byte> input,
    std::span<char>            output) noexcept;

/// Convenience: encode to a new std::string.
[[nodiscard]] std::string base64_encode(std::span<const std::byte> input);

// ── Base64 decoding ────────────────────────────────────────────────────────

/// Upper bound on the decoded byte count for a given Base64 string length.
[[nodiscard]] constexpr std::size_t base64_max_decoded_size(
        std::size_t encoded_size) noexcept {
    return (encoded_size / 4) * 3;
}

/// Decode a Base64 string.  Writes decoded bytes to |output|.  Returns the
/// actual number of bytes written, or an error.
[[nodiscard]]
expected<std::size_t, errc> base64_decode(
    std::string_view         input,
    std::span<std::byte>     output) noexcept;

} // namespace libwspo

#endif // LIBWSPO_BASE64_HPP
