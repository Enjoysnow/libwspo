// libFuzzer harness for UTF-8 validation (incremental and one-shot)
#include <libwspo.hpp>
#include <cstddef>
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (data == nullptr) return 0;
    std::span<const std::byte> input(reinterpret_cast<const std::byte*>(data), size);

    // One-shot validation
    (void)libwspo::is_valid_utf8(input);

    // Incremental validation: feed in chunks then finish
    libwspo::utf8_validator v;
    std::size_t pos = 0;
    while (pos < input.size()) {
        std::size_t chunk_size = (input.size() - pos >= 4) ? 4 : (input.size() - pos);
        if (!v.validate(input.subspan(pos, chunk_size)))
            break;
        pos += chunk_size;
    }
    (void)v.finish();

    return 0;
}
