find_package(Threads REQUIRED)

add_executable(thread_test test.cpp)

target_link_libraries(thread_test PRIVATE Threads::Threads)

add_test(
    NAME thread_test
    COMMAND thread_test
)

set_tests_properties(thread_test PROPERTIES
    TIMEOUT 30
)
foreach(target ebr_test ebr_bench)
    add_executable(${target} ${target}.cpp)
    target_include_directories(${target} PRIVATE ${PROJECT_SOURCE_DIR}/include)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    target_link_libraries(${target} PRIVATE Threads::Threads)
endforeach()

foreach(case basic reader reentry churn stress)
    add_test(NAME ebr_${case} COMMAND ebr_test ${case})
    set_tests_properties(ebr_${case} PROPERTIES TIMEOUT 90)
endforeach()

option(EBR_COMPARE_CK "Benchmark Concurrency Kit alongside MiniLSM" OFF)
if(EBR_COMPARE_CK)
    enable_language(C)
    find_path(CK_INCLUDE ck_epoch.h REQUIRED)
    find_library(CK_LIB ck REQUIRED)
    target_sources(ebr_bench PRIVATE ebr_ck.c)
    target_include_directories(ebr_bench SYSTEM PRIVATE ${CK_INCLUDE})
    target_link_libraries(ebr_bench PRIVATE ${CK_LIB})
    target_compile_definitions(ebr_bench PRIVATE EBR_COMPARE_CK)
endif()
