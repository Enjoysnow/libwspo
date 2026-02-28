#include <catch2/catch_test_macros.hpp>
#include <libwspo/frame.hpp>
#include <array>
#include <cstring>

using namespace libwspo;

// ── Compile-time guarantees ────────────────────────────────────────────────

static_assert(sizeof(frame_header) == 16);
static_assert(std::is_trivially_copyable_v<frame_header>);
static_assert(std::is_trivially_destructible_v<frame_header>);
static_assert(sizeof(opcode) == 1);
static_assert(sizeof(errc)   == 1);
static_assert(std::is_trivially_copyable_v<parse_result>);

// ── Helper: build raw frame bytes ──────────────────────────────────────────

static std::array<std::byte, 14> make_raw(
    std::uint8_t b0, std::uint8_t b1,
    std::initializer_list<std::uint8_t> extra = {})
{
    std::array<std::byte, 14> buf{};
    buf[0] = std::byte{b0};
    buf[1] = std::byte{b1};
    std::size_t i = 2;
    for (auto v : extra) buf[i++] = std::byte{v};
    return buf;
}

// ── Tests ──────────────────────────────────────────────────────────────────

TEST_CASE("parse minimal text frame", "[frame]") {
    // FIN=1 opcode=1(text) MASK=0 len=0
    auto buf = make_raw(0x81, 0x00);
    auto r = parse_frame_header(buf);
    REQUIRE(r.has_value());
    CHECK(r->bytes_consumed == 2);
    CHECK(r->header.fin());
    CHECK(!r->header.masked());
    CHECK(r->header.op == opcode::text);
    CHECK(r->header.payload_length == 0);
}

TEST_CASE("parse 7-bit length", "[frame]") {
    auto buf = make_raw(0x82, 0x7D);  // binary, len=125
    auto r = parse_frame_header(buf);
    REQUIRE(r.has_value());
    CHECK(r->header.payload_length == 125);
    CHECK(r->bytes_consumed == 2);
}

TEST_CASE("parse 16-bit length", "[frame]") {
    // len=126 → next 2 bytes = 0x01 0x00 = 256
    auto buf = make_raw(0x82, 0x7E, {0x01, 0x00});
    auto r = parse_frame_header(buf);
    REQUIRE(r.has_value());
    CHECK(r->header.payload_length == 256);
    CHECK(r->bytes_consumed == 4);
}

TEST_CASE("parse 64-bit length", "[frame]") {
    // len=127 → next 8 bytes
    auto buf = make_raw(0x82, 0x7F,
        {0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00});
    auto r = parse_frame_header(buf);
    REQUIRE(r.has_value());
    CHECK(r->header.payload_length == 65536);
    CHECK(r->bytes_consumed == 10);
}

TEST_CASE("parse masked frame", "[frame]") {
    // FIN=1 text MASK=1 len=5  key=0x37FA213D
    auto buf = make_raw(0x81, 0x85,
        {0x37, 0xFA, 0x21, 0x3D});
    auto r = parse_frame_header(buf);
    REQUIRE(r.has_value());
    CHECK(r->header.masked());
    CHECK(r->header.payload_length == 5);
    CHECK(r->bytes_consumed == 6);
    CHECK(r->header.masking_key[0] == std::byte{0x37});
    CHECK(r->header.masking_key[1] == std::byte{0xFA});
}

TEST_CASE("parse ping frame", "[frame]") {
    auto buf = make_raw(0x89, 0x00);  // FIN=1 ping len=0
    auto r = parse_frame_header(buf);
    REQUIRE(r.has_value());
    CHECK(r->header.op == opcode::ping);
    CHECK(r->header.fin());
}

TEST_CASE("parse pong frame", "[frame]") {
    auto buf = make_raw(0x8A, 0x05);  // FIN=1 pong len=5
    auto r = parse_frame_header(buf);
    REQUIRE(r.has_value());
    CHECK(r->header.op == opcode::pong);
}

TEST_CASE("error: reserved opcode", "[frame]") {
    auto buf = make_raw(0x83, 0x00);  // opcode=3 (reserved)
    auto r = parse_frame_header(buf);
    REQUIRE(!r.has_value());
    CHECK(r.error() == errc::reserved_opcode);
}

TEST_CASE("error: fragmented control frame", "[frame]") {
    auto buf = make_raw(0x09, 0x00);  // ping with FIN=0
    auto r = parse_frame_header(buf);
    REQUIRE(!r.has_value());
    CHECK(r.error() == errc::fragmented_control);
}

