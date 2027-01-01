
cmake_minimum_required(VERSION 3.28)

project(minilsm VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_library(minilsm_skiplist STATIC)
target_sources(minilsm_skiplist PUBLIC FILE_SET CXX_MODULES FILES
    include/node.cppm
    src/iterator.cppm
)
target_include_directories(minilsm_skiplist PUBLIC ${PROJECT_SOURCE_DIR}/include)

add_library(minilsm_core STATIC)
target_sources(minilsm_core PUBLIC FILE_SET CXX_MODULES FILES
    src/debug.cppm
    src/mem_table.cppm
    src/lsm_storage.cppm
)
target_link_libraries(minilsm_core PUBLIC minilsm_skiplist)

add_executable(minilsm src/main.cpp src/skiplist.cpp)
target_link_libraries(minilsm PRIVATE minilsm_core)

foreach(target minilsm_skiplist minilsm_core minilsm)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
endforeach()

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
