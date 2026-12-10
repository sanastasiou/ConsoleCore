# ConsoleCore unit tests. Every top-level test/*.cpp file is listed explicitly (no
# file(GLOB)) so this target stays in lockstep with test_sources() in
# scripts/ci/common.sh. test_main.cpp carries main(); the harness (test_harness.h)
# lives in this directory and the platform mocks in mocks/.
add_executable(consolecore_unit_tests
    test_adapters.cpp
    test_callback.cpp
    test_command.cpp
    test_command_line.cpp
    test_config.cpp
    test_console.cpp
    test_enum.cpp
    test_history.cpp
    test_line_editor.cpp
    test_main.cpp
    test_output.cpp
    test_parsers.cpp
    test_validators.cpp)

# ConsoleCore::ConsoleCore supplies the library sources and the src/ include path
# (PUBLIC interface) plus cxx_std_20 (PUBLIC compile feature).
target_link_libraries(consolecore_unit_tests PRIVATE ConsoleCore::ConsoleCore)

# Test-only include paths: the harness dir and the platform mocks. Never applied to
# ConsoleCore itself.
target_include_directories(consolecore_unit_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/mocks")

# Strict flags matching STRICT_FLAGS in scripts/ci/common.sh (GNU/Clang only).
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(consolecore_unit_tests PRIVATE
        -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -Werror
        -Wconversion -Wsign-conversion -Wshadow)
endif()

add_test(NAME consolecore_unit_tests COMMAND consolecore_unit_tests)
