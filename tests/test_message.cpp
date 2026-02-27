#include <catch2/catch_test_macros.hpp>
#include <libwspo/message.hpp>
#include <array>
#include <vector>

using namespace libwspo;

using frame_event = message_assembler::frame_event;

static frame_header make_hdr(opcode op, std::uint64_t len, bool fin) {
    return make_frame_header(op, len, fin);
}

TEST_CASE("single unfragmented text message", "[message]") {
    message_assembler asm_;

    auto hdr = make_hdr(opcode::text, 5, true);
    auto payload = std::array<std::byte, 5>{
        std::byte{'H'}, std::byte{'e'}, std::byte{'l'},
        std::byte{'l'}, std::byte{'o'}};

    auto r = asm_.on_frame(hdr, payload);
    REQUIRE(r.has_value());
    CHECK(r->type == frame_event::kind::message_complete);
    CHECK(r->message_op == opcode::text);
}

TEST_CASE("single unfragmented binary message", "[message]") {
    message_assembler asm_;

    auto hdr = make_hdr(opcode::binary, 3, true);
    std::array<std::byte, 3> payload{std::byte{1}, std::byte{2}, std::byte{3}};

    auto r = asm_.on_frame(hdr, payload);
    REQUIRE(r.has_value());
    CHECK(r->type == frame_event::kind::message_complete);
    CHECK(r->message_op == opcode::binary);
}

TEST_CASE("fragmented message (3 frames)", "[message]") {
    message_assembler asm_;

    // Frame 1: text, FIN=0 (start of fragment)
    auto hdr1 = make_hdr(opcode::text, 2, false);
    std::array<std::byte, 2> p1{std::byte{'H'}, std::byte{'e'}};
    auto r1 = asm_.on_frame(hdr1, p1);
    REQUIRE(r1.has_value());
    CHECK(r1->type == frame_event::kind::data_frame);

    // Frame 2: continuation, FIN=0
    auto hdr2 = make_hdr(opcode::continuation, 2, false);
    std::array<std::byte, 2> p2{std::byte{'l'}, std::byte{'l'}};
    auto r2 = asm_.on_frame(hdr2, p2);
    REQUIRE(r2.has_value());
    CHECK(r2->type == frame_event::kind::data_frame);

    // Frame 3: continuation, FIN=1 (end)
    auto hdr3 = make_hdr(opcode::continuation, 1, true);
    std::array<std::byte, 1> p3{std::byte{'o'}};
    auto r3 = asm_.on_frame(hdr3, p3);
    REQUIRE(r3.has_value());
    CHECK(r3->type == frame_event::kind::message_complete);
    CHECK(r3->message_op == opcode::text);
}

TEST_CASE("control frame during fragmentation", "[message]") {
    message_assembler asm_;

    // Start of fragmented message
    auto hdr1 = make_hdr(opcode::text, 2, false);
    std::array<std::byte, 2> p1{std::byte{'H'}, std::byte{'i'}};
    auto r1 = asm_.on_frame(hdr1, p1);
    REQUIRE(r1.has_value());
    CHECK(r1->type == frame_event::kind::data_frame);

    // Interleaved ping (control frames can appear within fragmented messages)
    auto ping = make_hdr(opcode::ping, 0, true);
    auto r2 = asm_.on_frame(ping, {});
    REQUIRE(r2.has_value());
    CHECK(r2->type == frame_event::kind::control_frame);
    CHECK(r2->message_op == opcode::ping);

    // Continue the message
    auto hdr3 = make_hdr(opcode::continuation, 1, true);
    std::array<std::byte, 1> p3{std::byte{'!'}};
    auto r3 = asm_.on_frame(hdr3, p3);
    REQUIRE(r3.has_value());
    CHECK(r3->type == frame_event::kind::message_complete);
}

TEST_CASE("error: unexpected continuation", "[message]") {
    message_assembler asm_;

    auto hdr = make_hdr(opcode::continuation, 5, true);
    std::array<std::byte, 5> payload{};
    auto r = asm_.on_frame(hdr, payload);
    CHECK(!r.has_value());
    CHECK(r.error() == errc::unexpected_continuation);
}

TEST_CASE("error: new message during fragmentation", "[message]") {
    message_assembler asm_;

    // Start fragment
    auto hdr1 = make_hdr(opcode::text, 2, false);
    std::array<std::byte, 2> p1{std::byte{'H'}, std::byte{'i'}};
    (void)asm_.on_frame(hdr1, p1);

    // New data message without finishing the fragment
    auto hdr2 = make_hdr(opcode::binary, 3, true);
    std::array<std::byte, 3> p2{std::byte{1}, std::byte{2}, std::byte{3}};
    auto r = asm_.on_frame(hdr2, p2);
    CHECK(!r.has_value());
    CHECK(r.error() == errc::message_in_progress);
}

TEST_CASE("text message UTF-8 validation failure", "[message]") {
    message_assembler asm_;

    auto hdr = make_hdr(opcode::text, 2, true);
    // Invalid UTF-8: lone continuation byte
    std::array<std::byte, 2> payload{std::byte{0xFF}, std::byte{0xFE}};
    auto r = asm_.on_frame(hdr, payload);
    CHECK(!r.has_value());
    CHECK(r.error() == errc::invalid_utf8);
}

TEST_CASE("message_splitter splits message", "[message]") {
    std::vector<std::byte> payload(25, std::byte{0x42});
    message_splitter splitter(opcode::binary, payload.size(), 10);

    std::vector<frame_header> frames;
    while (splitter.has_next())
        frames.push_back(splitter.next());

    REQUIRE(frames.size() == 3);
    CHECK(frames[0].op == opcode::binary);
    CHECK(!frames[0].fin());  // not final
    CHECK(frames[0].payload_length == 10);

    CHECK(frames[1].op == opcode::continuation);
    CHECK(!frames[1].fin());
    CHECK(frames[1].payload_length == 10);

    CHECK(frames[2].op == opcode::continuation);
    CHECK(frames[2].fin());  // final
    CHECK(frames[2].payload_length == 5);
}

TEST_CASE("message_splitter single frame", "[message]") {
    std::vector<std::byte> payload(50, std::byte{0x42});
    message_splitter splitter(opcode::text, payload.size(), 100);

    std::vector<frame_header> frames;
    while (splitter.has_next())
        frames.push_back(splitter.next());

    REQUIRE(frames.size() == 1);
    CHECK(frames[0].op == opcode::text);
    CHECK(frames[0].fin());
    CHECK(frames[0].payload_length == 50);
}
