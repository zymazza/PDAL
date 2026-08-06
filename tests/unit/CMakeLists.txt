add_executable(pdg_unit_tests
    coordinate_test.cpp
    dimension_test.cpp
    las_test.cpp
    memory_test.cpp
    point_batch_test.cpp)
target_compile_features(pdg_unit_tests PRIVATE cxx_std_20)
target_link_libraries(pdg_unit_tests PRIVATE PDG::core GTest::gtest_main)
target_compile_definitions(pdg_unit_tests PRIVATE
    PDG_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/test/data")

if(PDG_ENABLE_CUDA)
    target_sources(pdg_unit_tests PRIVATE las_cuda_test.cu)
    set_target_properties(pdg_unit_tests PROPERTIES
        CUDA_STANDARD 20
        CUDA_STANDARD_REQUIRED ON
        CUDA_ARCHITECTURES "86-real;89-real;90-real;90-virtual")
endif()

include(GoogleTest)
gtest_discover_tests(pdg_unit_tests
    DISCOVERY_TIMEOUT 30
    PROPERTIES LABELS "pdg;unit")

find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME pdg_dimension_generator_is_current
    COMMAND ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/scripts/pdg/generate_dimensions.py --check)
set_tests_properties(pdg_dimension_generator_is_current
    PROPERTIES LABELS "pdg;unit")
