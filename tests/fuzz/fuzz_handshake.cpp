// libFuzzer harness for parse_client_request
#include <libwspo.hpp>
#include <cstddef>
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (data == nullptr) return 0;
    std::string_view request(
        reinterpret_cast<const char*>(data),
        size);
    (void)libwspo::parse_client_request(request);
    return 0;
}
