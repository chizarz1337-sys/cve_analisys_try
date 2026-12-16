cmake_minimum_required(VERSION 3.20)
project(unishop_ai_auto_tests VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ENABLE_SANITIZERS "Build the tests and the library with ASan/UBSan" OFF)
option(ENABLE_COVERAGE "Build the tests and the library with gcov instrumentation" OFF)
option(ENABLE_MULL "Instrument the library for Mull mutation testing" OFF)
set(MULL_PLUGIN "" CACHE FILEPATH "Path to the Mull IR frontend plugin")

# The library under test is the UniShop code from the repository root. The
# AI_auto workspace only adds tests, it never copies production sources.
set(UNISHOP_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)

add_library(unishop_under_test STATIC
    ${UNISHOP_ROOT}/src/product.c
    ${UNISHOP_ROOT}/src/cart.c
    ${UNISHOP_ROOT}/src/pricing.c
    ${UNISHOP_ROOT}/src/auth.c
    ${UNISHOP_ROOT}/src/order.c
    ${UNISHOP_ROOT}/src/storage.c
    ${UNISHOP_ROOT}/src/files.c
)
target_include_directories(unishop_under_test PUBLIC ${UNISHOP_ROOT}/include)
target_compile_options(unishop_under_test PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(unishop_under_test PUBLIC m)

add_executable(unishop_tests_ai
    tests/test_framework.c
    tests/unit_product.c
    tests/unit_cart.c
    tests/unit_pricing.c
    tests/unit_auth.c
    tests/unit_storage.c
    tests/unit_files.c
    tests/coverage_extra.c
    tests/mutation_killers.c
    tests/table_driven.c
    tests/integration.c
    tests/order_transitions.c
)
target_link_libraries(unishop_tests_ai PRIVATE unishop_under_test)
target_compile_options(unishop_tests_ai PRIVATE -Wall -Wextra -Wpedantic)
target_compile_definitions(unishop_tests_ai PRIVATE _POSIX_C_SOURCE=200809L)

if(ENABLE_SANITIZERS)
    target_compile_options(unishop_under_test PUBLIC -O1 -g -fno-omit-frame-pointer
                                                   -fsanitize=address,undefined)
    target_link_options(unishop_under_test PUBLIC -fsanitize=address,undefined)
    target_compile_options(unishop_tests_ai PRIVATE -g -fsanitize=address,undefined)
    target_link_options(unishop_tests_ai PRIVATE -fsanitize=address,undefined)
endif()

if(ENABLE_COVERAGE)
    target_compile_options(unishop_under_test PUBLIC -O0 -g --coverage)
    target_link_options(unishop_under_test PUBLIC --coverage)
    target_compile_options(unishop_tests_ai PRIVATE -O0 -g --coverage)
    target_link_options(unishop_tests_ai PRIVATE --coverage)
endif()

if(ENABLE_MULL)
    if(NOT MULL_PLUGIN)
        message(FATAL_ERROR "ENABLE_MULL requires -DMULL_PLUGIN=/usr/lib/mull-ir-frontend-22")
    endif()
    target_compile_options(unishop_under_test PRIVATE -O0 -g -fpass-plugin=${MULL_PLUGIN})
endif()

include(CTest)
if(BUILD_TESTING)
    add_test(NAME unishop_ai_tests COMMAND unishop_tests_ai)
endif()