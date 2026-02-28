#ifndef LIBWSPO_FRAME_HPP
#define LIBWSPO_FRAME_HPP

#include "libwspo/types.hpp"
#include "libwspo/error.hpp"
#include "libwspo/byte_order.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace libwspo {

// ── frame_header ───────────────────────────────────────────────────────────
//
// Compact 16-byte structure — same size as an equivalent C struct.
//
// flags byte layout:
//   bit 7 = FIN   bit 6 = RSV1  bit 5 = RSV2  bit 4 = RSV3
//   bit 3 = MASK  bits 2-0 = unused
//
struct frame_header {
    std::uint8_t              flags;          //  1 B
    opcode                    op;             //  1 B
    std::array<std::byte, 4>  masking_key;    //  4 B
    std::uint64_t             payload_length; //  8 B   (aligned to 8)
    //                                  total = 14 + 2 padding = 16 B

    // ── flag accessors (zero-overhead, compile to single instructions) ──

    [[nodiscard]] constexpr bool fin()    const noexcept { return (flags & frame_flags::fin)  != 0; }
    [[nodiscard]] constexpr bool rsv1()   const noexcept { return (flags & frame_flags::rsv1) != 0; }
    [[nodiscard]] constexpr bool rsv2()   const noexcept { return (flags & frame_flags::rsv2) != 0; }
    [[nodiscard]] constexpr bool rsv3()   const noexcept { return (flags & frame_flags::rsv3) != 0; }
    [[nodiscard]] constexpr bool masked() const noexcept { return (flags & frame_flags::mask) != 0; }

    constexpr void set_fin (bool v) noexcept { if (v) flags |= frame_flags::fin;  else flags &= static_cast<std::uint8_t>(~frame_flags::fin);  }
    constexpr void set_rsv1(bool v) noexcept { if (v) flags |= frame_flags::rsv1; else flags &= static_cast<std::uint8_t>(~frame_flags::rsv1); }
    constexpr void set_rsv2(bool v) noexcept { if (v) flags |= frame_flags::rsv2; else flags &= static_cast<std::uint8_t>(~frame_flags::rsv2); }
    constexpr void set_rsv3(bool v) noexcept { if (v) flags |= frame_flags::rsv3; else flags &= static_cast<std::uint8_t>(~frame_flags::rsv3); }
    constexpr void set_mask(bool v) noexcept { if (v) flags |= frame_flags::mask; else flags &= static_cast<std::uint8_t>(~frame_flags::mask); }

    /// Number of bytes the serialised header will occupy (2 – 14).
    [[nodiscard]] constexpr std::size_t header_size() const noexcept {
        std::size_t s = 2;
        if (payload_length > 125) {
            s += (payload_length <= 0xFFFF) ? 2 : 8;
        }
        if (masked()) s += 4;
        return s;
    }
};

static_assert(sizeof(frame_header) == 16,
    "frame_header must be 16 bytes for zero-overhead parity with C");
static_assert(std::is_trivially_copyable_v<frame_header>);
static_assert(std::is_trivially_destructible_v<frame_header>);

// ── Factory ────────────────────────────────────────────────────────────────

[[nodiscard]] constexpr frame_header make_frame_header(
        opcode op,
        std::uint64_t payload_length,
        bool fin     = true,
        bool masked  = false,
        std::array<std::byte, 4> masking_key = {}) noexcept
{
    std::uint8_t f = 0;
    if (fin)    f |= frame_flags::fin;
    if (masked) f |= frame_flags::mask;
    return frame_header{f, op, masking_key, payload_length};
}

// ── Parse result ───────────────────────────────────────────────────────────

struct parse_result {
    std::size_t   bytes_consumed;
    frame_header  header;
};

static_assert(std::is_trivially_copyable_v<parse_result>);

// ── One-shot frame header parser (inline hot path) ─────────────────────────
//
// Returns the parsed header and number of consumed bytes on success.
// Returns errc::incomplete_data if the buffer is too short.
// Other errc values indicate protocol violations.

