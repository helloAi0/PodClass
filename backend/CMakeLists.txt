# PodClass backend - C++20
# Build:  cmake --preset dev && cmake --build --preset dev && ctest --preset dev
cmake_minimum_required(VERSION 3.25)

project(podclass_backend
    VERSION 0.1.0
    DESCRIPTION "PodClass AI interactive audio tutor - backend"
    LANGUAGES CXX)

option(PODCLASS_BUILD_TESTS "Build the GoogleTest unit tests" ON)
option(PODCLASS_WITH_SHERPA "Build the sherpa-onnx text-to-speech adapter (needs SHERPA_ONNX_ROOT)" OFF)
set(SHERPA_ONNX_ROOT "" CACHE PATH "Unpacked sherpa-onnx prebuilt (contains include/ and lib/)")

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

# --- Embedded lesson schema (schemas/lesson.schema.json is the source of truth)
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/schemas/lesson.schema.json LESSON_SCHEMA_JSON)
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/src/services/lesson_schema.hpp.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/podclass/services/lesson_schema.hpp
    @ONLY)
# Re-run CMake when the schema changes, so the embedded copy never goes stale.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS schemas/lesson.schema.json)

# --- Core library: everything except main(), so tests can link it -----------
add_library(podclass_core STATIC
    src/domain/error.cpp
    src/config/build_info.cpp
    src/util/text.cpp
    src/jobs/cancellable_job.cpp
    src/providers/gemini/gemini_provider.cpp
    src/providers/openai_compat/openai_compat_provider.cpp
    src/providers/fallback_llm_provider.cpp
    src/config/settings.cpp
    src/transport/url.cpp
    src/transport/https_client.cpp
    src/domain/lesson.cpp
    src/domain/tutor_state.cpp
    src/domain/voice.cpp
    src/providers/phonemizer.cpp
    src/services/lesson_validator.cpp
    src/services/lesson_prompt.cpp
    src/services/explanation_engine.cpp
    src/audio/wav_writer.cpp
    src/services/lesson_audio.cpp
    src/services/lesson_benchmark.cpp
    src/api/api_types.cpp
    src/api/router.cpp
    src/api/rate_limiter.cpp
    src/api/api_gateway.cpp
    src/api/core_routes.cpp
    src/api/voice_routes.cpp
    src/services/voice_preview.cpp
    src/services/language_check.cpp
    src/services/image_sanitizer.cpp
    src/domain/podcast.cpp
    src/services/podcast_validator.cpp
    src/services/podcast_engine.cpp
    src/services/podcast_service.cpp
    src/services/podcast_events.cpp
    src/api/library_routes.cpp
    src/api/podcast_routes.cpp
    src/storage/image_store.cpp
    src/api/image_routes.cpp
    src/api/ocr_routes.cpp
    src/api/stt_routes.cpp
    src/audio/wav_reader.cpp
    src/audio/episode.cpp
    src/providers/llm_ocr_engine.cpp
    src/util/base64.cpp
    src/transport/http_server.cpp
    src/util/sha256.cpp
    src/util/ids.cpp
    src/storage/audio_store.cpp
    src/storage/sqlite_lesson_repository.cpp
    src/jobs/job_pool.cpp
    src/services/lesson_service.cpp
    src/services/library_service.cpp
    src/services/answer_prompt.cpp
    src/services/tutor_service.cpp
    src/services/tutor_json.cpp
    src/services/event_hub.cpp
    src/services/lesson_json.cpp
    src/services/lesson_events.cpp
    src/api/sse.cpp
    src/api/http_range.cpp
    src/api/audio_routes.cpp
    src/api/lesson_routes.cpp
    src/api/tutor_routes.cpp)

