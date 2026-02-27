#ifndef LIBWSPO_MESSAGE_HPP
#define LIBWSPO_MESSAGE_HPP

#include "libwspo/error.hpp"
#include "libwspo/frame.hpp"
#include "libwspo/utf8.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace libwspo {

// ── message_assembler ──────────────────────────────────────────────────────
//
// Tracks WebSocket message fragmentation state and validates the frame
// sequence.  Does NOT buffer payload data — the caller is responsible for
// collecting/forwarding payloads.
//
// For text messages the assembler runs incremental UTF-8 validation over
// the payloads passed to on_frame().

class message_assembler {
public:
    struct frame_event {
        enum class kind : std::uint8_t {
            data_frame,         ///< intermediate data frame (more to come)
            message_complete,   ///< final data frame — message is complete
            control_frame,      ///< a control frame (ping / pong / close)
        };

        kind     type;
        opcode   message_op;     ///< text/binary for data, or control opcode
    };

    constexpr message_assembler() noexcept = default;

    /// Process one frame.  |payload| is the unmasked payload of the frame
    /// and is only used for UTF-8 validation (text messages).
    [[nodiscard]]
    expected<frame_event, errc> on_frame(
        const frame_header&         hdr,
        std::span<const std::byte>  payload) noexcept;

    /// Reset the assembler (e.g. after a connection close).
    void reset() noexcept;

private:
    opcode         current_op_{};
    bool           in_message_ = false;
    utf8_validator utf8_;
};

// ── message_splitter ───────────────────────────────────────────────────────
//
// Utility for splitting a large message into fixed-size frames.

class message_splitter {
public:
    /// Create a splitter for a message of |total_length| bytes with the
    /// given opcode and maximum size per frame fragment.
    constexpr message_splitter(opcode op,
                               std::uint64_t total_length,
                               std::uint64_t max_frame_payload) noexcept
        : op_(op)
        , remaining_(total_length)
        , max_payload_(max_frame_payload)
        , first_(true)
    {}

    /// Returns true if there are more frames to emit.
    [[nodiscard]] constexpr bool has_next() const noexcept {
        return remaining_ > 0 || first_;
    }

    /// Get the next frame_header.  The caller must then send the
    /// corresponding payload chunk.
    [[nodiscard]] constexpr frame_header next() noexcept {
        std::uint64_t len = (remaining_ < max_payload_)
                          ? remaining_
                          : max_payload_;
        bool is_last = (len == remaining_);

        frame_header hdr{};
        hdr.op = first_ ? op_ : opcode::continuation;
        hdr.payload_length = len;
        hdr.set_fin(is_last);

        remaining_ -= len;
        first_ = false;
        return hdr;
    }

private:
    opcode        op_;
    std::uint64_t remaining_;
    std::uint64_t max_payload_;
    bool          first_;
};

} // namespace libwspo

#endif // LIBWSPO_MESSAGE_HPP
