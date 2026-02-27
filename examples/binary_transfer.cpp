// binary_transfer.cpp — Client sends its own executable to the server via WebSocket.
//
// Demonstrates sending binary data (the running program's .exe) over
// WebSocket using libwspo's message-splitting for large payloads.
//
// Usage:  binary_transfer          (both client & server in one process)
//         binary_transfer server   (server only, prints port)
//         binary_transfer client <port> [file]  (send a specific file)

#include "socket_util.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

using namespace libwspo;
namespace fs = std::filesystem;

// ── Read a file into a byte vector ──────────────────────────────────────────

static std::vector<std::byte> read_file(const fs::path& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) throw std::runtime_error("cannot open " + path.string());
    auto sz = static_cast<std::size_t>(f.tellg());
    f.seekg(0);
    std::vector<std::byte> data(sz);
    f.read(reinterpret_cast<char*>(data.data()),
           static_cast<std::streamsize>(sz));
    return data;
}

// ── Write received bytes to disk ────────────────────────────────────────────

static void write_file(const fs::path& path,
                       const std::vector<std::byte>& data) {
    std::ofstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot write " + path.string());
    f.write(reinterpret_cast<const char*>(data.data()),
            static_cast<std::streamsize>(data.size()));
}

// ── Send a binary message, splitting into 64 KB frames ──────────────────────

static void ws_send_binary(socket_t s, const std::vector<std::byte>& data,
                           bool mask) {
    constexpr std::uint64_t chunk = 65536;              // 64 KB per frame
    message_splitter splitter(opcode::binary, data.size(), chunk);
    std::size_t offset = 0;

    while (splitter.has_next()) {
        auto hdr = splitter.next();
        auto len = static_cast<std::size_t>(hdr.payload_length);

        std::array<std::byte, 4> mkey{};
        if (mask) {
            mkey = generate_masking_key();
            hdr.set_mask(true);
            hdr.masking_key = mkey;
        }

        // Serialize & send header
        std::array<std::byte, 14> wire{};
        auto wlen = serialize_frame_header(hdr, wire);
        send_all(s, wire.data(), wlen);

        // Send payload (masked if client)
        if (len > 0) {
            std::vector<std::byte> buf(data.begin() + offset,
                                       data.begin() + offset + len);
            if (mask) apply_mask(buf, mkey);
            send_all(s, buf.data(), buf.size());
        }
        offset += len;
    }
}

// ── Receive a complete binary message (possibly fragmented) ─────────────────

static std::vector<std::byte> ws_recv_binary(socket_t s) {
    std::vector<std::byte> result;
    message_assembler assembler;

    for (;;) {
        auto frame = ws_recv_frame(s);
        auto event = assembler.on_frame(frame.hdr,
                                        std::span<const std::byte>(frame.payload));
        if (!event) throw std::runtime_error("protocol error in binary recv");

        if (event->type == message_assembler::frame_event::kind::control_frame) {
            // Handle close or ping inline if needed
            if (frame.hdr.op == opcode::close) break;
            continue;
        }

        result.insert(result.end(), frame.payload.begin(), frame.payload.end());

        if (event->type == message_assembler::frame_event::kind::message_complete)
            break;
    }
    return result;
}

// ────────────────────────────────────────────────────────────────────────────
// Server: receive binary data and save to "received.bin"
// ────────────────────────────────────────────────────────────────────────────

static void server_side(socket_t peer) {
    ws_server_handshake(peer);
    std::cout << "[server] handshake OK\n";

    auto data = ws_recv_binary(peer);
    std::cout << "[server] received " << data.size() << " bytes\n";

    fs::path out = "received.bin";
    write_file(out, data);
    std::cout << "[server] saved to " << fs::absolute(out).string() << "\n";

    // Send acknowledgement text
    std::string ack = "OK " + std::to_string(data.size()) + " bytes received";
    ws_send_text(peer, ack, /*mask=*/false);

    // Receive close, echo it
    auto cf = ws_recv_frame(peer);
    if (cf.hdr.op == opcode::close)
        ws_send_frame(peer, opcode::close,
                      cf.payload.data(), cf.payload.size());
    std::cout << "[server] done\n";
}

static void client_side(socket_t s, std::uint16_t port,
                        const fs::path& file) {
    auto host = "127.0.0.1:" + std::to_string(port);
    ws_client_handshake(s, host);
    std::cout << "[client] handshake OK\n";

    auto data = read_file(file);
    std::cout << "[client] sending " << file.filename().string()
              << " (" << data.size() << " bytes)\n";

    ws_send_binary(s, data, /*mask=*/true);
    std::cout << "[client] binary sent\n";

    auto ack = ws_recv_text(s);
    std::cout << "[client] server says: " << ack << "\n";

    // Close
    std::array<std::byte, 125> cp{};
    auto cpn = *serialize_close_payload(status_code::normal_closure, "done", cp);
    ws_send_frame(s, opcode::close, cp.data(), cpn, true, true);
    auto cr = ws_recv_frame(s);
    (void)cr;
    std::cout << "[client] done\n";
}

// ────────────────────────────────────────────────────────────────────────────
// main
// ────────────────────────────────────────────────────────────────────────────

int main(int argc, char* argv[]) {
    try {
        // Determine the file to send — default is the running executable
        fs::path exe_path = argv[0];
        if (!fs::exists(exe_path) && fs::exists(fs::path(std::string(argv[0]) + ".exe")))
            exe_path = std::string(argv[0]) + ".exe";

        if (argc >= 2 && std::string(argv[1]) == "server") {
            wsa_init wsa;
            std::uint16_t p = (argc >= 3)
                ? static_cast<std::uint16_t>(std::stoi(argv[2])) : 0;
            sock_guard ls(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
            auto port = bind_listen(ls, p);
            std::cout << "[server] listening on 127.0.0.1:" << port << "\n";
            sockaddr_in ca{}; socklen_t cl = sizeof(ca);
            sock_guard peer(accept(ls, reinterpret_cast<sockaddr*>(&ca), &cl));
            server_side(peer);
            return 0;
        }

        if (argc >= 3 && std::string(argv[1]) == "client") {
            wsa_init wsa;
            auto port = static_cast<std::uint16_t>(std::stoi(argv[2]));
            fs::path file = (argc >= 4) ? argv[3] : exe_path;
            sock_guard s(tcp_connect(port));
            client_side(s, port, file);
            return 0;
        }

        // Default: both in one process
        wsa_init wsa;
        sock_guard ls(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
        auto port = bind_listen(ls);

        std::cout << "=== Binary Transfer Demo (port " << port << ") ===\n";
        std::cout << "    Sending: " << exe_path.filename().string() << "\n";

        std::thread srv([&] {
            sockaddr_in ca{}; socklen_t cl = sizeof(ca);
            sock_guard peer(accept(ls, reinterpret_cast<sockaddr*>(&ca), &cl));
            server_side(peer);
        });

        sock_guard cs(tcp_connect(port));
        client_side(cs, port, exe_path);
        srv.join();

        // Verify
        auto original = read_file(exe_path);
        auto received = read_file("received.bin");
        if (original == received)
            std::cout << "=== Verify OK: files match ===\n";
        else
            std::cout << "=== Verify FAILED: files differ ===\n";

    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << "\n";
        return 1;
    }
}
