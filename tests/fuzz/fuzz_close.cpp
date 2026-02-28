// libFuzzer harness for parse_close_payload (control frame payload max 125 bytes)
#include <libwspo.hpp>
#include <algorithm>
#include <cstddef>
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (data == nullptr) return 0;
    std::size_t len = (std::min)(size, static_cast<std::size_t>(125));
    std::span<const std::byte> payload(reinterpret_cast<const std::byte*>(data), len);
    (void)libwspo::parse_close_payload(payload);
    return 0;
}
