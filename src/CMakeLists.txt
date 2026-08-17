if(PDG_QUALIFY_AUTOMATIC_APPROXIMATECOPLANAR AND NOT PDG_ENABLE_CUDA)
    message(FATAL_ERROR
        "PDG_QUALIFY_AUTOMATIC_APPROXIMATECOPLANAR requires PDG_ENABLE_CUDA")
endif()

set(PDG_CORE_SOURCES
    core/compaction.cpp
    core/coordinate.cpp
    core/dimension.cpp
    core/ExecutionStats.cpp
    core/FastMode.cpp
    core/memory.cpp
    core/point_batch.cpp
    core/scheduler.cpp
    core/SyntheticCloud.cpp
    expr/Expression.cpp
    index/SpatialIndex.cpp
    index/RasterGrid.cpp
    index/SpatialTile.cpp
    io/las/Las.cpp
    io/las/LasChunkDecoder.cpp
    io/las/LasFerry.cpp
    io/las/LasPointIo.cpp
    io/las/LasTranslate.cpp
    plan/Hybrid.cpp
    plan/LocalProfile.cpp
    plan/Placement.cpp
    plan/PlacementCalibration.cpp
    plan/PlacementProfile.cpp
    plan/ResidentPipeline.cpp
    plan/RuntimePlacement.cpp
    plan/Pipeline.cpp
    stages/Assign.cpp
    stages/ColorMap.cpp
    stages/Crop.cpp
    stages/Csf.cpp
    stages/Elm.cpp
    stages/Ferry.cpp
    stages/Histogram.cpp
    stages/Information.cpp
    stages/LabelDuplicates.cpp
    stages/Locate.cpp
    stages/Morton.cpp
    stages/Ordering.cpp
    stages/Ordinal.cpp
    stages/Partition.cpp
    stages/Pmf.cpp
    stages/Range.cpp
    stages/Robust.cpp
    stages/Smrf.cpp
    stages/Skewness.cpp
    stages/Summary.cpp
    stages/Transformation.cpp)

if (PDG_ENABLE_CUDA)
    list(APPEND PDG_CORE_SOURCES
        core/allocator.cu
        core/CalibrationProbes.cu
        core/compaction.cu
        core/packed_point_batch.cu
        index/SpatialIndexKernels.cu
        index/SpatialTileCuda.cu
        io/las/LasKernels.cu
        io/las/LasTranslateKernels.cu
        stages/AssignKernels.cu
        stages/ColorMapKernels.cu
        stages/CsfKernels.cu
        stages/ElmKernels.cu
        stages/FerryKernels.cu
        stages/HistogramKernels.cu
        stages/InformationKernels.cu
        stages/LabelDuplicatesKernels.cu
        stages/LocateKernels.cu
        stages/MortonKernels.cu
        stages/NeighborhoodKernels.cu
        stages/OrderingKernels.cu
        stages/OrdinalKernels.cu
        stages/PartitionKernels.cu
        stages/PmfKernels.cu
        stages/RobustKernels.cu
        stages/SmrfKernels.cu
        stages/SummaryKernels.cu
        stages/TransformationKernels.cu)
else()
    list(APPEND PDG_CORE_SOURCES
        core/CalibrationProbesCudaStub.cpp
        core/compaction_stub.cpp
        stages/AssignCudaStub.cpp
        stages/ColorMapCudaStub.cpp
        stages/CsfCudaStub.cpp
        stages/ElmCudaStub.cpp
        core/cuda_stub.cpp
        index/SpatialIndexCudaStub.cpp
        index/SpatialTileCudaStub.cpp
        stages/FerryCudaStub.cpp
        stages/HistogramCudaStub.cpp
        stages/InformationCudaStub.cpp
        stages/LabelDuplicatesCudaStub.cpp
        stages/LocateCudaStub.cpp
        stages/MortonCudaStub.cpp
        stages/NeighborhoodCudaStub.cpp
        stages/OrderingCudaStub.cpp
        stages/OrdinalCudaStub.cpp
        stages/PartitionCudaStub.cpp
        stages/PmfCudaStub.cpp
        stages/RobustCudaStub.cpp
        stages/SmrfCudaStub.cpp
        stages/SummaryCudaStub.cpp
        stages/TransformationCudaStub.cpp)
