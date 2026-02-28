#include <catch2/catch_test_macros.hpp>
#include <libwspo/close.hpp>
#include <array>
#include <cstring>

using namespace libwspo;

TEST_CASE("parse close with code and reason", "[close]") {
    // status_code 1000 (normal) + "bye"
    std::array<std::byte, 5> payload{
        std::byte{0x03}, std::byte{0xE8},  // 1000 big-endian
        std::byte{'b'}, std::byte{'y'}, std::byte{'e'}};

    auto r = parse_close_payload(payload);
    REQUIRE(r.has_value());
    CHECK(r->code == status_code::normal_closure);
    CHECK(r->reason == "bye");
}

TEST_CASE("parse close with code only", "[close]") {
    std::array<std::byte, 2> payload{
        std::byte{0x03}, std::byte{0xE9}};  // 1001

    auto r = parse_close_payload(payload);
    REQUIRE(r.has_value());
    CHECK(r->code == status_code::going_away);
    CHECK(r->reason.empty());
}

TEST_CASE("parse empty close payload", "[close]") {
    auto r = parse_close_payload({});
    REQUIRE(r.has_value());
    CHECK(r->code == status_code::no_status_received);
    CHECK(r->reason.empty());
}

TEST_CASE("parse close: 1 byte payload is invalid", "[close]") {
    std::array<std::byte, 1> payload{std::byte{0x00}};
    auto r = parse_close_payload(payload);
    CHECK(!r.has_value());
    CHECK(r.error() == errc::invalid_close_payload);
}

TEST_CASE("parse close: invalid code (999)", "[close]") {
    std::array<std::byte, 2> payload{
        std::byte{0x03}, std::byte{0xE7}};  // 999

    auto r = parse_close_payload(payload);
    CHECK(!r.has_value());
    CHECK(r.error() == errc::invalid_close_code);
}

TEST_CASE("parse close: reserved code 1005", "[close]") {
    std::array<std::byte, 2> payload{
        std::byte{0x03}, std::byte{0xED}};  // 1005

    auto r = parse_close_payload(payload);
    CHECK(!r.has_value());
    CHECK(r.error() == errc::invalid_close_code);
}

TEST_CASE("parse close: non-UTF-8 reason", "[close]") {
    std::array<std::byte, 4> payload{
        std::byte{0x03}, std::byte{0xE8},  // 1000
        std::byte{0xFF}, std::byte{0xFE}}; // invalid UTF-8

    auto r = parse_close_payload(payload);
    CHECK(!r.has_value());
    CHECK(r.error() == errc::invalid_utf8);
}

TEST_CASE("serialize close payload", "[close]") {
    std::array<std::byte, 125> buf{};
    auto r = serialize_close_payload(
        status_code::normal_closure, "goodbye", buf);
    REQUIRE(r.has_value());
    CHECK(*r == 9);  // 2 bytes code + 7 bytes "goodbye"

    // Parse it back
    auto parsed = parse_close_payload({buf.data(), *r});
    REQUIRE(parsed.has_value());
    CHECK(parsed->code == status_code::normal_closure);
    CHECK(parsed->reason == "goodbye");
}

TEST_CASE("serialize close payload: code only", "[close]") {
    std::array<std::byte, 125> buf{};
    auto r = serialize_close_payload(status_code::going_away, "", buf);
    REQUIRE(r.has_value());
    CHECK(*r == 2);
}

TEST_CASE("close state machine: client-initiated", "[close]") {
    close_state_machine csm;
    CHECK(csm.state() == close_state::open);

    auto a1 = csm.on_close_sent();
    REQUIRE(a1.has_value());
    CHECK(*a1 == close_action::none);  // just wait for peer's reply
    CHECK(csm.state() == close_state::sent);

    auto a2 = csm.on_close_received();
    REQUIRE(a2.has_value());
    CHECK(*a2 == close_action::close_transport);
    CHECK(csm.state() == close_state::closed);
}

TEST_CASE("close state machine: server-initiated", "[close]") {
    close_state_machine csm;

    auto a1 = csm.on_close_received();
    REQUIRE(a1.has_value());
    CHECK(*a1 == close_action::reply_close);
    CHECK(csm.state() == close_state::received);

    auto a2 = csm.on_close_sent();
    REQUIRE(a2.has_value());
    CHECK(*a2 == close_action::close_transport);
    CHECK(csm.state() == close_state::closed);
}

TEST_CASE("close state machine: double close sent", "[close]") {
    close_state_machine csm;

    (void)csm.on_close_sent();
    auto a = csm.on_close_sent();
    CHECK(!a.has_value());
    CHECK(a.error() == errc::close_already_sent);
}

TEST_CASE("close state machine: double close received", "[close]") {
    close_state_machine csm;

    (void)csm.on_close_received();
    auto a = csm.on_close_received();
    CHECK(!a.has_value());
    CHECK(a.error() == errc::close_already_received);
}

TEST_CASE("close state machine reset", "[close]") {
    close_state_machine csm;
    (void)csm.on_close_sent();
    csm.reset();
    CHECK(csm.state() == close_state::open);
}
