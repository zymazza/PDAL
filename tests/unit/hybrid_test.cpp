#include <pdg/Hybrid.hpp>

#include <gtest/gtest.h>

#include <string>

namespace
{

std::size_t occurrences(const std::string& text, std::string_view needle)
{
    std::size_t count = 0;
    std::size_t position = 0;
    while ((position = text.find(needle, position)) != std::string::npos)
    {
        ++count;
        position += needle.size();
    }
    return count;
}

TEST(HybridPipeline, FusesLinearRegionsAroundHostStages)
{
    const pdg::HybridPipelineRewrite rewritten = pdg::rewriteHybridPipeline(
        R"({"pipeline":[
          {"type":"readers.las","filename":"in.las"},
          {"type":"filters.assign","value":"Classification = 2"},
          {"type":"filters.ferry","dimensions":"Classification=>UserData"},
          {"type":"filters.stats","dimensions":"Z"},
          {"type":"filters.assign","value":"PointSourceId = 7"},
          {"type":"writers.las","filename":"out.las"}]})");

    EXPECT_EQ(rewritten.pointProgramRegions, 2U);
    EXPECT_EQ(rewritten.fusedStages, 3U);
    EXPECT_TRUE(rewritten.linearPipeline);
    EXPECT_EQ(occurrences(rewritten.json, pdg::HybridPointProgramStage), 2U);
    EXPECT_EQ(occurrences(rewritten.json, "filters.stats"), 1U);
    EXPECT_EQ(occurrences(rewritten.json, "filters.assign"), 2U);
    EXPECT_EQ(occurrences(rewritten.json, "filters.ferry"), 1U);
}

TEST(HybridPipeline, LeavesTaggedAndOptionRichStagesWithUpstream)
{
    const pdg::HybridPipelineRewrite rewritten = pdg::rewriteHybridPipeline(
        R"(["in.las",
          {"type":"filters.assign","tag":"named","value":"Z = 1"},
          {"type":"filters.assign","value":"Z = 2","where":"X > 0"},
          {"type":"filters.ferry","dimensions":"Z=>Height"},
          "out.las"])");

    EXPECT_EQ(rewritten.pointProgramRegions, 1U);
    EXPECT_EQ(rewritten.fusedStages, 1U);
    EXPECT_FALSE(rewritten.linearPipeline);
    EXPECT_EQ(occurrences(rewritten.json, pdg::HybridPointProgramStage), 1U);
    EXPECT_EQ(occurrences(rewritten.json, "\"tag\":\"named\""), 1U);
    EXPECT_EQ(occurrences(rewritten.json, "\"where\":\"X > 0\""), 1U);
}

TEST(HybridPipeline, RejectsImplicitMultiReaderGraphsAsLinear)
{
    const pdg::HybridPipelineRewrite rewritten = pdg::rewriteHybridPipeline(
        R"([{"type":"readers.las","filename":"first.las"},
          {"type":"readers.las","filename":"second.las"},
          {"type":"filters.assign","value":"Classification = 9"},
          {"type":"writers.las","filename":"out.las"}])");

    EXPECT_EQ(rewritten.pointProgramRegions, 1U);
    EXPECT_FALSE(rewritten.linearPipeline);
}

TEST(HybridPipeline, KeepsOrderedPredicateInsideOneFusedRegion)
{
    const pdg::HybridPipelineRewrite rewritten = pdg::rewriteHybridPipeline(
        R"(["in.las",
          {"type":"filters.assign","value":"Scratch = Intensity * 2"},
          {"type":"filters.expression","expression":"Scratch >= 100"},
          {"type":"filters.assign","value":"Classification = 5"},
          "out.las"])");

    EXPECT_EQ(rewritten.pointProgramRegions, 1U);
    EXPECT_EQ(rewritten.fusedStages, 3U);
    EXPECT_EQ(occurrences(rewritten.json, pdg::HybridPointProgramStage), 1U);
    EXPECT_EQ(occurrences(rewritten.json, "filters.expression"), 1U);
}

TEST(HybridPipeline, FusesRangeWithAdjacentPointPrograms)
{
    const pdg::HybridPipelineRewrite rewritten = pdg::rewriteHybridPipeline(
        R"(["in.las",
          {"type":"filters.assign","value":"Scratch = Intensity * 2"},
          {"type":"filters.range","limits":"Scratch(100:300]"},
          {"type":"filters.ferry","dimensions":"Classification=>UserData"},
          "out.las"])");

    EXPECT_EQ(rewritten.pointProgramRegions, 1U);
    EXPECT_EQ(rewritten.fusedStages, 3U);
    EXPECT_EQ(occurrences(rewritten.json, pdg::HybridPointProgramStage), 1U);
    EXPECT_EQ(occurrences(rewritten.json, "filters.range"), 1U);
}

