cmake_minimum_required(VERSION 3.20)
cmake_policy(SET CMP0091 NEW)

project(ItemSpawner CXX)

# Same settings the ZHMModSDK release build uses, so the mod matches the SDK.
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

if (NOT DEFINED ZHMMODSDK_DIR)
    message(FATAL_ERROR "Set ZHMMODSDK_DIR to the unpacked ZHMModSDK developer package (DevPkg-ZHMModSDK.zip).")
endif ()

if (NOT DEFINED DIRECTX_HEADERS_DIR)
    message(FATAL_ERROR "Set DIRECTX_HEADERS_DIR to a checkout of https://github.com/microsoft/DirectX-Headers.")
endif ()

# Imported target "ZHMModSDK" (headers, ZHMModSDK.lib, fmt, imgui).
add_subdirectory("${ZHMMODSDK_DIR}" "${CMAKE_BINARY_DIR}/zhmmodsdk")

add_compile_definitions(
        WIN32_LEAN_AND_MEAN
        NOMINMAX
)

add_library(ItemSpawner SHARED
        ItemSpawner/Src/ItemSpawner.cpp
        ItemSpawner/Src/ItemSpawner.h
        ItemSpawner/Src/SpawnerCore.cpp
        ItemSpawner/Src/SpawnerCore.h
        ItemSpawner/Src/SpawnerUI.cpp
        ItemSpawner/Src/SpawnerUI.h
)

target_include_directories(ItemSpawner PRIVATE
        ItemSpawner/Src
        "${DIRECTX_HEADERS_DIR}/include"
)

target_link_libraries(ItemSpawner PRIVATE
        ZHMModSDK
        implot
)

target_compile_options(ItemSpawner PRIVATE /utf-8 /W3 /permissive-)
