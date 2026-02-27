#include "libwspo/message.hpp"

namespace libwspo {

// ── message_assembler ──────────────────────────────────────────────────────

expected<message_assembler::frame_event, errc>
message_assembler::on_frame(
        const frame_header&        hdr,
        std::span<const std::byte> payload) noexcept
{
    // ── Control frames ─────────────────────────────────────────────────
    if (is_control(hdr.op)) {
        // Control frames are always complete (FIN=1 enforced by parser)
        return frame_event{frame_event::kind::control_frame, hdr.op};
    }

    // ── Data frames ────────────────────────────────────────────────────

    if (hdr.op != opcode::continuation) {
        // Start of a new message
        if (in_message_)
            return unexpected(errc::message_in_progress);

        current_op_  = hdr.op;
        in_message_  = !hdr.fin();  // if FIN, message is complete immediately

        // Begin UTF-8 validation for text messages
        if (current_op_ == opcode::text) {
            utf8_.reset();
            if (!utf8_.validate(payload))
                return unexpected(errc::invalid_utf8);
            if (hdr.fin() && !utf8_.finish())
                return unexpected(errc::invalid_utf8);
        }

        if (hdr.fin()) {
            return frame_event{
                frame_event::kind::message_complete, current_op_};
        }
        return frame_event{
            frame_event::kind::data_frame, current_op_};
    }

    // ── Continuation frame ─────────────────────────────────────────────

    if (!in_message_)
        return unexpected(errc::unexpected_continuation);

    // UTF-8 incremental check
    if (current_op_ == opcode::text) {
        if (!utf8_.validate(payload))
            return unexpected(errc::invalid_utf8);
        if (hdr.fin() && !utf8_.finish())
            return unexpected(errc::invalid_utf8);
    }

    if (hdr.fin()) {
        in_message_ = false;
        return frame_event{
            frame_event::kind::message_complete, current_op_};
    }

    return frame_event{frame_event::kind::data_frame, current_op_};
}

void message_assembler::reset() noexcept {
    current_op_  = {};
    in_message_  = false;
    utf8_.reset();
}

} // namespace libwspo
