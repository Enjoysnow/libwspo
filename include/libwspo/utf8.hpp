#ifndef LIBWSPO_UTF8_HPP
#define LIBWSPO_UTF8_HPP

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace libwspo {

// ── utf8_validator ─────────────────────────────────────────────────────────
//
// Incremental UTF-8 validator using a DFA (based on Björn Höhrmann's
// algorithm).  Supports validating data across fragment boundaries.
//
// Typical usage:
//   utf8_validator v;
//   v.validate(chunk1);
//   v.validate(chunk2);
//   bool ok = v.finish(); // false if invalid or incomplete sequence

class utf8_validator {
public:
    constexpr utf8_validator() noexcept = default;

    /// Feed a chunk of bytes.  Returns false immediately if invalid UTF-8
    /// is detected.  Returns true if the data is valid so far (may be in
    /// the middle of a multi-byte sequence).
    bool validate(std::span<const std::byte> data) noexcept;

    /// Finish validation.  Returns true only if the accumulated data forms
    /// complete, valid UTF-8 (no truncated multi-byte sequences).
    [[nodiscard]] bool finish() const noexcept { return state_ == 0; }

    /// Check whether any invalid byte has been seen.
    [[nodiscard]] bool valid() const noexcept { return state_ != 1; }

    /// Reset the validator to its initial state.
    constexpr void reset() noexcept { state_ = 0; }

private:
    std::uint32_t state_ = 0;  // 0 = accept, 1 = reject, 2-8 = intermediate
};

// ── Convenience one-shot validation ────────────────────────────────────────

[[nodiscard]] bool is_valid_utf8(std::string_view s) noexcept;
[[nodiscard]] bool is_valid_utf8(std::span<const std::byte> data) noexcept;

} // namespace libwspo

#endif // LIBWSPO_UTF8_HPP
