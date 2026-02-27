#ifndef LIBWSPO_TYPES_HPP
#define LIBWSPO_TYPES_HPP

#include <cstdint>
#include <utility>      // std::to_underlying

namespace libwspo {

// ── Frame opcodes (RFC 6455 §5.2) ──────────────────────────────────────────

enum class opcode : std::uint8_t {
    continuation = 0x0,
    text         = 0x1,
    binary       = 0x2,
    // 0x3–0x7 reserved for further non-control frames
    close        = 0x8,
    ping         = 0x9,
    pong         = 0xA,
    // 0xB–0xF reserved for further control frames
};

// ── Close status codes (RFC 6455 §7.4.1) ───────────────────────────────────

enum class status_code : std::uint16_t {
    normal_closure      = 1000,
    going_away          = 1001,
    protocol_error      = 1002,
    unsupported_data    = 1003,
    // 1004 reserved
    no_status_received  = 1005,  // must not be sent in a close frame
    abnormal_closure    = 1006,  // must not be sent in a close frame
    invalid_payload     = 1007,
    policy_violation    = 1008,
    message_too_big     = 1009,
    mandatory_extension = 1010,
    internal_error      = 1011,
    tls_handshake       = 1015,  // must not be sent in a close frame
};

// ── Frame flag constants ───────────────────────────────────────────────────
//
// Layout within frame_header::flags byte:
//   bit 7 = FIN    bit 6 = RSV1   bit 5 = RSV2   bit 4 = RSV3
//   bit 3 = MASK   bits 2-0 unused
//
namespace frame_flags {

inline constexpr std::uint8_t fin      = 0x80;
inline constexpr std::uint8_t rsv1     = 0x40;
inline constexpr std::uint8_t rsv2     = 0x20;
inline constexpr std::uint8_t rsv3     = 0x10;
inline constexpr std::uint8_t mask     = 0x08;
inline constexpr std::uint8_t rsv_all  = rsv1 | rsv2 | rsv3;

} // namespace frame_flags

// ── Helper functions ───────────────────────────────────────────────────────

[[nodiscard]] constexpr bool is_control(opcode op) noexcept {
    return (std::to_underlying(op) & 0x08) != 0;
}

[[nodiscard]] constexpr bool is_data(opcode op) noexcept {
    return !is_control(op);
}

[[nodiscard]] constexpr bool is_reserved_opcode(opcode op) noexcept {
    auto v = std::to_underlying(op);
    return (v >= 0x3 && v <= 0x7) || (v >= 0xB && v <= 0xF);
}

[[nodiscard]] constexpr bool is_valid_close_code(status_code code) noexcept {
    auto v = std::to_underlying(code);
    if (v < 1000) return false;
    if (v >= 1004 && v <= 1006) return false;
    // 1012-1014 are IANA-registered valid codes
    if (v == 1015) return false;
    if (v >= 5000) return false;
    return true;
}

/// Maximum payload length for control frames (RFC 6455 §5.5).
inline constexpr std::uint64_t max_control_payload = 125;

/// Maximum serialised frame header size in bytes.
inline constexpr std::size_t max_header_size = 14;

/// WebSocket protocol version sent in Sec-WebSocket-Version.
inline constexpr std::uint8_t protocol_version = 13;

/// Magic GUID used in the opening handshake (RFC 6455 §4.2.2).
inline constexpr char handshake_guid[] =
    "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

} // namespace libwspo

#endif // LIBWSPO_TYPES_HPP
