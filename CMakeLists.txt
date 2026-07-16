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
# NO_MEDIA drops the entire SRTP/RTP/audio-video pipeline -- we only need
# reliable/unreliable data channels, never audio or video, so there is no
# reason to build or ship that code. USE_NICE stays OFF, which keeps the
# ICE implementation as libjuice (a small from-scratch library by the same
# author) instead of libnice, which would drag in GLib/GStreamer.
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

# Core library: the tick scheduler, transport, and (soon) simulation/entity
# code. Kept separate from the executable so tests and future tools (replay
# viewer, headless benchmarks) can link against it directly.
add_library(statecradle_core
    src/tick_scheduler.cpp
    src/rtc_transport.cpp
)
target_include_directories(statecradle_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(statecradle_core PUBLIC LibDataChannel::LibDataChannel)
target_compile_options(statecradle_core PRIVATE
    -Wall -Wextra -Wpedantic
)

add_executable(statecradle_server src/main.cpp)
target_link_libraries(statecradle_server PRIVATE statecradle_core)

enable_testing()
add_subdirectory(tests)