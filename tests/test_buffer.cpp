#include <catch2/catch_test_macros.hpp>
#include <libwspo/buffer.hpp>
#include <cstring>

using namespace libwspo;

TEST_CASE("frame_buffer prepare and finalise", "[buffer]") {
    frame_buffer buf;
    auto payload = buf.prepare_payload(5);
    REQUIRE(payload.size() == 5);

    // Fill payload with "Hello"
    const char* text = "Hello";
    std::memcpy(payload.data(), text, 5);

    auto hdr = make_frame_header(opcode::text, 5, true);
    auto wire = buf.finalise(hdr);

    // Header should be 2 bytes (7-bit length, no mask): FIN+text=0x81, len=5
    REQUIRE(wire.size() == 2 + 5);
    CHECK(std::to_integer<uint8_t>(wire[0]) == 0x81);
    CHECK(std::to_integer<uint8_t>(wire[1]) == 5);
    CHECK(std::memcmp(wire.data() + 2, "Hello", 5) == 0);
}

TEST_CASE("frame_buffer empty payload", "[buffer]") {
    frame_buffer buf;
    auto payload = buf.prepare_payload(0);
    CHECK(payload.size() == 0);

    auto hdr = make_frame_header(opcode::ping, 0, true);
    auto wire = buf.finalise(hdr);
    REQUIRE(wire.size() == 2);
    CHECK(std::to_integer<uint8_t>(wire[0]) == 0x89); // FIN + ping
    CHECK(std::to_integer<uint8_t>(wire[1]) == 0);
}

TEST_CASE("frame_buffer with masking", "[buffer]") {
    frame_buffer buf;
    auto payload = buf.prepare_payload(4);
    std::memcpy(payload.data(), "ABCD", 4);

    std::array<std::byte, 4> mask_key = {
        std::byte{0x12}, std::byte{0x34}, std::byte{0x56}, std::byte{0x78}};
    auto hdr = make_frame_header(opcode::binary, 4, true, true, mask_key);
    auto wire = buf.finalise(hdr);

    // Header: 2 bytes + 4-byte mask key = 6 bytes, plus 4 payload = 10
    REQUIRE(wire.size() == 10);
    CHECK(std::to_integer<uint8_t>(wire[1]) == (0x80 | 4)); // MASK bit set + len

    // Payload should be XOR-masked
    auto* masked_payload = wire.data() + 6;
    for (std::size_t i = 0; i < 4; ++i) {
        std::byte original = static_cast<std::byte>("ABCD"[i]);
        std::byte expected = original ^ mask_key[i % 4];
        CHECK(masked_payload[i] == expected);
    }
}

TEST_CASE("frame_buffer 16-bit payload length", "[buffer]") {
    frame_buffer buf;
    auto payload = buf.prepare_payload(300);
    REQUIRE(payload.size() == 300);

    auto hdr = make_frame_header(opcode::binary, 300, true);
    auto wire = buf.finalise(hdr);

    // Header: 2 + 2 (extended 16-bit length) = 4 bytes
    REQUIRE(wire.size() == 4 + 300);
    CHECK(std::to_integer<uint8_t>(wire[1]) == 126); // 16-bit extended
}

TEST_CASE("frame_buffer storage accessor", "[buffer]") {
    frame_buffer buf;
    CHECK(buf.storage().empty());
    buf.prepare_payload(10);
    CHECK(buf.storage().size() == max_header_size + 10);
}