[[nodiscard]]
inline expected<parse_result, errc>
parse_frame_header(std::span<const std::byte> input) noexcept
{
    if (input.size() < 2)
        [[unlikely]] return unexpected(errc::incomplete_data);

    auto byte0 = std::to_integer<std::uint8_t>(input[0]);
    auto byte1 = std::to_integer<std::uint8_t>(input[1]);

    // Decode opcode and validate
    auto op_val = static_cast<std::uint8_t>(byte0 & 0x0Fu);
    if ((op_val >= 0x3u && op_val <= 0x7u) || op_val >= 0xBu)
        [[unlikely]] return unexpected(errc::reserved_opcode);

    auto op = static_cast<opcode>(op_val);
    bool is_ctrl = (op_val & 0x08u) != 0;

    // FIN check for control frames
    bool fin_bit = (byte0 & 0x80u) != 0;
    if (is_ctrl && !fin_bit)
        [[unlikely]] return unexpected(errc::fragmented_control);

    // Build flags byte:  FIN|RSV1|RSV2|RSV3 from byte0,  MASK from byte1
    std::uint8_t flags = static_cast<std::uint8_t>(
        (byte0 & 0xF0u) | ((byte1 & 0x80u) >> 4));

    // Payload length
    std::uint64_t payload_len = byte1 & 0x7Fu;
    std::size_t   hdr_size    = 2;

    if (payload_len == 126) {
        if (input.size() < 4)
            [[unlikely]] return unexpected(errc::incomplete_data);
        payload_len = read_be16(
            std::span<const std::byte, 2>{input.data() + 2, 2});
        hdr_size = 4;
    } else if (payload_len == 127) {
        if (input.size() < 10)
            [[unlikely]] return unexpected(errc::incomplete_data);
        payload_len = read_be64(
            std::span<const std::byte, 8>{input.data() + 2, 8});
        if (payload_len >> 63)
            [[unlikely]] return unexpected(errc::payload_too_large);
        hdr_size = 10;
    }

    if (is_ctrl && payload_len > max_control_payload)
        [[unlikely]] return unexpected(errc::control_frame_too_large);

    // Masking key
    std::array<std::byte, 4> mkey{};
    bool mask_bit = (byte1 & 0x80u) != 0;
    if (mask_bit) {
        if (input.size() < hdr_size + 4)
            [[unlikely]] return unexpected(errc::incomplete_data);
        std::memcpy(mkey.data(), input.data() + hdr_size, 4);
        hdr_size += 4;
    }

    [[likely]] return parse_result{
        hdr_size,
        frame_header{flags, op, mkey, payload_len}
    };
}

// ── Serialize frame header (inline hot path) ───────────────────────────────
//
// Writes the binary header to |output| which must be at least
// max_header_size (14) bytes.  Returns the actual number of bytes written.

[[nodiscard]]
inline std::size_t serialize_frame_header(
        const frame_header& hdr,
        std::span<std::byte> output) noexcept
{
    assert(output.size() >= max_header_size);

    std::size_t pos = 0;

    // Byte 0: FIN|RSV1|RSV2|RSV3 (from flags upper nibble) | opcode
    output[pos++] = static_cast<std::byte>(
        (hdr.flags & 0xF0u) | (std::to_underlying(hdr.op) & 0x0Fu));

    // Byte 1: MASK (from flags bit 3 → bit 7) | payload length
    std::uint8_t b1 = static_cast<std::uint8_t>((hdr.flags & 0x08u) << 4);

    if (hdr.payload_length <= 125) {
        b1 |= static_cast<std::uint8_t>(hdr.payload_length);
        output[pos++] = static_cast<std::byte>(b1);
    } else if (hdr.payload_length <= 0xFFFF) {
        b1 |= 126;
        output[pos++] = static_cast<std::byte>(b1);
        write_be16(std::span<std::byte, 2>{output.data() + pos, 2},
                   static_cast<std::uint16_t>(hdr.payload_length));
        pos += 2;
    } else {
        b1 |= 127;
        output[pos++] = static_cast<std::byte>(b1);
        write_be64(std::span<std::byte, 8>{output.data() + pos, 8},
                   hdr.payload_length);
        pos += 8;
    }

    // Masking key
    if (hdr.masked()) {
        std::memcpy(output.data() + pos, hdr.masking_key.data(), 4);
        pos += 4;
    }

    return pos;
}

