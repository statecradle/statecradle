cmake_minimum_required(VERSION 3.20)
project(statecradle
    VERSION 0.1.0
    DESCRIPTION "Headless, engine-agnostic MMO state server"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_library(statecradle_core
    src/tick_scheduler.cpp
)
target_include_directories(statecradle_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_compile_options(statecradle_core PRIVATE
    -Wall -Wextra -Wpedantic
)

add_executable(statecradle_server src/main.cpp)
target_link_libraries(statecradle_server PRIVATE statecradle_core)

enable_testing()
add_subdirectory(tests)
