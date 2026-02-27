#ifndef LIBWSPO_BYTE_ORDER_HPP
#define LIBWSPO_BYTE_ORDER_HPP

#include <array>
#include <bit>        // std::endian
#include <cstdint>
#include <cstring>    // std::memcpy
#include <span>

namespace libwspo {

// ── constexpr byte-swap helpers ────────────────────────────────────────────

[[nodiscard]] constexpr std::uint16_t byte_swap(std::uint16_t v) noexcept {
#if defined(__cpp_lib_byteswap) && __cpp_lib_byteswap >= 202110L
    return std::byteswap(v);
#else
    return static_cast<std::uint16_t>((v >> 8) | (v << 8));
#endif
}

[[nodiscard]] constexpr std::uint32_t byte_swap(std::uint32_t v) noexcept {
#if defined(__cpp_lib_byteswap) && __cpp_lib_byteswap >= 202110L
    return std::byteswap(v);
#else
    return ((v >> 24) & 0x000000FFu) |
           ((v >>  8) & 0x0000FF00u) |
           ((v <<  8) & 0x00FF0000u) |
           ((v << 24) & 0xFF000000u);
#endif
}

[[nodiscard]] constexpr std::uint64_t byte_swap(std::uint64_t v) noexcept {
#if defined(__cpp_lib_byteswap) && __cpp_lib_byteswap >= 202110L
    return std::byteswap(v);
#else
    return ((v >> 56) & 0x00000000000000FFull) |
           ((v >> 40) & 0x000000000000FF00ull) |
           ((v >> 24) & 0x0000000000FF0000ull) |
           ((v >>  8) & 0x00000000FF000000ull) |
           ((v <<  8) & 0x000000FF00000000ull) |
           ((v << 24) & 0x0000FF0000000000ull) |
           ((v << 40) & 0x00FF000000000000ull) |
           ((v << 56) & 0xFF00000000000000ull);
#endif
}

// ── host <-> network byte order ────────────────────────────────────────────

template<class T>
    requires (std::is_same_v<T, std::uint16_t> ||
              std::is_same_v<T, std::uint32_t> ||
              std::is_same_v<T, std::uint64_t>)
[[nodiscard]] constexpr T host_to_network(T v) noexcept {
    if constexpr (std::endian::native == std::endian::big)
        return v;
    else
        return byte_swap(v);
}

template<class T>
    requires (std::is_same_v<T, std::uint16_t> ||
              std::is_same_v<T, std::uint32_t> ||
              std::is_same_v<T, std::uint64_t>)
[[nodiscard]] constexpr T network_to_host(T v) noexcept {
    return host_to_network(v); // symmetric operation
}

// ── Read big-endian integers from byte spans ───────────────────────────────
//
// These use std::memcpy to avoid strict-aliasing UB.

[[nodiscard]] inline std::uint16_t read_be16(
        std::span<const std::byte, 2> src) noexcept {
    std::uint16_t v;
    std::memcpy(&v, src.data(), 2);
    return network_to_host(v);
}

[[nodiscard]] inline std::uint64_t read_be64(
        std::span<const std::byte, 8> src) noexcept {
    std::uint64_t v;
    std::memcpy(&v, src.data(), 8);
    return network_to_host(v);
}

// ── Write big-endian integers to byte spans ────────────────────────────────

inline void write_be16(std::span<std::byte, 2> dst,
                       std::uint16_t v) noexcept {
    v = host_to_network(v);
    std::memcpy(dst.data(), &v, 2);
}

inline void write_be64(std::span<std::byte, 8> dst,
                       std::uint64_t v) noexcept {
    v = host_to_network(v);
    std::memcpy(dst.data(), &v, 8);
}

} // namespace libwspo

#endif // LIBWSPO_BYTE_ORDER_HPP
