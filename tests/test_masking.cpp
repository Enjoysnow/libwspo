#include <catch2/catch_test_macros.hpp>
#include <libwspo/masking.hpp>
#include <array>
#include <cstring>
#include <vector>

using namespace libwspo;

TEST_CASE("mask empty data", "[masking]") {
    std::array<std::byte, 4> key{
        std::byte{0x37}, std::byte{0xFA}, std::byte{0x21}, std::byte{0x3D}};
    std::span<std::byte> empty;
    apply_mask(empty, key);  // should not crash
}

TEST_CASE("mask self-inverse", "[masking]") {
    std::array<std::byte, 4> key{
        std::byte{0x37}, std::byte{0xFA}, std::byte{0x21}, std::byte{0x3D}};

    std::vector<std::byte> original(256);
    for (std::size_t i = 0; i < original.size(); ++i)
        original[i] = static_cast<std::byte>(i & 0xFF);

    auto masked = original;
    apply_mask(masked, key);
    CHECK(masked != original);

    apply_mask(masked, key);
    CHECK(masked == original);
}

TEST_CASE("mask correctness RFC example", "[masking]") {
    // RFC 6455 §5.7 example: "Hello" masked with key 0x37FA213D
    std::array<std::byte, 4> key{
        std::byte{0x37}, std::byte{0xFA}, std::byte{0x21}, std::byte{0x3D}};

    std::array<std::byte, 5> data{
        std::byte{'H'}, std::byte{'e'}, std::byte{'l'},
        std::byte{'l'}, std::byte{'o'}};

    apply_mask(data, key);

    CHECK(data[0] == static_cast<std::byte>('H' ^ 0x37));
    CHECK(data[1] == static_cast<std::byte>('e' ^ 0xFA));
    CHECK(data[2] == static_cast<std::byte>('l' ^ 0x21));
    CHECK(data[3] == static_cast<std::byte>('l' ^ 0x3D));
    CHECK(data[4] == static_cast<std::byte>('o' ^ 0x37));
}

TEST_CASE("mask various lengths", "[masking]") {
    std::array<std::byte, 4> key{
        std::byte{0xAA}, std::byte{0xBB}, std::byte{0xCC}, std::byte{0xDD}};

    for (auto len : {std::size_t{1}, std::size_t{2}, std::size_t{3}, std::size_t{4},
                      std::size_t{5}, std::size_t{7}, std::size_t{8}, std::size_t{9},
                      std::size_t{15}, std::size_t{16}, std::size_t{17},
                      std::size_t{31}, std::size_t{32}, std::size_t{33}, std::size_t{100}}) {
        std::vector<std::byte> data(len, std::byte{0x42});
        auto original = data;
        apply_mask(data, key);
        apply_mask(data, key);
        CHECK(data == original);
    }
}

TEST_CASE("mask with payload offset", "[masking]") {
    std::array<std::byte, 4> key{
        std::byte{0x11}, std::byte{0x22}, std::byte{0x33}, std::byte{0x44}};

    // Mask a payload in two chunks with proper offset
    std::vector<std::byte> full(8, std::byte{0xFF});
    auto chunk1 = full;
    auto chunk2 = full;

    // Full mask in one call
    apply_mask(full, key, 0);

    // Split: first 3 bytes then remaining 5
    std::vector<std::byte> part1(chunk1.begin(), chunk1.begin() + 3);
    std::vector<std::byte> part2(chunk2.begin() + 3, chunk2.end());
    apply_mask(part1, key, 0);
    apply_mask(part2, key, 3);

    // Recombine and compare
    std::vector<std::byte> combined;
    combined.insert(combined.end(), part1.begin(), part1.end());
    combined.insert(combined.end(), part2.begin(), part2.end());
    CHECK(combined == std::vector<std::byte>(full.begin(), full.end()));
}

TEST_CASE("generate_masking_key produces bytes", "[masking]") {
    auto k1 = generate_masking_key();
    auto k2 = generate_masking_key();
    // Extremely unlikely to be identical
    bool all_zero_k1 = (k1[0] == std::byte{0} && k1[1] == std::byte{0} &&
                        k1[2] == std::byte{0} && k1[3] == std::byte{0});
    CHECK(!all_zero_k1);
    // Two consecutive keys should differ (probabilistically)
    CHECK(k1 != k2);
}
