// socket_util.hpp — Minimal cross-platform socket helpers for libwspo examples.
#ifndef EXAMPLE_SOCKET_UTIL_HPP
#define EXAMPLE_SOCKET_UTIL_HPP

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
  constexpr socket_t bad_sock = INVALID_SOCKET;

  struct wsa_init {
      WSADATA d;
      wsa_init()  { WSAStartup(MAKEWORD(2,2), &d); }
      ~wsa_init() { WSACleanup(); }
  };
  inline int  close_socket(socket_t s) { return closesocket(s); }
#else
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  using socket_t = int;
  constexpr socket_t bad_sock = -1;
  struct wsa_init {};
  inline int close_socket(socket_t s) { return close(s); }
#endif

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>

// ── RAII socket ─────────────────────────────────────────────────────────────

struct sock_guard {
    socket_t fd = bad_sock;
    explicit sock_guard(socket_t f = bad_sock) : fd(f) {}
    ~sock_guard() { if (fd != bad_sock) close_socket(fd); }
    sock_guard(sock_guard&& o) noexcept : fd(o.fd) { o.fd = bad_sock; }
    sock_guard& operator=(sock_guard&& o) noexcept {
        if (fd != bad_sock) close_socket(fd);
        fd = o.fd; o.fd = bad_sock; return *this;
    }
    sock_guard(const sock_guard&) = delete;
    sock_guard& operator=(const sock_guard&) = delete;
    operator socket_t() const noexcept { return fd; }   // NOLINT
};

// ── Send / Recv helpers ─────────────────────────────────────────────────────

inline void send_all(socket_t s, const void* data, std::size_t len) {
    auto* p = static_cast<const char*>(data);
    while (len > 0) {
        auto n = send(s, p, static_cast<int>(len), 0);
        if (n <= 0) throw std::runtime_error("send failed");
        p   += n;
        len -= static_cast<std::size_t>(n);
    }
}

inline std::size_t recv_exact(socket_t s, void* buf, std::size_t len) {
    auto* p = static_cast<char*>(buf);
    std::size_t got = 0;
    while (got < len) {
        auto n = recv(s, p + got, static_cast<int>(len - got), 0);
        if (n <= 0) break;
        got += static_cast<std::size_t>(n);
    }
    return got;
}

// ── WebSocket frame send/recv (using libwspo) ──────────────────────────────

#include <libwspo.hpp>
#include <array>
#include <vector>

// Send one WebSocket frame.
// If |do_mask| is true the payload is masked (clients must mask).
inline void ws_send_frame(socket_t s, libwspo::opcode op,
                          const void* payload, std::size_t len,
                          bool fin = true, bool do_mask = false)
{
    using namespace libwspo;
    std::array<std::byte, 4> mkey{};
    if (do_mask) mkey = generate_masking_key();

    auto hdr = make_frame_header(op, len, fin, do_mask, mkey);
    std::array<std::byte, 14> wire{};
    auto wlen = serialize_frame_header(hdr, wire);
    send_all(s, wire.data(), wlen);

    if (len > 0) {
        std::vector<std::byte> buf(len);
        std::memcpy(buf.data(), payload, len);
        if (do_mask) apply_mask(buf, mkey);
        send_all(s, buf.data(), buf.size());
    }
}

// Receive one WebSocket frame. Returns the unmasked payload.
struct ws_frame {
    libwspo::frame_header hdr;
    std::vector<std::byte> payload;
};

inline ws_frame ws_recv_frame(socket_t s) {
    using namespace libwspo;

    // Read first 2 bytes to determine header length
    std::uint8_t first2[2];
    if (recv_exact(s, first2, 2) < 2)
        throw std::runtime_error("connection closed");

    std::size_t extra = 0;
    auto len7 = first2[1] & 0x7Fu;
    if (len7 == 126) extra += 2;
    else if (len7 == 127) extra += 8;
    if (first2[1] & 0x80u) extra += 4;

    std::vector<std::byte> hdr_buf(2 + extra);
    std::memcpy(hdr_buf.data(), first2, 2);
    if (extra > 0) recv_exact(s, hdr_buf.data() + 2, extra);

    auto parsed = parse_frame_header(hdr_buf);
    if (!parsed) throw std::runtime_error("bad frame header");

    std::vector<std::byte> payload(
        static_cast<std::size_t>(parsed->header.payload_length));
    if (!payload.empty())
        recv_exact(s, payload.data(), payload.size());

    if (parsed->header.masked())
        apply_mask(payload, parsed->header.masking_key);

    return {parsed->header, std::move(payload)};
}

// Convenience: send a text frame (string)
inline void ws_send_text(socket_t s, std::string_view msg, bool mask) {
    ws_send_frame(s, libwspo::opcode::text, msg.data(), msg.size(), true, mask);
}

// Convenience: receive a text frame as string
inline std::string ws_recv_text(socket_t s) {
    auto f = ws_recv_frame(s);
    return std::string(reinterpret_cast<const char*>(f.payload.data()),
                       f.payload.size());
}

// ── WebSocket handshake helpers ─────────────────────────────────────────────

// Client side: perform the opening handshake, return the socket key used.
inline std::array<std::byte,16> ws_client_handshake(
        socket_t s, std::string_view host, std::string_view path = "/")
{
    using namespace libwspo;
    auto key = generate_key();
    auto req = build_client_request_string(
        std::string(host), std::string(path), key);
    send_all(s, req.data(), req.size());

    char resp[4096];
    auto n = recv(s, resp, sizeof(resp) - 1, 0);
    if (n <= 0) throw std::runtime_error("handshake recv failed");
    resp[n] = '\0';

    auto r = validate_server_response(
        std::string_view(resp, static_cast<std::size_t>(n)), key);
    if (!r) throw std::runtime_error("handshake validation failed");
    return key;
}

// Server side: wait for and complete the handshake.
inline void ws_server_handshake(socket_t s) {
    using namespace libwspo;
    char req[4096];
    auto n = recv(s, req, sizeof(req) - 1, 0);
    if (n <= 0) throw std::runtime_error("handshake recv failed");
    req[n] = '\0';

    auto info = parse_client_request(
        std::string_view(req, static_cast<std::size_t>(n)));
    if (!info) throw std::runtime_error("bad client request");

    auto resp = build_server_response_string(info->key);
    send_all(s, resp.data(), resp.size());
}

// ── Listen helper ───────────────────────────────────────────────────────────

// Bind a TCP socket to loopback:port, listen, return the actual port.
inline std::uint16_t bind_listen(socket_t s, std::uint16_t port = 0) {
    int on = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&on), sizeof(on));
    sockaddr_in a{};
    a.sin_family      = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port        = htons(port);
    if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0)
        throw std::runtime_error("bind failed");
    socklen_t len = sizeof(a);
    getsockname(s, reinterpret_cast<sockaddr*>(&a), &len);
    if (listen(s, 1) != 0)
        throw std::runtime_error("listen failed");
    return ntohs(a.sin_port);
}

inline socket_t tcp_connect(std::uint16_t port) {
    socket_t s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == bad_sock) throw std::runtime_error("socket failed");
    sockaddr_in a{};
    a.sin_family      = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port        = htons(port);
    if (connect(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0) {
        close_socket(s);
        throw std::runtime_error("connect failed");
    }
    return s;
}

#endif // EXAMPLE_SOCKET_UTIL_HPP
