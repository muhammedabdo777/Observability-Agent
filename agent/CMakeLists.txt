cmake_minimum_required(VERSION 3.17)
project(obs-agent VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD          17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS        OFF)

# Platform detection 
if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
    message(STATUS "[obs-agent] Platform: QNX")
    add_compile_definitions(OBS_PLATFORM_QNX)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(STATUS "[obs-agent] Platform: Linux")
    add_compile_definitions(OBS_PLATFORM_LINUX)
else()
    message(WARNING "[obs-agent] Unknown platform: ${CMAKE_SYSTEM_NAME}")
endif()

# Dependencies (fetched automatically — no system installs required) ─────────
include(FetchContent)

FetchContent_Declare(json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(json)

FetchContent_Declare(httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
    GIT_TAG        v0.15.3
)
FetchContent_MakeAvailable(httplib)


add_executable(obs-agent
    src/main.cpp
    src/Config.cpp
    src/LogReader.cpp
    src/MetricsCollector.cpp
    src/LokiForwarder.cpp
    src/LokiFlushLoop.cpp
    src/AgentCore.cpp
)

target_include_directories(obs-agent PRIVATE include)

target_link_libraries(obs-agent PRIVATE
    nlohmann_json::nlohmann_json
    httplib::httplib
    $<$<PLATFORM_ID:Linux>:pthread>
    $<$<PLATFORM_ID:Linux>:stdc++fs>
    $<$<STREQUAL:${CMAKE_SYSTEM_NAME},QNX>:socket>
)

target_compile_options(obs-agent PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Wno-unused-parameter
    $<$<CONFIG:Release>:-O2>
    $<$<CONFIG:Debug>:-g3>
)

install(TARGETS   obs-agent          DESTINATION bin)
install(FILES     config.json        DESTINATION etc/obs-agent
        RENAME    config.json)
