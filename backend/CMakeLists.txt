# PodClass backend - C++20
# Build:  cmake --preset dev && cmake --build --preset dev && ctest --preset dev
cmake_minimum_required(VERSION 3.25)

project(podclass_backend
    VERSION 0.1.0
    DESCRIPTION "PodClass AI interactive audio tutor - backend"
    LANGUAGES CXX)

option(PODCLASS_BUILD_TESTS "Build the GoogleTest unit tests" ON)

# --- Language standard: C++20, no compiler-specific extensions -------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# --- Warnings as errors, applied to our targets only (not to vcpkg libs) ----
add_library(podclass_warnings INTERFACE)
if(MSVC)
    target_compile_options(podclass_warnings INTERFACE
        /W4            # high warning level
        /WX            # warnings are errors
        /permissive-   # strict standard conformance
        /utf-8         # source and execution character sets are UTF-8 (Hindi text!)
        /Zc:__cplusplus # report the real C++ version in __cplusplus
    )
else()
    target_compile_options(podclass_warnings INTERFACE
        -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Werror)
endif()

# --- Generated build information (version, compiler) -------------------------
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/src/config/build_info.hpp.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/podclass/config/build_info.hpp
    @ONLY)

# --- Core library: everything except main(), so tests can link it -----------
add_library(podclass_core STATIC
    src/domain/error.cpp
    src/config/build_info.cpp
    src/util/text.cpp
    src/jobs/cancellable_job.cpp
    src/providers/gemini/gemini_provider.cpp)
target_include_directories(podclass_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_BINARY_DIR}/generated)
find_package(Threads REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
target_link_libraries(podclass_core
    PUBLIC
        Threads::Threads                 # std::jthread needs the platform thread library
        nlohmann_json::nlohmann_json     # JSON appears in provider interfaces
    PRIVATE podclass_warnings)

# --- Server executable (an HTTP server from Phase 3; prints build info for now)
add_executable(podclass_server src/main.cpp)
target_link_libraries(podclass_server PRIVATE podclass_core podclass_warnings)

# --- Tests ----------------------------------------------------------------------
if(PODCLASS_BUILD_TESTS)
    enable_testing()
    find_package(GTest CONFIG REQUIRED)

    add_executable(podclass_unit_tests
        tests/unit/result_test.cpp
        tests/unit/build_info_test.cpp
        tests/unit/scope_exit_test.cpp
        tests/unit/text_test.cpp
        tests/unit/cancellable_job_test.cpp
        tests/unit/gemini_provider_test.cpp)
    target_include_directories(podclass_unit_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    target_link_libraries(podclass_unit_tests PRIVATE
        podclass_core podclass_warnings GTest::gtest GTest::gtest_main)

    include(GoogleTest)
    gtest_discover_tests(podclass_unit_tests DISCOVERY_MODE PRE_TEST)
endif()
