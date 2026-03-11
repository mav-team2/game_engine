cmake_minimum_required(VERSION 3.22)
project(game_server LANGUAGES CXX C)

include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---- Build-speed toggles ------------------------------------------------
option(GS_PCH "Enable precompiled headers for game_server target" ON)

# ---- E2: Link-Time Optimization for Release builds ----------------------
include(CheckIPOSupported)
check_ipo_supported(RESULT ipo_supported OUTPUT ipo_error)
if (ipo_supported)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
endif()

# ---- E3: Aggressive optimization flags for Release ----------------------
if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(
        "$<$<CONFIG:Release>:-O3>"
        "$<$<CONFIG:Release>:-march=native>"
    )
endif()

set(FETCHCONTENT_QUIET ON)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON)

include(FetchContent)

# ── Protocol Buffers (system-installed) ───────────────────────────────

find_package(Protobuf REQUIRED)

# ── ankerl::unordered_dense (B2: flat hash map) ─────────────────────

FetchContent_Declare(unordered_dense
    GIT_REPOSITORY https://github.com/martinus/unordered_dense.git
    GIT_TAG        v4.5.0
    GIT_SHALLOW    TRUE
    EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(unordered_dense)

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

# redis-plus-plus's find_path(HIREDIS_HEADER hiredis) needs a directory that
# contains a "hiredis/" subdirectory.  FetchContent names ours "hiredis-src/",
# so create a symlink: <build>/hiredis_compat/hiredis -> hiredis_SOURCE_DIR
set(_hiredis_compat "${CMAKE_BINARY_DIR}/hiredis_compat")
file(MAKE_DIRECTORY "${_hiredis_compat}")
if (NOT EXISTS "${_hiredis_compat}/hiredis")
    file(CREATE_LINK "${hiredis_SOURCE_DIR}" "${_hiredis_compat}/hiredis" SYMBOLIC)
endif()
set(HIREDIS_HEADER "${_hiredis_compat}" CACHE PATH "" FORCE)
set(HIREDIS_LIB    hiredis              CACHE STRING "" FORCE)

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

# ── Protobuf code generation ─────────────────────────────────────────

set(PROTO_SRC ${CMAKE_CURRENT_SOURCE_DIR}/proto/messages.proto)
protobuf_generate_cpp(PROTO_GENERATED_SRC PROTO_GENERATED_HDR ${PROTO_SRC})

# ── Game Server executable ────────────────────────────────────────────

add_executable(game_server
    src/main.cpp
    src/ecs/systems.cpp
    src/game/world.cpp
    src/game/game_loop.cpp
    src/net/protocol.cpp
    src/net/socket_policy.cpp
    src/store/redis_store.cpp
    ${PROTO_GENERATED_SRC}
)

target_include_directories(game_server PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_BINARY_DIR}          # generated .pb.h files
    ${Protobuf_INCLUDE_DIRS}
)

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
    <entt/entt.hpp>
    <nlohmann/json.hpp>
  )
endif()

target_link_libraries(game_server PRIVATE
    uWebSockets
    EnTT::EnTT
    nlohmann_json::nlohmann_json
    ${Protobuf_LITE_LIBRARIES}
    unordered_dense::unordered_dense
    hiredis
    redis++::redis++_static
    pthread
)

if (BUILD_TESTING)
    add_executable(game_server_tests
        tests/test_main.cpp
        tests/world_systems_test.cpp
        tests/protocol_test.cpp
        tests/display_socket_policy_test.cpp
        tests/redis_store_integration_test.cpp
        src/ecs/systems.cpp
        src/game/world.cpp
        src/net/protocol.cpp
        src/net/socket_policy.cpp
        src/store/redis_store.cpp
        ${PROTO_GENERATED_SRC}
    )

    target_include_directories(game_server_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_BINARY_DIR}
        ${Protobuf_INCLUDE_DIRS}
    )

    target_link_libraries(game_server_tests PRIVATE
        EnTT::EnTT
        nlohmann_json::nlohmann_json
        ${Protobuf_LITE_LIBRARIES}
        unordered_dense::unordered_dense
        hiredis
        redis++::redis++_static
        pthread
    )

    add_test(NAME game_server_tests COMMAND game_server_tests)
    set_tests_properties(game_server_tests PROPERTIES
        ENVIRONMENT "REDIS_URL=tcp://127.0.0.1:6379"
    )
endif()
