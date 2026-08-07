add_executable(pdg_placement_audit placement_model_audit.cpp)
target_compile_features(pdg_placement_audit PRIVATE cxx_std_20)
target_link_libraries(pdg_placement_audit PRIVATE PDG::core)
target_include_directories(pdg_placement_audit PRIVATE
    ${NLOHMANN_INCLUDE_DIR})

if(PDG_BUILD_TESTS)
    add_test(NAME pdg_placement_model_matrix_audit
        COMMAND pdg_placement_audit --calibration
            ${PROJECT_SOURCE_DIR}/test/data/pdg/placement-calibration-sm89.json)
    set_tests_properties(pdg_placement_model_matrix_audit
        PROPERTIES LABELS "pdg;placement;benchmark-audit")
endif()

if (MSVC)
    target_compile_options(pdg_placement_audit PRIVATE /W4)
    if (PDG_WARNINGS_AS_ERRORS)
        target_compile_options(pdg_placement_audit PRIVATE /WX)
    endif()
else()
    target_compile_options(pdg_placement_audit PRIVATE
        -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    if (PDG_WARNINGS_AS_ERRORS)
        target_compile_options(pdg_placement_audit PRIVATE -Werror)
    endif()
endif()

if (PDG_ENABLE_CUDA)
    add_executable(pdg_spatial_benchmark spatial_index_benchmark.cpp)
    target_compile_features(pdg_spatial_benchmark PRIVATE cxx_std_20)
    target_link_libraries(pdg_spatial_benchmark PRIVATE
        PDG::core CUDA::cudart)
    target_include_directories(pdg_spatial_benchmark PRIVATE
        ${NLOHMANN_INCLUDE_DIR})

    if (MSVC)
        target_compile_options(pdg_spatial_benchmark PRIVATE /W4)
        if (PDG_WARNINGS_AS_ERRORS)
            target_compile_options(pdg_spatial_benchmark PRIVATE /WX)
        endif()
    else()
        target_compile_options(pdg_spatial_benchmark PRIVATE
            -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
        if (PDG_WARNINGS_AS_ERRORS)
            target_compile_options(pdg_spatial_benchmark PRIVATE -Werror)
        endif()
    endif()
endif()
