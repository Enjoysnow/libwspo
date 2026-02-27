#include <catch2/catch_test_macros.hpp>
#include <libwspo/utf8.hpp>
#include <vector>

using namespace libwspo;

static std::span<const std::byte> as_bytes(const char* s, std::size_t n) {
    return {reinterpret_cast<const std::byte*>(s), n};
}

static std::span<const std::byte> as_bytes(std::string_view sv) {
    return as_bytes(sv.data(), sv.size());
}

TEST_CASE("valid ASCII", "[utf8]") {
    CHECK(is_valid_utf8("Hello, World!"));
    CHECK(is_valid_utf8(""));
    CHECK(is_valid_utf8("0123456789"));
}

TEST_CASE("valid 2-byte UTF-8", "[utf8]") {
    CHECK(is_valid_utf8("\xC2\xA3"));       // £  (U+00A3)
    CHECK(is_valid_utf8("\xC3\xA9"));       // é  (U+00E9)
    CHECK(is_valid_utf8("\xDF\xBF"));       // U+07FF
}

TEST_CASE("valid 3-byte UTF-8", "[utf8]") {
    CHECK(is_valid_utf8("\xE2\x82\xAC"));   // €  (U+20AC)
    CHECK(is_valid_utf8("\xEF\xBF\xBD"));   // U+FFFD (replacement char)
}

TEST_CASE("valid 4-byte UTF-8", "[utf8]") {
    CHECK(is_valid_utf8("\xF0\x9F\x98\x80"));  // 😀 (U+1F600)
    CHECK(is_valid_utf8("\xF4\x8F\xBF\xBF"));  // U+10FFFF (max)
}

TEST_CASE("invalid: lone continuation byte", "[utf8]") {
    CHECK(!is_valid_utf8("\x80"));
    CHECK(!is_valid_utf8("\xBF"));
}

TEST_CASE("invalid: missing continuation byte", "[utf8]") {
    CHECK(!is_valid_utf8("\xC2"));            // 2-byte start, no continuation
    CHECK(!is_valid_utf8("\xE2\x82"));        // 3-byte start, only 1 continuation
    CHECK(!is_valid_utf8("\xF0\x9F\x98"));    // 4-byte start, only 2 continuations
}

TEST_CASE("invalid: overlong encoding", "[utf8]") {
    CHECK(!is_valid_utf8("\xC0\x80"));        // overlong NUL
    CHECK(!is_valid_utf8("\xC1\xBF"));        // overlong U+007F
    CHECK(!is_valid_utf8("\xE0\x80\x80"));    // overlong 3-byte NUL
    CHECK(!is_valid_utf8("\xE0\x9F\xBF"));    // overlong U+07FF
}

TEST_CASE("invalid: surrogates (U+D800 to U+DFFF)", "[utf8]") {
    CHECK(!is_valid_utf8("\xED\xA0\x80"));    // U+D800
    CHECK(!is_valid_utf8("\xED\xAD\xBF"));    // U+DB7F
    CHECK(!is_valid_utf8("\xED\xBF\xBF"));    // U+DFFF
}

TEST_CASE("invalid: beyond U+10FFFF", "[utf8]") {
    CHECK(!is_valid_utf8("\xF4\x90\x80\x80")); // U+110000
    CHECK(!is_valid_utf8("\xF5\x80\x80\x80")); // invalid start byte
}

TEST_CASE("invalid: unexpected start bytes", "[utf8]") {
    CHECK(!is_valid_utf8("\xFE"));
    CHECK(!is_valid_utf8("\xFF"));
}

TEST_CASE("incremental validation across boundaries", "[utf8]") {
    // Split a valid 3-byte sequence across two chunks
    utf8_validator v;
    CHECK(v.validate(as_bytes("\xE2\x82")));     // partial €
    CHECK(v.valid());
    CHECK(!v.finish());                            // incomplete

    CHECK(v.validate(as_bytes("\xAC")));          // complete €
    CHECK(v.finish());
}

TEST_CASE("incremental validation detects error", "[utf8]") {
    utf8_validator v;
    CHECK(v.validate(as_bytes("Hello")));
    CHECK(!v.validate(as_bytes("\xFF")));
    CHECK(!v.valid());
}

TEST_CASE("validator reset", "[utf8]") {
    utf8_validator v;
    v.validate(as_bytes("\xFF"));
    CHECK(!v.valid());
    v.reset();
    CHECK(v.validate(as_bytes("OK")));
    CHECK(v.finish());
}
