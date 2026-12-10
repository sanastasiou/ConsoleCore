# Stand-alone ESP-IDF example: consumes ConsoleCore as an idf component. The
# repository root (two levels up) is added as a component directory so that
# idf_component.yml / CMakeLists.txt drive the ConsoleCore component.
cmake_minimum_required(VERSION 3.16)

get_filename_component(CONSOLECORE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
list(APPEND EXTRA_COMPONENT_DIRS "${CONSOLECORE_ROOT}")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(consolecore_esp_idf_example)