endif()

add_library(pdg_core STATIC ${PDG_CORE_SOURCES})
add_library(PDG::core ALIAS pdg_core)
set_target_properties(pdg_core PROPERTIES
    OUTPUT_NAME pdg
    POSITION_INDEPENDENT_CODE ON)

target_compile_features(pdg_core PUBLIC cxx_std_20)
target_link_libraries(pdg_core PUBLIC Threads::Threads)
# B0150/D0212: LAZ decode reuses the lazperf already vendored and built by the
# fork, so no new third-party code enters the tree and AGENTS.md priority 5's
# LASzip prohibition is satisfied by construction.
target_link_libraries(pdg_core PRIVATE ${PDAL_LAZPERF_LIB_NAME})
# SYSTEM: lazperf's vendored headers trip the engine's -Werror -Wshadow
# -Wpedantic. Their warnings are not ours to fix and must not be relaxed
# for our own code.
target_include_directories(pdg_core SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/vendor)
target_include_directories(pdg_core
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/core
        ${NLOHMANN_INCLUDE_DIR}
        ${PDAL_VENDOR_EIGEN_DIR})
target_compile_definitions(pdg_core
    PUBLIC
        PDG_HAS_CUDA=$<BOOL:${PDG_ENABLE_CUDA}>
        PDG_QUALIFY_AUTOMATIC_APPROXIMATECOPLANAR=$<BOOL:${PDG_QUALIFY_AUTOMATIC_APPROXIMATECOPLANAR}>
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
    # Exact mode must not depend on whether nvcc finds a contraction opportunity
    # in a new translation unit or on an architecture's denormal policy.
    target_compile_options(pdg_core PRIVATE
        $<$<COMPILE_LANGUAGE:CUDA>:--fmad=false>
        $<$<COMPILE_LANGUAGE:CUDA>:--ftz=false>
        $<$<COMPILE_LANGUAGE:CUDA>:--prec-div=true>
        $<$<COMPILE_LANGUAGE:CUDA>:--prec-sqrt=true>)
    set_source_files_properties(index/SpatialIndexKernels.cu PROPERTIES
        COMPILE_OPTIONS
            "--expt-relaxed-constexpr;-Xcompiler=-Wno-unknown-pragmas")
    set_source_files_properties(stages/NeighborhoodKernels.cu PROPERTIES
        COMPILE_OPTIONS "--expt-relaxed-constexpr")
    set_target_properties(pdg_core PROPERTIES
        CUDA_STANDARD 20
        CUDA_STANDARD_REQUIRED ON
        CUDA_ARCHITECTURES "${PDG_CUDA_ARCHITECTURES}")
    target_link_libraries(pdg_core PUBLIC CUDA::cudart CUDA::nvtx3
        CUDA::cuda_driver ${CMAKE_DL_LIBS})
# B0155: NVRTC is resolved with dlopen at first fused-JIT compilation instead of
# being a DT_NEEDED dependency, keeping its 5.4 ms load off every invocation
# that never compiles a kernel.
endif()

add_library(pdg_dispatch STATIC
    cli/Dispatch.cpp)
target_compile_features(pdg_dispatch PUBLIC cxx_std_20)
target_include_directories(pdg_dispatch PRIVATE ${NLOHMANN_INCLUDE_DIR})

add_executable(pdg_engine
    cli/Calibrate.cpp
    cli/HybridPipeline.cpp
    cli/ResidentPipeline.cpp
    cli/main.cpp
    pdal/PdgApproximateCoplanarFilter.cpp
    pdal/PdgColorinterpFilter.cpp
    pdal/PdgCsfFilter.cpp
    pdal/PdgElmFilter.cpp
    pdal/PdgCovarianceFeaturesFilter.cpp
    pdal/PdgDividerFilter.cpp
    pdal/PdgEigenvaluesFilter.cpp
    pdal/PdgEstimateRankFilter.cpp
    pdal/PdgGroupByFilter.cpp
    pdal/PdgHagDelaunayFilter.cpp
    pdal/PdgHagNnFilter.cpp
    pdal/PdgInfoFilter.cpp
    pdal/PdgLabelDuplicatesFilter.cpp
    pdal/PdgLocateFilter.cpp
    pdal/PdgLofFilter.cpp
    pdal/PdgMergeFilter.cpp
    pdal/PdgMortonOrderFilter.cpp
    pdal/PdgNNDistanceFilter.cpp
    pdal/PdgNeighborhood.cpp
    pdal/PdgNeighborClassifierFilter.cpp
    pdal/PdgNormalFilter.cpp
    pdal/PdgOptimalNeighborhoodFilter.cpp
    pdal/PdgOrderFilter.cpp
    pdal/PdgOutlierFilter.cpp
    pdal/PdgPointProgramFilter.cpp
    pdal/PdgRadialDensityFilter.cpp
    pdal/PdgRadiusAssignFilter.cpp
    pdal/PdgResidentBoundaryFilter.cpp
    pdal/PdgResidentContext.cpp
    pdal/PdgResidentLasSourceReader.cpp
    pdal/PdgPmfFilter.cpp
    pdal/PdgReturnsFilter.cpp
    pdal/PdgRobustFilter.cpp
    pdal/PdgSmrfFilter.cpp
    pdal/PdgSkewnessBalancingFilter.cpp
    pdal/PdgStatsFilter.cpp
    pdal/PdgExpressionStatsFilter.cpp
    ${PROJECT_SOURCE_DIR}/filters/private/DimRange.cpp
    ${PROJECT_SOURCE_DIR}/filters/private/expr/AssignParser.cpp
    ${PROJECT_SOURCE_DIR}/filters/private/expr/AssignStatement.cpp
    ${PROJECT_SOURCE_DIR}/filters/private/expr/BaseParser.cpp
    ${PROJECT_SOURCE_DIR}/filters/private/expr/ConditionalExpression.cpp
    ${PROJECT_SOURCE_DIR}/filters/private/expr/ConditionalParser.cpp
    ${PROJECT_SOURCE_DIR}/filters/private/expr/Expression.cpp
    ${PROJECT_SOURCE_DIR}/filters/private/expr/IdentExpression.cpp
    ${PROJECT_SOURCE_DIR}/filters/private/expr/Lexer.cpp
    ${PROJECT_SOURCE_DIR}/filters/private/expr/MathExpression.cpp
    ${PROJECT_SOURCE_DIR}/filters/private/expr/MathParser.cpp)
target_sources(pdg_engine PRIVATE pdal/PdgSplitterFilter.cpp)
set_target_properties(pdg_engine PROPERTIES OUTPUT_NAME pdg-engine)
target_compile_features(pdg_engine PRIVATE cxx_std_20)
target_link_libraries(pdg_engine PRIVATE PDG::core PDAL::PDAL GDAL::GDAL)
target_include_directories(pdg_engine PRIVATE ${NLOHMANN_INCLUDE_DIR})
target_include_directories(pdg_engine PRIVATE
    ${PROJECT_SOURCE_DIR}
    ${PROJECT_BINARY_DIR}/include
    ${PDAL_VENDOR_EIGEN_DIR})

add_executable(pdg_cli cli/DispatchMain.cpp)
set_target_properties(pdg_cli PROPERTIES OUTPUT_NAME pdg)
target_compile_features(pdg_cli PRIVATE cxx_std_20)
target_link_libraries(pdg_cli PRIVATE pdg_dispatch)
add_dependencies(pdg_cli pdg_engine)

find_package(Python3 QUIET COMPONENTS Interpreter)
if (Python3_Interpreter_FOUND)
    add_custom_target(pdg_check_dimensions
        COMMAND ${Python3_EXECUTABLE}
            ${PROJECT_SOURCE_DIR}/scripts/pdg/generate_dimensions.py --check
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        COMMENT "Checking PDG dimension table against upstream PDAL")
endif()

install(TARGETS pdg_core pdg_cli pdg_engine
    EXPORT PDGTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY ${PROJECT_SOURCE_DIR}/include/pdg
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
