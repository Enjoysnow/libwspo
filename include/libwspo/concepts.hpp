#ifndef LIBWSPO_CONCEPTS_HPP
#define LIBWSPO_CONCEPTS_HPP

#include "libwspo/error.hpp"

#include <concepts>
#include <cstddef>
#include <span>

namespace libwspo {

// ── I/O abstraction concepts ───────────────────────────────────────────────
//
// These concepts allow users to plug ANY transport layer into libwspo.
// The library core never uses these itself — they exist purely so that
// higher-level adapters (e.g. for ASIO, raw sockets, libevent) can
// constrain their template parameters.
//
// Example:
//   template<sync_read_stream Stream>
//   expected<frame_header, errc> read_frame(Stream& s);

/// A synchronous stream that can read some bytes into a mutable span.
template<typename T>
concept sync_read_stream = requires(T& s, std::span<std::byte> buf) {
    { s.read_some(buf) } -> std::convertible_to<expected<std::size_t, errc>>;
};

/// A synchronous stream that can write all bytes from a span.
template<typename T>
concept sync_write_stream = requires(T& s, std::span<const std::byte> buf) {
    { s.write(buf) } -> std::convertible_to<expected<std::size_t, errc>>;
};

/// A bidirectional synchronous stream.
template<typename T>
concept sync_stream = sync_read_stream<T> && sync_write_stream<T>;

/// A contiguous byte-like buffer (data() + size()).
template<typename T>
concept byte_buffer = requires(const T& t) {
    { t.data() } -> std::convertible_to<const std::byte*>;
    { t.size() } -> std::convertible_to<std::size_t>;
};

/// A mutable contiguous byte buffer.
template<typename T>
concept mutable_byte_buffer = requires(T& t) {
    { t.data() } -> std::convertible_to<std::byte*>;
    { t.size() } -> std::convertible_to<std::size_t>;
};

} // namespace libwspo

#endif // LIBWSPO_CONCEPTS_HPP
