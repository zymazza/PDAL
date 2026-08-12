// B0159: why cardinality-changing filters are unplaceable.
//
// `buildRuntimePlacement` refuses a plan containing a non-cardinality-preserving
// stage unless that stage qualifies as a declared predicate, and one clause of
// that test is `preferredResidency == MemoryKind::Device`. Plan-time residency
// comes from `predicateSupportsExactDevice(program)`, which calls
// `exactDeviceExpression(expression, /*allowCoordinateLoads=*/false)` — so any
// predicate reading X, Y, or Z is forced to Host and the whole pipeline is
// refused, reported as `non_cardinality_preserving_stage`.
//
// The conservatism has a real basis: a coordinate load is only exact on device
// when the column is binary64, or signed-32 with a zero scale offset, which is
// a property of the runtime batch rather than the plan. The two-argument
// overload checks exactly that. But the consequence is that `filters.crop`,
// which is inherently a coordinate predicate, can never be placed, and neither
// can `filters.range` on Z — two of the most-used filters in PDAL.
//
// These cases pin the current behaviour so that a change to it is deliberate
// and visible rather than silent.

#include <pdg/Plan.hpp>

#include <gtest/gtest.h>

#include <variant>

namespace
{

pdg::PlannedStage compiledFilter(const char* pipeline)
{
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(pipeline, dimensions);
    return plan.stages().at(1U);
}

void expectQualifiesExceptResidency(const pdg::PlannedStage& stage)
{
    EXPECT_TRUE(stage.native);
    EXPECT_TRUE(std::holds_alternative<pdg::PredicateProgram>(stage.payload));
    EXPECT_TRUE(stage.descriptor.fusion.pure);
    EXPECT_TRUE(stage.descriptor.fusion.deterministicSafe);
    EXPECT_TRUE(stage.descriptor.preservesOrder);
    EXPECT_FALSE(stage.descriptor.mutatesCoordinates);
    EXPECT_FALSE(stage.descriptor.fusion.hasWhere);
    EXPECT_EQ(stage.descriptor.fusion.whereMerge,
              pdg::WhereMergeMode::NotApplicable);
    EXPECT_FALSE(stage.descriptor.fusion.cardinalityPreserving);
}

} // unnamed namespace

TEST(PredicateResidency, CoordinatePredicatesArePlannedToHost)
{
    for (const char* pipeline : {
             R"JSON(["in.las", {"type":"filters.expression","expression":"Z > 0"}, "out.las"])JSON",
             R"JSON(["in.las", {"type":"filters.range","limits":"Z[0:200]"}, "out.las"])JSON",
             R"JSON(["in.las", {"type":"filters.crop","bounds":"([0,10],[0,10])"}, "out.las"])JSON"})
    {
        SCOPED_TRACE(pipeline);
        const pdg::PlannedStage stage = compiledFilter(pipeline);
        expectQualifiesExceptResidency(stage);
        // The single clause that disqualifies them from the declared-predicate
        // exemption, and therefore refuses the entire pipeline.
        EXPECT_EQ(stage.preferredResidency, pdg::MemoryKind::Host);
    }
}

TEST(PredicateResidency, NonCoordinatePredicatesArePlannedToDevice)
{
    for (const char* pipeline : {
             R"JSON(["in.las", {"type":"filters.expression","expression":"Intensity > 100"}, "out.las"])JSON",
             R"JSON(["in.las", {"type":"filters.range","limits":"Intensity[100:200]"}, "out.las"])JSON"})
    {
        SCOPED_TRACE(pipeline);
        const pdg::PlannedStage stage = compiledFilter(pipeline);
        expectQualifiesExceptResidency(stage);
        EXPECT_EQ(stage.preferredResidency, pdg::MemoryKind::Device);
    }
}
