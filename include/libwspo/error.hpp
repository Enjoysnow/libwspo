#ifndef LIBWSPO_ERROR_HPP
#define LIBWSPO_ERROR_HPP

#include <cstdint>
#include <type_traits>
#include <memory>       // std::construct_at
#include <functional>   // std::invoke
#include <utility>      // std::forward, std::move

// Detect std::expected availability
#include <version>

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
    return "unknown error";
}

// ── expected<T,E> ──────────────────────────────────────────────────────────

#if defined(__cpp_lib_expected) && __cpp_lib_expected >= 202211L

// ── Use standard library expected ──────────────────────────────────────────
#include <expected>

using std::expected;
using std::unexpected;
using std::unexpect;
using std::unexpect_t;

#else // polyfill

// ── unexpected<E> wrapper ──────────────────────────────────────────────────

template<class E>
class unexpected {
    E err_;
public:
    constexpr explicit unexpected(const E& e)
        noexcept(std::is_nothrow_copy_constructible_v<E>) : err_(e) {}
    constexpr explicit unexpected(E&& e)
        noexcept(std::is_nothrow_move_constructible_v<E>) : err_(std::move(e)) {}

    [[nodiscard]] constexpr const E&  error() const&  noexcept { return err_; }
    [[nodiscard]] constexpr E&        error() &       noexcept { return err_; }
    [[nodiscard]] constexpr E&&       error() &&      noexcept { return std::move(err_); }
    [[nodiscard]] constexpr const E&& error() const&& noexcept { return std::move(err_); }
};

template<class E> unexpected(E) -> unexpected<E>;

struct unexpect_t { explicit constexpr unexpect_t() noexcept = default; };
inline constexpr unexpect_t unexpect{};

// ── expected<T,E> polyfill ─────────────────────────────────────────────────

template<class T, class E>
class expected {
    union {
        T val_;
        E err_;
    };
    bool has_val_;

public:
    using value_type      = T;
    using error_type      = E;
    using unexpected_type = unexpected<E>;

    // ── Construction ────────────────────────────────────────────────────

    constexpr expected()
        noexcept(std::is_nothrow_default_constructible_v<T>)
        requires std::is_default_constructible_v<T>
        : val_{}, has_val_(true) {}

    constexpr expected(const T& v)
        noexcept(std::is_nothrow_copy_constructible_v<T>)
        : val_(v), has_val_(true) {}

    constexpr expected(T&& v)
        noexcept(std::is_nothrow_move_constructible_v<T>)
        : val_(std::move(v)), has_val_(true) {}

    template<class G>
        requires std::is_constructible_v<E, const G&>
    constexpr expected(const unexpected<G>& u)
        noexcept(std::is_nothrow_constructible_v<E, const G&>)
        : err_(u.error()), has_val_(false) {}

    template<class G>
        requires std::is_constructible_v<E, G>
    constexpr expected(unexpected<G>&& u)
        noexcept(std::is_nothrow_constructible_v<E, G>)
        : err_(std::move(u).error()), has_val_(false) {}

    template<class... Args>
        requires std::is_constructible_v<T, Args...>
    constexpr explicit expected(std::in_place_t, Args&&... args)
        noexcept(std::is_nothrow_constructible_v<T, Args...>)
        : val_(std::forward<Args>(args)...), has_val_(true) {}

    template<class... Args>
        requires std::is_constructible_v<E, Args...>
    constexpr explicit expected(unexpect_t, Args&&... args)
        noexcept(std::is_nothrow_constructible_v<E, Args...>)
        : err_(std::forward<Args>(args)...), has_val_(false) {}

    // ── Copy / Move ─────────────────────────────────────────────────────

    constexpr expected(const expected&)
        requires (std::is_trivially_copy_constructible_v<T> &&
                  std::is_trivially_copy_constructible_v<E>) = default;

    constexpr expected(const expected& o)
        noexcept(std::is_nothrow_copy_constructible_v<T> &&
                 std::is_nothrow_copy_constructible_v<E>)
        : has_val_(o.has_val_)
    {
        if (has_val_) std::construct_at(&val_, o.val_);
        else          std::construct_at(&err_, o.err_);
    }

    constexpr expected(expected&&)
        requires (std::is_trivially_move_constructible_v<T> &&
                  std::is_trivially_move_constructible_v<E>) = default;

    constexpr expected(expected&& o)
        noexcept(std::is_nothrow_move_constructible_v<T> &&
                 std::is_nothrow_move_constructible_v<E>)
        : has_val_(o.has_val_)
    {
        if (has_val_) std::construct_at(&val_, std::move(o.val_));
        else          std::construct_at(&err_, std::move(o.err_));
    }

    // ── Destructor ──────────────────────────────────────────────────────

    constexpr ~expected()
        requires (std::is_trivially_destructible_v<T> &&
                  std::is_trivially_destructible_v<E>) = default;

