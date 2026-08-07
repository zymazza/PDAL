#include <pdg/Hybrid.hpp>
#include <pdg/Placement.hpp>
#include <pdg/Plan.hpp>
#include <pdg/ResidentPipeline.hpp>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <string>

namespace
{
using Json = nlohmann::json;

pdg::Plan compile(std::string_view pipeline)
{
    pdg::DimensionRegistry dimensions;
    return pdg::compilePipeline(pipeline, dimensions);
}

pdg::PlanPlacementEstimate selectAll(const pdg::Plan& plan)
{
    pdg::PlanPlacementEstimate placement;
    placement.choice = pdg::PlacementChoice::Device;
    for (std::size_t region = 0; region < plan.summary().residentRegions;
         ++region)
    {
        pdg::PlacementRegionEstimate selected;
        selected.residentRegion = region;
        selected.selected = true;
        for (const pdg::PlannedStage& stage : plan.stages())
            if (stage.residentRegion == region)
                selected.stageIds.push_back(stage.id);
        placement.regions.push_back(std::move(selected));
    }
    placement.selectedRegionCount = placement.regions.size();
    return placement;
}
} // unnamed namespace

TEST(ResidentPipeline, MaterializesSelectedPointProgramRegion)
{
    constexpr std::string_view Pipeline = R"({"pipeline":[
      {"type":"readers.las","filename":"in.las"},
      {"type":"filters.assign","value":"Classification = 7"},
      {"type":"filters.ferry","dimensions":"Classification=>UserData"},
      {"type":"writers.las","filename":"out.las"}
    ]})";
    const pdg::Plan plan = compile(Pipeline);
    const pdg::ResidentPipelineRewrite rewritten =
        pdg::rewriteResidentPlacement(Pipeline, plan, selectAll(plan));
    ASSERT_TRUE(rewritten.executable) << rewritten.reason;
    EXPECT_EQ(rewritten.pointProgramRegions, 1U);
    EXPECT_EQ(rewritten.selectedStageIds, (std::vector<std::size_t>{1U, 2U}));
    const Json document = Json::parse(rewritten.json);
    ASSERT_EQ(document.at("pipeline").size(), 3U);
    const Json& replacement = document.at("pipeline").at(1U);
    EXPECT_EQ(replacement.at("type"), pdg::HybridPointProgramStage);
    EXPECT_TRUE(replacement.at("pdg_plan_cuda").get<bool>());
    EXPECT_EQ(replacement.at("pdg_execution_region"), 0U);
    EXPECT_EQ(Json::parse(replacement.at("program").get<std::string>()).size(),
              2U);
}

TEST(ResidentPipeline, PreservesHostBoundaryBetweenSelectedRegions)
{
    constexpr std::string_view Pipeline = R"({"pipeline":[
      {"type":"readers.las","filename":"in.las"},
      {"type":"filters.assign","value":"Classification = 7"},
      {"type":"filters.randomize","seed":17},
      {"type":"filters.assign","value":"UserData = 3"},
      {"type":"writers.las","filename":"out.las"}
    ]})";
    const pdg::Plan plan = compile(Pipeline);
    ASSERT_EQ(plan.summary().residentRegions, 2U);
    const pdg::ResidentPipelineRewrite rewritten =
        pdg::rewriteResidentPlacement(Pipeline, plan, selectAll(plan));
    ASSERT_TRUE(rewritten.executable) << rewritten.reason;
    EXPECT_EQ(rewritten.pointProgramRegions, 2U);
    const Json stages = Json::parse(rewritten.json).at("pipeline");
    ASSERT_EQ(stages.size(), 5U);
    EXPECT_EQ(stages.at(1U).at("type"), pdg::HybridPointProgramStage);
    EXPECT_EQ(stages.at(2U).at("type"), "filters.randomize");
    EXPECT_EQ(stages.at(3U).at("type"), pdg::HybridPointProgramStage);
    EXPECT_EQ(stages.at(1U).at("pdg_execution_region"), 0U);
    EXPECT_EQ(stages.at(3U).at("pdg_execution_region"), 1U);
}

TEST(ResidentPipeline, LeavesHostDecisionUntouched)
{
    constexpr std::string_view Pipeline = R"([
      {"type":"readers.las","filename":"in.las"},
      {"type":"filters.assign","value":"Classification = 7"},
      {"type":"writers.las","filename":"out.las"}
    ])";
    const pdg::Plan plan = compile(Pipeline);
    pdg::PlanPlacementEstimate placement;
    const pdg::ResidentPipelineRewrite rewritten =
        pdg::rewriteResidentPlacement(Pipeline, plan, placement);
    ASSERT_TRUE(rewritten.executable) << rewritten.reason;
    EXPECT_EQ(Json::parse(rewritten.json), Json::parse(Pipeline));
    EXPECT_TRUE(rewritten.selectedStageIds.empty());
}

TEST(ResidentPipeline, FailsClosedForUnsupportedSelectedRegion)
{
    constexpr std::string_view Pipeline = R"([
      {"type":"readers.las","filename":"in.las"},
      {"type":"filters.approximatecoplanar"},
      {"type":"writers.las","filename":"out.las"}
    ])";
    const pdg::Plan plan = compile(Pipeline);
    const pdg::ResidentPipelineRewrite rewritten =
        pdg::rewriteResidentPlacement(Pipeline, plan, selectAll(plan));
    EXPECT_FALSE(rewritten.executable);
    EXPECT_EQ(rewritten.reason,
              "selected resident region has no point-program executor");
}

TEST(ResidentPipeline, RejectsPartialOrInconsistentSelection)
{
    constexpr std::string_view Pipeline = R"([
      {"type":"readers.las","filename":"in.las"},
      {"type":"filters.assign","value":"Classification = 7"},
      {"type":"filters.ferry","dimensions":"Classification=>UserData"},
      {"type":"writers.las","filename":"out.las"}
    ])";
    const pdg::Plan plan = compile(Pipeline);
    pdg::PlanPlacementEstimate placement = selectAll(plan);
    placement.regions.front().stageIds.pop_back();
    pdg::ResidentPipelineRewrite rewritten =
        pdg::rewriteResidentPlacement(Pipeline, plan, placement);
    EXPECT_FALSE(rewritten.executable);
    EXPECT_EQ(rewritten.reason,
              "placement selected only part of a resident region");

    placement = selectAll(plan);
    placement.selectedRegionCount = 0U;
    rewritten = pdg::rewriteResidentPlacement(Pipeline, plan, placement);
    EXPECT_FALSE(rewritten.executable);
    EXPECT_EQ(rewritten.reason,
              "placement selected-region count is inconsistent");
}
