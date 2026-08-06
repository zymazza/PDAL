#include <pdg/Plan.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <string>
#include <variant>
#include <vector>

namespace
{
bool contains(const std::vector<pdg::DimensionId>& values,
              pdg::DimensionId value)
{
    return std::find(values.begin(), values.end(), value) != values.end();
}
} // unnamed namespace

TEST(PipelinePlan, CompilesNativeFerryDagAndResourceSummary)
{
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(
        R"({
            "pipeline": [
                {"type":"readers.las", "filename":"input.las",
                 "tag":"source"},
                {"type":"filters.ferry",
                 "dimensions":["Intensity=>PointSourceId", "=>Scratch"],
                 "inputs":"source", "tag":"copy"},
                {"type":"writers.las", "filename":"output.las",
                 "inputs":["copy"]}
            ]
        })",
        dimensions);

    const auto& stages = plan.stages();
    ASSERT_EQ(stages.size(), 3U);
    EXPECT_EQ(stages[0].role, pdg::StageRole::Reader);
    EXPECT_EQ(stages[1].role, pdg::StageRole::Filter);
    EXPECT_EQ(stages[2].role, pdg::StageRole::Writer);
    EXPECT_TRUE(stages[0].inputs.empty());
    EXPECT_EQ(stages[1].inputs, std::vector<std::size_t>({0}));
    EXPECT_EQ(stages[2].inputs, std::vector<std::size_t>({1}));
    EXPECT_EQ(stages[1].descriptor.kind, pdg::StageKind::Pointwise);
    EXPECT_EQ(stages[1].preferredResidency, pdg::MemoryKind::Device);

    const auto& ferry = std::get<pdg::FerryProgram>(stages[1].payload);
    ASSERT_EQ(ferry.copies.size(), 2U);
    EXPECT_TRUE(ferry.copies[0].hasSource);
    EXPECT_EQ(ferry.copies[0].source,
              pdg::DimensionId(pdg::StandardDimension::Intensity));
    EXPECT_EQ(ferry.copies[0].destination,
              pdg::DimensionId(pdg::StandardDimension::PointSourceId));
    EXPECT_FALSE(ferry.copies[0].destinationCreated);
    EXPECT_FALSE(ferry.copies[1].hasSource);
    EXPECT_TRUE(ferry.copies[1].destinationCreated);

    const auto& scratch = dimensions.require("Scratch");
    EXPECT_EQ(scratch.type, pdg::DimensionType::Double);
    EXPECT_EQ(ferry.copies[1].destination, scratch.id);

    const auto intensity = pdg::DimensionId(pdg::StandardDimension::Intensity);
    const auto pointSource =
        pdg::DimensionId(pdg::StandardDimension::PointSourceId);
    EXPECT_TRUE(contains(stages[1].liveBefore, intensity));
    EXPECT_TRUE(contains(stages[1].liveBefore, pointSource));
    EXPECT_FALSE(contains(stages[1].liveBefore, scratch.id));
    EXPECT_TRUE(contains(stages[1].liveAfter, scratch.id));

    const pdg::PlanSummary& summary = plan.summary();
    EXPECT_TRUE(summary.allStagesNative);
    EXPECT_TRUE(summary.fallbackReasons.empty());
    EXPECT_EQ(summary.touchedDimensions.size(), 3U);
    EXPECT_EQ(summary.bytesPerPoint, 12U);
    EXPECT_EQ(summary.hostDeviceTransfers, 2U);
    EXPECT_EQ(plan.estimatedDeviceBytes(100), 1200U);
    const std::size_t overflowingCapacity =
        std::numeric_limits<std::size_t>::max() / summary.bytesPerPoint + 1U;
    EXPECT_THROW(
        static_cast<void>(plan.estimatedDeviceBytes(overflowingCapacity)),
        std::overflow_error);
}

