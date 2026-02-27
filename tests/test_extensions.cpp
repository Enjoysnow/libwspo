#ifdef LIBWSPO_HAS_DEFLATE

#include <catch2/catch_test_macros.hpp>
#include <libwspo/extensions.hpp>
#include <vector>
#include <string>

using namespace libwspo;

TEST_CASE("deflate compress/decompress roundtrip", "[extensions]") {
    deflate_extension::config cfg;
    deflate_extension ext(cfg);

    std::string input = "Hello, WebSocket compression! This is a test message.";
    std::span<const std::byte> in_span(
        reinterpret_cast<const std::byte*>(input.data()), input.size());

    auto compressed = ext.compress(in_span);
    REQUIRE(compressed.has_value());
    CHECK(compressed->size() < input.size());  // should compress

    auto decompressed = ext.decompress(*compressed);
    REQUIRE(decompressed.has_value());
    CHECK(decompressed->size() == input.size());
    CHECK(std::memcmp(decompressed->data(), input.data(), input.size()) == 0);
}

TEST_CASE("deflate empty input", "[extensions]") {
    deflate_extension::config cfg;
    deflate_extension ext(cfg);

    auto compressed = ext.compress({});
    REQUIRE(compressed.has_value());

    auto decompressed = ext.decompress(*compressed);
    REQUIRE(decompressed.has_value());
    CHECK(decompressed->empty());
}

TEST_CASE("deflate large input", "[extensions]") {
    deflate_extension::config cfg;
    deflate_extension ext(cfg);

    std::vector<std::byte> input(100000);
    for (std::size_t i = 0; i < input.size(); ++i)
        input[i] = static_cast<std::byte>(i % 256);

    auto compressed = ext.compress(input);
    REQUIRE(compressed.has_value());
    CHECK(compressed->size() < input.size());

    auto decompressed = ext.decompress(*compressed);
    REQUIRE(decompressed.has_value());
    CHECK(*decompressed == input);
}

TEST_CASE("deflate multiple messages", "[extensions]") {
    deflate_extension::config cfg;
    deflate_extension ext(cfg);

    for (int i = 0; i < 5; ++i) {
        std::string msg = "Message number " + std::to_string(i);
        std::span<const std::byte> in(
            reinterpret_cast<const std::byte*>(msg.data()), msg.size());

        auto comp = ext.compress(in);
        REQUIRE(comp.has_value());
        auto decomp = ext.decompress(*comp);
        REQUIRE(decomp.has_value());
        CHECK(std::string_view(
            reinterpret_cast<const char*>(decomp->data()), decomp->size()) == msg);
    }
}

TEST_CASE("parse extension offers", "[extensions]") {
    std::vector<std::pair<std::string_view, std::vector<extension_param>>> offers;

    parse_extension_offers(
        "permessage-deflate; server_no_context_takeover; client_max_window_bits=12",
        [&](std::string_view name, std::span<const extension_param> params) {
            auto& entry = offers.emplace_back();
            entry.first = name;
            for (auto& p : params) entry.second.push_back(p);
        });

    REQUIRE(offers.size() == 1);
    CHECK(offers[0].first == "permessage-deflate");
    REQUIRE(offers[0].second.size() == 2);
    CHECK(offers[0].second[0].name == "server_no_context_takeover");
    CHECK(offers[0].second[0].value.empty());
    CHECK(offers[0].second[1].name == "client_max_window_bits");
    CHECK(offers[0].second[1].value == "12");
}

TEST_CASE("negotiate permessage-deflate", "[extensions]") {
    // Parse the offer string into extension_params, then negotiate
    std::vector<extension_param> params;
    parse_extension_offers(
        "permessage-deflate; server_no_context_takeover",
        [&](std::string_view name, std::span<const extension_param> p) {
            if (name == "permessage-deflate") {
                for (auto& ep : p) params.push_back(ep);
            }
        });

    auto result = deflate_extension::negotiate(params);
    REQUIRE(result.has_value());
    CHECK(result->server_no_context_takeover);
}

TEST_CASE("build offer string", "[extensions]") {
    deflate_extension::config cfg;
    cfg.client_max_window_bits = 12;
    auto offer = deflate_extension::build_offer(cfg);
    CHECK(offer.find("permessage-deflate") != std::string::npos);
    CHECK(offer.find("client_max_window_bits=12") != std::string::npos);
}

#else

// Provide a dummy test when deflate is disabled
#include <catch2/catch_test_macros.hpp>
TEST_CASE("deflate disabled", "[extensions]") {
    SUCCEED("permessage-deflate not enabled; skipping extension tests");
}

#endif // LIBWSPO_HAS_DEFLATE
