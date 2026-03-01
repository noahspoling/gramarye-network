cmake_minimum_required(VERSION 3.27)
project(gramarye-network C CXX)
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)

# Build options
option(BUILD_STEAM "Build with Steamworks SDK (Steam release); when OFF, use standalone GameNetworkingSockets" OFF)
option(BUILD_SHARED_LIBS "Build shared library" OFF)
option(BUILD_TESTS "Build tests" ON)

# Steamworks SDK path when BUILD_STEAM=ON (e.g. -DSTEAMWORKS_SDK=/path/to/sdk)
set(STEAMWORKS_SDK "" CACHE PATH "Path to Steamworks SDK (required when BUILD_STEAM=ON)")
if(BUILD_STEAM AND NOT STEAMWORKS_SDK)
    set(Steamworks_ROOT "" CACHE PATH "Alternative: Steamworks root directory")
    if(Steamworks_ROOT)
        set(STEAMWORKS_SDK "${Steamworks_ROOT}")
    endif()
endif()

# WebAssembly / Emscripten
if(EMSCRIPTEN)
    set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
endif()

include(FetchContent)

# gramarye-libcore (required)
if(NOT TARGET gramarye-libcore)
    FetchContent_Declare(
        gramarye_libcore
        GIT_REPOSITORY "https://github.com/noahspoling/gramarye-libcore.git"
        GIT_TAG "main"
        GIT_PROGRESS TRUE
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(gramarye_libcore)
else()
    message(STATUS "gramarye-libcore already available (from parent project)")
endif()

# Backend: Emscripten stub, Steamworks, or standalone GameNetworkingSockets
if(EMSCRIPTEN)
    set(NET_SOURCES src/net_stub.c)
    message(STATUS "gramarye-network: Building Emscripten stub (no network)")
elseif(BUILD_STEAM)
    set(NET_SOURCES src/net_impl.cpp)
    if(NOT STEAMWORKS_SDK OR NOT EXISTS "${STEAMWORKS_SDK}")
        message(FATAL_ERROR "BUILD_STEAM=ON requires STEAMWORKS_SDK (or Steamworks_ROOT) set to a valid Steamworks SDK path")
    endif()
    set(STEAMWORKS_INCLUDE "${STEAMWORKS_SDK}/public/steam")
    if(NOT EXISTS "${STEAMWORKS_INCLUDE}/steam_api.h")
        message(FATAL_ERROR "Steamworks SDK path does not contain public/steam/steam_api.h")
    endif()
    if(WIN32)
        set(STEAMWORKS_LIB "${STEAMWORKS_SDK}/redistributable_bin/win64/steam_api64.lib")
    elseif(APPLE)
        set(STEAMWORKS_LIB "${STEAMWORKS_SDK}/redistributable_bin/osx/libsteam_api.dylib")
    else()
        set(STEAMWORKS_LIB "${STEAMWORKS_SDK}/redistributable_bin/linux64/libsteam_api.so")
    endif()
    if(NOT EXISTS "${STEAMWORKS_LIB}")
        message(FATAL_ERROR "Steamworks library not found at ${STEAMWORKS_LIB}")
    endif()
    message(STATUS "gramarye-network: Building with Steamworks SDK at ${STEAMWORKS_SDK}")
else()
    set(NET_SOURCES src/net_impl.cpp)
    # Standalone: Fetch GameNetworkingSockets (requires OpenSSL and Protobuf on the system)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIB OFF CACHE BOOL "" FORCE)
    set(BUILD_STATIC_LIB ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
        GameNetworkingSockets
        GIT_REPOSITORY "https://github.com/ValveSoftware/GameNetworkingSockets.git"
        GIT_TAG "v1.4.1"
        GIT_PROGRESS TRUE
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(GameNetworkingSockets)
    # Required when linking the static GNS into a shared library (e.g. libgramarye-network.so)
    set_target_properties(GameNetworkingSockets_s PROPERTIES POSITION_INDEPENDENT_CODE ON)
    message(STATUS "gramarye-network: Building with standalone GameNetworkingSockets")
endif()

add_library(gramarye-network ${NET_SOURCES})

target_include_directories(gramarye-network PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

target_link_libraries(gramarye-network PUBLIC gramarye-libcore)

if(EMSCRIPTEN)
    # Stub has no extra deps beyond gramarye-libcore (already PUBLIC)
elseif(BUILD_STEAM)
    target_include_directories(gramarye-network PRIVATE ${STEAMWORKS_INCLUDE})
    target_link_libraries(gramarye-network PRIVATE ${STEAMWORKS_LIB})
    target_compile_definitions(gramarye-network PRIVATE GRAMARYE_NETWORK_STEAM=1)
else()
    target_link_libraries(gramarye-network PRIVATE GameNetworkingSockets_s)
    target_compile_definitions(gramarye-network PRIVATE GRAMARYE_NETWORK_STEAM=0)
endif()

# Install / export for FetchContent and find_package
include(GNUInstallDirs)
install(TARGETS gramarye-network
    EXPORT networkTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

install(EXPORT networkTargets
    FILE networkTargets.cmake
    NAMESPACE gramarye-network::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/network
)

if(NOT TARGET gramarye-network::gramarye-network)
    add_library(gramarye-network::gramarye-network ALIAS gramarye-network)
endif()

# Tests
if(BUILD_TESTS)
    file(GLOB TEST_SRCS tests/*.c)
    list(FILTER TEST_SRCS EXCLUDE REGEX ".*test_runner\\.c$")
    add_executable(network_tests tests/test_runner.c ${TEST_SRCS})
    target_link_libraries(network_tests PRIVATE gramarye-network gramarye-libcore)
    target_include_directories(network_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/tests
    )
endif()
