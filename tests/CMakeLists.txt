if(LIBWSPO_BUILD_TESTS)
# Try system-installed Catch2 first, fallback to FetchContent
find_package(Catch2 3 QUIET)

if(NOT Catch2_FOUND)
    message(STATUS "Catch2 not found via find_package, fetching with FetchContent...")
    include(FetchContent)

    # Ensure Catch2 is compiled with C++20 for std::byte / std::string_view support
    set(CMAKE_CXX_STANDARD 23 CACHE STRING "" FORCE)
    set(CMAKE_CXX_STANDARD_REQUIRED ON CACHE BOOL "" FORCE)

    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://gitcode.com/GitHub_Trending/ca/Catch2.git
        GIT_TAG        v3.7.1
    )
    FetchContent_MakeAvailable(Catch2)

    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
endif()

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
endif(LIBWSPO_BUILD_TESTS)

# ── Fuzzing (libFuzzer, Clang only) ───────────────────────────────────────────
if(LIBWSPO_BUILD_FUZZING)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        add_subdirectory(fuzz)
    else()
        message(STATUS "Fuzzing skipped: requires Clang")
    endif()
endif()