    constexpr ~expected() {
        if (has_val_) val_.~T();
        else          err_.~E();
    }

    // ── Assignment ──────────────────────────────────────────────────────

    constexpr expected& operator=(const expected&)
        requires (std::is_trivially_copy_assignable_v<T> &&
                  std::is_trivially_copy_assignable_v<E> &&
                  std::is_trivially_copy_constructible_v<T> &&
                  std::is_trivially_copy_constructible_v<E> &&
                  std::is_trivially_destructible_v<T> &&
                  std::is_trivially_destructible_v<E>) = default;

    constexpr expected& operator=(const expected& o) {
        if (this == &o) return *this;
        if (has_val_ && o.has_val_) {
            val_ = o.val_;
        } else if (!has_val_ && !o.has_val_) {
            err_ = o.err_;
        } else if (has_val_) {
            val_.~T();
            std::construct_at(&err_, o.err_);
            has_val_ = false;
        } else {
            err_.~E();
            std::construct_at(&val_, o.val_);
            has_val_ = true;
        }
        return *this;
    }

    constexpr expected& operator=(expected&&)
        requires (std::is_trivially_move_assignable_v<T> &&
                  std::is_trivially_move_assignable_v<E> &&
                  std::is_trivially_move_constructible_v<T> &&
                  std::is_trivially_move_constructible_v<E> &&
                  std::is_trivially_destructible_v<T> &&
                  std::is_trivially_destructible_v<E>) = default;

    constexpr expected& operator=(expected&& o) {
        if (this == &o) return *this;
        if (has_val_ && o.has_val_) {
            val_ = std::move(o.val_);
        } else if (!has_val_ && !o.has_val_) {
            err_ = std::move(o.err_);
        } else if (has_val_) {
            val_.~T();
            std::construct_at(&err_, std::move(o.err_));
            has_val_ = false;
        } else {
            err_.~E();
            std::construct_at(&val_, std::move(o.val_));
            has_val_ = true;
        }
        return *this;
    }

    // ── Observers ───────────────────────────────────────────────────────

    [[nodiscard]] constexpr bool has_value() const noexcept { return has_val_; }
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return has_val_; }

    [[nodiscard]] constexpr const T&  value() const&  noexcept { return val_; }
    [[nodiscard]] constexpr T&        value() &       noexcept { return val_; }
    [[nodiscard]] constexpr T&&       value() &&      noexcept { return std::move(val_); }

    [[nodiscard]] constexpr const E&  error() const&  noexcept { return err_; }
    [[nodiscard]] constexpr E&        error() &       noexcept { return err_; }
    [[nodiscard]] constexpr E&&       error() &&      noexcept { return std::move(err_); }

    [[nodiscard]] constexpr const T&  operator*() const& noexcept { return val_; }
    [[nodiscard]] constexpr T&        operator*() &      noexcept { return val_; }
    [[nodiscard]] constexpr T&&       operator*() &&     noexcept { return std::move(val_); }

    [[nodiscard]] constexpr const T*  operator->() const noexcept { return &val_; }
    [[nodiscard]] constexpr T*        operator->()       noexcept { return &val_; }

    // ── Monadic ─────────────────────────────────────────────────────────

    template<class F>
    constexpr auto and_then(F&& f) & {
        using U = std::remove_cvref_t<std::invoke_result_t<F, T&>>;
        if (has_val_) return std::invoke(std::forward<F>(f), val_);
        return U(unexpect, err_);
    }

    template<class F>
    constexpr auto and_then(F&& f) const& {
        using U = std::remove_cvref_t<std::invoke_result_t<F, const T&>>;
        if (has_val_) return std::invoke(std::forward<F>(f), val_);
        return U(unexpect, err_);
    }

    template<class F>
    constexpr auto transform(F&& f) & {
        using U = std::remove_cvref_t<std::invoke_result_t<F, T&>>;
        if (has_val_) return expected<U, E>(std::invoke(std::forward<F>(f), val_));
        return expected<U, E>(unexpect, err_);
    }

    template<class F>
    constexpr auto transform(F&& f) const& {
        using U = std::remove_cvref_t<std::invoke_result_t<F, const T&>>;
        if (has_val_) return expected<U, E>(std::invoke(std::forward<F>(f), val_));
        return expected<U, E>(unexpect, err_);
    }

    template<class U>
    [[nodiscard]] constexpr T value_or(U&& default_value) const& {
        return has_val_ ? val_ : static_cast<T>(std::forward<U>(default_value));
    }

    template<class U>
    [[nodiscard]] constexpr T value_or(U&& default_value) && {
        return has_val_ ? std::move(val_) : static_cast<T>(std::forward<U>(default_value));
    }
};

#endif // __cpp_lib_expected

} // namespace libwspo

#endif // LIBWSPO_ERROR_HPP
