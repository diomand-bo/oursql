cmake_minimum_required(VERSION 3.16)
project(oursql LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

add_library(oursql_core
    src/core/oursql_core.cpp
)

target_include_directories(oursql_core
    PUBLIC
        src
)

add_executable(oursql_server
    src/server/main.cpp
)

target_link_libraries(oursql_server
    PRIVATE
        oursql_core
)

add_executable(oursql_client
    src/client/main.cpp
)

target_include_directories(oursql_client
    PRIVATE
        src
)

add_executable(oursql_core_tests
    tests/core_tests.cpp
)

target_link_libraries(oursql_core_tests
    PRIVATE
        oursql_core
)

add_test(NAME oursql_core_tests COMMAND oursql_core_tests)

add_executable(oursql_container_tests
    tests/container_tests.cpp
)

target_include_directories(oursql_container_tests
    PRIVATE
        src
)

add_test(NAME oursql_container_tests COMMAND oursql_container_tests)
