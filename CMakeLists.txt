cmake_minimum_required(VERSION 3.14)

project(Rapidbuf LANGUAGES CXX)

set(RAPIDBUF_VERSION "v1.0.0")

if(EMSCRIPTEN)
    set(RAPIDBUF_PLATFORM "wasm")
elseif(WIN32)
    set(RAPIDBUF_PLATFORM "win")
elseif(APPLE)
    set(RAPIDBUF_PLATFORM "macos")
else()
    set(RAPIDBUF_PLATFORM "linux")
endif()

# 核心实现使用 C++11；公开 ABI 仍保持 C 类型
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(POLICY CMP0091)
    cmake_policy(SET CMP0091 NEW)
endif()
set(RAPIDBUF_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "MSVC runtime library for Rapidbuf targets")

# 根据目标架构生成文件名后缀
if(EMSCRIPTEN)
    set(RAPIDBUF_ARCH "wasm32")
elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
        set(RAPIDBUF_ARCH "arm64")
    else()
        set(RAPIDBUF_ARCH "x64")
    endif()
else()
    set(RAPIDBUF_ARCH "x86")
endif()

# macOS presets can target a different architecture from the build host.
if(APPLE AND CMAKE_OSX_ARCHITECTURES)
    if(CMAKE_OSX_ARCHITECTURES MATCHES ";")
        set(RAPIDBUF_ARCH "universal")
    elseif(CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
        set(RAPIDBUF_ARCH "arm64")
    else()
        set(RAPIDBUF_ARCH "x64")
    endif()
endif()

# 动态库始终是默认发布形式；静态库仅供 CMake 子项目显式启用。
option(RAPIDBUF_BUILD_SHARED "Build the Rapidbuf shared library" ON)
option(RAPIDBUF_BUILD_STATIC "Build the Rapidbuf static library" OFF)

set(RAPIDBUF_SOURCE
    src/rapidbuf.cpp
    src/builder.cpp
    src/reader.cpp
)

set(RAPIDBUF_FLATBUFFERS_INCLUDE_DIR "" CACHE PATH "Path to FlatBuffers include directory")
if(NOT RAPIDBUF_FLATBUFFERS_INCLUDE_DIR)
    foreach(_fb_candidate
        "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/flatbuffers-25.12.19/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/../3rdparty/flatbuffers-25.12.19/include"
    )
        if(EXISTS "${_fb_candidate}/flatbuffers/flatbuffer_builder.h")
            set(RAPIDBUF_FLATBUFFERS_INCLUDE_DIR "${_fb_candidate}")
            break()
        endif()
    endforeach()
    if(NOT RAPIDBUF_FLATBUFFERS_INCLUDE_DIR)
        find_path(_RAPIDBUF_SYSTEM_FLATBUFFERS_INCLUDE flatbuffers/flatbuffer_builder.h)
        if(_RAPIDBUF_SYSTEM_FLATBUFFERS_INCLUDE)
            set(RAPIDBUF_FLATBUFFERS_INCLUDE_DIR "${_RAPIDBUF_SYSTEM_FLATBUFFERS_INCLUDE}")
        endif()
    endif()
endif()
if(NOT RAPIDBUF_FLATBUFFERS_INCLUDE_DIR OR NOT EXISTS "${RAPIDBUF_FLATBUFFERS_INCLUDE_DIR}/flatbuffers/flatbuffer_builder.h")
    message(FATAL_ERROR "FlatBuffers headers not found. Place them under 3rdparty/flatbuffers-25.12.19/include or set -DRAPIDBUF_FLATBUFFERS_INCLUDE_DIR=/path/to/flatbuffers/include")
endif()

function(rapidbuf_configure_target target output_name)
    # 公开头文件不依赖任何 C++ 库；FlatBuffers 只用于私有编码实现。
    target_include_directories(${target} BEFORE
        PUBLIC
            ${CMAKE_CURRENT_SOURCE_DIR}/include
        PRIVATE
            ${RAPIDBUF_FLATBUFFERS_INCLUDE_DIR}
    )

    # DLL 默认使用静态 CRT；被宿主（如 ObjectARX）静态链接时可通过 RAPIDBUF_MSVC_RUNTIME_LIBRARY 覆写为 MultiThreadedDLL。
    if(MSVC)
        set_property(TARGET ${target} PROPERTY MSVC_RUNTIME_LIBRARY "${RAPIDBUF_MSVC_RUNTIME_LIBRARY}")
        target_compile_options(${target} PRIVATE /utf-8 /W3)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -finput-charset=UTF-8)
    endif()

    # 输出名称带架构后缀；Unix 下去掉 lib 前缀，保证跨平台名称一致。
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME "${output_name}"
        PREFIX ""
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN YES
    )
