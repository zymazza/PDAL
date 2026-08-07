#include <pdg/Plan.hpp>
#include <pdg/RuntimePlacement.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

namespace
{
const pdg::PlacementCalibrationProfile& sm89Profile()
{
    const pdg::PlacementCalibrationProfile* profile =
        pdg::placementCalibrationFor({.name = "NVIDIA GeForce RTX 4090",
                                      .computeCapability = "8.9",
                                      .driverVersion = "610.43.03",
                                      .cudaToolkitVersion = "13.3"});
    EXPECT_NE(profile, nullptr);
    return *profile;
}

pdg::RuntimePlacementFacts factsFor(const pdg::Plan& plan,
                                    std::size_t pointCount)
{
    pdg::RuntimePlacementFacts facts;
    facts.inputPointCount = pointCount;
    facts.inputRecordBytes = 30U;
    facts.outputRecordBytes = 36U;
    facts.fallbackRecordBytes = 36U;
    facts.tilePointCapacity = 131072U;
    facts.stageScratchBytes.assign(plan.stages().size(), 0U);
    facts.stageAdditionalSynchronizations.assign(plan.stages().size(), 0U);
    facts.deviceMemoryBudgetBytes = 2U * 1024U * 1024U * 1024U;
    return facts;
}
} // unnamed namespace

TEST(RuntimePlacement, BuildsFusedPointProgramRequestFromExactFacts)
{
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(
        R"(["in.las",
             {"type":"filters.assign","value":"Tmp = Intensity * 2"},
             {"type":"filters.ferry","dimensions":"Tmp=>Classification"},
             "out.las"])",
        dimensions);
    pdg::RuntimePlacementFacts facts = factsFor(plan, 20'000'000U);
    facts.tilePointCapacity = 131'072U;

    const pdg::RuntimePlacementResult result =
        pdg::buildRuntimePlacement(plan, facts, sm89Profile());
    ASSERT_TRUE(result.available());
    ASSERT_EQ(result.regionCalibrations.size(), 1U);
    EXPECT_EQ(result.regionCalibrations[0].model, "fused-point-program");
    ASSERT_EQ(result.request.stageInputPointCounts.size(), plan.stages().size());
    EXPECT_EQ(result.request.stageInputPointCounts[0], 0U);
    EXPECT_EQ(result.request.stageOutputPointCounts[0], facts.inputPointCount);
    for (std::size_t index = 1U; index < plan.stages().size(); ++index)
    {
        EXPECT_EQ(result.request.stageInputPointCounts[index],
                  facts.inputPointCount);
        EXPECT_EQ(result.request.stageOutputPointCounts[index],
                  facts.inputPointCount);
        EXPECT_EQ(result.request.stagePointCapacities[index],
                  facts.tilePointCapacity);
    }
    EXPECT_TRUE(result.request.stageCosts[1].calibrated);
    EXPECT_TRUE(result.request.stageCosts[2].calibrated);
    EXPECT_DOUBLE_EQ(result.request.stageCosts[2].hostNanosecondsPerPoint,
                     0.0);
}

TEST(RuntimePlacement, UsesDescriptorDeclaredApproximateCoplanarModel)
{
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(
        R"(["in.las", {"type":"filters.approximatecoplanar","knn":8},
             "out.las"])",
        dimensions);
    const pdg::RuntimePlacementResult result = pdg::buildRuntimePlacement(
        plan, factsFor(plan, 262'144U), sm89Profile());
    ASSERT_TRUE(result.available());
    ASSERT_EQ(result.regionCalibrations.size(), 1U);
    EXPECT_EQ(result.regionCalibrations[0].model, "approximatecoplanar");
    EXPECT_EQ(result.request.stageCosts[1].minimumDevicePointCount, 131'072U);
}

TEST(RuntimePlacement, RejectsNonCardinalityPreservingFilterBeforeEvaluation)
{
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(
        R"(["in.las", {"type":"filters.expression","expression":"Z > 0"},
             "out.las"])",
        dimensions);
    const pdg::RuntimePlacementResult result =
        pdg::buildRuntimePlacement(plan, factsFor(plan, 1000U), sm89Profile());
    EXPECT_FALSE(result.available());
    EXPECT_EQ(result.unavailableReason,
              pdg::RuntimePlacementUnavailableReason::NonCardinalityPreservingStage);
}

