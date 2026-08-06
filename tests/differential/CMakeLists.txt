find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_library(pdg_frozen_time SHARED support/frozen_time.c)
target_compile_definitions(pdg_frozen_time PRIVATE _GNU_SOURCE)
# POSIX specifies conversion of dlsym's void pointer to a function pointer;
# ISO C's -Wpedantic rejects that required interposition pattern.
target_compile_options(pdg_frozen_time PRIVATE -Wall -Wextra -Werror)
target_link_libraries(pdg_frozen_time PRIVATE ${CMAKE_DL_LIBS})

add_custom_target(pdg_differential_prerequisites
    DEPENDS pdal pdg_cli pdg_frozen_time)

function(pdg_add_native_las_test name fixture)
    add_test(NAME ${name}
        COMMAND ${CMAKE_COMMAND} -E env PDG_REQUIRE_NATIVE=1
            ${Python3_EXECUTABLE}
            ${PROJECT_SOURCE_DIR}/scripts/pdg/differential.py
            --oracle $<TARGET_FILE:pdal>
            --candidate $<TARGET_FILE:pdg_cli>
            --case ${name}
            --work-dir ${PROJECT_BINARY_DIR}/tests/differential
            --frozen-time-library $<TARGET_FILE:pdg_frozen_time>
            -- translate ${PROJECT_SOURCE_DIR}/test/data/las/${fixture} out.las)
    set_tests_properties(${name}
        PROPERTIES LABELS "differential;native;exact")
endfunction()

pdg_add_native_las_test(pdg_native_translate_format_0 hextest.las)
pdg_add_native_las_test(pdg_native_translate_format_1_nan gps-time-nan.las)
pdg_add_native_las_test(pdg_native_translate_format_3 simple.las)
pdg_add_native_las_test(pdg_native_translate_color 1.2-with-color.las)
pdg_add_native_las_test(pdg_native_translate_nonzero_offset sample_c.las)

function(pdg_add_native_ferry_test name pipeline)
    add_test(NAME ${name}
        COMMAND ${CMAKE_COMMAND} -E env PDG_REQUIRE_NATIVE=1
            ${Python3_EXECUTABLE}
            ${PROJECT_SOURCE_DIR}/scripts/pdg/differential.py
            --oracle $<TARGET_FILE:pdal>
            --candidate $<TARGET_FILE:pdg_cli>
            --case ${name}
            --work-dir ${PROJECT_BINARY_DIR}/tests/differential
            --frozen-time-library $<TARGET_FILE:pdg_frozen_time>
            --seed-file input.las=${PROJECT_SOURCE_DIR}/test/data/las/simple.las
            --seed-file pipeline.json=${PROJECT_SOURCE_DIR}/test/data/pdg/${pipeline}
            -- pipeline pipeline.json)
    set_tests_properties(${name}
        PROPERTIES LABELS "differential;native;exact;ferry")
endfunction()

pdg_add_native_ferry_test(pdg_native_ferry_standard ferry-standard.json)
pdg_add_native_ferry_test(pdg_native_ferry_return_summary
    ferry-return-summary.json)

function(pdg_add_native_point_program_test name pipeline)
    add_test(NAME ${name}
        COMMAND ${CMAKE_COMMAND} -E env PDG_REQUIRE_NATIVE=1
            ${Python3_EXECUTABLE}
            ${PROJECT_SOURCE_DIR}/scripts/pdg/differential.py
            --oracle $<TARGET_FILE:pdal>
            --candidate $<TARGET_FILE:pdg_cli>
            --case ${name}
            --work-dir ${PROJECT_BINARY_DIR}/tests/differential
            --frozen-time-library $<TARGET_FILE:pdg_frozen_time>
            --seed-file input.las=${PROJECT_SOURCE_DIR}/test/data/las/simple.las
            --seed-file pipeline.json=${PROJECT_SOURCE_DIR}/test/data/pdg/${pipeline}
            -- pipeline pipeline.json)
    set_tests_properties(${name}
        PROPERTIES LABELS "differential;native;exact;point-program")
endfunction()

pdg_add_native_point_program_test(pdg_native_assign_standard
    assign-standard.json)
pdg_add_native_point_program_test(pdg_native_assign_ferry_fused
    assign-ferry-fused.json)
pdg_add_native_point_program_test(pdg_native_assign_math assign-math.json)

