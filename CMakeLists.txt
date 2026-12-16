cmake_minimum_required(VERSION 3.25)
project(DeepSukiQQNT LANGUAGES C CXX)
# Prefer the newest dialect that CMake maps for this toolchain. An explicit
# -DCMAKE_CXX_STANDARD=26 is strict; never silently decay to C++23.
if(NOT DEFINED CMAKE_CXX_STANDARD)
    if("cxx_std_26" IN_LIST CMAKE_CXX_COMPILE_FEATURES)
        set(CMAKE_CXX_STANDARD 26)
    else()
        set(CMAKE_CXX_STANDARD 23)
    endif()
endif()
if(NOT CMAKE_CXX_STANDARD MATCHES "^(23|26)$")
    message(FATAL_ERROR "DeepSukiQQNT requires CMAKE_CXX_STANDARD=23 or 26")
endif()
if(NOT "cxx_std_${CMAKE_CXX_STANDARD}" IN_LIST CMAKE_CXX_COMPILE_FEATURES)
    message(FATAL_ERROR "CMake ${CMAKE_VERSION} cannot select C++${CMAKE_CXX_STANDARD} "
        "with ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}. "
        "Upgrade the toolchain or explicitly request -DCMAKE_CXX_STANDARD=23.")
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
message(STATUS "DeepSukiQQNT: C++${CMAKE_CXX_STANDARD} (${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION})")
include(CheckCXXSourceCompiles)
check_cxx_source_compiles("
    #include <expected>
    #include <span>
    #include <cstdint>
    #if ${CMAKE_CXX_STANDARD} == 26 && !defined(_MSVC_LANG)
    static_assert(__cplusplus > 202302L);
    #elif ${CMAKE_CXX_STANDARD} == 26
    static_assert(_MSVC_LANG > 202302L);
    #endif
    int main() {
        std::expected<std::span<const std::uint8_t>, int> value;
        return value->empty() ? 0 : 1;
    }" DEEPSUKI_HAS_CXX${CMAKE_CXX_STANDARD}_BASELINE)
if(NOT DEEPSUKI_HAS_CXX${CMAKE_CXX_STANDARD}_BASELINE)
    message(FATAL_ERROR "C++${CMAKE_CXX_STANDARD} mode with std::expected and std::span is required. Check the compiler and standard library.")
endif()
if(MSVC)
    add_compile_options(/utf-8)
endif()
option(DEEPSUKI_QQNT_BUILD_TESTS "Build QQNT tests" ON)
enable_testing()
add_subdirectory(qqnt)
if(DEEPSUKI_QQNT_BUILD_TESTS)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/qsign/tests")
        add_test(NAME qsign_auth COMMAND "${Python3_EXECUTABLE}" -m unittest discover -s "${CMAKE_CURRENT_SOURCE_DIR}/qsign/tests")
    endif()
    if(Python3_Interpreter_FOUND AND TARGET qqnt_onebot)
        add_test(NAME qqnt_management_integration
            COMMAND "${CMAKE_COMMAND}" -E env "QQNT_ONEBOT_BIN=$<TARGET_FILE:qqnt_onebot>"
                "${Python3_EXECUTABLE}" -m unittest discover -s "${CMAKE_CURRENT_SOURCE_DIR}/qqnt/tests"
                -p test_management_integration.py)
    endif()
endif()
