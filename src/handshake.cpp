#include "libwspo/handshake.hpp"
#include "libwspo/base64.hpp"
#include "libwspo/sha1.hpp"

#include <algorithm>
#include <cstring>
#include <random>

namespace libwspo {

// ── helpers ────────────────────────────────────────────────────────────────

namespace {

// Case-insensitive comparison for ASCII header names
bool iequals(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        char ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return false;
    }
    return true;
}

std::string_view trim(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back()  == ' ' || s.back()  == '\t')) s.remove_suffix(1);
    return s;
}

// Find a header value by name (case-insensitive).
// Returns empty string_view if not found.
std::string_view find_header(std::string_view headers,
                              std::string_view name) noexcept {
    std::size_t pos = 0;
    while (pos < headers.size()) {
        auto eol = headers.find("\r\n", pos);
        if (eol == std::string_view::npos) break;
        auto line = headers.substr(pos, eol - pos);
        pos = eol + 2;

        auto colon = line.find(':');
        if (colon == std::string_view::npos) continue;

        auto hname = trim(line.substr(0, colon));
        if (iequals(hname, name))
            return trim(line.substr(colon + 1));
    }
    return {};
}

// Append string_view to a char span, return new position or size_t(-1) on overflow.
std::size_t append(std::span<char> out, std::size_t pos, std::string_view sv) noexcept {
    if (pos == static_cast<std::size_t>(-1) || pos + sv.size() > out.size())
        return static_cast<std::size_t>(-1);
    std::memcpy(out.data() + pos, sv.data(), sv.size());
    return pos + sv.size();
}

} // anonymous namespace

// ── compute_accept_key ─────────────────────────────────────────────────────

std::array<char, 28> compute_accept_key(std::string_view client_key) noexcept {
    // Concatenate key + magic GUID
    // Sec-WebSocket-Key is always 24 chars (base64 of 16 bytes).
    // Clamp to prevent buffer overflow from malformed input.
    constexpr std::size_t max_key_len = 24;
    char concat[max_key_len + 36];
    auto key_len = (client_key.size() <= max_key_len) ? client_key.size() : max_key_len;
    std::size_t len = 0;
    std::memcpy(concat, client_key.data(), key_len);
    len += key_len;
    std::memcpy(concat + len, handshake_guid, 36);
    len += 36;

    // SHA-1 hash
    auto hash = sha1(std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(concat), len));

    // Base64 encode the 20-byte hash → 28 characters
    std::array<char, 28> result{};
    (void)base64_encode(
        std::span<const std::byte>(hash),
        std::span<char>(result.data(), 28));
    return result;
}

// ── generate_key ───────────────────────────────────────────────────────────

std::array<std::byte, 16> generate_key() {
    std::random_device rd;
    std::array<std::byte, 16> key;
    for (std::size_t i = 0; i < 16; i += 4) {
        auto val = rd();
        std::memcpy(key.data() + i, &val, 4);
    }
    return key;
}

// ── build_client_request ───────────────────────────────────────────────────

expected<std::size_t, errc> build_client_request(
        std::span<char>                output,
        std::string_view               host,
        std::string_view               resource,
        std::span<const std::byte, 16> key,
        std::string_view               subprotocols,
        std::string_view               extensions,
        std::string_view               origin) noexcept
{
    // Base64-encode the key
    char key_b64[24];
    (void)base64_encode(std::span<const std::byte>(key.data(), 16),
                        std::span<char>(key_b64, 24));

    std::size_t p = 0;
    auto a = [&](std::string_view sv) {
        p = append(output, p, sv);
    };

    a("GET "); a(resource); a(" HTTP/1.1\r\n");
    a("Host: "); a(host); a("\r\n");
    a("Upgrade: websocket\r\n");
    a("Connection: Upgrade\r\n");
    a("Sec-WebSocket-Key: "); a(std::string_view(key_b64, 24)); a("\r\n");
    a("Sec-WebSocket-Version: 13\r\n");

    if (!subprotocols.empty()) {
        a("Sec-WebSocket-Protocol: "); a(subprotocols); a("\r\n");
    }
    if (!extensions.empty()) {
        a("Sec-WebSocket-Extensions: "); a(extensions); a("\r\n");
    }
    if (!origin.empty()) {
        a("Origin: "); a(origin); a("\r\n");
    }
    a("\r\n");

    if (p == static_cast<std::size_t>(-1))
        return unexpected(errc::buffer_too_small);

    return p;
}

std::string build_client_request_string(
        std::string_view               host,
        std::string_view               resource,
        std::span<const std::byte, 16> key,
        std::string_view               subprotocols,
        std::string_view               extensions,
        std::string_view               origin)
{
    std::string buf(1024, '\0');
    for (std::size_t attempts = 0; attempts < 20; ++attempts) {
        auto r = build_client_request(
            std::span<char>(buf.data(), buf.size()),
            host, resource, key, subprotocols, extensions, origin);
        if (r) { buf.resize(*r); return buf; }
        buf.resize(buf.size() * 2);
    }
    return {}; // unreachable in practice
}

// ── validate_server_response ───────────────────────────────────────────────

