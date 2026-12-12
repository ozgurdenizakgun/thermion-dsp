function(thermion_add_test name)
    add_executable(${name} ${name}.cpp TestUtils.h)
    target_link_libraries(${name} PRIVATE thermion_dsp)

    if(NOT MSVC)
        target_compile_options(${name} PRIVATE -Wall -Wextra)
    endif()

    add_test(NAME ${name} COMMAND ${name})
endfunction()

thermion_add_test(test_solvers)
thermion_add_test(test_oversampler)
thermion_add_test(test_harmonics)
thermion_add_test(test_realtime)

# Contains a benchmark, so it must not compete with the other tests for a core.
set_tests_properties(test_realtime PROPERTIES RUN_SERIAL TRUE)

# Largest share of the real-time budget that the benchmark accepts. Raise it only for machines that
# are known to be slow, such as shared CI runners.
set(THERMION_BENCHMARK_LIMIT "0.33" CACHE STRING "Benchmark limit as a share of the block time")
target_compile_definitions(test_realtime PRIVATE THERMION_BENCHMARK_LIMIT=${THERMION_BENCHMARK_LIMIT})