if(PDG_ENABLE_CUDA)
    add_test(NAME pdg_cuda_assign_ferry_fused
        COMMAND ${CMAKE_COMMAND} -E env
            PDG_REQUIRE_CUDA_POINT_PROGRAM=1
            ${Python3_EXECUTABLE}
            ${PROJECT_SOURCE_DIR}/scripts/pdg/differential.py
            --oracle $<TARGET_FILE:pdal>
            --candidate $<TARGET_FILE:pdg_cli>
            --case pdg_cuda_assign_ferry_fused
            --work-dir ${PROJECT_BINARY_DIR}/tests/differential
            --frozen-time-library $<TARGET_FILE:pdg_frozen_time>
            --seed-file input.las=${PROJECT_SOURCE_DIR}/test/data/las/simple.las
            --seed-file pipeline.json=${PROJECT_SOURCE_DIR}/test/data/pdg/assign-ferry-fused.json
            -- pipeline pipeline.json)
    set_tests_properties(pdg_cuda_assign_ferry_fused
        PROPERTIES LABELS "differential;cuda;exact;point-program")
endif()

add_test(NAME pdg_fallback_assign_coordinate_matches_oracle
    COMMAND ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/scripts/pdg/differential.py
        --oracle $<TARGET_FILE:pdal>
        --candidate $<TARGET_FILE:pdg_cli>
        --case pdg_fallback_assign_coordinate_matches_oracle
        --work-dir ${PROJECT_BINARY_DIR}/tests/differential
        --frozen-time-library $<TARGET_FILE:pdg_frozen_time>
        --seed-file input.las=${PROJECT_SOURCE_DIR}/test/data/las/sample_c.las
        --seed-file pipeline.json=${PROJECT_SOURCE_DIR}/test/data/pdg/assign-coordinate-fallback.json
        -- pipeline pipeline.json)
set_tests_properties(pdg_fallback_assign_coordinate_matches_oracle
    PROPERTIES LABELS "differential;fallback;exact;assign")

add_test(NAME pdg_native_ferry_format_0
    COMMAND ${CMAKE_COMMAND} -E env PDG_REQUIRE_NATIVE=1
        ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/scripts/pdg/differential.py
        --oracle $<TARGET_FILE:pdal>
        --candidate $<TARGET_FILE:pdg_cli>
        --case pdg_native_ferry_format_0
        --work-dir ${PROJECT_BINARY_DIR}/tests/differential
        --frozen-time-library $<TARGET_FILE:pdg_frozen_time>
        --seed-file input.las=${PROJECT_SOURCE_DIR}/test/data/las/hextest.las
        --seed-file pipeline.json=${PROJECT_SOURCE_DIR}/test/data/pdg/ferry-base.json
        -- pipeline pipeline.json)
set_tests_properties(pdg_native_ferry_format_0
    PROPERTIES LABELS "differential;native;exact;ferry")

add_test(NAME pdg_fallback_ferry_custom_matches_oracle
    COMMAND ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/scripts/pdg/differential.py
        --oracle $<TARGET_FILE:pdal>
        --candidate $<TARGET_FILE:pdg_cli>
        --case pdg_fallback_ferry_custom_matches_oracle
        --work-dir ${PROJECT_BINARY_DIR}/tests/differential
        --frozen-time-library $<TARGET_FILE:pdg_frozen_time>
        --seed-file input.las=${PROJECT_SOURCE_DIR}/test/data/las/simple.las
        --seed-file pipeline.json=${PROJECT_SOURCE_DIR}/test/data/pdg/ferry-custom-fallback.json
        -- pipeline pipeline.json)
set_tests_properties(pdg_fallback_ferry_custom_matches_oracle
    PROPERTIES LABELS "differential;fallback;exact;ferry")

add_test(NAME pdg_fallback_ferry_type_widening_matches_oracle
    COMMAND ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/scripts/pdg/differential.py
        --oracle $<TARGET_FILE:pdal>
        --candidate $<TARGET_FILE:pdg_cli>
        --case pdg_fallback_ferry_type_widening_matches_oracle
        --work-dir ${PROJECT_BINARY_DIR}/tests/differential
        --frozen-time-library $<TARGET_FILE:pdg_frozen_time>
        --seed-file input.las=${PROJECT_SOURCE_DIR}/test/data/las/simple.las
        --seed-file pipeline.json=${PROJECT_SOURCE_DIR}/test/data/pdg/ferry-widen-fallback.json
        -- pipeline pipeline.json)