expected<handshake_result, errc> validate_server_response(
        std::string_view               response,
        std::span<const std::byte, 16> original_key) noexcept
{
    // Check status line
    if (!response.starts_with("HTTP/1.1 101"))
        return unexpected(errc::invalid_http_response);

    auto first_line_end = response.find("\r\n");
    if (first_line_end == std::string_view::npos)
        return unexpected(errc::invalid_http_response);

    auto headers = response.substr(first_line_end + 2);

    // Validate required headers
    auto upgrade = find_header(headers, "Upgrade");
    if (!iequals(upgrade, "websocket"))
        return unexpected(errc::missing_header);

    auto conn = find_header(headers, "Connection");
    if (conn.empty())
        return unexpected(errc::missing_header);
    // Connection header must contain "Upgrade" (could have multiple tokens)
    bool has_upgrade = false;
    for_each_token(conn, ',', [&](std::string_view tok) {
        if (iequals(tok, "Upgrade")) has_upgrade = true;
    });
    if (!has_upgrade)
        return unexpected(errc::missing_header);

    // Validate Sec-WebSocket-Accept
    auto accept = find_header(headers, "Sec-WebSocket-Accept");
    if (accept.empty())
        return unexpected(errc::invalid_accept);

    // Compute expected accept from original key
    char key_b64[24];
    (void)base64_encode(
        std::span<const std::byte>(original_key.data(), 16),
        std::span<char>(key_b64, 24));
    auto expected_accept = compute_accept_key(
        std::string_view(key_b64, 24));

    if (accept != std::string_view(expected_accept.data(), 28))
        return unexpected(errc::invalid_accept);

    // Extract optional negotiated values
    handshake_result result;
    result.selected_protocol   = find_header(headers, "Sec-WebSocket-Protocol");
    result.selected_extensions = find_header(headers, "Sec-WebSocket-Extensions");

    return result;
}

// ── parse_client_request ───────────────────────────────────────────────────

expected<client_request_info, errc> parse_client_request(
        std::string_view request) noexcept
{
    // Parse request line: GET /resource HTTP/1.1
    if (!request.starts_with("GET "))
        return unexpected(errc::invalid_http_request);

    auto first_line_end = request.find("\r\n");
    if (first_line_end == std::string_view::npos)
        return unexpected(errc::invalid_http_request);

    auto request_line = request.substr(0, first_line_end);
    auto space1 = request_line.find(' ');
    auto space2 = request_line.find(' ', space1 + 1);
    if (space2 == std::string_view::npos)
        return unexpected(errc::invalid_http_request);

    auto resource = request_line.substr(space1 + 1, space2 - space1 - 1);
    auto version  = request_line.substr(space2 + 1);
    if (!version.starts_with("HTTP/1.1"))
        return unexpected(errc::invalid_http_request);

    auto headers = request.substr(first_line_end + 2);

    // Validate required headers
    auto upgrade = find_header(headers, "Upgrade");
    if (!iequals(upgrade, "websocket"))
        return unexpected(errc::missing_header);

    auto conn = find_header(headers, "Connection");
    bool has_upgrade = false;
    for_each_token(conn, ',', [&](std::string_view tok) {
        if (iequals(tok, "Upgrade")) has_upgrade = true;
    });
    if (!has_upgrade)
        return unexpected(errc::missing_header);

    auto key = find_header(headers, "Sec-WebSocket-Key");
    if (key.empty() || key.size() != 24)
        return unexpected(errc::invalid_key);

    auto ver = find_header(headers, "Sec-WebSocket-Version");
    if (ver != "13")
        return unexpected(errc::version_mismatch);

    auto host = find_header(headers, "Host");
    if (host.empty())
        return unexpected(errc::missing_header);

    client_request_info info;
    info.resource   = resource;
    info.host       = host;
    info.key        = key;
    info.origin     = find_header(headers, "Origin");
    info.protocols  = find_header(headers, "Sec-WebSocket-Protocol");
    info.extensions = find_header(headers, "Sec-WebSocket-Extensions");

    return info;
}

// ── build_server_response ──────────────────────────────────────────────────

expected<std::size_t, errc> build_server_response(
        std::span<char>   output,
        std::string_view  client_key,
        std::string_view  selected_protocol,
        std::string_view  selected_extensions) noexcept
{
    auto accept = compute_accept_key(client_key);

    std::size_t p = 0;
    auto a = [&](std::string_view sv) {
        p = append(output, p, sv);
    };

    a("HTTP/1.1 101 Switching Protocols\r\n");
    a("Upgrade: websocket\r\n");
    a("Connection: Upgrade\r\n");
    a("Sec-WebSocket-Accept: ");
    a(std::string_view(accept.data(), 28));
    a("\r\n");

    if (!selected_protocol.empty()) {
        a("Sec-WebSocket-Protocol: "); a(selected_protocol); a("\r\n");
    }
    if (!selected_extensions.empty()) {
        a("Sec-WebSocket-Extensions: "); a(selected_extensions); a("\r\n");
    }
    a("\r\n");

    if (p == static_cast<std::size_t>(-1))
        return unexpected(errc::buffer_too_small);

    return p;
}

std::string build_server_response_string(
        std::string_view  client_key,
        std::string_view  selected_protocol,
        std::string_view  selected_extensions)
{
    std::string buf(512, '\0');
    for (std::size_t attempts = 0; attempts < 20; ++attempts) {
        auto r = build_server_response(
            std::span<char>(buf.data(), buf.size()),
            client_key, selected_protocol, selected_extensions);
        if (r) { buf.resize(*r); return buf; }
        buf.resize(buf.size() * 2);
    }
    return {}; // unreachable in practice
}

} // namespace libwspo
