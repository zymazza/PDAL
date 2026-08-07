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
