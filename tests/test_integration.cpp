// Integration test: local TCP loopback WebSocket handshake + frame exchange
// This test creates a local server socket, performs a full WebSocket interaction.

#include <catch2/catch_test_macros.hpp>
#include <libwspo.hpp>
#include <array>
#include <cstring>
#include <thread>
#include <vector>

// ── Platform-specific socket setup ─────────────────────────────────────────

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  using socket_t = SOCKET;
  constexpr socket_t invalid_socket = INVALID_SOCKET;

  struct wsa_guard {
      WSADATA wsa;
      wsa_guard() { WSAStartup(MAKEWORD(2, 2), &wsa); }
      ~wsa_guard() { WSACleanup(); }
  };

  inline int close_socket(socket_t s) { return closesocket(s); }
  inline int sock_error() { return WSAGetLastError(); }
  inline int send_bytes(socket_t s, const char* b, int n) {
      return send(s, b, n, 0);
  }
  inline int recv_bytes(socket_t s, char* b, int n) {
      return recv(s, b, n, 0);
  }
#else
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  #include <cerrno>
  using socket_t = int;
  constexpr socket_t invalid_socket = -1;

  struct wsa_guard { wsa_guard() = default; };  // no-op on POSIX, use [[maybe_unused]] at call sites

  inline int close_socket(socket_t s) { return close(s); }
  inline int sock_error() { return errno; }
  inline int send_bytes(socket_t s, const char* b, int n) {
      return static_cast<int>(send(s, b, static_cast<std::size_t>(n), 0));
  }
  inline int recv_bytes(socket_t s, char* b, int n) {
      return static_cast<int>(recv(s, b, static_cast<std::size_t>(n), 0));
  }
#endif

// ── RAII socket guard ──────────────────────────────────────────────────────

struct socket_guard {
    socket_t fd;
    socket_guard() : fd(invalid_socket) {}
    explicit socket_guard(socket_t f) : fd(f) {}
    ~socket_guard() { if (fd != invalid_socket) close_socket(fd); }
    socket_guard(const socket_guard&) = delete;
    socket_guard& operator=(const socket_guard&) = delete;
    socket_guard(socket_guard&& o) noexcept : fd(o.fd) { o.fd = invalid_socket; }
    socket_guard& operator=(socket_guard&& o) noexcept {
        if (fd != invalid_socket) close_socket(fd);
        fd = o.fd; o.fd = invalid_socket; return *this;
    }
    [[nodiscard]] operator socket_t() const noexcept { return fd; }  // NOLINT
};

// ── Helpers ────────────────────────────────────────────────────────────────

static bool send_all(socket_t s, const void* data, std::size_t len) {
    auto* p = static_cast<const char*>(data);
    while (len > 0) {
        auto sent = send_bytes(s, p, static_cast<int>(len));
        if (sent <= 0) return false;
        p += sent;
        len -= static_cast<std::size_t>(sent);
    }
    return true;
}

static std::size_t recv_all(socket_t s, void* data, std::size_t len) {
    auto* p = static_cast<char*>(data);
    std::size_t total = 0;
    while (total < len) {
        auto got = recv_bytes(s, p + total, static_cast<int>(len - total));
        if (got <= 0) break;
        total += static_cast<std::size_t>(got);
    }
    return total;
}

// ── Integration Tests ──────────────────────────────────────────────────────

using namespace libwspo;

