# libwspo

**A library for WebSocket Protocol Only** — A lightweight, zero-overhead C++23 WebSocket protocol library.

## Features

- Full RFC 6455 WebSocket protocol implementation
- Zero I/O dependency — pure protocol logic, bring your own transport
- Compact data structures (16-byte frame header, same as C equivalent)
- Hot-path functions fully inlined for maximum performance
- PMR allocator support for user-controlled memory allocation
- permessage-deflate compression extension (RFC 7692)
- Cross-platform: Windows, Linux, macOS
- C++23 (requires a C++23-capable compiler)
- Ping/Pong is handled by the application layer (respond to `opcode::ping` with `opcode::pong`)

## Building

```bash
cmake --preset <platform>
cmake --build build/<preset> --config Release
ctest --test-dir build/<preset> --config Release --output-on-failure
```

## Integration

### CMake FetchContent

```cmake
include(FetchContent)
FetchContent_Declare(libwspo
    GIT_REPOSITORY https://gitee.com/paul3rd/libwspo.git
    GIT_TAG v0.1.0
)
FetchContent_MakeAvailable(libwspo)
target_link_libraries(your_target PRIVATE libwspo::libwspo)
```

### CMake find_package

```cmake
find_package(libwspo REQUIRED)
target_link_libraries(your_target PRIVATE libwspo::libwspo)
```

## Quick Example

```cpp
#include <libwspo.hpp>

// Parse a frame header from raw bytes
std::array<std::byte, 14> raw = /* received from socket */;
auto result = libwspo::parse_frame_header(raw);

if (result) {
    auto& [consumed, header] = *result;
    // header.op, header.payload_length, header.fin(), header.masked()
}
```

## License

MIT