TEST(RuntimePlacement, RejectsMissingAndMixedDescriptorModels)
{
    pdg::DimensionRegistry dimensions;
    const pdg::Plan missing = pdg::compilePipeline(
        R"(["in.las", {"type":"filters.colorinterp","dimension":"Z"},
             "out.las"])",
        dimensions);
    const pdg::RuntimePlacementResult missingResult =
        pdg::buildRuntimePlacement(missing, factsFor(missing, 1000U),
                                   sm89Profile());
    EXPECT_FALSE(missingResult.available());
    EXPECT_EQ(missingResult.unavailableReason,
              pdg::RuntimePlacementUnavailableReason::MissingCalibrationModel);

    pdg::DimensionRegistry mixedDimensions;
    const pdg::Plan base = pdg::compilePipeline(
        R"(["in.las", {"type":"filters.assign","value":"Tmp = Intensity"},
             {"type":"filters.ferry","dimensions":"Tmp=>Classification"},
             "out.las"])",
        mixedDimensions);
    std::vector<pdg::PlannedStage> stages = base.stages();
    stages[2].descriptor.placementModel = "approximatecoplanar";
    const pdg::Plan mixed(std::move(stages), base.summary());
    const pdg::RuntimePlacementResult mixedResult =
        pdg::buildRuntimePlacement(mixed, factsFor(mixed, 1000U),
                                   sm89Profile());
    EXPECT_FALSE(mixedResult.available());
    EXPECT_EQ(mixedResult.unavailableReason,
              pdg::RuntimePlacementUnavailableReason::MixedCalibrationModels);

    std::vector<pdg::PlannedStage> unknownStages = base.stages();
    unknownStages[1].descriptor.placementModel = "not-calibrated";
    unknownStages[2].descriptor.placementModel = "not-calibrated";
    const pdg::Plan unknown(std::move(unknownStages), base.summary());
    const pdg::RuntimePlacementResult unknownResult =
        pdg::buildRuntimePlacement(unknown, factsFor(unknown, 1000U),
                                   sm89Profile());
    EXPECT_FALSE(unknownResult.available());
    EXPECT_EQ(unknownResult.unavailableReason,
              pdg::RuntimePlacementUnavailableReason::UnknownCalibrationModel);
}

TEST(RuntimePlacement, RejectsCopiedProfileAndNonLinearTopology)
{
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(
        R"(["in.las", {"type":"filters.ferry",
             "dimensions":"Intensity=>PointSourceId"}, "out.las"])",
        dimensions);
    const pdg::PlacementCalibrationProfile copied = sm89Profile();
    const pdg::RuntimePlacementResult copiedResult =
        pdg::buildRuntimePlacement(plan, factsFor(plan, 1000U), copied);
    EXPECT_FALSE(copiedResult.available());
    EXPECT_EQ(copiedResult.unavailableReason,
              pdg::RuntimePlacementUnavailableReason::ProfileNotExact);

    pdg::DimensionRegistry branchDimensions;
    const pdg::Plan branched = pdg::compilePipeline(
        R"([
            {"type":"readers.las","filename":"in.las","tag":"source"},
            {"type":"filters.ferry","dimensions":"Intensity=>PointSourceId",
             "inputs":"source","tag":"left"},
            {"type":"filters.ferry","dimensions":"Intensity=>Classification",
             "inputs":"source","tag":"right"},
            {"type":"writers.las","filename":"out.las","inputs":"right"}
        ])",
        branchDimensions);
    const pdg::RuntimePlacementResult branchedResult =
        pdg::buildRuntimePlacement(branched, factsFor(branched, 1000U),
                                   sm89Profile());
    EXPECT_FALSE(branchedResult.available());
    EXPECT_EQ(branchedResult.unavailableReason,
              pdg::RuntimePlacementUnavailableReason::UnsupportedTopology);
}
