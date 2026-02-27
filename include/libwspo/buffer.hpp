#ifndef LIBWSPO_BUFFER_HPP
#define LIBWSPO_BUFFER_HPP

#include "libwspo/frame.hpp"
#include "libwspo/masking.hpp"

#include <cassert>
#include <cstddef>
#include <cstring>
#include <memory_resource>
#include <span>
#include <vector>

namespace libwspo {

/// Convenience alias for a PMR-backed byte vector.
using byte_vector = std::pmr::vector<std::byte>;

// ── frame_buffer ───────────────────────────────────────────────────────────
//
// A buffer that reserves max_header_size bytes at the front so that the
// complete frame (header + payload) can be obtained as one contiguous
// span — avoiding a copy of the header into a separate buffer or a
// scatter/gather write.
//
//   +--- max_header_size ---+---- payload ----+
//   |  (reserved / header)  |   user data     |
//
// Usage:
//   frame_buffer buf;
//   auto payload = buf.prepare_payload(100);
//   // fill payload with data…
//   auto wire = buf.finalise(make_frame_header(opcode::text, 100, true));
//   // wire is contiguous: header ++ payload
//

class frame_buffer {
public:
    explicit frame_buffer(
        std::pmr::memory_resource* mr = std::pmr::get_default_resource())
        : data_(mr)
    {}

    /// Reserve space and return a writable span for the payload.
    std::span<std::byte> prepare_payload(std::size_t payload_size) {
        data_.resize(max_header_size + payload_size);
        return std::span<std::byte>(
            data_.data() + max_header_size, payload_size);
    }

    /// Write the frame header just before the payload and return the
    /// full wire-format span (header + payload).  The header is written
    /// right-aligned so that the returned span is contiguous.
    std::span<const std::byte> finalise(const frame_header& hdr) noexcept {
        std::size_t hdr_len = hdr.header_size();
        std::size_t payload_len = data_.size() - max_header_size;
        assert(payload_len == hdr.payload_length);

        std::byte* hdr_start = data_.data() + (max_header_size - hdr_len);
        (void)serialize_frame_header(hdr,
            std::span<std::byte>(hdr_start, max_header_size));

        // Optionally apply mask in-place
        if (hdr.masked()) {
            apply_mask(
                std::span<std::byte>(
                    data_.data() + max_header_size, payload_len),
                hdr.masking_key);
        }

        return std::span<const std::byte>(hdr_start, hdr_len + payload_len);
    }

    /// Access the underlying PMR vector.
    [[nodiscard]] byte_vector&       storage()       noexcept { return data_; }
    [[nodiscard]] const byte_vector& storage() const noexcept { return data_; }

private:
    byte_vector data_;
};

} // namespace libwspo

#endif // LIBWSPO_BUFFER_HPP