TEST(PipelinePlan, SupportsStringShorthandAndConservativeFallback)
{
    {
        pdg::DimensionRegistry dimensions;
        const pdg::Plan plan = pdg::compilePipeline(
            R"(["input.LAS",
                 {"type":"filters.ferry",
                  "dimensions":"Intensity=>PointSourceId"},
                 "output.las"])",
            dimensions);
        ASSERT_EQ(plan.stages().size(), 3U);
        EXPECT_EQ(plan.stages()[0].descriptor.type, "readers.las");
        EXPECT_EQ(plan.stages()[2].descriptor.type, "writers.las");
        EXPECT_TRUE(plan.summary().allStagesNative);
    }

    const std::vector<std::string> pipelines = {
        R"(["input.laz", "output.las"])",
        R"([{"type":"readers.las", "filename":"input.laz"},
             "output.las"])",
        R"([{"type":"readers.las", "filename":"input.las",
              "count":10}, "output.las"])",
        R"(["input.las",
             {"type":"filters.ferry", "dimensions":"X=>CopyX",
              "extra":"unsupported"},
             "output.las"])",
        R"(["input.las", {"type":"filters.range"}, "output.las"])",
    };
    for (const std::string& pipeline : pipelines)
    {
        pdg::DimensionRegistry dimensions;
        const pdg::Plan plan = pdg::compilePipeline(pipeline, dimensions);
        EXPECT_FALSE(plan.summary().allStagesNative) << pipeline;
        EXPECT_FALSE(plan.summary().fallbackReasons.empty()) << pipeline;

        pdg::DimensionRegistry strictDimensions;
        EXPECT_THROW(
            static_cast<void>(pdg::compilePipeline(pipeline, strictDimensions,
                                                   pdg::PlannerOptions{true})),
            pdg::PlanError)
            << pipeline;
    }
}

TEST(PipelinePlan, ResolvesExplicitInputsAndRejectsInvalidPipelines)
{
    pdg::DimensionRegistry dimensions;
    const pdg::Plan branched = pdg::compilePipeline(
        R"([
            {"type":"readers.las", "filename":"a.las", "tag":"A"},
            {"type":"readers.las", "filename":"b.las", "tag":"B"},
            {"type":"filters.ferry", "dimensions":"X=>CopyX",
             "inputs":["A", "B"], "tag":"Merge"},
            {"type":"writers.las", "filename":"out.las",
             "inputs":"Merge"}
        ])",
        dimensions);
    ASSERT_EQ(branched.stages().size(), 4U);
    EXPECT_EQ(branched.stages()[2].inputs, std::vector<std::size_t>({0, 1}));
    EXPECT_EQ(branched.stages()[3].inputs, std::vector<std::size_t>({2}));

    const std::vector<std::string> invalid = {
        "",
        "{}",
        "[]",
        "[12]",
        R"([{"type":"writers.las", "filename":"out.las"}])",
        R"([{"type":"readers.las", "filename":"in.las", "tag":"9bad"}])",
        R"([{"type":"readers.las", "filename":"a.las", "tag":"same"},
             {"type":"readers.las", "filename":"b.las", "tag":"same"}])",
        R"(["in.las", {"type":"filters.ferry",
                         "dimensions":"X=>CopyX", "inputs":"missing"}])",
        R"(["in.las", {"type":"filters.ferry", "dimensions":"X"}])",
        R"(["in.las", {"type":"filters.ferry", "dimensions":"X=>X"}])",
        R"(["in.las", {"type":"filters.ferry",
                         "dimensions":["X=>Copy", "Y=>Copy"]}])",
        R"(["in.las", {"type":"filters.ferry",
                         "dimensions":"Missing=>Copy"}])",
        R"(["in.las", {"type":"filters.ferry",
                         "dimensions":"X=>A=>B"}])",
        R"(["in.las", {"type":"filters.ferry", "dimensions":4}])",
    };

    for (const std::string& pipeline : invalid)
    {
        pdg::DimensionRegistry caseDimensions;
        EXPECT_THROW(
            static_cast<void>(pdg::compilePipeline(pipeline, caseDimensions)),
            pdg::PlanError)
            << pipeline;
    }
}
