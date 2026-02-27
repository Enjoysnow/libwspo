#include "libwspo/close.hpp"
#include "libwspo/byte_order.hpp"
#include "libwspo/utf8.hpp"

#include <cstring>
#include <utility>      // std::unreachable

namespace libwspo {

// ── parse_close_payload ────────────────────────────────────────────────────

expected<close_info, errc> parse_close_payload(
        std::span<const std::byte> payload) noexcept
{
    // Empty close payload is valid (no code, no reason)
    if (payload.empty())
        return close_info{status_code::no_status_received, {}};

    // If there is a body, it must be at least 2 bytes (the status code)
    if (payload.size() == 1)
        return unexpected(errc::invalid_close_payload);

    // Read 2-byte big-endian status code
    auto code_val = read_be16(
        std::span<const std::byte, 2>{payload.data(), 2});
    auto code = static_cast<status_code>(code_val);

    // Validate code
    if (!is_valid_close_code(code))
        return unexpected(errc::invalid_close_code);

    // Optional reason text (must be valid UTF-8)
    std::string_view reason;
    if (payload.size() > 2) {
        auto reason_data = payload.subspan(2);
        if (!is_valid_utf8(reason_data))
            return unexpected(errc::invalid_utf8);
        reason = std::string_view(
            reinterpret_cast<const char*>(reason_data.data()),
            reason_data.size());
    }

    return close_info{code, reason};
}

// ── serialize_close_payload ────────────────────────────────────────────────

expected<std::size_t, errc> serialize_close_payload(
        status_code          code,
        std::string_view     reason,
        std::span<std::byte> output) noexcept
{
    std::size_t needed = 2 + reason.size();
    if (output.size() < needed)
        return unexpected(errc::buffer_too_small);
    if (needed > max_control_payload)
        return unexpected(errc::control_frame_too_large);

    // Write status code (big-endian)
    write_be16(std::span<std::byte, 2>{output.data(), 2},
               std::to_underlying(code));

    // Write reason
    if (!reason.empty())
        std::memcpy(output.data() + 2, reason.data(), reason.size());

    return needed;
}

// ── close_state_machine ────────────────────────────────────────────────────

expected<close_action, errc> close_state_machine::on_close_sent() noexcept {
    switch (state_) {
    case close_state::open:
        state_ = close_state::sent;
        return close_action::none;  // wait for peer's close reply
    case close_state::received:
        state_ = close_state::closed;
        return close_action::close_transport;
    case close_state::sent:
        return unexpected(errc::close_already_sent);
    case close_state::closed:
        return unexpected(errc::close_already_sent);
    }
    std::unreachable();
}

expected<close_action, errc> close_state_machine::on_close_received() noexcept {
    switch (state_) {
    case close_state::open:
        state_ = close_state::received;
        return close_action::reply_close;
    case close_state::sent:
        state_ = close_state::closed;
        return close_action::close_transport;
    case close_state::received:
        return unexpected(errc::close_already_received);
    case close_state::closed:
        return unexpected(errc::close_already_received);
    }
    std::unreachable();
}

} // namespace libwspo
