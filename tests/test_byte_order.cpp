#include <catch2/catch_test_macros.hpp>
#include <libwspo/byte_order.hpp>
#include <array>

using namespace libwspo;

TEST_CASE("byte_swap uint16", "[byte_order]") {
    CHECK(byte_swap(std::uint16_t{0x0102}) == 0x0201);
    CHECK(byte_swap(std::uint16_t{0x0000}) == 0x0000);
    CHECK(byte_swap(std::uint16_t{0xFFFF}) == 0xFFFF);
    CHECK(byte_swap(std::uint16_t{0xFF00}) == 0x00FF);
}

TEST_CASE("byte_swap uint32", "[byte_order]") {
    CHECK(byte_swap(std::uint32_t{0x01020304}) == 0x04030201);
    CHECK(byte_swap(std::uint32_t{0x00000000}) == 0x00000000);
    CHECK(byte_swap(std::uint32_t{0xFF000000}) == 0x000000FF);
}

TEST_CASE("byte_swap uint64", "[byte_order]") {
    CHECK(byte_swap(std::uint64_t{0x0102030405060708ULL}) == 0x0807060504030201ULL);
}

TEST_CASE("host_to_network / network_to_host roundtrip u16", "[byte_order]") {
    std::uint16_t val = 0x1234;
    CHECK(network_to_host(host_to_network(val)) == val);
}

TEST_CASE("host_to_network / network_to_host roundtrip u64", "[byte_order]") {
    std::uint64_t val = 0x0123456789ABCDEFULL;
    CHECK(network_to_host(host_to_network(val)) == val);
}

TEST_CASE("read_be16", "[byte_order]") {
    std::array<std::byte, 2> buf{std::byte{0x01}, std::byte{0x00}};
    CHECK(read_be16(buf) == 256);
}

TEST_CASE("write_be16 then read_be16", "[byte_order]") {
    std::array<std::byte, 2> buf{};
    write_be16(buf, 12345);
    CHECK(read_be16(buf) == 12345);
}

TEST_CASE("read_be64", "[byte_order]") {
    std::array<std::byte, 8> buf{};
    for (int i = 0; i < 8; ++i) buf[static_cast<std::size_t>(i)] = std::byte{0};
    buf[6] = std::byte{0x01};
    buf[7] = std::byte{0x00};
    CHECK(read_be64(buf) == 256);
}

TEST_CASE("write_be64 then read_be64", "[byte_order]") {
    std::array<std::byte, 8> buf{};
    std::uint64_t val = 0x0102030405060708ULL;
    write_be64(buf, val);
    CHECK(read_be64(buf) == val);
}

TEST_CASE("byte_swap self-inverse u16", "[byte_order]") {
    std::uint16_t val = 0xABCD;
    CHECK(byte_swap(byte_swap(val)) == val);
}

TEST_CASE("byte_swap self-inverse u64", "[byte_order]") {
    std::uint64_t val = 0xDEADBEEFCAFEBABEULL;
    CHECK(byte_swap(byte_swap(val)) == val);
}
