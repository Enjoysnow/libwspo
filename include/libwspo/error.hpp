#ifndef LIBWSPO_ERROR_HPP
#define LIBWSPO_ERROR_HPP

#include <cstdint>
#include <expected>
#include <utility>      // std::unreachable

namespace libwspo {

// ── Error codes ────────────────────────────────────────────────────────────

enum class errc : std::uint8_t {
    success = 0,
    incomplete_data,
    invalid_frame,
    invalid_opcode,
    reserved_opcode,
    reserved_bits,
    invalid_utf8,
    payload_too_large,
    mask_required,
    mask_not_allowed,
    unexpected_continuation,
    fragmented_control,
    control_frame_too_large,
    invalid_close_code,
    invalid_close_payload,
    close_already_sent,
    close_already_received,
    handshake_failed,
    invalid_http_request,
    invalid_http_response,
    missing_header,
    invalid_key,
    invalid_accept,
    version_mismatch,
    extension_error,
    deflate_error,
    buffer_too_small,
    message_in_progress,
    invalid_encoding,
};

[[nodiscard]] constexpr const char* to_string(errc e) noexcept {
    switch (e) {
    case errc::success:                return "success";
    case errc::incomplete_data:        return "incomplete data";
    case errc::invalid_frame:          return "invalid frame";
    case errc::invalid_opcode:         return "invalid opcode";
    case errc::reserved_opcode:        return "reserved opcode";
    case errc::reserved_bits:          return "reserved bits set";
    case errc::invalid_utf8:           return "invalid UTF-8";
    case errc::payload_too_large:      return "payload too large";
    case errc::mask_required:          return "mask required";
    case errc::mask_not_allowed:       return "mask not allowed";
    case errc::unexpected_continuation:return "unexpected continuation frame";
    case errc::fragmented_control:     return "fragmented control frame";
    case errc::control_frame_too_large:return "control frame too large";
    case errc::invalid_close_code:     return "invalid close code";
    case errc::invalid_close_payload:  return "invalid close payload";
    case errc::close_already_sent:     return "close already sent";
    case errc::close_already_received: return "close already received";
    case errc::handshake_failed:       return "handshake failed";
    case errc::invalid_http_request:   return "invalid HTTP request";
    case errc::invalid_http_response:  return "invalid HTTP response";
    case errc::missing_header:         return "missing required header";
    case errc::invalid_key:            return "invalid WebSocket key";
    case errc::invalid_accept:         return "invalid Sec-WebSocket-Accept";
    case errc::version_mismatch:       return "WebSocket version mismatch";
    case errc::extension_error:        return "extension error";
    case errc::deflate_error:          return "deflate error";
    case errc::buffer_too_small:       return "buffer too small";
    case errc::message_in_progress:    return "message in progress";
    case errc::invalid_encoding:       return "invalid encoding";
    }
    std::unreachable();
}

// ── expected<T,E> — using C++23 standard library ───────────────────────────

using std::expected;
using std::unexpected;
using std::unexpect;
using std::unexpect_t;

} // namespace libwspo

#endif // LIBWSPO_ERROR_HPP
