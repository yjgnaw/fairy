cmake_minimum_required(VERSION 3.21)
project(fairy_engine VERSION 0.1.0 LANGUAGES CXX)

include(FetchContent)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(FAIRY_ENABLE_WARNINGS "Enable compiler warnings" ON)
option(FAIRY_ENABLE_TESTS "Build tests" ON)
option(FAIRY_ENABLE_ONNXRUNTIME "Enable ONNX Runtime inference path" OFF)

FetchContent_Declare(
    chess_library
    GIT_REPOSITORY https://github.com/Disservin/chess-library.git
    GIT_TAG c7a6248
)
FetchContent_MakeAvailable(chess_library)

if(MSVC)
    add_compile_options(/permissive- /EHsc /Zc:__cplusplus)
    if(FAIRY_ENABLE_WARNINGS)
        add_compile_options(/W4)
    endif()
else()
    if(FAIRY_ENABLE_WARNINGS)
        add_compile_options(-Wall -Wextra -Wpedantic)
    endif()
endif()

add_library(fairy_core
    src/engine/board.cpp
    src/search/mcts.cpp
    src/nn/evaluator.cpp
    src/nn/policy_codec.cpp
    src/training/selfplay_logger.cpp
    src/uci/uci_loop.cpp
)

target_include_directories(fairy_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${chess_library_SOURCE_DIR}/include
)

if(FAIRY_ENABLE_ONNXRUNTIME)
    find_package(onnxruntime CONFIG REQUIRED)

    target_compile_definitions(fairy_core PUBLIC FAIRY_ENABLE_ONNXRUNTIME=1)

    if(TARGET onnxruntime::onnxruntime)
        target_link_libraries(fairy_core PRIVATE onnxruntime::onnxruntime)
    elseif(TARGET onnxruntime)
        target_link_libraries(fairy_core PRIVATE onnxruntime)
    else()
        message(FATAL_ERROR "ONNX Runtime enabled, but no known CMake target found (expected onnxruntime::onnxruntime or onnxruntime).")
    endif()
endif()

add_executable(fairy_engine src/main.cpp)
target_link_libraries(fairy_engine PRIVATE fairy_core)

if(FAIRY_ENABLE_TESTS)
    enable_testing()

    add_executable(fairy_smoke_test tests/smoke_test.cpp)
    target_link_libraries(fairy_smoke_test PRIVATE fairy_core)

    add_executable(fairy_perft_test tests/perft_test.cpp)
    target_link_libraries(fairy_perft_test PRIVATE fairy_core)

    add_executable(fairy_evaluator_test tests/evaluator_test.cpp)
    target_link_libraries(fairy_evaluator_test PRIVATE fairy_core)

    add_executable(fairy_policy_codec_test tests/policy_codec_test.cpp)
    target_link_libraries(fairy_policy_codec_test PRIVATE fairy_core)

    add_executable(fairy_selfplay_logger_test tests/selfplay_logger_test.cpp)
    target_link_libraries(fairy_selfplay_logger_test PRIVATE fairy_core)

    add_executable(fairy_mcts_test tests/mcts_test.cpp)
    target_link_libraries(fairy_mcts_test PRIVATE fairy_core)

    add_executable(fairy_board_terminal_test tests/board_terminal_test.cpp)
    target_link_libraries(fairy_board_terminal_test PRIVATE fairy_core)

    add_executable(fairy_uci_loop_test tests/uci_loop_test.cpp)
    target_link_libraries(fairy_uci_loop_test PRIVATE fairy_core)

    add_test(NAME fairy_smoke_test COMMAND fairy_smoke_test)
    add_test(NAME fairy_perft_test COMMAND fairy_perft_test)
    add_test(NAME fairy_evaluator_test COMMAND fairy_evaluator_test)
    add_test(NAME fairy_policy_codec_test COMMAND fairy_policy_codec_test)
    add_test(NAME fairy_selfplay_logger_test COMMAND fairy_selfplay_logger_test)
    add_test(NAME fairy_mcts_test COMMAND fairy_mcts_test)
    add_test(NAME fairy_board_terminal_test COMMAND fairy_board_terminal_test)
    add_test(NAME fairy_uci_loop_test COMMAND fairy_uci_loop_test)
endif()
