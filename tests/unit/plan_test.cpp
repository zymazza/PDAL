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

TEST(PipelinePlan, CompilesNativeOrderedAssignProgram)
{
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(
        R"([
            "input.las",
            {"type":"filters.assign", "tag":"calculate",
             "value":["Scratch = Intensity * 2",
                      "Classification = 7 WHERE Scratch >= 10"]},
            {"type":"writers.las", "filename":"output.las",
             "inputs":"calculate"}
        ])",
        dimensions);

    ASSERT_EQ(plan.stages().size(), 3U);
    const pdg::PlannedStage& stage = plan.stages()[1];
    EXPECT_TRUE(stage.native);
    EXPECT_EQ(stage.descriptor.kind, pdg::StageKind::Pointwise);
    EXPECT_EQ(stage.preferredResidency, pdg::MemoryKind::Device);
    EXPECT_FALSE(stage.descriptor.mutatesCoordinates);

    const auto& program = std::get<pdg::AssignProgram>(stage.payload);
    ASSERT_EQ(program.assignments.size(), 2U);
    const pdg::DimensionId scratch = dimensions.require("Scratch").id;
    EXPECT_TRUE(program.assignments[0].destinationCreated);
    EXPECT_EQ(program.assignments[0].destination, scratch);
    EXPECT_EQ(program.assignments[1].destination,
              pdg::DimensionId(pdg::StandardDimension::Classification));
    EXPECT_TRUE(contains(stage.descriptor.reads,
                         pdg::DimensionId(pdg::StandardDimension::Intensity)));
    EXPECT_TRUE(contains(stage.descriptor.reads, scratch));
    EXPECT_TRUE(contains(stage.descriptor.writes, scratch));
    EXPECT_TRUE(plan.summary().allStagesNative);
    EXPECT_TRUE(plan.summary().fallbackReasons.empty());

    pdg::DimensionRegistry coordinateDimensions;
    const pdg::Plan coordinatePlan = pdg::compilePipeline(
        R"(["input.las",
             {"type":"filters.assign", "value":"X = X + 0.01"},
             "output.las"])",
        coordinateDimensions);
    EXPECT_TRUE(coordinatePlan.summary().allStagesNative);
    EXPECT_EQ(coordinatePlan.stages()[1].preferredResidency,
              pdg::MemoryKind::Host);

    pdg::DimensionRegistry mathDimensions;
    const pdg::Plan mathPlan = pdg::compilePipeline(
        R"json(["input.las",
                 {"type":"filters.assign", "value":"Z = sqrt(X)"},
                 "output.las"])json",
        mathDimensions);
    EXPECT_TRUE(mathPlan.summary().allStagesNative);
    EXPECT_EQ(mathPlan.stages()[1].preferredResidency, pdg::MemoryKind::Host);
}

TEST(PipelinePlan, CompilesStableExpressionPredicate)
{
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(
        R"(["in.las", {"type":"filters.expression",
             "expression":"Intensity >= 10 && X < 20"}, "out.las"])",
        dimensions);

    ASSERT_EQ(plan.stages().size(), 3U);
    const pdg::PlannedStage& filter = plan.stages()[1];
    EXPECT_TRUE(filter.native);
    EXPECT_EQ(filter.descriptor.kind, pdg::StageKind::Split);
    EXPECT_TRUE(filter.descriptor.preservesOrder);
    const auto& predicate = std::get<pdg::PredicateProgram>(filter.payload);
    EXPECT_EQ(predicate.reads.size(), 2U);
    EXPECT_TRUE(predicate.expression.boolean);
}

TEST(PipelinePlan, CompilesRangeIntoTheStablePredicatePrimitive)
{
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(
        R"(["in.las", {"type":"filters.range",
             "limits":["X[0:10], X![20:30]", "Classification[1:4]"]},
             "out.las"])",
        dimensions);

    ASSERT_EQ(plan.stages().size(), 3U);
    const pdg::PlannedStage& filter = plan.stages()[1];
    EXPECT_TRUE(filter.native);
    EXPECT_EQ(filter.descriptor.kind, pdg::StageKind::Split);
    EXPECT_TRUE(filter.descriptor.preservesOrder);
    const auto& predicate = std::get<pdg::PredicateProgram>(filter.payload);
    EXPECT_EQ(predicate.reads.size(), 2U);
    EXPECT_TRUE(predicate.expression.boolean);
}

TEST(PipelinePlan, CompilesSingleBoundsCropIntoTheStablePredicatePrimitive)
{
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(
        R"json(["in.las", {"type":"filters.crop",
             "bounds":"([0,10],[20,30],[-5,5])", "outside":true},
             "out.las"])json",
        dimensions);

    ASSERT_EQ(plan.stages().size(), 3U);
    const pdg::PlannedStage& filter = plan.stages()[1];
    EXPECT_TRUE(filter.native);
    EXPECT_EQ(filter.descriptor.kind, pdg::StageKind::Split);
    EXPECT_TRUE(filter.descriptor.preservesOrder);
    const auto& predicate = std::get<pdg::PredicateProgram>(filter.payload);
    EXPECT_EQ(predicate.reads.size(), 3U);
    EXPECT_TRUE(predicate.expression.boolean);

    const std::vector<std::string> fallbackPipelines = {
        R"json(["in.las", {"type":"filters.crop",
             "bounds":["([0,1],[0,1])", "([2,3],[2,3])"]},
             "out.las"])json",
        R"json(["in.las", {"type":"filters.crop",
             "bounds":"([0,1],[0,1])", "a_srs":"EPSG:4326"},
             "out.las"])json",
        R"json(["in.las", {"type":"filters.crop",
             "bounds":"([0,1],[0,1])", "outside":"true"},
             "out.las"])json",
    };
    for (const std::string& pipeline : fallbackPipelines)
    {
        pdg::DimensionRegistry fallbackDimensions;
        const pdg::Plan fallback =
            pdg::compilePipeline(pipeline, fallbackDimensions);
        EXPECT_FALSE(fallback.summary().allStagesNative) << pipeline;
        EXPECT_TRUE(std::holds_alternative<pdg::FallbackStagePlan>(
            fallback.stages()[1].payload))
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
        R"(["in.las", {"type":"filters.assign", "value":4}])",
        R"(["in.las", {"type":"filters.assign", "value":"X ="}])",
        R"(["in.las", {"type":"filters.assign",
                          "value":"X = 1, Y = 2"}])",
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
