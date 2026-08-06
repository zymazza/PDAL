#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace pdg
{

inline constexpr std::string_view HybridPointProgramStage =
    "filters.pdg_pointprogram";

struct HybridPipelineRewrite
{
    std::string json;
    std::size_t pointProgramRegions = 0;
    std::size_t fusedStages = 0;
    bool linearPipeline = false;
    bool hasUnstableInputOrderRegion = false;
    bool standardModeRewriteIsExact = false;
};

// Replaces conservative, linear assign/ferry regions with one internal
// point-program stage. Every other stage and option remains in the upstream
// PDAL pipeline and is therefore executed by its original implementation.
// Invalid JSON is reported to the caller so the exact CLI can delegate it to
// the pinned oracle without changing diagnostics.
[[nodiscard]] HybridPipelineRewrite
rewriteHybridPipeline(std::string_view pipelineJson);

} // namespace pdg