set_tests_properties(pdg_fallback_ferry_type_widening_matches_oracle
    PROPERTIES LABELS "differential;fallback;exact;ferry")

add_test(NAME pdg_native_translate_generated_matrix
    COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/native_las_matrix.py
        --oracle $<TARGET_FILE:pdal>
        --candidate $<TARGET_FILE:pdg_cli>
        --differential ${PROJECT_SOURCE_DIR}/scripts/pdg/differential.py
        --work-dir ${PROJECT_BINARY_DIR}/tests/differential
        --frozen-time-library $<TARGET_FILE:pdg_frozen_time>)
set_tests_properties(pdg_native_translate_generated_matrix
    PROPERTIES LABELS "differential;native;exact;generated")

add_test(NAME pdg_fallback_translate_vlr_matches_oracle
    COMMAND ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/scripts/pdg/differential.py
        --oracle $<TARGET_FILE:pdal>
        --candidate $<TARGET_FILE:pdg_cli>
        --case fallback-translate-vlr
        --work-dir ${PROJECT_BINARY_DIR}/tests/differential
        --frozen-time-library $<TARGET_FILE:pdg_frozen_time>
        -- translate ${PROJECT_SOURCE_DIR}/test/data/las/test1_4.las out.las)
set_tests_properties(pdg_fallback_translate_vlr_matches_oracle
    PROPERTIES LABELS "differential;fallback;exact")

add_test(NAME pdg_fallback_existing_output_matches_oracle
    COMMAND ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/scripts/pdg/differential.py
        --oracle $<TARGET_FILE:pdal>
        --candidate $<TARGET_FILE:pdg_cli>
        --case fallback-existing-output
        --work-dir ${PROJECT_BINARY_DIR}/tests/differential
        --frozen-time-library $<TARGET_FILE:pdg_frozen_time>
        --seed-file out.las=${PROJECT_SOURCE_DIR}/test/data/las/hextest.las
        -- translate ${PROJECT_SOURCE_DIR}/test/data/las/simple.las out.las)
set_tests_properties(pdg_fallback_existing_output_matches_oracle
    PROPERTIES LABELS "differential;fallback;exact")

add_test(NAME pdg_fallback_failure_matches_oracle
    COMMAND ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/scripts/pdg/differential.py
        --oracle $<TARGET_FILE:pdal>
        --candidate $<TARGET_FILE:pdg_cli>
        --case fallback-missing-input
        --work-dir ${PROJECT_BINARY_DIR}/tests/differential
        --frozen-time-library $<TARGET_FILE:pdg_frozen_time>
        -- info definitely-missing-input.las)
set_tests_properties(pdg_fallback_failure_matches_oracle
    PROPERTIES LABELS "differential;fallback")

add_test(NAME pdg_fallback_metadata_matches_oracle
    COMMAND ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/scripts/pdg/differential.py
        --oracle $<TARGET_FILE:pdal>
        --candidate $<TARGET_FILE:pdg_cli>
        --case fallback-info-metadata
        --work-dir ${PROJECT_BINARY_DIR}/tests/differential
        --frozen-time-library $<TARGET_FILE:pdg_frozen_time>
        -- info --metadata ${PROJECT_SOURCE_DIR}/test/data/las/simple.las)
set_tests_properties(pdg_fallback_metadata_matches_oracle
    PROPERTIES LABELS "differential;fallback")

add_test(NAME pdg_fallback_no_arguments_matches_oracle
    COMMAND ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/scripts/pdg/differential.py
        --oracle $<TARGET_FILE:pdal>
        --candidate $<TARGET_FILE:pdg_cli>
        --case fallback-no-arguments
        --work-dir ${PROJECT_BINARY_DIR}/tests/differential
        --frozen-time-library $<TARGET_FILE:pdg_frozen_time>
        --allow-empty-command --)
set_tests_properties(pdg_fallback_no_arguments_matches_oracle
    PROPERTIES LABELS "differential;fallback")

add_test(NAME pdg_fallback_version_matches_oracle
    COMMAND ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/scripts/pdg/differential.py
        --oracle $<TARGET_FILE:pdal>
        --candidate $<TARGET_FILE:pdg_cli>
        --case fallback-version
        --work-dir ${PROJECT_BINARY_DIR}/tests/differential
        --frozen-time-library $<TARGET_FILE:pdg_frozen_time>
        -- --version)
set_tests_properties(pdg_fallback_version_matches_oracle
    PROPERTIES LABELS "differential;fallback")
