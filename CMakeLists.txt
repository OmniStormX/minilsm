
cmake_minimum_required(VERSION 3.20)

project(minilsm VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)



add_executable(minilsm 
    src/main.cpp
    src/skiplist.cpp
)

set_target_properties(minilsm PROPERTIES CXX_SCAN_FOR_MODULES ON)
target_sources(minilsm PRIVATE
    FILE_SET CXX_MODULES FILES
    src/mem_table.cppm
    src/debug.cppm
)

target_compile_options(minilsm PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

target_include_directories(minilsm PRIVATE ${PROJECT_SOURCE_DIR}/include)
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
