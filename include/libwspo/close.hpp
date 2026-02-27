#ifndef LIBWSPO_CLOSE_HPP
#define LIBWSPO_CLOSE_HPP

#include "libwspo/error.hpp"
#include "libwspo/types.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace libwspo {

// ── close_info ─────────────────────────────────────────────────────────────
//
// Parsed content of a Close frame's payload.

struct close_info {
    status_code      code;
    std::string_view reason;   // view into the original payload buffer
};

// ── Parse / serialize close payload ────────────────────────────────────────

/// Parse a Close frame's payload into a status code and optional reason.
/// The reason string_view points into |payload|.
[[nodiscard]]
expected<close_info, errc> parse_close_payload(
    std::span<const std::byte> payload) noexcept;

/// Serialize a Close frame's payload (2-byte code + UTF-8 reason).
/// Returns the number of bytes written, or errc::buffer_too_small.
[[nodiscard]]
expected<std::size_t, errc> serialize_close_payload(
    status_code          code,
    std::string_view     reason,
    std::span<std::byte> output) noexcept;

// ── close_state_machine ────────────────────────────────────────────────────

enum class close_state : std::uint8_t {
    open,
    sent,       ///< we initiated the close (sent Close frame)
    received,   ///< peer initiated the close (received Close frame)
    closed,     ///< both sides have exchanged Close frames
};

enum class close_action : std::uint8_t {
    none,
    reply_close,       ///< need to send a Close reply
    close_transport,   ///< TCP connection may be closed
};

class close_state_machine {
public:
    constexpr close_state_machine() noexcept = default;

    /// Record that we have sent a Close frame.
    [[nodiscard]]
    expected<close_action, errc> on_close_sent() noexcept;

    /// Record that we have received a Close frame.
    [[nodiscard]]
    expected<close_action, errc> on_close_received() noexcept;

    [[nodiscard]] constexpr close_state state() const noexcept { return state_; }

    constexpr void reset() noexcept { state_ = close_state::open; }

private:
    close_state state_ = close_state::open;
};

} // namespace libwspo

#endif // LIBWSPO_CLOSE_HPP
