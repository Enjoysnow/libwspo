#ifndef LIBWSPO_EXTENSIONS_HPP
#define LIBWSPO_EXTENSIONS_HPP

#include "libwspo/error.hpp"
#include "libwspo/types.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <memory_resource>
#include <span>
#include <string_view>
#include <vector>

namespace libwspo {

// ── Extension negotiation helpers ──────────────────────────────────────────

struct extension_param {
    std::string_view name;
    std::string_view value;   // empty if the parameter has no value
};

/// Parse a Sec-WebSocket-Extensions header value and invoke |on_offer|
/// for each extension offer.  |params| points to a short-lived stack array
/// and is only valid during the callback invocation.
template<class F>
void parse_extension_offers(std::string_view header, F&& on_offer) {
    // Split on ','
    while (!header.empty()) {
        auto comma = header.find(',');
        auto offer = header.substr(0, comma);
        // trim
        while (!offer.empty() && offer.front() == ' ') offer.remove_prefix(1);
        while (!offer.empty() && offer.back()  == ' ') offer.remove_suffix(1);

        if (!offer.empty()) {
            // Parse extension name and params (split on ';')
            extension_param params[16];
            std::size_t     num_params = 0;
            std::string_view name;

            auto semi = offer.find(';');
            name = offer.substr(0, semi);
            while (!name.empty() && name.back() == ' ') name.remove_suffix(1);

            if (semi != std::string_view::npos) {
                auto rest = offer.substr(semi + 1);
                while (!rest.empty() && num_params < 16) {
                    semi = rest.find(';');
                    auto p = rest.substr(0, semi);
                    while (!p.empty() && p.front() == ' ') p.remove_prefix(1);
                    while (!p.empty() && p.back()  == ' ') p.remove_suffix(1);

                    if (!p.empty()) {
                        auto eq = p.find('=');
                        if (eq != std::string_view::npos) {
                            auto pname = p.substr(0, eq);
                            auto pval  = p.substr(eq + 1);
                            // Trim whitespace around '='
                            while (!pname.empty() && pname.back()  == ' ') pname.remove_suffix(1);
                            while (!pval.empty()  && pval.front() == ' ') pval.remove_prefix(1);
                            params[num_params].name  = pname;
                            params[num_params].value = pval;
                        } else {
                            params[num_params].name  = p;
                            params[num_params].value = {};
                        }
                        ++num_params;
                    }

                    if (semi == std::string_view::npos) break;
                    rest.remove_prefix(semi + 1);
                }
            }

            on_offer(name,
                     std::span<const extension_param>(params, num_params));
        }

        if (comma == std::string_view::npos) break;
        header.remove_prefix(comma + 1);
    }
}

// ── permessage-deflate (RFC 7692) ──────────────────────────────────────────

#ifdef LIBWSPO_HAS_DEFLATE

class deflate_extension {
public:
    struct config {
        bool          server_no_context_takeover = false;
        bool          client_no_context_takeover = false;
        std::uint8_t  server_max_window_bits     = 15;
        std::uint8_t  client_max_window_bits     = 15;
    };

    explicit deflate_extension(
        const config& cfg = {},
        std::pmr::memory_resource* mr = std::pmr::get_default_resource());

    ~deflate_extension();

    deflate_extension(const deflate_extension&) = delete;
    deflate_extension& operator=(const deflate_extension&) = delete;
    deflate_extension(deflate_extension&& other) noexcept;
    deflate_extension& operator=(deflate_extension&& other) noexcept;

    /// Compress a message payload.
    [[nodiscard]]
    expected<std::pmr::vector<std::byte>, errc> compress(
        std::span<const std::byte> payload);

    /// Decompress a message payload.
    [[nodiscard]]
    expected<std::pmr::vector<std::byte>, errc> decompress(
        std::span<const std::byte> payload);

    /// Name string for extension negotiation headers.
    [[nodiscard]] static constexpr std::string_view name() noexcept {
        return "permessage-deflate";
    }

    /// Negotiate extension parameters from a client offer.
    [[nodiscard]]
    static expected<config, errc> negotiate(
        std::span<const extension_param> client_params,
        const config& server_preference = {}) noexcept;

    /// Build the offer string for a client handshake request.
    [[nodiscard]]
    static std::string build_offer(const config& cfg = {});

    /// Build the server's accepted extension response value.
    [[nodiscard]]
    static std::string build_response(const config& cfg);

private:
    struct impl;
    std::unique_ptr<impl> pimpl_;
};

#endif // LIBWSPO_HAS_DEFLATE

} // namespace libwspo

#endif // LIBWSPO_EXTENSIONS_HPP
