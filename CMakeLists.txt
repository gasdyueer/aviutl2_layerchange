cmake_minimum_required(VERSION 3.20)
project(LayerChange LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(LayerChange SHARED
    src/LayerChange.cpp
    src/LayerChange.rc
)

target_include_directories(LayerChange PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/sdk
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(LayerChange PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
)

target_compile_options(LayerChange PRIVATE /utf-8 /W3)

# 拡張子を .aux2 (汎用プラグイン) にする
set_target_properties(LayerChange PROPERTIES
    OUTPUT_NAME "LayerChange"
    PREFIX ""
    SUFFIX ".aux2"
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)