TEST(HybridPipeline, FusesOnlySingleBoundsCropEnvelope)
{
    const pdg::HybridPipelineRewrite rewritten = pdg::rewriteHybridPipeline(
        R"json(["in.las",
          {"type":"filters.assign","value":"Scratch = Intensity * 2"},
          {"type":"filters.crop","bounds":"([0,10],[20,30])",
           "outside":true},
          {"type":"filters.ferry","dimensions":"Classification=>UserData"},
          "out.las"])json");

    EXPECT_EQ(rewritten.pointProgramRegions, 1U);
    EXPECT_EQ(rewritten.fusedStages, 3U);
    EXPECT_EQ(occurrences(rewritten.json, pdg::HybridPointProgramStage), 1U);
    EXPECT_EQ(occurrences(rewritten.json, "filters.crop"), 1U);

    const pdg::HybridPipelineRewrite unsupported = pdg::rewriteHybridPipeline(
        R"json(["in.las",
              {"type":"filters.crop",
               "bounds":["([0,1],[0,1])","([2,3],[2,3])"]},
              {"type":"filters.crop","bounds":"([0,1],[0,1])",
               "a_srs":"EPSG:4326"},
              "out.las"])json");
    EXPECT_EQ(unsupported.pointProgramRegions, 0U);
    EXPECT_EQ(occurrences(unsupported.json, pdg::HybridPointProgramStage), 0U);
    EXPECT_EQ(occurrences(unsupported.json, "filters.crop"), 2U);
}

TEST(HybridPipeline, FlagsUnsortedParallelReaderOrder)
{
    const pdg::HybridPipelineRewrite unsafe = pdg::rewriteHybridPipeline(
        R"([{"type":"readers.copc","filename":"in.copc.laz"},
          {"type":"filters.expression","expression":"X < Y"},
          "out.las"])");
    EXPECT_TRUE(unsafe.hasUnstableInputOrderRegion);

    const pdg::HybridPipelineRewrite normalized = pdg::rewriteHybridPipeline(
        R"([{"type":"readers.copc","filename":"in.copc.laz"},
          {"type":"filters.sort","dimensions":"X"},
          {"type":"filters.expression","expression":"X < Y"},
          "out.las"])");
    EXPECT_FALSE(normalized.hasUnstableInputOrderRegion);
}

TEST(HybridPipeline, ProvesStreamToStandardModeOnlyForCoveredLinearIo)
{
    const pdg::HybridPipelineRewrite covered = pdg::rewriteHybridPipeline(
        R"([{"type":"readers.las","filename":"in.laz"},
          {"type":"filters.expression","expression":"X < Y"},
          {"type":"writers.las","filename":"out.las"}])");
    EXPECT_TRUE(covered.standardModeRewriteIsExact);

    const pdg::HybridPipelineRewrite shorthand = pdg::rewriteHybridPipeline(
        R"(["in.bpf",
          {"type":"filters.expression","expression":"X < Y"},
          "out.las"])");
    EXPECT_TRUE(shorthand.standardModeRewriteIsExact);

    const pdg::HybridPipelineRewrite unknown = pdg::rewriteHybridPipeline(
        R"([{"type":"readers.e57","filename":"in.e57"},
          {"type":"filters.expression","expression":"X < Y"},
          {"type":"writers.las","filename":"out.las"}])");
    EXPECT_FALSE(unknown.standardModeRewriteIsExact);
    EXPECT_TRUE(unknown.hasUnstableInputOrderRegion);

    const pdg::HybridPipelineRewrite compound = pdg::rewriteHybridPipeline(
        R"(["in.copc.laz",
          {"type":"filters.expression","expression":"X < Y"},
          "out.las"])");
    EXPECT_FALSE(compound.standardModeRewriteIsExact);
    EXPECT_TRUE(compound.hasUnstableInputOrderRegion);
}

TEST(HybridPipeline, RejectsNonPipelineRoots)
{
    EXPECT_THROW(static_cast<void>(pdg::rewriteHybridPipeline(R"({"x":1})")),
                 std::invalid_argument);
    EXPECT_THROW(static_cast<void>(pdg::rewriteHybridPipeline("{")),
                 std::invalid_argument);
}

} // unnamed namespace
