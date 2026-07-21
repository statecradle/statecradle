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

# --- libdatachannel: WebRTC data channels, no media stack ---
include(FetchContent)
set(NO_MEDIA ON CACHE BOOL "" FORCE)
set(NO_EXAMPLES ON CACHE BOOL "" FORCE)
set(NO_TESTS ON CACHE BOOL "" FORCE)
set(USE_NICE OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    libdatachannel
    GIT_REPOSITORY https://github.com/paullouisageneau/libdatachannel.git
    GIT_TAG        v0.24.5
    GIT_SUBMODULES deps/plog deps/usrsctp deps/libjuice deps/json
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(libdatachannel)

# nlohmann/json: fetched as the single-header release asset rather than the
# whole repository -- the signaling protocol needs json.hpp, not the test
# suite or the amalgamation tooling that comes with a full clone.
set(NLOHMANN_JSON_DIR "${CMAKE_BINARY_DIR}/_fetched/nlohmann_json")
set(NLOHMANN_JSON_HEADER "${NLOHMANN_JSON_DIR}/nlohmann/json.hpp")
if(NOT EXISTS "${NLOHMANN_JSON_HEADER}")
    file(DOWNLOAD
        "https://github.com/nlohmann/json/releases/download/v3.12.0/json.hpp"
        "${NLOHMANN_JSON_HEADER}"
        SHOW_PROGRESS
        TLS_VERIFY ON
    )
endif()
add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json INTERFACE "${NLOHMANN_JSON_DIR}")

add_library(statecradle_core
    src/tick_scheduler.cpp
    src/rtc_transport.cpp
    src/signaling_server.cpp
    src/world.cpp
)
target_include_directories(statecradle_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(statecradle_core PUBLIC
    LibDataChannel::LibDataChannel
    nlohmann_json
)
target_compile_options(statecradle_core PRIVATE
    -Wall -Wextra -Wpedantic
)

add_executable(statecradle_server src/main.cpp)
target_link_libraries(statecradle_server PRIVATE statecradle_core)

add_executable(dev_client tools/dev_client.cpp)
target_link_libraries(dev_client PRIVATE statecradle_core)

enable_testing()
add_subdirectory(tests)