include(FetchContent)

# Ensure Catch2 is compiled with C++20 for std::byte / std::string_view support
set(CMAKE_CXX_STANDARD 20 CACHE STRING "" FORCE)
set(CMAKE_CXX_STANDARD_REQUIRED ON CACHE BOOL "" FORCE)

FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG        v3.7.1
)
FetchContent_MakeAvailable(Catch2)

list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(Catch)

# ── Core unit tests ──────────────────────────────────────────────────────────
add_executable(libwspo_tests
    test_frame.cpp
    test_masking.cpp
    test_utf8.cpp
    test_handshake.cpp
    test_sha1.cpp
    test_base64.cpp
    test_message.cpp
    test_close.cpp
    test_byte_order.cpp
    test_buffer.cpp
)
target_link_libraries(libwspo_tests PRIVATE libwspo::libwspo Catch2::Catch2WithMain)
libwspo_set_warnings(libwspo_tests)
catch_discover_tests(libwspo_tests)

# ── Deflate extension tests (conditional) ────────────────────────────────────
if(LIBWSPO_ENABLE_DEFLATE)
    add_executable(libwspo_deflate_tests test_extensions.cpp)
    target_link_libraries(libwspo_deflate_tests PRIVATE libwspo::libwspo Catch2::Catch2WithMain)
    libwspo_set_warnings(libwspo_deflate_tests)
    catch_discover_tests(libwspo_deflate_tests)
endif()

# ── Integration test (local loopback) ────────────────────────────────────────
add_executable(libwspo_integration_tests test_integration.cpp)
target_link_libraries(libwspo_integration_tests PRIVATE libwspo::libwspo Catch2::Catch2WithMain)
libwspo_set_warnings(libwspo_integration_tests)
if(WIN32)
    target_link_libraries(libwspo_integration_tests PRIVATE ws2_32)
endif()
catch_discover_tests(libwspo_integration_tests)
