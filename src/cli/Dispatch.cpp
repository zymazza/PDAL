#include "Dispatch.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <exception>
#include <string_view>

namespace pdg::cli
{

namespace
{
using Json = nlohmann::json;

constexpr std::array<std::string_view, 31> CandidateStages{
    "filters.approximatecoplanar",
    "filters.assign",
    "filters.colorinterp",
    "filters.covariancefeatures",
    "filters.crop",
    "filters.decimation",
    "filters.divider",
    "filters.eigenvalues",
    "filters.expression",
    "filters.expressionstats",
    "filters.ferry",
    "filters.groupby",
    "filters.head",
    "filters.info",
    "filters.iqr",
    "filters.locate",
    "filters.mad",
    "filters.merge",
    "filters.mortonorder",
    "filters.nndistance",
    "filters.normal",
    "filters.outlier",
    "filters.radialdensity",
    "filters.randomize",
    "filters.range",
    "filters.returns",
    "filters.sort",
    "filters.splitter",
    "filters.stats",
    "filters.tail",
    "filters.transformation",
};

constexpr std::array<std::string_view, 68> EngineEnvironmentVariables{
    "PDG_CUDA_CHUNK_POINTS",
    "PDG_CUDA_SCHEDULER_LANES",
    "PDG_DEBUG_HYBRID",
    "PDG_DISABLE_CUDA_HYBRID",
    "PDG_DISABLE_CUDA_POINT_PROGRAM",
    "PDG_DISABLE_HYBRID",
    "PDG_DISABLE_NATIVE",
    "PDG_EXPERIMENTAL_CUDA_HYBRID",
    "PDG_EXPERIMENTAL_CUDA_POINT_PROGRAM",
    "PDG_EXPERIMENTAL_CUDA_TRANSLATE",
    "PDG_NATIVE_WORKERS",
    "PDG_REQUIRE_CUDA_HYBRID",
    "PDG_REQUIRE_FUSED_CUDA_POINT_PROGRAM",
    "PDG_REQUIRE_CUDA_POINT_PROGRAM",
    "PDG_REQUIRE_CUDA_TRANSLATE",
    "PDG_EXPERIMENTAL_DIRECT_EXTRA_DOUBLE_OUTPUT",
    "PDG_REQUIRE_DIRECT_EXTRA_DOUBLE_OUTPUT",
    "PDG_EXPERIMENTAL_DIRECT_SKEWNESS_COMPOSITION",
    "PDG_REQUIRE_DIRECT_SKEWNESS_COMPOSITION",
    "PDG_EXPERIMENTAL_DIRECT_SORT_COMPOSITION",
    "PDG_REQUIRE_DIRECT_SORT_COMPOSITION",
    "PDG_REQUIRE_HYBRID",
    "PDG_REQUIRE_NATIVE",
    "PDG_REQUIRE_STREAMING_HYBRID",
    "PDG_FORCE_MORTON_BVH",
    "PDG_FORCE_LEGACY_CUDA_ALLOCATOR",
    "PDG_FORCE_UNIFORM_GRID",
    "PDG_REQUIRE_NEIGHBORHOOD_COLUMN_REUSE",
    "PDG_REQUIRE_NEIGHBORHOOD_COPLANAR_COLUMN_REUSE",
    "PDG_REQUIRE_NEIGHBORHOOD_BRIDGE_REBUILD",
    "PDG_REQUIRE_NEIGHBORHOOD_EIGENSYSTEM_REUSE",
    "PDG_REQUIRE_NEIGHBORHOOD_REUSE",
    "PDG_REQUIRE_NONTERMINAL_NEIGHBORHOOD_COLUMN_REUSE",
    "PDG_REQUIRE_NEIGHBORHOOD_TIE_REPAIR",
    "PDG_REQUIRE_NND_DEVICE_REPAIR",
    "PDG_DISABLE_NND_DEVICE_REPAIR",
    "PDG_EXPERIMENTAL_NND_PARALLEL_REPAIR",
    "PDG_DISABLE_NND_PARALLEL_REPAIR",
    "PDG_REQUIRE_NND_PARALLEL_REPAIR",
    "PDG_REQUIRE_NND_DEVICE_ONLY_HANDOFF",
    "PDG_REQUIRE_NND_HOST_RESTORE",
    "PDG_REQUIRE_OUTLIER_DEVICE_REPAIR",
    "PDG_DISABLE_OUTLIER_DEVICE_REPAIR",
    "PDG_REQUIRE_OUTLIER_PARALLEL_REPAIR",
    "PDG_REQUIRE_RADIUS_OUTLIER_RADIALDENSITY_COMPOSITION",
    "PDG_DISABLE_OUTLIER_PARALLEL_REPAIR",
    "PDG_REQUIRE_KNN_GATHER_REUSE",
    "PDG_REQUIRE_AUTOMATIC_APPROXIMATECOPLANAR_CUDA",
    "PDG_REQUIRE_AUTOMATIC_EIGEN_FAMILY_RESIDENT",
    "PDG_REQUIRE_AUTOMATIC_RANK_OPTIMAL_RESIDENT",
    "PDG_REQUIRE_AUTOMATIC_OUTLIER_NNDISTANCE_RESIDENT",
    "PDG_REQUIRE_AUTOMATIC_RADIUS_OUTLIER_RADIALDENSITY_RESIDENT",
    "PDG_REQUIRE_AUTOMATIC_RADIUSASSIGN_RESIDENT",
    "PDG_REQUIRE_AUTOMATIC_APPROXIMATECOPLANAR_RESIDENT",
    "PDG_REQUIRE_AUTOMATIC_RESIDENT_LAS_OUTPUT",
    "PDG_REQUIRE_APPROXIMATECOPLANAR_HOST_FALLBACK",
    "PDG_TEST_APPROXIMATECOPLANAR_RECOVERABLE_CUDA_FAILURE",
    "PDG_TEST_AUTOMATIC_OUTLIER_PROOF_FAILURE",
    "PDG_TEST_AUTOMATIC_RADIUS_COMPOSITION_PROOF_FAILURE",
    "PDG_TEST_AUTOMATIC_RADIUSASSIGN_PROOF_FAILURE",
    "PDG_TEST_AUTOMATIC_COPLANAR_PROOF_FAILURE",
    "PDG_TEST_AUTOMATIC_RESIDENT_PREFLIGHT_FAILURE",
    "PDG_TEST_DIRECT_SKEWNESS_PROOF_FAILURE",
    "PDG_TEST_DIRECT_SKEWNESS_PREFLIGHT_FAILURE",
    "PDG_TEST_DIRECT_SORT_PROOF_FAILURE",
    "PDG_TEST_DIRECT_SORT_PREFLIGHT_FAILURE",
    "PDG_REQUIRE_SPATIAL_TILING",
    "PDG_SPATIAL_TILE_EDGE",
};

bool isCandidateStage(std::string_view type) noexcept
{
    return std::find(CandidateStages.begin(), CandidateStages.end(), type) !=
           CandidateStages.end();
}

bool hasLasExtension(std::string_view filename) noexcept
{
    if (filename.size() < 4U)
        return false;
    const std::string_view extension = filename.substr(filename.size() - 4U);
    return (extension[0] == '.' &&
            (extension[1] == 'l' || extension[1] == 'L') &&
            (extension[2] == 'a' || extension[2] == 'A') &&
            (extension[3] == 's' || extension[3] == 'S'));
}

// B0197/D0219: a bare LAS reader-to-writer pipeline, with no filter between
// them.
//
// No `pipeline` route can accelerate this shape. The automatic resident
// attempt declines at plan compilation in 0.17 ms (B0196), `tryNativePipeline`
// requires at least three stages, and the engine ends at `runOracle`, which
// `execv`s pinned PDAL. Sending it to the engine therefore loads the 11 MB
// engine image and its 76 shared libraries -- `libcudart` and `libcuda`
// included, which PDAL does not link -- purely to hand the work straight back,
// costing a measured ~15-17 ms.
//
// Deliberately narrow: exactly two stages, both LAS file stages. Anything with
// a filter keeps its engine route, because a filter is what every accelerated
// shape has.
bool isBareLasTranslate(const Json& pipeline) noexcept
{
    if (pipeline.size() != 2U)
        return false;
    const auto isLasFileStage = [](const Json& stage, bool reader) noexcept
    {
        if (stage.is_string())
            return hasLasExtension(stage.get_ref<const std::string&>());
        if (!stage.is_object())
            return false;
        const auto type = stage.find("type");
        if (type == stage.end() || !type->is_string())
            return false;
        return type->get_ref<const std::string&>() ==
               (reader ? "readers.las" : "writers.las");
    };
    return isLasFileStage(pipeline.at(0U), true) &&
           isLasFileStage(pipeline.at(1U), false);
}

bool hasPotentialNativeLasIo(const Json& pipeline) noexcept
{
    bool reader = false;
    bool writer = false;
    for (std::size_t index = 0; index < pipeline.size(); ++index)
    {
        const Json& stage = pipeline.at(index);
        if (stage.is_string())
        {
            const std::string& filename = stage.get_ref<const std::string&>();
            if (hasLasExtension(filename))
            {
                reader = reader || index == 0U;
                writer = writer || index + 1U == pipeline.size();
            }
            continue;
        }
        if (!stage.is_object())
            continue;
        const auto type = stage.find("type");
        if (type == stage.end() || !type->is_string())
            continue;
        const std::string& name = type->get_ref<const std::string&>();
        reader = reader || name == "readers.las";
        writer = writer || name == "writers.las";
    }
    return reader && writer;
}

} // unnamed namespace

DispatchRoute
classifyPipelineForDispatch(std::string_view pipelineJson) noexcept
{
    try
    {
        const Json root = Json::parse(pipelineJson, nullptr, true, true);
        const Json* pipeline = nullptr;
        if (root.is_array())
            pipeline = &root;
        else if (root.is_object())
        {
            const auto position = root.find("pipeline");
            if (position != root.end() && position->is_array())
                pipeline = &*position;
        }
        if (!pipeline)
            return DispatchRoute::Engine;

        if (isBareLasTranslate(*pipeline))
            return DispatchRoute::Oracle;
        if (hasPotentialNativeLasIo(*pipeline))
            return DispatchRoute::Engine;

        for (const Json& stage : *pipeline)
        {
            if (!stage.is_object())
                continue;
            const auto type = stage.find("type");
            if (type == stage.end() || !type->is_string())
                return DispatchRoute::Engine;
            if (isCandidateStage(type->get_ref<const std::string&>()))
                return DispatchRoute::Engine;
        }
        return DispatchRoute::Oracle;
    }
    catch (const std::exception&)
    {
        return DispatchRoute::Engine;
    }
}

bool dispatchEnvironmentRequiresEngine(
    std::span<const std::string_view> presentVariables) noexcept
{
    const auto present = [&](std::string_view name)
    {
        return std::find(presentVariables.begin(), presentVariables.end(),
                         name) != presentVariables.end();
    };
    return std::any_of(EngineEnvironmentVariables.begin(),
                       EngineEnvironmentVariables.end(), present);
}

std::span<const std::string_view> dispatchEngineEnvironmentVariables() noexcept
{
    return EngineEnvironmentVariables;
}

} // namespace pdg::cli
