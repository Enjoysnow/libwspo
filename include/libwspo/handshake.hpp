#ifndef LIBWSPO_HANDSHAKE_HPP
#define LIBWSPO_HANDSHAKE_HPP

#include "libwspo/error.hpp"
#include "libwspo/types.hpp"

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace libwspo {

// ── Client-side handshake ──────────────────────────────────────────────────

/// Generate a random 16-byte nonce for Sec-WebSocket-Key.
std::array<std::byte, 16> generate_key();

/// Build the HTTP Upgrade request into a caller-provided buffer.
/// Returns the number of characters written, or errc::buffer_too_small.
[[nodiscard]]
expected<std::size_t, errc> build_client_request(
    std::span<char>          output,
    std::string_view         host,
    std::string_view         resource,
    std::span<const std::byte, 16> key,
    std::string_view         subprotocols  = {},
    std::string_view         extensions    = {},
    std::string_view         origin        = {}) noexcept;

/// Convenience overload returning std::string.
[[nodiscard]]
std::string build_client_request_string(
    std::string_view         host,
    std::string_view         resource,
    std::span<const std::byte, 16> key,
    std::string_view         subprotocols  = {},
    std::string_view         extensions    = {},
    std::string_view         origin        = {});

/// Result of validating the server's 101 response.
struct handshake_result {
    std::string_view selected_protocol;
    std::string_view selected_extensions;
};

/// Validate the server's HTTP 101 response.
/// |original_key| is the 16-byte nonce sent in the request.
/// All string_views in the result point into |response|.
[[nodiscard]]
expected<handshake_result, errc> validate_server_response(
    std::string_view               response,
    std::span<const std::byte, 16> original_key) noexcept;

// ── Server-side handshake ──────────────────────────────────────────────────

/// Parsed client request info.  All string_views point into the original
/// request buffer.
struct client_request_info {
    std::string_view resource;
    std::string_view host;
    std::string_view key;          // Base64-encoded Sec-WebSocket-Key
    std::string_view origin;
    std::string_view protocols;    // raw comma-separated list
    std::string_view extensions;   // raw comma-separated list
};

/// Parse an HTTP Upgrade request from a client.
[[nodiscard]]
expected<client_request_info, errc> parse_client_request(
    std::string_view request) noexcept;

/// Build the 101 Switching Protocols response into a caller-provided buffer.
[[nodiscard]]
expected<std::size_t, errc> build_server_response(
    std::span<char>   output,
    std::string_view  client_key,
    std::string_view  selected_protocol  = {},
    std::string_view  selected_extensions = {}) noexcept;

/// Convenience overload returning std::string.
[[nodiscard]]
std::string build_server_response_string(
    std::string_view  client_key,
    std::string_view  selected_protocol  = {},
    std::string_view  selected_extensions = {});

// ── Accept-key computation ─────────────────────────────────────────────────

/// Compute the value of Sec-WebSocket-Accept from the client's
/// Sec-WebSocket-Key.  Returns exactly 28 Base64 characters.
std::array<char, 28> compute_accept_key(std::string_view client_key) noexcept;

// ── Utility: iterate comma-separated tokens ────────────────────────────────
//
// Invokes |fn| for each trimmed, non-empty token in |str| delimited by
// |delim| (typically ','). Useful for parsing Sec-WebSocket-Protocol and
// Sec-WebSocket-Extensions header values.

template<class F>
void for_each_token(std::string_view str, char delim, F&& fn) {
    while (!str.empty()) {
        auto pos = str.find(delim);
        auto tok = str.substr(0, pos);
        // trim leading/trailing whitespace
        while (!tok.empty() && (tok.front() == ' ' || tok.front() == '\t')) tok.remove_prefix(1);
        while (!tok.empty() && (tok.back()  == ' ' || tok.back()  == '\t')) tok.remove_suffix(1);
        if (!tok.empty())
            fn(tok);
        if (pos == std::string_view::npos) break;
        str.remove_prefix(pos + 1);
    }
}

} // namespace libwspo

#endif // LIBWSPO_HANDSHAKE_HPP
