cmake_minimum_required(VERSION 3.25)
project(x64c VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_library(x64c_warnings INTERFACE)
target_compile_options(x64c_warnings INTERFACE
    -Wall
    -Wextra
    -Wpedantic
    -Wconversion
    -Wsign-conversion
    -Werror
    $<$<CONFIG:Debug>:-O1 -g3 -fno-omit-frame-pointer -fsanitize=address,undefined>
    $<$<CONFIG:Release>:-O3 -march=native>
)
target_link_options(x64c_warnings INTERFACE
    $<$<CONFIG:Debug>:-fsanitize=address,undefined>
)

add_library(x64c_core
    src/lexer.cpp
    src/parser.cpp
    src/sema.cpp
    src/ir_lower.cpp
    src/opt.cpp
    src/regalloc.cpp
    src/codegen_x64.cpp
    src/jit.cpp
)
target_include_directories(x64c_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(x64c_core PUBLIC
    x64c_warnings
    ${CMAKE_DL_LIBS}
)

add_executable(x64c src/main.cpp)
target_link_libraries(x64c PRIVATE x64c_core)

include(CTest)
if(BUILD_TESTING)
    find_package(GTest REQUIRED)
    add_executable(x64c_tests
        tests/part1_test.cpp
        tests/part2_test.cpp
        tests/part3_test.cpp
    )
    target_link_libraries(x64c_tests PRIVATE x64c_core GTest::gtest_main)
    include(GoogleTest)
    gtest_discover_tests(x64c_tests)
endif()