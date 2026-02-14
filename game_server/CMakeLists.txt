cmake_minimum_required(VERSION 4.0)
project(game_server LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---- Build-speed toggles ------------------------------------------------
option(GS_PCH "Enable precompiled headers for game_server target" OFF)

set(FETCHCONTENT_QUIET ON)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON)

include(FetchContent)

# ── Header-only dependencies ──────────────────────────────────────────

FetchContent_Declare(EnTT
    GIT_REPOSITORY https://github.com/skypjack/entt.git
    GIT_TAG        v3.16.0
    GIT_SHALLOW    TRUE
    EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(EnTT)

FetchContent_Declare(json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.12.0
    GIT_SHALLOW    TRUE
    EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(json)

# ── uWebSockets + uSockets ───────────────────────────────────────────
# DOWNLOAD_ONLY — no CMakeLists.txt in these repos, just fetch sources

FetchContent_Declare(uwebsockets
    GIT_REPOSITORY https://github.com/uNetworking/uWebSockets.git
    GIT_TAG        v20.74.0
    GIT_SHALLOW    TRUE
    DOWNLOAD_ONLY  YES
)
FetchContent_MakeAvailable(uwebsockets)

FetchContent_Declare(usockets
    GIT_REPOSITORY https://github.com/uNetworking/uSockets.git
    GIT_TAG        v0.8.8
    GIT_SHALLOW    TRUE
    DOWNLOAD_ONLY  YES
)
FetchContent_MakeAvailable(usockets)

# Build uSockets as a static library from source
set(USOCKETS_SRC ${usockets_SOURCE_DIR}/src)
add_library(uSockets STATIC
    ${USOCKETS_SRC}/bsd.c
    ${USOCKETS_SRC}/context.c
    ${USOCKETS_SRC}/loop.c
    ${USOCKETS_SRC}/socket.c
    ${USOCKETS_SRC}/eventing/epoll_kqueue.c
    ${USOCKETS_SRC}/crypto/openssl.c
    ${USOCKETS_SRC}/crypto/sni_tree.cpp
)
target_include_directories(uSockets PUBLIC ${USOCKETS_SRC})
target_compile_definitions(uSockets PRIVATE LIBUS_USE_OPENSSL)

find_package(OpenSSL REQUIRED)
find_package(ZLIB REQUIRED)
target_link_libraries(uSockets PRIVATE OpenSSL::SSL OpenSSL::Crypto ZLIB::ZLIB)

# uWebSockets interface target (headers only, links uSockets)
add_library(uWebSockets INTERFACE)
target_include_directories(uWebSockets INTERFACE
    ${uwebsockets_SOURCE_DIR}/src
    ${usockets_SOURCE_DIR}/src
)
target_link_libraries(uWebSockets INTERFACE
    uSockets OpenSSL::SSL OpenSSL::Crypto ZLIB::ZLIB
)

# ── hiredis (built from source via FetchContent) ─────────────────────

FetchContent_Declare(hiredis
    GIT_REPOSITORY https://github.com/redis/hiredis.git
    GIT_TAG        v1.3.0
    GIT_SHALLOW    TRUE
)
set(DISABLE_TESTS ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(hiredis)

# ── redis-plus-plus (built from source via FetchContent) ─────────────

FetchContent_Declare(redis_pp
    GIT_REPOSITORY https://github.com/sewenew/redis-plus-plus.git
    GIT_TAG        1.3.15
    GIT_SHALLOW    TRUE
)
set(REDIS_PLUS_PLUS_BUILD_TEST OFF CACHE BOOL "" FORCE)
set(REDIS_PLUS_PLUS_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(REDIS_PLUS_PLUS_BUILD_STATIC ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(redis_pp)

# ── Game Server executable ────────────────────────────────────────────

add_executable(game_server
    src/main.cpp
    src/ecs/systems.cpp
    src/game/world.cpp
    src/game/game_loop.cpp
    src/net/protocol.cpp
    src/store/redis_store.cpp
)

target_include_directories(game_server PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

# PCH only for this target
if (GS_PCH)
  target_precompile_headers(game_server PRIVATE
    <cstdint>
    <string>
    <vector>
    <unordered_map>
    <memory>
    <optional>
    <chrono>
  )
endif()

target_link_libraries(game_server PRIVATE
    uWebSockets
    EnTT::EnTT
    nlohmann_json::nlohmann_json
    hiredis
    redis++::redis++_static
    pthread
)
