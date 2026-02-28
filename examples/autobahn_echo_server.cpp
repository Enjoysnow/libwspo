// autobahn_echo_server.cpp — Long-running WebSocket echo server for
// Autobahn Testsuite (fuzzingclient) or browser interop testing.
//
// Usage: autobahn_echo_server [port]
// Default port 9001 (Autobahn default). Then run e.g.:
//   docker run -it --rm --network host crossbario/autobahn-testsuite \
//     wstest -m fuzzingclient -s /config/fuzzingclient.json
// with config pointing to ws://127.0.0.1:9001

#include "socket_util.hpp"

#include <iostream>
#include <cstring>

using namespace libwspo;

static void handle_connection(socket_t peer) {
    try {
        ws_server_handshake(peer);

        for (;;) {
            ws_frame f = ws_recv_frame(peer);

            switch (f.hdr.op) {
            case opcode::text:
            case opcode::binary:
            case opcode::continuation:
                ws_send_frame(peer, f.hdr.op, f.payload.data(), f.payload.size(),
                              f.hdr.fin(), false);
                break;
            case opcode::ping:
                ws_send_frame(peer, opcode::pong, f.payload.data(), f.payload.size(),
                              true, false);
                break;
            case opcode::close:
                ws_send_frame(peer, opcode::close,
                              f.payload.data(), f.payload.size(), true, false);
                return;
            default:
                break;
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "[echo] " << e.what() << "\n";
    }
}

int main(int argc, char* argv[]) {
    std::uint16_t port = 9001;
    if (argc >= 2)
        port = static_cast<std::uint16_t>(std::stoi(argv[1]));

    wsa_init wsa;

    sock_guard listen_sock(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    auto actual_port = bind_listen(listen_sock, port);

    std::cout << "WebSocket echo server on 127.0.0.1:" << actual_port
              << " (for Autobahn fuzzingclient or browser interop)\n";

    for (;;) {
        sockaddr_in ca{};
        socklen_t cl = sizeof(ca);
        socket_t fd = accept(listen_sock, reinterpret_cast<sockaddr*>(&ca), &cl);
        if (fd == bad_sock) continue;
        sock_guard peer(fd);
        handle_connection(peer);
    }
}