TEST_CASE("full WebSocket handshake + text echo", "[integration]") {
    [[maybe_unused]] wsa_guard wsa;

    // Create server socket
    socket_guard server_sock(
        socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    REQUIRE(server_sock.fd != invalid_socket);

    // Allow reuse
    int optval = 1;
    setsockopt(server_sock, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&optval), sizeof(optval));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;  // OS-assigned port

    REQUIRE(bind(server_sock, reinterpret_cast<sockaddr*>(&addr),
                 sizeof(addr)) == 0);

    // Get the assigned port
    socklen_t addr_len = sizeof(addr);
    REQUIRE(getsockname(server_sock,
                        reinterpret_cast<sockaddr*>(&addr), &addr_len) == 0);
    auto port = ntohs(addr.sin_port);

    REQUIRE(listen(server_sock, 1) == 0);

    // Server thread: accept, handshake, echo one text frame back
    std::thread server_thread([&]() {
        sockaddr_in client_addr{};
        socklen_t cl = sizeof(client_addr);
        socket_guard client(
            accept(server_sock,
                   reinterpret_cast<sockaddr*>(&client_addr), &cl));
        if (client.fd == invalid_socket) return;

        // Receive client handshake request
        char req_buf[4096];
        auto req_len = recv_bytes(client, req_buf,
                                  static_cast<int>(sizeof(req_buf) - 1));
        if (req_len <= 0) return;
        req_buf[req_len] = '\0';

        auto info = parse_client_request(
            std::string_view(req_buf, static_cast<std::size_t>(req_len)));
        if (!info) return;

        auto response = build_server_response_string(info->key);
        send_all(client, response.data(), response.size());

        // Receive a frame — read header first, then payload
        char frame_buf[1024];
        std::size_t total = recv_all(client, frame_buf, 2);
        if (total < 2) return;

        // Determine how much more header to read
        auto b1 = static_cast<std::uint8_t>(frame_buf[1]);
        std::size_t more = 0;
        auto len7 = b1 & 0x7Fu;
        if (len7 == 126) more += 2;
        else if (len7 == 127) more += 8;
        if (b1 & 0x80u) more += 4;  // masked

        if (more > 0) {
            auto got = recv_all(client, frame_buf + total, more);
            total += got;
        }

        auto parsed = parse_frame_header(
            {reinterpret_cast<const std::byte*>(frame_buf), total});
        if (!parsed) return;

        // Read payload
        auto payload_len = parsed->header.payload_length;
        if (payload_len > 0) {
            auto got = recv_all(client,
                frame_buf + total, static_cast<std::size_t>(payload_len));
            total += got;
        }

        auto frame_len = static_cast<int>(total);

        // Extract and unmask payload
        auto payload_start = parsed->bytes_consumed;
        if (payload_start + parsed->header.payload_length > static_cast<std::size_t>(frame_len))
            return;

        std::vector<std::byte> payload(
            reinterpret_cast<const std::byte*>(frame_buf) + payload_start,
            reinterpret_cast<const std::byte*>(frame_buf) + payload_start + parsed->header.payload_length);

        if (parsed->header.masked())
            apply_mask(payload, parsed->header.masking_key);

        // Echo back unmasked (server-to-client must not mask)
        auto echo_hdr = make_frame_header(
            parsed->header.op, payload.size(), true, false);
        std::array<std::byte, 14> wire{};
        auto wire_len = serialize_frame_header(echo_hdr, wire);
        send_all(client, wire.data(), wire_len);
        send_all(client, payload.data(), payload.size());
    });

    // Client: connect, handshake, send text, receive echo
    socket_guard client_sock(
        socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    REQUIRE(client_sock.fd != invalid_socket);

    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    dest.sin_port = htons(port);
    REQUIRE(connect(client_sock, reinterpret_cast<sockaddr*>(&dest),
                    sizeof(dest)) == 0);

    // Send handshake
    auto key = generate_key();
    auto host = "127.0.0.1:" + std::to_string(port);
    auto request = build_client_request_string(host, "/", key);
    REQUIRE(send_all(client_sock, request.data(), request.size()));

    // Receive response
    char resp_buf[4096];
    auto resp_len = recv_bytes(client_sock, resp_buf,
                               static_cast<int>(sizeof(resp_buf) - 1));
    REQUIRE(resp_len > 0);
    resp_buf[resp_len] = '\0';

    auto result = validate_server_response(
        std::string_view(resp_buf, static_cast<std::size_t>(resp_len)), key);
    REQUIRE(result.has_value());

    // Send a text frame (client must mask)
    const char* msg = "Hello, WebSocket!";
    auto msg_len = std::strlen(msg);
    auto mask_key = generate_masking_key();
    auto hdr = make_frame_header(opcode::text, msg_len, true, true, mask_key);

    std::array<std::byte, 14> wire{};
    auto wire_len = serialize_frame_header(hdr, wire);
    REQUIRE(send_all(client_sock, wire.data(), wire_len));

    std::vector<std::byte> masked_payload(msg_len);
    std::memcpy(masked_payload.data(), msg, msg_len);
    apply_mask(masked_payload, mask_key);
    REQUIRE(send_all(client_sock, masked_payload.data(), masked_payload.size()));

    // Receive echo
    char echo_buf[1024];
    auto echo_len = recv_all(client_sock, echo_buf, 2 + msg_len);
    REQUIRE(echo_len >= 2);

    auto echo_parsed = parse_frame_header(
        {reinterpret_cast<const std::byte*>(echo_buf), echo_len});
    REQUIRE(echo_parsed.has_value());
    CHECK(echo_parsed->header.op == opcode::text);
    CHECK(!echo_parsed->header.masked());
    CHECK(echo_parsed->header.payload_length == msg_len);

    auto echo_payload_start = echo_parsed->bytes_consumed;
    std::string echo_msg(
        echo_buf + echo_payload_start,
        static_cast<std::size_t>(echo_parsed->header.payload_length));
    CHECK(echo_msg == std::string(msg));

    server_thread.join();
}

TEST_CASE("close handshake over loopback", "[integration]") {
    [[maybe_unused]] wsa_guard wsa;

    socket_guard server_sock(
        socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    REQUIRE(server_sock.fd != invalid_socket);

    int optval = 1;
    setsockopt(server_sock, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&optval), sizeof(optval));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;

    REQUIRE(bind(server_sock, reinterpret_cast<sockaddr*>(&addr),
                 sizeof(addr)) == 0);

    socklen_t addr_len = sizeof(addr);
    getsockname(server_sock,
                reinterpret_cast<sockaddr*>(&addr), &addr_len);
    auto port = ntohs(addr.sin_port);
    REQUIRE(listen(server_sock, 1) == 0);

    std::thread server_thread([&]() {
        sockaddr_in ca{};
        socklen_t cl = sizeof(ca);
        socket_guard peer(accept(server_sock,
                                 reinterpret_cast<sockaddr*>(&ca), &cl));
        if (peer.fd == invalid_socket) return;

        // Skip handshake for this test — raw frame exchange
        // Receive close frame from client
        char buf[128];
        auto n = recv_bytes(peer, buf, sizeof(buf));
        if (n <= 0) return;

        auto parsed = parse_frame_header(
            {reinterpret_cast<const std::byte*>(buf),
             static_cast<std::size_t>(n)});
        if (!parsed || parsed->header.op != opcode::close) return;

        // Extract close payload
        auto pstart = parsed->bytes_consumed;
        auto plen = parsed->header.payload_length;
        std::vector<std::byte> payload(
            reinterpret_cast<const std::byte*>(buf) + pstart,
            reinterpret_cast<const std::byte*>(buf) + pstart + plen);
        if (parsed->header.masked())
            apply_mask(payload, parsed->header.masking_key);

        // Echo the close frame back (unmasked)
        auto reply_hdr = make_frame_header(opcode::close, payload.size(), true, false);
        std::array<std::byte, 14> wire{};
        auto wlen = serialize_frame_header(reply_hdr, wire);
        send_all(peer, wire.data(), wlen);
        send_all(peer, payload.data(), payload.size());
    });

    socket_guard client_sock(
        socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    REQUIRE(client_sock.fd != invalid_socket);

    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    dest.sin_port = htons(port);
    REQUIRE(connect(client_sock, reinterpret_cast<sockaddr*>(&dest),
                    sizeof(dest)) == 0);

    // Build and send close frame
    std::array<std::byte, 125> close_payload{};
    auto cp_r = serialize_close_payload(
        status_code::normal_closure, "bye", close_payload);
    REQUIRE(cp_r.has_value());

    auto mask_key = generate_masking_key();
    auto close_hdr = make_frame_header(
        opcode::close, *cp_r, true, true, mask_key);

    std::array<std::byte, 14> wire{};
    auto wlen = serialize_frame_header(close_hdr, wire);
    send_all(client_sock, wire.data(), wlen);

    std::vector<std::byte> masked(close_payload.begin(),
                                   close_payload.begin() + *cp_r);
    apply_mask(masked, mask_key);
    send_all(client_sock, masked.data(), masked.size());

    // Receive close reply
    char buf[128];
    auto n = recv_all(client_sock, buf, sizeof(buf));
    REQUIRE(n > 0);

    auto reply = parse_frame_header(
        {reinterpret_cast<const std::byte*>(buf), n});
    REQUIRE(reply.has_value());
    CHECK(reply->header.op == opcode::close);

    auto rpstart = reply->bytes_consumed;
    auto rplen = reply->header.payload_length;
    auto close_info = parse_close_payload(
        {reinterpret_cast<const std::byte*>(buf) + rpstart, rplen});
    REQUIRE(close_info.has_value());
    CHECK(close_info->code == status_code::normal_closure);
    CHECK(std::string(close_info->reason) == "bye");

    server_thread.join();
}
