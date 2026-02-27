#include <catch2/catch_test_macros.hpp>
#include <libwspo/base64.hpp>
#include <cstring>

using namespace libwspo;

static std::span<const std::byte> str_bytes(const char* s) {
    return {reinterpret_cast<const std::byte*>(s), std::strlen(s)};
}

// ── RFC 4648 test vectors ──────────────────────────────────────────────────

TEST_CASE("base64 encode empty", "[base64]") {
    CHECK(base64_encode(str_bytes("")) == "");
}

TEST_CASE("base64 encode 'f'", "[base64]") {
    CHECK(base64_encode(str_bytes("f")) == "Zg==");
}

TEST_CASE("base64 encode 'fo'", "[base64]") {
    CHECK(base64_encode(str_bytes("fo")) == "Zm8=");
}

TEST_CASE("base64 encode 'foo'", "[base64]") {
    CHECK(base64_encode(str_bytes("foo")) == "Zm9v");
}

TEST_CASE("base64 encode 'foob'", "[base64]") {
    CHECK(base64_encode(str_bytes("foob")) == "Zm9vYg==");
}

TEST_CASE("base64 encode 'fooba'", "[base64]") {
    CHECK(base64_encode(str_bytes("fooba")) == "Zm9vYmE=");
}

TEST_CASE("base64 encode 'foobar'", "[base64]") {
    CHECK(base64_encode(str_bytes("foobar")) == "Zm9vYmFy");
}

TEST_CASE("base64 encode to buffer", "[base64]") {
    char buf[16];
    auto r = base64_encode(str_bytes("foo"),
                           std::span<char>(buf, sizeof(buf)));
    REQUIRE(r.has_value());
    CHECK(*r == 4);
    CHECK(std::string_view(buf, 4) == "Zm9v");
}

TEST_CASE("base64 encode buffer too small", "[base64]") {
    char buf[2];
    auto r = base64_encode(str_bytes("foo"),
                           std::span<char>(buf, sizeof(buf)));
    CHECK(!r.has_value());
    CHECK(r.error() == errc::buffer_too_small);
}

TEST_CASE("base64 decode 'Zm9v'", "[base64]") {
    std::byte buf[4];
    auto r = base64_decode("Zm9v", std::span<std::byte>(buf, 4));
    REQUIRE(r.has_value());
    CHECK(*r == 3);
    CHECK(buf[0] == std::byte{'f'});
    CHECK(buf[1] == std::byte{'o'});
    CHECK(buf[2] == std::byte{'o'});
}

TEST_CASE("base64 decode 'Zm9vYmFy'", "[base64]") {
    std::byte buf[8];
    auto r = base64_decode("Zm9vYmFy", std::span<std::byte>(buf, 8));
    REQUIRE(r.has_value());
    CHECK(*r == 6);
    CHECK(std::string_view(reinterpret_cast<const char*>(buf), 6) == "foobar");
}

TEST_CASE("base64 decode with padding", "[base64]") {
    std::byte buf[4];
    auto r = base64_decode("Zg==", std::span<std::byte>(buf, 4));
    REQUIRE(r.has_value());
    CHECK(*r == 1);
    CHECK(buf[0] == std::byte{'f'});
}

TEST_CASE("base64 encode/decode roundtrip", "[base64]") {
    const char* input = "Hello, WebSocket!";
    auto encoded = base64_encode(str_bytes(input));

    std::vector<std::byte> decoded(base64_max_decoded_size(encoded.size()));
    auto r = base64_decode(encoded,
                           std::span<std::byte>(decoded));
    REQUIRE(r.has_value());
    decoded.resize(*r);

    CHECK(std::string_view(
        reinterpret_cast<const char*>(decoded.data()), decoded.size())
        == input);
}

TEST_CASE("base64 decode invalid characters in first two positions", "[base64]") {
    std::byte buf[4];
    auto r = base64_decode("@@@@", std::span<std::byte>(buf, 4));
    CHECK(!r.has_value());
    CHECK(r.error() == errc::invalid_encoding);
}

TEST_CASE("base64 decode invalid character in third position", "[base64]") {
    std::byte buf[4];
    auto r = base64_decode("Zm@v", std::span<std::byte>(buf, 4));
    CHECK(!r.has_value());
    CHECK(r.error() == errc::invalid_encoding);
}

TEST_CASE("base64 decode invalid character in fourth position", "[base64]") {
    std::byte buf[4];
    auto r = base64_decode("Zm9@", std::span<std::byte>(buf, 4));
    CHECK(!r.has_value());
    CHECK(r.error() == errc::invalid_encoding);
}

TEST_CASE("base64 decode wrong length", "[base64]") {
    std::byte buf[4];
    auto r = base64_decode("abc", std::span<std::byte>(buf, 4));
    CHECK(!r.has_value());
    CHECK(r.error() == errc::invalid_encoding);
}
