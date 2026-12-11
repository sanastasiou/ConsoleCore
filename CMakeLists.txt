# ConsoleCore: dual-mode build.
#   * ESP-IDF component (ESP_PLATFORM set by the IDF build system) -> idf_component_register.
#   * Standalone / FetchContent / add_subdirectory -> a plain CMake STATIC library with
#     a namespaced ConsoleCore::ConsoleCore target and full install/export rules.
# The core sources never reference Arduino or ESP-IDF; the opt-in platform adapters are
# header-only (src/ConsoleCore/ArduinoStream.h, src/ConsoleCore/EspIdfUart.h).
cmake_minimum_required(VERSION 3.16)

set(CONSOLECORE_SOURCES
    src/ConsoleCore/Command.cpp
    src/ConsoleCore/CommandLine.cpp
    src/ConsoleCore/Console.cpp
    src/ConsoleCore/History.cpp
    src/ConsoleCore/LineEditor.cpp
    src/ConsoleCore/Output.cpp
    src/ConsoleCore/Parsers.cpp
    src/ConsoleCore/Validators.cpp)

if(ESP_PLATFORM)
    idf_component_register(SRCS ${CONSOLECORE_SOURCES}
                           INCLUDE_DIRS "src"
                           PRIV_REQUIRES driver)
    target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_20)
    return()
endif()

project(ConsoleCore VERSION 2.0.2 LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

add_library(ConsoleCore STATIC ${CONSOLECORE_SOURCES})
add_library(ConsoleCore::ConsoleCore ALIAS ConsoleCore)

target_compile_features(ConsoleCore PUBLIC cxx_std_20)
target_include_directories(ConsoleCore PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

option(CONSOLECORE_BUILD_TESTS "Build ConsoleCore unit tests" OFF)
if(CONSOLECORE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(test)
endif()

install(TARGETS ConsoleCore
        EXPORT ConsoleCoreTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES src/ConsoleCore.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(DIRECTORY src/ConsoleCore/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ConsoleCore FILES_MATCHING PATTERN "*.h")

configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/ConsoleCoreConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/ConsoleCoreConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/ConsoleCore)
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/ConsoleCoreConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)
install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/ConsoleCoreConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/ConsoleCoreConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/ConsoleCore)
install(EXPORT ConsoleCoreTargets
        FILE ConsoleCoreTargets.cmake
        NAMESPACE ConsoleCore::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/ConsoleCore)
