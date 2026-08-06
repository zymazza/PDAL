set(PDG_CORE_SOURCES
    core/compaction.cpp
    core/coordinate.cpp
    core/dimension.cpp
    core/memory.cpp
    core/point_batch.cpp
    expr/Expression.cpp
    io/las/Las.cpp
    io/las/LasFerry.cpp
    io/las/LasPointIo.cpp
    io/las/LasTranslate.cpp
    plan/Hybrid.cpp
    plan/Pipeline.cpp
    stages/Assign.cpp
    stages/Crop.cpp
    stages/Ferry.cpp
    stages/Range.cpp)

if (PDG_ENABLE_CUDA)
    list(APPEND PDG_CORE_SOURCES
        core/allocator.cu
        core/compaction.cu
        core/packed_point_batch.cu
        io/las/LasKernels.cu
        io/las/LasTranslateKernels.cu
        stages/AssignKernels.cu
        stages/FerryKernels.cu)
else()
    list(APPEND PDG_CORE_SOURCES
        core/compaction_stub.cpp
        stages/AssignCudaStub.cpp
        core/cuda_stub.cpp
        stages/FerryCudaStub.cpp)
endif()

add_library(pdg_core STATIC ${PDG_CORE_SOURCES})
add_library(PDG::core ALIAS pdg_core)
set_target_properties(pdg_core PROPERTIES
    OUTPUT_NAME pdg
    POSITION_INDEPENDENT_CODE ON)

target_compile_features(pdg_core PUBLIC cxx_std_20)
target_link_libraries(pdg_core PUBLIC Threads::Threads)
target_include_directories(pdg_core
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/core
        ${NLOHMANN_INCLUDE_DIR})
target_compile_definitions(pdg_core
    PUBLIC
        PDG_HAS_CUDA=$<BOOL:${PDG_ENABLE_CUDA}>
        PDG_ORACLE_COMMIT="${PDG_ORACLE_COMMIT}"
        PDG_ORACLE_VERSION="${PDG_ORACLE_VERSION}")

if (MSVC)
    target_compile_options(pdg_core PRIVATE /W4)
    if (PDG_WARNINGS_AS_ERRORS)
        target_compile_options(pdg_core PRIVATE /WX)
    endif()
else()
    target_compile_options(pdg_core PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Wconversion;-Wshadow>
        # nvcc's generated host stubs use non-standard line directives, so
        # -Wpedantic cannot be promoted to an error for CUDA translation units.
        $<$<COMPILE_LANGUAGE:CUDA>:-Xcompiler=-Wall,-Wextra,-Wconversion,-Wshadow>)
    if (PDG_WARNINGS_AS_ERRORS)
        target_compile_options(pdg_core PRIVATE
            $<$<COMPILE_LANGUAGE:CXX>:-Werror>
            $<$<COMPILE_LANGUAGE:CUDA>:-Xcompiler=-Werror>)
    endif()
endif()

if (PDG_ENABLE_CUDA)
    set_target_properties(pdg_core PROPERTIES
        CUDA_STANDARD 20
        CUDA_STANDARD_REQUIRED ON
        CUDA_ARCHITECTURES "86-real;89-real;90-real;90-virtual")
    target_link_libraries(pdg_core PUBLIC CUDA::cudart CUDA::nvtx3)
endif()

add_executable(pdg_cli
    cli/HybridPipeline.cpp
    cli/main.cpp
    pdal/PdgPointProgramFilter.cpp)
set_target_properties(pdg_cli PROPERTIES OUTPUT_NAME pdg)
target_compile_features(pdg_cli PRIVATE cxx_std_20)
target_link_libraries(pdg_cli PRIVATE PDG::core PDAL::PDAL)
target_include_directories(pdg_cli PRIVATE ${NLOHMANN_INCLUDE_DIR})
target_include_directories(pdg_cli PRIVATE
    ${PROJECT_SOURCE_DIR}
    ${PROJECT_BINARY_DIR}/include)

find_package(Python3 QUIET COMPONENTS Interpreter)
if (Python3_Interpreter_FOUND)
    add_custom_target(pdg_check_dimensions
        COMMAND ${Python3_EXECUTABLE}
            ${PROJECT_SOURCE_DIR}/scripts/pdg/generate_dimensions.py --check
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        COMMENT "Checking PDG dimension table against upstream PDAL")
endif()

install(TARGETS pdg_core pdg_cli
    EXPORT PDGTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY ${PROJECT_SOURCE_DIR}/include/pdg
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