// ── Incremental frame parser ───────────────────────────────────────────────
//
// State machine that accumulates bytes across multiple feed() calls.
// Useful when receiving data in small chunks.

class frame_parser {
public:
    enum class state : std::uint8_t {
        ready,
        need_more,
        complete,
        error
    };

    struct feed_result {
        std::size_t bytes_consumed;
    };

    constexpr frame_parser() noexcept = default;

    /// Feed bytes into the parser.  Returns how many bytes were consumed
    /// from |input|.  Check state() afterwards.
    inline feed_result feed(std::span<const std::byte> input) noexcept {
        if (state_ == state::complete || state_ == state::error)
            [[unlikely]] return {0};

        std::size_t consumed = 0;

        // Phase 1: collect first 2 bytes (fast path when buffer empty and enough input)
        if (buf_pos_ == 0 && input.size() >= 2) {
            std::memcpy(buf_, input.data(), 2);
            buf_pos_ = 2;
            consumed = 2;
        } else {
            while (buf_pos_ < 2 && consumed < input.size())
                buf_[buf_pos_++] = input[consumed++];
        }

        if (buf_pos_ < 2) {
            state_ = state::need_more;
            return {consumed};
        }

        // Compute total header size needed (once)
        if (needed_ == 0) {
            needed_ = compute_needed();
            if (state_ == state::error)
                [[unlikely]] return {consumed};
        }

        // Phase 2: collect remaining header bytes
        std::size_t remaining = needed_ - buf_pos_;
        std::size_t avail     = input.size() - consumed;
        std::size_t to_copy   = (remaining < avail) ? remaining : avail;
        std::memcpy(buf_ + buf_pos_, input.data() + consumed, to_copy);
        buf_pos_ = static_cast<std::uint8_t>(buf_pos_ + to_copy);
        consumed += to_copy;

        if (buf_pos_ >= needed_) {
            auto r = parse_frame_header(
                std::span<const std::byte>(buf_, buf_pos_));
            if (r) [[likely]] {
                header_ = r->header;
                state_  = state::complete;
            } else [[unlikely]] {
                err_   = r.error();
                state_ = state::error;
            }
        } else {
            state_ = state::need_more;
        }

        return {consumed};
    }

    [[nodiscard]] constexpr state         current_state() const noexcept { return state_; }
    [[nodiscard]] constexpr const frame_header& header() const noexcept { return header_; }
    [[nodiscard]] constexpr errc          last_error()   const noexcept { return err_; }

    constexpr void reset() noexcept {
        header_  = {};
        state_   = state::ready;
        err_     = errc::success;
        buf_pos_ = 0;
        needed_  = 0;
    }

private:
    std::uint8_t compute_needed() noexcept {
        auto b0 = std::to_integer<std::uint8_t>(buf_[0]);
        auto b1 = std::to_integer<std::uint8_t>(buf_[1]);

        auto op_val = static_cast<std::uint8_t>(b0 & 0x0Fu);
        if ((op_val >= 3 && op_val <= 7) || op_val >= 0xB) {
            err_   = errc::reserved_opcode;
            state_ = state::error;
            return 0;
        }

        bool is_ctrl = (op_val & 0x08) != 0;
        bool fin_bit = (b0 & 0x80) != 0;
        if (is_ctrl && !fin_bit) {
            err_   = errc::fragmented_control;
            state_ = state::error;
            return 0;
        }

        std::uint8_t len7   = b1 & 0x7F;
        bool         masked = (b1 & 0x80) != 0;

        if (is_ctrl && len7 > 125) {
            err_   = errc::control_frame_too_large;
            state_ = state::error;
            return 0;
        }

        std::uint8_t total = 2;
        if (len7 == 126)      total += 2;
        else if (len7 == 127) total += 8;
        if (masked)           total += 4;
        return total;
    }

    frame_header  header_{};
    state         state_   = state::ready;
    errc          err_     = errc::success;
    std::byte     buf_[14]{};
    std::uint8_t  buf_pos_ = 0;
    std::uint8_t  needed_  = 0;
};

} // namespace libwspo

#endif // LIBWSPO_FRAME_HPP
