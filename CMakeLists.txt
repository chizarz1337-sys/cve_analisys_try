cmake_minimum_required(VERSION 3.20)
project(unishop_bug_lab VERSION 0.2.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ENABLE_SANITIZERS "Enable ASan and UBSan" OFF)
option(ENABLE_COVERAGE "Enable GCC coverage instrumentation" OFF)
option(BUILD_FUZZERS "Build libFuzzer target with Clang" OFF)

if(ENABLE_COVERAGE)
    add_compile_definitions(UNISHOP_COVERAGE=1)
endif()

set(UNISHOP_SOURCES
    src/product.c
    src/cart.c
    src/pricing.c
    src/auth.c
    src/order.c
    src/storage.c
    src/files.c
)

add_library(unishop ${UNISHOP_SOURCES})
target_include_directories(unishop PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(unishop PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
target_link_libraries(unishop PUBLIC m)

if(ENABLE_SANITIZERS)
    target_compile_options(unishop PUBLIC -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined)
    target_link_options(unishop PUBLIC -fsanitize=address,undefined)
endif()

if(ENABLE_COVERAGE)
    target_compile_options(unishop PUBLIC -O0 -g --coverage)
    target_link_options(unishop PUBLIC --coverage)
endif()

add_executable(unishop_cli src/main.c)
target_link_libraries(unishop_cli PRIVATE unishop)

include(CTest)
if(BUILD_TESTING)
    add_executable(unishop_tests tests/test_main.c)
    target_link_libraries(unishop_tests PRIVATE unishop)
    add_test(NAME unishop_tests COMMAND unishop_tests)

    # Спецификационные тесты этапа 3.2.1: на исходной версии часть из них
    # обязана падать, фиксируя обнаруженные дефекты.
    add_executable(unishop_spec_tests tests/test_spec.c)
    target_link_libraries(unishop_spec_tests PRIVATE unishop)
    add_test(NAME unishop_spec_tests COMMAND unishop_spec_tests)

    # 8 table-driven наборов: границы, матрица переходов и разбор строк.
    add_executable(unishop_table_tests tests/test_table.c)
    target_link_libraries(unishop_table_tests PRIVATE unishop)
    add_test(NAME unishop_table_tests COMMAND unishop_table_tests)

    # 6 интеграционных сценариев: сквозные цепочки модулей.
    add_executable(unishop_integration_tests tests/test_integration.c)
    target_link_libraries(unishop_integration_tests PRIVATE unishop)
    add_test(NAME unishop_integration_tests COMMAND unishop_integration_tests)

    # Coverage-focused тесты: error paths и malformed-данные.
    add_executable(unishop_coverage_tests tests/test_coverage.c)
    target_link_libraries(unishop_coverage_tests PRIVATE unishop)
    add_test(NAME unishop_coverage_tests COMMAND unishop_coverage_tests)

    # Тесты, усиливающие набор под выживших мутантов Mull.
    add_executable(unishop_mutation_tests tests/test_mutation.c)
    target_link_libraries(unishop_mutation_tests PRIVATE unishop)
    add_test(NAME unishop_mutation_tests COMMAND unishop_mutation_tests)
endif()

if(BUILD_FUZZERS)
    if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "BUILD_FUZZERS requires Clang")
    endif()

    # Отдельная инструментированная библиотека: SanitizerCoverage + ASan/UBSan
    # должны быть во всех объектах, которые видит libFuzzer. Обычная unishop
    # остаётся без фаззерных флагов, чтобы CLI и тесты линковались как раньше.
    add_library(unishop_fuzz STATIC ${UNISHOP_SOURCES})
    target_include_directories(unishop_fuzz PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_compile_options(unishop_fuzz PRIVATE
        -Wall -Wextra -Wpedantic -Wconversion -Wshadow
        -g -O1 -fno-omit-frame-pointer
        -fsanitize=fuzzer-no-link,address,undefined)
    target_link_libraries(unishop_fuzz PUBLIC m)

    add_executable(fuzz_import fuzz/fuzz_import.c)
    target_link_libraries(fuzz_import PRIVATE unishop_fuzz)
    target_compile_options(fuzz_import PRIVATE
        -g -O1 -fno-omit-frame-pointer -fsanitize=fuzzer,address,undefined)
    target_link_options(fuzz_import PRIVATE
        -fsanitize=fuzzer,address,undefined)
endif()
