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
