# libFuzzer targets — built only when LIBWSPO_BUILD_FUZZING=ON and Clang

add_executable(libwspo_fuzz_frame fuzz_frame.cpp)
target_link_libraries(libwspo_fuzz_frame PRIVATE libwspo::libwspo)
target_compile_options(libwspo_fuzz_frame PRIVATE
    -fsanitize=fuzzer,address
    -fno-omit-frame-pointer
    -g
)
target_link_options(libwspo_fuzz_frame PRIVATE
    -fsanitize=fuzzer,address
)

add_executable(libwspo_fuzz_handshake fuzz_handshake.cpp)
target_link_libraries(libwspo_fuzz_handshake PRIVATE libwspo::libwspo)
target_compile_options(libwspo_fuzz_handshake PRIVATE
    -fsanitize=fuzzer,address
    -fno-omit-frame-pointer
    -g
)
target_link_options(libwspo_fuzz_handshake PRIVATE
    -fsanitize=fuzzer,address
)

add_executable(libwspo_fuzz_close fuzz_close.cpp)
target_link_libraries(libwspo_fuzz_close PRIVATE libwspo::libwspo)
target_compile_options(libwspo_fuzz_close PRIVATE
    -fsanitize=fuzzer,address
    -fno-omit-frame-pointer
    -g
)
target_link_options(libwspo_fuzz_close PRIVATE
    -fsanitize=fuzzer,address
)

add_executable(libwspo_fuzz_utf8 fuzz_utf8.cpp)
target_link_libraries(libwspo_fuzz_utf8 PRIVATE libwspo::libwspo)
target_compile_options(libwspo_fuzz_utf8 PRIVATE
    -fsanitize=fuzzer,address
    -fno-omit-frame-pointer
    -g
)
target_link_options(libwspo_fuzz_utf8 PRIVATE
    -fsanitize=fuzzer,address
)