TEST_CASE("error: control frame > 125 bytes", "[frame]") {
    auto buf = make_raw(0x89, 0x7E, {0x00, 0x80});  // ping len=128
    auto r = parse_frame_header(buf);
    REQUIRE(!r.has_value());
    CHECK(r.error() == errc::control_frame_too_large);
}

TEST_CASE("error: incomplete data", "[frame]") {
    std::array<std::byte, 1> buf{std::byte{0x81}};
    auto r = parse_frame_header(buf);
    REQUIRE(!r.has_value());
    CHECK(r.error() == errc::incomplete_data);
}

TEST_CASE("error: payload too large (64-bit length high bit set)", "[frame]") {
    // len=127 with high bit set in extended payload length -> errc::payload_too_large
    auto buf = make_raw(0x82, 0x7F,
        {0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
    auto r = parse_frame_header(buf);
    REQUIRE(!r.has_value());
    CHECK(r.error() == errc::payload_too_large);
}

TEST_CASE("serialize-parse roundtrip", "[frame]") {
    auto hdr = make_frame_header(opcode::binary, 300, true, false);
    std::array<std::byte, 14> wire{};
    auto written = serialize_frame_header(hdr, wire);
    CHECK(written == 4);  // 2 base + 2 extended length

    auto r = parse_frame_header(std::span(wire).first(written));
    REQUIRE(r.has_value());
    CHECK(r->header.op == opcode::binary);
    CHECK(r->header.payload_length == 300);
    CHECK(r->header.fin());
    CHECK(!r->header.masked());
}

TEST_CASE("serialize-parse roundtrip with mask", "[frame]") {
    auto key = std::array<std::byte,4>{
        std::byte{0xAB}, std::byte{0xCD}, std::byte{0xEF}, std::byte{0x01}};
    auto hdr = make_frame_header(opcode::text, 42, true, true, key);
    std::array<std::byte, 14> wire{};
    auto written = serialize_frame_header(hdr, wire);
    CHECK(written == 6);

    auto r = parse_frame_header(std::span(wire).first(written));
    REQUIRE(r.has_value());
    CHECK(r->header.masked());
    CHECK(r->header.masking_key == key);
}

TEST_CASE("incremental parser byte-by-byte", "[frame]") {
    // Build a frame: FIN=1 text MASK=1 len=5 key=...
    auto buf = make_raw(0x81, 0x85,
        {0x37, 0xFA, 0x21, 0x3D});

    frame_parser parser;
    std::size_t total_consumed = 0;
    for (std::size_t i = 0; i < 6; ++i) {
        auto r = parser.feed(std::span(&buf[i], 1));
        total_consumed += r.bytes_consumed;
    }
    CHECK(total_consumed == 6);
    CHECK(parser.current_state() == frame_parser::state::complete);
    CHECK(parser.header().op == opcode::text);
    CHECK(parser.header().masked());
    CHECK(parser.header().payload_length == 5);
}

TEST_CASE("frame_header flag accessors", "[frame]") {
    frame_header hdr{};
    hdr.flags = 0;
    CHECK(!hdr.fin());
    hdr.set_fin(true);
    CHECK(hdr.fin());
    CHECK(hdr.flags == frame_flags::fin);

    hdr.set_rsv1(true);
    CHECK(hdr.rsv1());
    hdr.set_mask(true);
    CHECK(hdr.masked());
    hdr.set_fin(false);
    CHECK(!hdr.fin());
    CHECK(hdr.rsv1());
}

TEST_CASE("frame_header header_size calculation", "[frame]") {
    CHECK(make_frame_header(opcode::text, 0).header_size()     == 2);
    CHECK(make_frame_header(opcode::text, 125).header_size()   == 2);
    CHECK(make_frame_header(opcode::text, 126).header_size()   == 4);
    CHECK(make_frame_header(opcode::text, 65535).header_size() == 4);
    CHECK(make_frame_header(opcode::text, 65536).header_size() == 10);
    CHECK(make_frame_header(opcode::text, 0, true, true).header_size() == 6);
}

TEST_CASE("64-bit payload length roundtrip", "[frame]") {
    std::uint64_t big_len = 0x0001'0000'0000ULL; // 4GB
    auto hdr = make_frame_header(opcode::binary, big_len, true);
    CHECK(hdr.header_size() == 10);

    std::array<std::byte, 14> wire{};
    auto written = serialize_frame_header(hdr, wire);
    CHECK(written == 10);

    auto parsed = parse_frame_header(wire);
    REQUIRE(parsed.has_value());
    CHECK(parsed->header.payload_length == big_len);
    CHECK(parsed->header.op == opcode::binary);
    CHECK(parsed->header.fin());
    CHECK(parsed->bytes_consumed == 10);
}
