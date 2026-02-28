# ── Example programs ─────────────────────────────────────────────────────────

add_executable(text_greeting text_greeting.cpp)
target_link_libraries(text_greeting PRIVATE libwspo::libwspo)
target_include_directories(text_greeting PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(text_greeting PROPERTIES
    CXX_STANDARD 23
    CXX_STANDARD_REQUIRED ON
)
if(WIN32)
    target_link_libraries(text_greeting PRIVATE ws2_32)
endif()

add_executable(binary_transfer binary_transfer.cpp)
target_link_libraries(binary_transfer PRIVATE libwspo::libwspo)
target_include_directories(binary_transfer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(binary_transfer PROPERTIES
    CXX_STANDARD 23
    CXX_STANDARD_REQUIRED ON
)
if(WIN32)
    target_link_libraries(binary_transfer PRIVATE ws2_32)
endif()

# Echo server for Autobahn Testsuite (fuzzingclient) or browser interop
add_executable(autobahn_echo_server autobahn_echo_server.cpp)
target_link_libraries(autobahn_echo_server PRIVATE libwspo::libwspo)
target_include_directories(autobahn_echo_server PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(autobahn_echo_server PROPERTIES
    CXX_STANDARD 23
    CXX_STANDARD_REQUIRED ON
)
if(WIN32)
    target_link_libraries(autobahn_echo_server PRIVATE ws2_32)
endif()
