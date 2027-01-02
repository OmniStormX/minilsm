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
foreach(target ebr_test ebr_bench ebr_interval_bench skiplist_bench)
    add_executable(${target} ${target}.cpp)
    target_include_directories(${target} PRIVATE ${PROJECT_SOURCE_DIR}/include)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    target_link_libraries(${target} PRIVATE Threads::Threads)
endforeach()

foreach(case interval basic reader reentry churn stress)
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
    add_executable(ebr_ck_compare ebr_ck_compare.cpp ebr_ck_mixed.c)
    target_include_directories(ebr_ck_compare PRIVATE ${PROJECT_SOURCE_DIR}/include)
    target_include_directories(ebr_ck_compare SYSTEM PRIVATE ${CK_INCLUDE})
    target_link_libraries(ebr_ck_compare PRIVATE Threads::Threads ${CK_LIB})
    target_compile_options(ebr_ck_compare PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(skip_gc_bench EXCLUDE_FROM_ALL skip_gc_bench.cpp)
target_include_directories(skip_gc_bench PRIVATE ${PROJECT_SOURCE_DIR}/include)
target_compile_options(skip_gc_bench PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(skip_gc_bench PRIVATE minilsm_skiplist Threads::Threads)
target_link_libraries(skiplist_bench PRIVATE minilsm_skiplist)

# Individual MiniLSM workloads run without Rust or Python.
set(skiplist_cases insert insert_duplicate contains_hit contains_miss erase_missing erase)
foreach(reads 90 50 10)
    foreach(keys 1 64 4096)
        list(APPEND skiplist_cases read${reads}_keys${keys})
    endforeach()
endforeach()
foreach(case IN LISTS skiplist_cases)
    add_test(NAME skiplist_${case} COMMAND skiplist_bench 0 ${case})
    set_tests_properties(skiplist_${case} PROPERTIES
        LABELS "benchmark;skiplist" RUN_SERIAL TRUE TIMEOUT 180)
endforeach()

# Keep the two engines in one test so alternating trials cannot be reordered.
set(BENCH_REPORT_DIR "${CMAKE_BINARY_DIR}/reports" CACHE PATH "Benchmark output directory")
set(BENCH_PYTHON "python3" CACHE STRING "Python with matplotlib and numpy")
add_test(NAME skiplist_crossbeam
    COMMAND bash docs/bench/run_ci.sh $<TARGET_FILE:skiplist_bench> "${BENCH_REPORT_DIR}"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_tests_properties(skiplist_crossbeam PROPERTIES
    LABELS "benchmark;comparison" RUN_SERIAL TRUE TIMEOUT 1800
    FIXTURES_SETUP skiplist_samples)
add_test(NAME skiplist_charts
    COMMAND "${BENCH_PYTHON}" "${PROJECT_SOURCE_DIR}/docs/bench/plot_ci.py" "${BENCH_REPORT_DIR}")
set_tests_properties(skiplist_charts PROPERTIES
    LABELS "benchmark;comparison" FIXTURES_REQUIRED skiplist_samples TIMEOUT 120)

add_executable(mem_table_test mem_table_test.cpp internal_key_test.cpp)
target_link_libraries(mem_table_test PRIVATE minilsm_core Threads::Threads)

function(add_mem_table_test kind case)
    add_test(NAME mem_table_${case} COMMAND mem_table_test ${case})
    set_tests_properties(mem_table_${case} PROPERTIES
        LABELS "mem_table;${kind}" TIMEOUT 30)
endfunction()

foreach(case internal_key_order missing roundtrip empty binary overwrite remove reinsert)
    add_mem_table_test(unit ${case})
endforeach()
foreach(case neighbors binary_prefix isolation mixed)
    add_mem_table_test(integration ${case})
endforeach()

add_executable(skiplist_lifetime_test skiplist_lifetime_test.cpp)
target_link_libraries(skiplist_lifetime_test PRIVATE minilsm_skiplist Threads::Threads)
include(CheckLinkerFlag)
check_linker_flag(CXX "-fsanitize=leak" MINILSM_HAS_LSAN)
if(MINILSM_HAS_LSAN)
    target_link_options(skiplist_lifetime_test PRIVATE -fsanitize=leak)
endif()
add_test(NAME skiplist_lifetime COMMAND skiplist_lifetime_test)
set_tests_properties(skiplist_lifetime PROPERTIES LABELS "integration;skiplist" TIMEOUT 30)
foreach(case empty insert_only erase_all repeated)
    add_test(NAME skiplist_lifetime_${case} COMMAND skiplist_lifetime_test ${case})
    set_tests_properties(skiplist_lifetime_${case} PROPERTIES LABELS "integration;skiplist" TIMEOUT 30)
endforeach()