# Composition root helpers (settings -> real providers), shared by the CLI and the server.
add_library(podclass_app STATIC src/app/provider_factory.cpp)
target_include_directories(podclass_app PUBLIC src)
target_link_libraries(podclass_app PUBLIC podclass_core PRIVATE podclass_warnings)
target_include_directories(podclass_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_BINARY_DIR}/generated)
find_package(Threads REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(httplib CONFIG REQUIRED)   # cpp-httplib, built with OpenSSL
find_package(nlohmann_json_schema_validator CONFIG REQUIRED)
find_package(SQLiteCpp CONFIG REQUIRED)    # RAII wrapper over SQLite (TECH_STACK.md §2.2)
target_link_libraries(podclass_core
    PUBLIC
        Threads::Threads                 # std::jthread needs the platform thread library
        nlohmann_json::nlohmann_json     # JSON appears in provider interfaces
    PRIVATE
        podclass_warnings
        httplib::httplib
        SQLiteCpp
        nlohmann_json_schema_validator::validator)                # only transport/https_client.cpp includes it

# --- Optional: real text-to-speech through sherpa-onnx (ADR 0002) -----------
# Off by default so a plain build needs no 300 MB model and no prebuilt library.
if(PODCLASS_WITH_SHERPA)
    if(NOT SHERPA_ONNX_ROOT)
        message(FATAL_ERROR "PODCLASS_WITH_SHERPA=ON needs -DSHERPA_ONNX_ROOT=<unpacked prebuilt>")
    endif()
    find_library(SHERPA_C_API sherpa-onnx-c-api PATHS ${SHERPA_ONNX_ROOT}/lib NO_DEFAULT_PATH REQUIRED)
    add_library(podclass_sherpa STATIC src/providers/sherpa/sherpa_tts_engine.cpp src/providers/sherpa/sherpa_stt_engine.cpp)
    target_include_directories(podclass_sherpa SYSTEM PRIVATE ${SHERPA_ONNX_ROOT}/include)
    target_link_libraries(podclass_sherpa PUBLIC podclass_core PRIVATE podclass_warnings ${SHERPA_C_API})
    target_compile_definitions(podclass_core PUBLIC PODCLASS_WITH_SHERPA=1)
    target_link_libraries(podclass_app PUBLIC podclass_sherpa)
endif()

# cpp-httplib 0.69 has unreachable code after a `throw` inside an inline
# constructor (httplib.h, Client::Client). MSVC reports it as C4702 during code
# generation, which /external:W0 cannot silence, so /WX would fail the build.
# Disable just that warning, just for the two files that include httplib.h.
if(MSVC)
    set_source_files_properties(
        src/transport/https_client.cpp
        src/transport/http_server.cpp
        tests/integration/https_client_test.cpp
        tests/integration/http_server_test.cpp
        PROPERTIES COMPILE_OPTIONS /wd4702)
endif()

# --- Server executable: podclass_server (HTTP API, Phase 3)
add_executable(podclass_server src/main.cpp)
target_link_libraries(podclass_server PRIVATE podclass_app podclass_core podclass_warnings)

# --- Developer command line: podclass-cli -------------------------------------
add_executable(podclass_cli src/cli/main.cpp)
set_target_properties(podclass_cli PROPERTIES OUTPUT_NAME podclass-cli)
target_link_libraries(podclass_cli PRIVATE podclass_app podclass_core podclass_warnings)

# --- Tests ----------------------------------------------------------------------
if(PODCLASS_BUILD_TESTS)
    enable_testing()
    find_package(GTest CONFIG REQUIRED)

    add_executable(podclass_unit_tests
        tests/unit/result_test.cpp
        tests/unit/build_info_test.cpp
        tests/unit/scope_exit_test.cpp
        tests/unit/text_test.cpp
        tests/unit/tutor_state_test.cpp
        tests/unit/voice_test.cpp
        tests/unit/phonemizer_test.cpp
        tests/unit/language_check_test.cpp
        tests/unit/image_sanitizer_test.cpp
        tests/unit/image_routes_test.cpp
        tests/unit/ocr_test.cpp
        tests/unit/stt_test.cpp
        tests/unit/podcast_test.cpp
        tests/unit/podcast_engine_test.cpp
        tests/unit/episode_test.cpp
        tests/unit/library_test.cpp
        tests/unit/podcast_routes_test.cpp
        tests/unit/podcast_render_test.cpp
        tests/unit/podcast_repository_test.cpp
        tests/unit/answer_prompt_test.cpp
        tests/unit/tutor_repository_test.cpp
        tests/unit/tutor_service_test.cpp
        tests/unit/cancellable_job_test.cpp
        tests/unit/gemini_provider_test.cpp
        tests/unit/url_test.cpp
        tests/unit/settings_test.cpp
        tests/unit/lesson_validator_test.cpp
        tests/unit/lesson_prompt_test.cpp
        tests/unit/explanation_engine_test.cpp
        tests/unit/openai_compat_provider_test.cpp
        tests/unit/fallback_llm_provider_test.cpp
        tests/unit/wav_writer_test.cpp
        tests/unit/lesson_audio_test.cpp
        tests/unit/lesson_benchmark_test.cpp
        tests/unit/router_test.cpp
        tests/unit/rate_limiter_test.cpp
        tests/unit/api_gateway_test.cpp
        tests/unit/sha256_test.cpp
        tests/unit/ids_test.cpp
        tests/unit/audio_store_test.cpp
        tests/unit/sqlite_lesson_repository_test.cpp
        tests/unit/job_pool_test.cpp
        tests/unit/lesson_service_test.cpp
        tests/unit/lesson_routes_test.cpp
        tests/unit/tutor_routes_test.cpp
        tests/unit/event_hub_test.cpp
        tests/unit/sse_test.cpp
        tests/unit/lesson_events_test.cpp
        tests/unit/lesson_sse_routes_test.cpp
        tests/unit/http_range_test.cpp
        tests/unit/audio_routes_test.cpp)
    target_include_directories(podclass_unit_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    # Lets the voice test check the voice library against LICENCE_INVENTORY.md.
    target_compile_definitions(podclass_unit_tests PRIVATE
        PODCLASS_REPO_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
    target_link_libraries(podclass_unit_tests PRIVATE
        podclass_core podclass_warnings SQLiteCpp GTest::gtest GTest::gtest_main)

    # Integration tests: real HttpsClient against a local server (no internet).
    add_executable(podclass_integration_tests
        tests/integration/https_client_test.cpp
        tests/integration/http_server_test.cpp
        tests/integration/sse_server_test.cpp
        tests/integration/tutor_server_test.cpp
        tests/integration/persistence_test.cpp)
    target_include_directories(podclass_integration_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    target_link_libraries(podclass_integration_tests PRIVATE
        podclass_core podclass_warnings httplib::httplib GTest::gtest GTest::gtest_main)

    include(GoogleTest)
    gtest_discover_tests(podclass_unit_tests DISCOVERY_MODE PRE_TEST)
    gtest_discover_tests(podclass_integration_tests DISCOVERY_MODE PRE_TEST
        PROPERTIES LABELS integration)
endif()
