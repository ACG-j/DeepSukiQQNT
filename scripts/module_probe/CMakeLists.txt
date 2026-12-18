# Standalone: do not raise the CMake requirements of the production build.
cmake_minimum_required(VERSION 3.30)
project(QQNTModuleProbe LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_MODULE_STD ON)
set(qqnt_dir "${CMAKE_CURRENT_SOURCE_DIR}/../../qqnt")

add_executable(module_probe main.cpp value.cpp)
target_include_directories(module_probe PRIVATE "${qqnt_dir}/include")
target_sources(module_probe PRIVATE FILE_SET CXX_MODULES
    BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}" "${qqnt_dir}/src"
    FILES value.cppm "${qqnt_dir}/src/qqnt.cppm")

enable_testing()
add_test(NAME module_probe COMMAND module_probe)
set_tests_properties(module_probe PROPERTIES PASS_REGULAR_EXPRESSION "probe=11")
