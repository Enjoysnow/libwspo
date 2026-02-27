#include "libwspo/extensions.hpp"

#ifdef LIBWSPO_HAS_DEFLATE

#include <zlib.h>
#include <algorithm>
#include <cstring>

namespace libwspo {

// ── pimpl impl ─────────────────────────────────────────────────────────────

struct deflate_extension::impl {
    z_stream deflate_stream{};
    z_stream inflate_stream{};
    config   cfg{};
    std::pmr::memory_resource* mr = nullptr;
    bool deflate_init = false;
    bool inflate_init = false;

    ~impl() {
        if (deflate_init) deflateEnd(&deflate_stream);
        if (inflate_init) inflateEnd(&inflate_stream);
    }
};

// ── Construction ───────────────────────────────────────────────────────────

deflate_extension::deflate_extension(
        const config& cfg,
        std::pmr::memory_resource* mr)
    : pimpl_(std::make_unique<impl>())
{
    auto& d = *pimpl_;
    d.cfg = cfg;
    d.mr  = mr;

    // Initialise deflate
    std::memset(&d.deflate_stream, 0, sizeof(z_stream));
    int ret = deflateInit2(
        &d.deflate_stream,
        Z_DEFAULT_COMPRESSION,
        Z_DEFLATED,
        -static_cast<int>(cfg.client_max_window_bits),  // negative = raw deflate
        8,  // memLevel
        Z_DEFAULT_STRATEGY);
    d.deflate_init = (ret == Z_OK);

    // Initialise inflate
    std::memset(&d.inflate_stream, 0, sizeof(z_stream));
    ret = inflateInit2(
        &d.inflate_stream,
        -static_cast<int>(cfg.server_max_window_bits));
    d.inflate_init = (ret == Z_OK);
}

deflate_extension::~deflate_extension() = default;

deflate_extension::deflate_extension(deflate_extension&& other) noexcept
    : pimpl_(std::move(other.pimpl_)) {}

deflate_extension& deflate_extension::operator=(
        deflate_extension&& other) noexcept {
    pimpl_ = std::move(other.pimpl_);
    return *this;
}

// ── compress ───────────────────────────────────────────────────────────────

expected<std::pmr::vector<std::byte>, errc>
deflate_extension::compress(std::span<const std::byte> payload)
{
    if (!pimpl_ || !pimpl_->deflate_init)
        return unexpected(errc::deflate_error);

    auto& zs = pimpl_->deflate_stream;
    std::pmr::vector<std::byte> out(pimpl_->mr);
    out.resize(deflateBound(&zs, static_cast<uLong>(payload.size())));

    zs.next_in  = reinterpret_cast<Bytef*>(
        const_cast<std::byte*>(payload.data()));
    zs.avail_in = static_cast<uInt>(payload.size());
    zs.next_out = reinterpret_cast<Bytef*>(out.data());
    zs.avail_out = static_cast<uInt>(out.size());

    int ret = deflate(&zs, Z_SYNC_FLUSH);
    if (ret != Z_OK && ret != Z_BUF_ERROR)
        return unexpected(errc::deflate_error);

    std::size_t produced = out.size() - zs.avail_out;

    // Remove trailing 0x00 0x00 0xFF 0xFF (RFC 7692 §7.2.1)
    if (produced >= 4) {
        auto* tail = reinterpret_cast<const std::uint8_t*>(
            out.data() + produced - 4);
        if (tail[0] == 0x00 && tail[1] == 0x00 &&
            tail[2] == 0xFF && tail[3] == 0xFF)
            produced -= 4;
    }

    out.resize(produced);

    // Reset if no_context_takeover
    if (pimpl_->cfg.client_no_context_takeover)
        deflateReset(&zs);

    return out;
}

// ── decompress ─────────────────────────────────────────────────────────────

expected<std::pmr::vector<std::byte>, errc>
deflate_extension::decompress(std::span<const std::byte> payload)
{
    if (!pimpl_ || !pimpl_->inflate_init)
        return unexpected(errc::deflate_error);

    auto& zs = pimpl_->inflate_stream;
    std::pmr::vector<std::byte> out(pimpl_->mr);

    // Append trailing 0x00 0x00 0xFF 0xFF before decompressing
    std::pmr::vector<std::byte> input(pimpl_->mr);
    input.resize(payload.size() + 4);
    std::memcpy(input.data(), payload.data(), payload.size());
    input[payload.size()    ] = std::byte{0x00};
    input[payload.size() + 1] = std::byte{0x00};
    input[payload.size() + 2] = std::byte{0xFF};
    input[payload.size() + 3] = std::byte{0xFF};

    zs.next_in  = reinterpret_cast<Bytef*>(input.data());
    zs.avail_in = static_cast<uInt>(input.size());

    // Decompress in chunks
    constexpr std::size_t chunk = 4096;
    std::size_t total = 0;

    do {
        out.resize(total + chunk);
        zs.next_out  = reinterpret_cast<Bytef*>(out.data() + total);
        zs.avail_out = static_cast<uInt>(chunk);

        int ret = inflate(&zs, Z_SYNC_FLUSH);
        if (ret != Z_OK && ret != Z_BUF_ERROR)
            return unexpected(errc::deflate_error);

        total += chunk - zs.avail_out;
    } while (zs.avail_out == 0);

    out.resize(total);

    if (pimpl_->cfg.server_no_context_takeover)
        inflateReset(&zs);

    return out;
}

// ── negotiate ──────────────────────────────────────────────────────────────

expected<deflate_extension::config, errc>
deflate_extension::negotiate(
        std::span<const extension_param> client_params,
        const config& server_pref) noexcept
{
    config result = server_pref;

    for (const auto& p : client_params) {
        if (p.name == "server_no_context_takeover")
            result.server_no_context_takeover = true;
        else if (p.name == "client_no_context_takeover")
            result.client_no_context_takeover = true;
        else if (p.name == "server_max_window_bits") {
            if (!p.value.empty()) {
                int v = 0;
                for (char c : p.value) {
                    if (c < '0' || c > '9')
                        return unexpected(errc::extension_error);
                    v = v * 10 + (c - '0');
                }
                if (v < 8 || v > 15)
                    return unexpected(errc::extension_error);
                result.server_max_window_bits =
                    std::min(static_cast<std::uint8_t>(v),
                             server_pref.server_max_window_bits);
            }
        } else if (p.name == "client_max_window_bits") {
            if (!p.value.empty()) {
                int v = 0;
                for (char c : p.value) {
                    if (c < '0' || c > '9')
                        return unexpected(errc::extension_error);
                    v = v * 10 + (c - '0');
                }
                if (v < 8 || v > 15)
                    return unexpected(errc::extension_error);
                result.client_max_window_bits = static_cast<std::uint8_t>(v);
            }
        }
    }

    return result;
}

// ── build_offer / build_response ───────────────────────────────────────────

std::string deflate_extension::build_offer(const config& cfg) {
    std::string s = "permessage-deflate";
    if (cfg.client_no_context_takeover)
        s += "; client_no_context_takeover";
    if (cfg.server_no_context_takeover)
        s += "; server_no_context_takeover";
    if (cfg.client_max_window_bits != 15) {
        s += "; client_max_window_bits=";
        s += std::to_string(cfg.client_max_window_bits);
    }
    if (cfg.server_max_window_bits != 15) {
        s += "; server_max_window_bits=";
        s += std::to_string(cfg.server_max_window_bits);
    }
    return s;
}

std::string deflate_extension::build_response(const config& cfg) {
    return build_offer(cfg);  // same format
}

} // namespace libwspo

#endif // LIBWSPO_HAS_DEFLATE
