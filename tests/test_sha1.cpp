#include <catch2/catch_test_macros.hpp>
#include <libwspo/sha1.hpp>
#include <cstring>

using namespace libwspo;

static std::array<std::byte, 20> hex_to_bytes(const char* hex) {
    std::array<std::byte, 20> out{};
    for (std::size_t i = 0; i < 20; ++i) {
        auto nibble = [](char c) -> std::uint8_t {
            if (c >= '0' && c <= '9') return static_cast<std::uint8_t>(c - '0');
            if (c >= 'a' && c <= 'f') return static_cast<std::uint8_t>(c - 'a' + 10);
            if (c >= 'A' && c <= 'F') return static_cast<std::uint8_t>(c - 'A' + 10);
            return 0;
        };
        out[i] = static_cast<std::byte>((nibble(hex[i*2]) << 4) | nibble(hex[i*2+1]));
    }
    return out;
}

static std::span<const std::byte> str_bytes(const char* s) {
    return {reinterpret_cast<const std::byte*>(s), std::strlen(s)};
}

TEST_CASE("SHA-1: 'abc' (RFC 3174 test 1)", "[sha1]") {
    auto digest = sha1(str_bytes("abc"));
    auto expected = hex_to_bytes("A9993E364706816ABA3E25717850C26C9CD0D89D");
    CHECK(digest == expected);
}

TEST_CASE("SHA-1: 448-bit message (RFC 3174 test 2)", "[sha1]") {
    auto digest = sha1(str_bytes(
        "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"));
    auto expected = hex_to_bytes("84983E441C3BD26EBAAE4AA1F95129E5E54670F1");
    CHECK(digest == expected);
}

TEST_CASE("SHA-1: empty string", "[sha1]") {
    auto digest = sha1(str_bytes(""));
    auto expected = hex_to_bytes("DA39A3EE5E6B4B0D3255BFEF95601890AFD80709");
    CHECK(digest == expected);
}

TEST_CASE("SHA-1: incremental update", "[sha1]") {
    sha1_context ctx;
    sha1_init(ctx);
    sha1_update(ctx, str_bytes("abc"));
    sha1_update(ctx, str_bytes("dbcdecdefdefg"));
    sha1_update(ctx, str_bytes("efghfghighijhijkijkljklmklmnlmnomnopnopq"));
    auto digest = sha1_final(ctx);
    auto expected = hex_to_bytes("84983E441C3BD26EBAAE4AA1F95129E5E54670F1");
    CHECK(digest == expected);
}

TEST_CASE("SHA-1: WebSocket accept key test vector", "[sha1]") {
    // From RFC 6455 §4.2.2:
    // Input: "dGhlIHNhbXBsZSBub25jZQ==258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
    const char* input =
        "dGhlIHNhbXBsZSBub25jZQ==258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    auto digest = sha1(str_bytes(input));
    auto expected = hex_to_bytes("B37A4F2CC0624F1690F64606CF385945B2BEC4EA");
    CHECK(digest == expected);
}
