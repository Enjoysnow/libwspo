// libFuzzer harness for parse_frame_header
#include <libwspo.hpp>
#include <cstddef>
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (data == nullptr) return 0;
    std::span<const std::byte> input(reinterpret_cast<const std::byte*>(data), size);
    (void)libwspo::parse_frame_header(input);
    return 0;
}
