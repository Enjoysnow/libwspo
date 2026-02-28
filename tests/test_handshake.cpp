#include <catch2/catch_test_macros.hpp>
#include <libwspo/handshake.hpp>
#include <libwspo/base64.hpp>
#include <array>
#include <cstring>

using namespace libwspo;

TEST_CASE("compute_accept_key RFC example", "[handshake]") {
    // RFC 6455 §4.2.2 example
    auto accept = compute_accept_key("dGhlIHNhbXBsZSBub25jZQ==");
    std::string_view result(accept.data(), accept.size());
    CHECK(result == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");
}

TEST_CASE("build and parse client request", "[handshake]") {
    auto key = generate_key();
    auto request = build_client_request_string(
        "example.com", "/chat", key, "chat", "", "http://example.com");

    // Parse the request back
    auto info = parse_client_request(request);
    REQUIRE(info.has_value());
    CHECK(info->resource == "/chat");
    CHECK(info->host == "example.com");
    CHECK(!info->key.empty());
    CHECK(info->protocols == "chat");
    CHECK(info->origin == "http://example.com");
}

TEST_CASE("build and validate server response", "[handshake]") {
    auto key = generate_key();
    auto request = build_client_request_string(
        "example.com", "/", key);

    auto info = parse_client_request(request);
    REQUIRE(info.has_value());

    auto response = build_server_response_string(info->key, "chat");

    auto result = validate_server_response(response, key);
    REQUIRE(result.has_value());
    CHECK(result->selected_protocol == "chat");
}

TEST_CASE("invalid request: missing GET", "[handshake]") {
    auto r = parse_client_request("POST / HTTP/1.1\r\n\r\n");
    CHECK(!r.has_value());
    CHECK(r.error() == errc::invalid_http_request);
}

TEST_CASE("invalid request: missing Upgrade header", "[handshake]") {
    auto r = parse_client_request(
        "GET / HTTP/1.1\r\n"
        "Host: example.com\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "\r\n");
    CHECK(!r.has_value());
    CHECK(r.error() == errc::missing_header);
}

TEST_CASE("invalid request: wrong version", "[handshake]") {
    auto r = parse_client_request(
        "GET / HTTP/1.1\r\n"
        "Host: example.com\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
        "Sec-WebSocket-Version: 8\r\n"
        "\r\n");
    CHECK(!r.has_value());
    CHECK(r.error() == errc::version_mismatch);
}

TEST_CASE("invalid request: invalid key", "[handshake]") {
    // Key must be exactly 24 characters (base64 of 16 bytes)
    auto r = parse_client_request(
        "GET / HTTP/1.1\r\n"
        "Host: example.com\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Key: short\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "\r\n");
    CHECK(!r.has_value());
    CHECK(r.error() == errc::invalid_key);
}

TEST_CASE("validate response: wrong accept key", "[handshake]") {
    auto key = generate_key();
    // Build a response with a different key
    auto response =
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Accept: AAAAAAAAAAAAAAAAAAAAAAAAAAAA\r\n"
        "\r\n";

    auto r = validate_server_response(response, key);
    CHECK(!r.has_value());
    CHECK(r.error() == errc::invalid_accept);
}

TEST_CASE("validate response: non-101 response", "[handshake]") {
    auto key = generate_key();
    auto response =
        "HTTP/1.1 200 OK\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Accept: x\r\n"
        "\r\n";
    auto r = validate_server_response(response, key);
    CHECK(!r.has_value());
    CHECK(r.error() == errc::invalid_http_response);
}

TEST_CASE("validate response: missing Upgrade in Connection", "[handshake]") {
    auto key = generate_key();
    char key_b64[24];
    auto enc = base64_encode(key, std::span(key_b64, 24));
    REQUIRE(enc.has_value());
    CHECK(*enc == 24);
    auto accept = compute_accept_key(std::string_view(key_b64, 24));
    std::string response =
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: keep-alive\r\n"
        "Sec-WebSocket-Accept: ";
    response.append(accept.data(), 28);
    response.append("\r\n\r\n");
    auto r = validate_server_response(response, key);
    CHECK(!r.has_value());
    CHECK(r.error() == errc::missing_header);
}

TEST_CASE("for_each_token", "[handshake]") {
    std::vector<std::string_view> tokens;
    for_each_token("chat, superchat , binary", ',',
        [&](std::string_view tok) { tokens.push_back(tok); });

    REQUIRE(tokens.size() == 3);
    CHECK(tokens[0] == "chat");
    CHECK(tokens[1] == "superchat");
    CHECK(tokens[2] == "binary");
}

TEST_CASE("build client request to buffer", "[handshake]") {
    auto key = generate_key();
    char buf[2048];
    auto r = build_client_request(
        std::span<char>(buf, sizeof(buf)),
        "example.com", "/ws", key);
    REQUIRE(r.has_value());
    CHECK(*r > 0);
    std::string_view sv(buf, *r);
    CHECK(sv.starts_with("GET /ws HTTP/1.1\r\n"));
    CHECK(sv.ends_with("\r\n\r\n"));
}

TEST_CASE("build client request buffer too small", "[handshake]") {
    auto key = generate_key();
    char buf[10];
    auto r = build_client_request(
        std::span<char>(buf, sizeof(buf)),
        "example.com", "/ws", key);
    CHECK(!r.has_value());
    CHECK(r.error() == errc::buffer_too_small);
}
