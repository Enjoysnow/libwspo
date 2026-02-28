cmake_minimum_required(VERSION 3.21)

project(libwspo
    VERSION 0.2.0
    DESCRIPTION "A C++23 WebSocket Protocol Library"
    HOMEPAGE_URL "https://gitee.com/paul3rd/libwspo"
    LANGUAGES CXX
)

# ── Options ──────────────────────────────────────────────────────────────────
option(LIBWSPO_BUILD_TESTS "Build tests" ${PROJECT_IS_TOP_LEVEL})
option(LIBWSPO_BUILD_EXAMPLES "Build example programs" ${PROJECT_IS_TOP_LEVEL})
option(LIBWSPO_BUILD_FUZZING "Build libFuzzer fuzz targets (Clang only)" OFF)
option(LIBWSPO_ENABLE_DEFLATE "Enable permessage-deflate extension (requires zlib)" OFF)
option(LIBWSPO_ENABLE_INSTALL   "Enable installation rules" ON)
option(LIBWSPO_ENABLE_PACKAGE   "Enable CPack packaging" ON)
option(BUILD_SHARED_LIBS "Build shared libraries" OFF)

# Compiler warnings
include(cmake/CompilerWarnings.cmake)

# Dependencies
if(LIBWSPO_ENABLE_DEFLATE)
    find_package(ZLIB REQUIRED)
endif()

# Library sources
set(LIBWSPO_SOURCES
    src/utf8.cpp
    src/handshake.cpp
    src/message.cpp
    src/close.cpp
    src/base64.cpp
    src/sha1.cpp
)

if(LIBWSPO_ENABLE_DEFLATE)
    list(APPEND LIBWSPO_SOURCES src/extensions.cpp)
endif()

# Library target
add_library(libwspo ${LIBWSPO_SOURCES})
add_library(libwspo::libwspo ALIAS libwspo)

set_target_properties(libwspo PROPERTIES
    OUTPUT_NAME wspo
    EXPORT_NAME libwspo
    CXX_STANDARD 23
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
    POSITION_INDEPENDENT_CODE ON
)

target_compile_features(libwspo PUBLIC cxx_std_23)

target_include_directories(libwspo
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

libwspo_set_warnings(libwspo)

if(LIBWSPO_ENABLE_DEFLATE)
    target_link_libraries(libwspo PUBLIC ZLIB::ZLIB)
    target_compile_definitions(libwspo PUBLIC LIBWSPO_HAS_DEFLATE=1)
endif()

if(WIN32)
    target_compile_options(libwspo PUBLIC /utf-8)
    target_compile_definitions(libwspo PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()

# ── Install / Export ─────────────────────────────────────────────────────────
if(LIBWSPO_ENABLE_INSTALL)
    include(GNUInstallDirs)
    include(CMakePackageConfigHelpers)

    install(TARGETS libwspo
        EXPORT libwspoTargets
        LIBRARY  DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE  DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME  DESTINATION ${CMAKE_INSTALL_BINDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )

    install(FILES include/libwspo.hpp
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

    install(DIRECTORY include/libwspo
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

    install(EXPORT libwspoTargets
        FILE libwspoTargets.cmake
        NAMESPACE libwspo::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libwspo
    )

    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/libwspoConfigVersion.cmake"
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMajorVersion
    )

    configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/libwspoConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/libwspoConfig.cmake"
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libwspo
    )

    install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/libwspoConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/libwspoConfigVersion.cmake"
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libwspo
    )
endif()

# ── CPack ────────────────────────────────────────────────────────────────────
if(LIBWSPO_ENABLE_PACKAGE)
    set(CPACK_PACKAGE_NAME "libwspo")
    set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
    set(CPACK_GENERATOR "TGZ;ZIP")
    set(CPACK_SOURCE_GENERATOR "TGZ;ZIP")
    set(CPACK_SOURCE_IGNORE_FILES "/build/;/\\.git/;/\\.vscode/;/\\.vs/;CMakeUserPresets\\.json")
    include(CPack)
endif()

# ── Tests / Fuzzing ──────────────────────────────────────────────────────────
if(LIBWSPO_BUILD_TESTS OR LIBWSPO_BUILD_FUZZING)
    if(LIBWSPO_BUILD_TESTS)
        enable_testing()
    endif()
    add_subdirectory(tests)
endif()

# ── Examples ─────────────────────────────────────────────────────────────────
if(LIBWSPO_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
