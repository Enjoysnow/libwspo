// text_greeting.cpp — WebSocket text message exchange example.
//
// Demonstrates a client and server exchanging text "blessing" messages
// over a WebSocket connection using libwspo + raw sockets.
//
// Usage:  text_greeting          (runs both client & server in one process)
//         text_greeting server   (run server only, prints port)
//         text_greeting client <port>

#include "socket_util.hpp"

#include <iostream>
#include <string>
#include <thread>

using namespace libwspo;

// ────────────────────────────────────────────────────────────────────────────
// Server: accept one client, exchange greetings, close gracefully.
// ────────────────────────────────────────────────────────────────────────────

static void run_server(std::uint16_t port, bool standalone) {
    wsa_init wsa;

    sock_guard listen_sock(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    auto actual_port = bind_listen(listen_sock, port);

    if (standalone)
        std::cout << "[server] listening on 127.0.0.1:" << actual_port << "\n";

    sockaddr_in ca{};
    socklen_t cl = sizeof(ca);
    sock_guard peer(accept(listen_sock,
                           reinterpret_cast<sockaddr*>(&ca), &cl));
    if (peer.fd == bad_sock) return;

    // WebSocket handshake
    ws_server_handshake(peer);
    std::cout << "[server] handshake complete\n";

    // Receive client's greeting
    auto msg = ws_recv_text(peer);
    std::cout << "[server] received: " << msg << "\n";

    // Send a greeting back (server → client, no mask)
    ws_send_text(peer, "Happy New Year from Server!", /*mask=*/false);
    std::cout << "[server] sent greeting\n";

    // Receive client's close frame, reply with close
    auto close_frame = ws_recv_frame(peer);
    if (close_frame.hdr.op == opcode::close) {
        ws_send_frame(peer, opcode::close,
                      close_frame.payload.data(), close_frame.payload.size());
        std::cout << "[server] close handshake done\n";
    }
}

// ────────────────────────────────────────────────────────────────────────────
// Client: connect, exchange greetings, initiate close.
// ────────────────────────────────────────────────────────────────────────────

static void run_client(std::uint16_t port) {
    wsa_init wsa;

    sock_guard s(tcp_connect(port));

    // WebSocket handshake
    auto host = "127.0.0.1:" + std::to_string(port);
    ws_client_handshake(s, host);
    std::cout << "[client] handshake complete\n";

    // Send a greeting (client must mask)
    ws_send_text(s, "Hello! Best wishes from Client!", /*mask=*/true);
    std::cout << "[client] sent greeting\n";

    // Receive server's greeting
    auto reply = ws_recv_text(s);
    std::cout << "[client] received: " << reply << "\n";

    // Initiate close
    std::array<std::byte, 125> cp{};
    auto cp_len = *serialize_close_payload(status_code::normal_closure, "bye", cp);
    ws_send_frame(s, opcode::close, cp.data(), cp_len, true, /*mask=*/true);

    auto close_reply = ws_recv_frame(s);
    std::cout << "[client] close handshake done\n";
    (void)close_reply;
}

// ────────────────────────────────────────────────────────────────────────────
// main
// ────────────────────────────────────────────────────────────────────────────

int main(int argc, char* argv[]) {
    try {
        if (argc >= 2 && std::string(argv[1]) == "server") {
            std::uint16_t p = (argc >= 3) ? static_cast<std::uint16_t>(std::stoi(argv[2])) : 0;
            run_server(p, true);
            return 0;
        }
        if (argc >= 3 && std::string(argv[1]) == "client") {
            run_client(static_cast<std::uint16_t>(std::stoi(argv[2])));
            return 0;
        }

        // Default: run both in one process via threads
        wsa_init wsa;
        sock_guard listen_sock(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
        auto port = bind_listen(listen_sock);
        std::cout << "=== Text Greeting Demo (port " << port << ") ===\n";

        std::thread srv([&] {
            sockaddr_in ca{};
            socklen_t cl = sizeof(ca);
            sock_guard peer(accept(listen_sock,
                                   reinterpret_cast<sockaddr*>(&ca), &cl));
            ws_server_handshake(peer);
            std::cout << "[server] handshake OK\n";

            auto msg = ws_recv_text(peer);
            std::cout << "[server] got: " << msg << "\n";

            ws_send_text(peer, "Happy New Year from Server!", false);

            auto cf = ws_recv_frame(peer);
            if (cf.hdr.op == opcode::close)
                ws_send_frame(peer, opcode::close,
                              cf.payload.data(), cf.payload.size());
            std::cout << "[server] done\n";
        });

        sock_guard cs(tcp_connect(port));
        auto host = "127.0.0.1:" + std::to_string(port);
        ws_client_handshake(cs, host);
        std::cout << "[client] handshake OK\n";

        ws_send_text(cs, "Hello! Best wishes from Client!", true);

        auto reply = ws_recv_text(cs);
        std::cout << "[client] got: " << reply << "\n";

        std::array<std::byte, 125> cp{};
        auto cpn = *serialize_close_payload(status_code::normal_closure, "bye", cp);
        ws_send_frame(cs, opcode::close, cp.data(), cpn, true, true);
        auto cr = ws_recv_frame(cs);
        (void)cr;
        std::cout << "[client] done\n";

        srv.join();
        std::cout << "=== Success ===\n";
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << "\n";
        return 1;
    }
}
