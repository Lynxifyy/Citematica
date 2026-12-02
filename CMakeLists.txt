cmake_minimum_required(VERSION 3.22)
project(citematica_caramel LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CORE_SOURCES
    src/core/nbt.cpp
    src/core/litematic_loader.cpp
    src/core/schematic_placement.cpp
    src/core/catalog_parser.cpp
)

if(ANDROID)
    if(NOT CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
        message(FATAL_ERROR "CaramelClient / SweetLoader requires arm64-v8a")
    endif()

    set(SWEETLOADER_INCLUDE_DIR "" CACHE PATH "Path to SweetLoader include/ directory")
    if(NOT SWEETLOADER_INCLUDE_DIR)
        message(FATAL_ERROR "Pass -DSWEETLOADER_INCLUDE_DIR=/path/to/SweetLoader-main/include")
    endif()

    include(FetchContent)
    FetchContent_Declare(
        nlohmann_json
        GIT_REPOSITORY https://github.com/nlohmann/json.git
        GIT_TAG v3.11.3
    )
    FetchContent_Declare(
        boost_pfr
        GIT_REPOSITORY https://github.com/boostorg/pfr.git
        GIT_TAG boost-1.88.0
    )
    FetchContent_Declare(
        magic_enum
        GIT_REPOSITORY https://github.com/Neargye/magic_enum.git
        GIT_TAG v0.9.7
    )
    FetchContent_Declare(
        fmt
        GIT_REPOSITORY https://github.com/fmtlib/fmt.git
        GIT_TAG 11.2.0
    )
    set(FMT_DOC OFF CACHE BOOL "Disable fmt docs" FORCE)
    set(FMT_TEST OFF CACHE BOOL "Disable fmt tests" FORCE)
    set(FMT_INSTALL OFF CACHE BOOL "Disable fmt install rules" FORCE)
    FetchContent_MakeAvailable(nlohmann_json boost_pfr magic_enum fmt)

    add_library(citematica SHARED
        ${CORE_SOURCES}
        src/android/GhostRenderer.cpp
        src/android/CitematicaCatalogUI.cpp
        src/android/LitematicaMod.cpp
    )

    target_include_directories(citematica PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src/android
        ${SWEETLOADER_INCLUDE_DIR}
    )

    target_compile_options(citematica PRIVATE
        -Wall -Wextra -Wpedantic
        -fvisibility=hidden -fvisibility-inlines-hidden
    )

    target_link_options(citematica PRIVATE
        -Wl,--gc-sections
        -Wl,--unresolved-symbols=ignore-all
        -Wl,-z,max-page-size=16384
    )

    find_library(LOG_LIB log REQUIRED)
    find_library(GLES3_LIB GLESv3 REQUIRED)
    find_library(ZLIB_LIB z REQUIRED)
    target_link_libraries(citematica PRIVATE
        ${LOG_LIB} ${GLES3_LIB} ${ZLIB_LIB}
        nlohmann_json::nlohmann_json
        Boost::pfr
        magic_enum::magic_enum
        fmt::fmt
    )
else()
    enable_testing()
    add_executable(test_litematica_core
        ${CORE_SOURCES}
        tests/test_litematica_core.cpp
    )
    target_include_directories(test_litematica_core PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_compile_options(test_litematica_core PRIVATE -Wall -Wextra)
    find_package(ZLIB REQUIRED)
    target_link_libraries(test_litematica_core PRIVATE ZLIB::ZLIB)
    add_test(NAME citematica_core COMMAND test_litematica_core)
endif()
