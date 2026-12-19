cmake_minimum_required(VERSION 4.5)
project(DeepSukiQQNT LANGUAGES C CXX)

if(DEFINED CMAKE_CXX_STANDARD AND NOT CMAKE_CXX_STANDARD STREQUAL "26")
    message(FATAL_ERROR "DeepSukiQQNT requires C++26; remove the old CMAKE_CXX_STANDARD override.")
endif()
if(NOT CMAKE_GENERATOR MATCHES "^Ninja" OR NOT CMAKE_CXX_STDLIB_MODULES_JSON
   OR NOT "cxx_std_26" IN_LIST CMAKE_CXX_COMPILE_FEATURES)
    message(FATAL_ERROR "Use Ninja and a C++26 toolchain providing import std (e.g. g++ with libstdc++.modules.json).")
endif()
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES ON)

# Build libstdc++'s std BMI and all consumers for the same portable x64 ISA.
# With MSYS2's SSE3 default, <random> and winnt.h disagree on intrinsic linkage.
if(MINGW AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    string(APPEND CMAKE_CXX_FLAGS " -march=x86-64")
elseif(MINGW AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|ARM64|arm64)$")
    # Arm's native GNU runtime loses exceptions across module units with DLLs.
    add_link_options(-static)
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
