#include "HybridPipeline.hpp"

#include <pdg/Hybrid.hpp>

#include <pdal/Log.hpp>
#include <pdal/PDALUtils.hpp>
#include <pdal/PipelineManager.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>

namespace pdg::cli
{

std::optional<int> tryHybridPipeline(int argc, char** argv)
{
    if (argc != 3 || std::string_view(argv[1]) != "pipeline" ||
        std::getenv("PDG_DISABLE_HYBRID"))
        return std::nullopt;

    const std::filesystem::path path(argv[2]);
    std::error_code error;
    constexpr std::uintmax_t MaximumPipelineBytes = 16U * 1024U * 1024U;
    if (!std::filesystem::is_regular_file(path, error) || error ||
        std::filesystem::file_size(path, error) > MaximumPipelineBytes || error)
        return std::nullopt;

    std::ifstream input(path, std::ios::binary);
    if (!input)
        return std::nullopt;
    const std::string text((std::istreambuf_iterator<char>(input)),
                           std::istreambuf_iterator<char>());
    if (input.bad())
        return std::nullopt;

    HybridPipelineRewrite rewritten;
    try
    {
        rewritten = rewriteHybridPipeline(text);
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }
    if (!rewritten.pointProgramRegions || !rewritten.linearPipeline ||
        rewritten.hasUnstableInputOrderRegion)
        return std::nullopt;

    bool originalStreamable = false;
    try
    {
        // Validate the untouched pipeline without emitting warnings. If its
        // options, dimensions, or inputs are invalid, delegate so the pinned
        // CLI owns the exact diagnostic and failure boundary.
        pdal::PipelineManager original;
        original.setLog(pdal::Log::makeLog("PDAL", "devnull"));
        std::istringstream originalPipeline(text);
        original.readPipeline(originalPipeline);
        if (!original.hasReader())
            return std::nullopt;
        original.prepare();
        originalStreamable = original.pipelineStreamable();
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }

    // Replacing a Streamable filter with a batch GPU filter changes PDAL's
    // execution mode on builds without the bounded batch-stream extension.
    // Retain the coverage flag as a conservative envelope check.
    if (originalStreamable && !rewritten.standardModeRewriteIsExact)
        return std::nullopt;
    if (std::getenv("PDG_REQUIRE_STREAMING_HYBRID") && !originalStreamable)
        return std::nullopt;

    try
    {
        // Preparation is still side-effect free for point data and output.
        // Use it as the final envelope check so any PDG parser/layout gap
        // delegates before a reader, filter, or writer executes.
        pdal::PipelineManager prepared;
        prepared.setLog(pdal::Log::makeLog("PDAL", "devnull"));
        std::istringstream pipeline(rewritten.json);
        prepared.readPipeline(pipeline);
        if (!prepared.hasReader())
            return std::nullopt;
        prepared.prepare();
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }

    try
    {
        constexpr pdal::point_count_t StreamBatchPoints = 131072U;
        pdal::PipelineManager manager(StreamBatchPoints);
        manager.setLog(pdal::Log::makeLog("PDAL", "stderr"));
        std::istringstream pipeline(rewritten.json);
        manager.readPipeline(pipeline);
        if (!manager.hasReader())
            throw pdal::pdal_error("Pipeline does not start with a reader.");
        const pdal::PipelineManager::ExecResult result =
            manager.execute(pdal::ExecMode::PreferStream);
        if (result.m_mode == pdal::ExecMode::None)
            throw pdal::pdal_error(
                "Couldn't run pipeline in requested execution mode.");
        return 0;
    }
    catch (const std::exception& exception)
    {
        pdal::Utils::printError(exception.what());
        return 1;
    }
}

} // namespace pdg::cli