endfunction()

if(RAPIDBUF_BUILD_SHARED)
    add_library(rapidbuf SHARED ${RAPIDBUF_SOURCE})
    add_library(Rapidbuf::Rapidbuf ALIAS rapidbuf)
    rapidbuf_configure_target(rapidbuf "rapidbuf_${RAPIDBUF_PLATFORM}_${RAPIDBUF_ARCH}_${RAPIDBUF_VERSION}")

    # 原生调用方直接声明并链接导出函数，DLL 自身单独控制 dllexport。
    target_compile_definitions(rapidbuf PUBLIC RAPIDBUF_BUILD)
    target_compile_definitions(rapidbuf PRIVATE RAPIDBUF_IMPLEMENTATION)

    # Windows 下显式关闭“自动导出全部符号”，确保只暴露 C ABI。
    if(WIN32)
        set_target_properties(rapidbuf PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS OFF)
    endif()

    # 安装动态库；Windows 的 DLL 放入 bin，其他平台放入 lib。
    install(TARGETS rapidbuf
        RUNTIME DESTINATION bin
        LIBRARY DESTINATION lib
        ARCHIVE DESTINATION lib
    )
endif()

if(RAPIDBUF_BUILD_STATIC)
    add_library(rapidbuf_static STATIC ${RAPIDBUF_SOURCE})
    add_library(Rapidbuf::RapidbufStatic ALIAS rapidbuf_static)
    rapidbuf_configure_target(rapidbuf_static "rapidbuf_static_${RAPIDBUF_PLATFORM}_${RAPIDBUF_ARCH}_${RAPIDBUF_VERSION}")

    # 调用方与实现方都必须关闭 dllimport/dllexport；静态库可继续链接进共享库。
    target_compile_definitions(rapidbuf_static PUBLIC RAPIDBUF_BUILD RAPIDBUF_STATIC)
    set_target_properties(rapidbuf_static PROPERTIES POSITION_INDEPENDENT_CODE ON)

    install(TARGETS rapidbuf_static
        ARCHIVE DESTINATION lib
    )
endif()

if(RAPIDBUF_BUILD_SHARED OR RAPIDBUF_BUILD_STATIC)
    install(FILES include/rapidbuf.h include/rapidbuf.hpp DESTINATION include)
    install(DIRECTORY loader csharp python DESTINATION share/rapidbuf
        PATTERN ".DS_Store" EXCLUDE
        PATTERN "__pycache__" EXCLUDE
    )
endif()

include(CTest)
if(BUILD_TESTING AND (TARGET rapidbuf OR TARGET rapidbuf_static))
    if(TARGET rapidbuf)
        set(RAPIDBUF_TEST_LIBRARY rapidbuf)
    else()
        set(RAPIDBUF_TEST_LIBRARY rapidbuf_static)
    endif()
    add_executable(rapidbuf_tests tests/test_rapidbuf.cpp)
    target_link_libraries(rapidbuf_tests PRIVATE ${RAPIDBUF_TEST_LIBRARY})
    target_include_directories(rapidbuf_tests PRIVATE
        ${RAPIDBUF_FLATBUFFERS_INCLUDE_DIR}
    )
    add_test(NAME rapidbuf.roundtrip COMMAND rapidbuf_tests)

    add_executable(rapidbuf_benchmark tests/benchmark.cpp)
    target_link_libraries(rapidbuf_benchmark PRIVATE ${RAPIDBUF_TEST_LIBRARY})
    target_include_directories(rapidbuf_benchmark PRIVATE
        ${RAPIDBUF_FLATBUFFERS_INCLUDE_DIR}
    )

    if(TARGET rapidbuf)
        add_executable(rapidbuf_cabi03 tests/cabi03.cpp tests/cabi03_helper.cpp)
        set_target_properties(rapidbuf_cabi03 PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
        target_include_directories(rapidbuf_cabi03 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
        target_link_libraries(rapidbuf_cabi03 PRIVATE ${CMAKE_DL_LIBS})
        add_test(NAME rapidbuf.cabi03 COMMAND rapidbuf_cabi03 $<TARGET_FILE:rapidbuf>)
    endif()

    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME rapidbuf.python COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_python.py)
    endif()

    find_program(DOTNET_EXECUTABLE dotnet)
    if(DOTNET_EXECUTABLE)
        add_test(NAME rapidbuf.csharp COMMAND ${DOTNET_EXECUTABLE} run --project ${CMAKE_CURRENT_SOURCE_DIR}/tests/csharp/Rapidbuf.Tests.csproj -c Release)
    endif()
endif()
