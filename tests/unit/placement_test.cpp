#include <pdg/Placement.hpp>
#include <pdg/Plan.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <vector>

namespace
{
pdg::PlacementRequest uniformRequest(const pdg::Plan& plan, std::size_t points)
{
    pdg::PlacementRequest request;
    request.stageInputPointCounts.assign(plan.stages().size(), points);
    request.stageOutputPointCounts.assign(plan.stages().size(), points);
    request.stagePointCapacities.assign(plan.stages().size(), points);
    request.stageScratchBytes.assign(plan.stages().size(), 0U);
    request.stageCosts.resize(plan.stages().size());
    return request;
}
} // unnamed namespace

TEST(PlacementModel, AccountsForBoundariesPackingIndexReuseAndMemory)
{
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(
        R"(["in.las",
          {"type":"filters.outlier","method":"radius","radius":2,
           "min_k":4},
          {"type":"filters.outlier","method":"radius","radius":1,
           "min_k":2},
          "out.las"])",
        dimensions);
    ASSERT_EQ(plan.summary().indexBuilds, 1U);

    constexpr std::size_t Points = 1000U;
    pdg::PlacementRequest request = uniformRequest(plan, Points);
    request.inputRecordBytes = 30U;
    request.outputRecordBytes = 36U;
    for (std::size_t stage : {1U, 2U})
    {
        request.stageCosts[stage] = {.hostNanosecondsPerPoint = 1000.0,
                                     .deviceNanosecondsPerPoint = 10.0,
                                     .calibrated = true};
    }
    const pdg::PlacementModelCoefficients coefficients{
        .cudaStartupNanoseconds = 1000.0,
        .hostToDeviceNanosecondsPerByte = 2.0,
        .deviceToHostNanosecondsPerByte = 3.0,
        .packingNanosecondsPerByte = 4.0,
        .indexBuildNanosecondsPerByte = 5.0,
        .synchronizationNanoseconds = 6.0};

    const pdg::PlacementEstimate estimate =
        pdg::evaluatePlacement(plan, request, coefficients);
    EXPECT_TRUE(estimate.calibrationComplete);
    EXPECT_TRUE(estimate.layoutComplete);
    EXPECT_TRUE(estimate.deviceMemoryFeasible);
    EXPECT_EQ(estimate.choice, pdg::PlacementChoice::Device);
    EXPECT_EQ(estimate.reason, pdg::PlacementReason::DeviceFaster);
    EXPECT_EQ(estimate.synchronizationCount, 2U);
    EXPECT_EQ(estimate.packingBytes, 66U * Points);
    EXPECT_EQ(estimate.indexBuildBytes, 28U * Points);
    EXPECT_EQ(estimate.hostToDeviceBytes + estimate.deviceToHostBytes,
              plan.summary().hostDeviceTransferBytesPerPoint * Points);
    EXPECT_DOUBLE_EQ(estimate.host.stageNanoseconds, 2'000'000.0);
    EXPECT_DOUBLE_EQ(estimate.device.stageNanoseconds, 20'000.0);
    EXPECT_DOUBLE_EQ(estimate.device.startupNanoseconds, 1000.0);
    EXPECT_DOUBLE_EQ(estimate.device.transferNanoseconds,
                     static_cast<double>(estimate.hostToDeviceBytes) * 2.0 +
                         static_cast<double>(estimate.deviceToHostBytes) * 3.0);
    EXPECT_DOUBLE_EQ(estimate.device.packingNanoseconds, 264'000.0);
    EXPECT_DOUBLE_EQ(estimate.device.indexBuildNanoseconds, 140'000.0);
    EXPECT_DOUBLE_EQ(estimate.device.synchronizationNanoseconds, 12.0);

    pdg::PlacementRequest constrained = request;
    ASSERT_GT(estimate.peakDeviceBytes, 0U);
    constrained.deviceMemoryBudgetBytes = estimate.peakDeviceBytes - 1U;
    const pdg::PlacementEstimate rejected =
        pdg::evaluatePlacement(plan, constrained, coefficients);
    EXPECT_FALSE(rejected.deviceMemoryFeasible);
    EXPECT_EQ(rejected.choice, pdg::PlacementChoice::Host);
    EXPECT_EQ(rejected.reason,
              pdg::PlacementReason::DeviceMemoryBudgetExceeded);
}

TEST(PlacementModel, UsesInputAndOutputCardinalityAtEachBoundary)
{
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(
        R"(["in.las",{"type":"filters.expression",
             "expression":"Classification <= 5"},"out.las"])",
        dimensions);
    pdg::PlacementRequest request = uniformRequest(plan, 1000U);
    request.stageInputPointCounts = {0U, 1000U, 250U};
    request.stageOutputPointCounts = {1000U, 250U, 250U};
    request.stagePointCapacities = {1000U, 1000U, 250U};
    request.inputRecordBytes = 30U;
    request.outputRecordBytes = 36U;
    request.stageCosts[1] = {.hostNanosecondsPerPoint = 10.0,
                             .deviceNanosecondsPerPoint = 1.0,
                             .calibrated = true};

    const pdg::PlacementEstimate estimate =
        pdg::evaluatePlacement(plan, request,
                               {.hostToDeviceNanosecondsPerByte = 1.0,
                                .deviceToHostNanosecondsPerByte = 1.0,
                                .packingNanosecondsPerByte = 1.0});
    const auto upload = std::find_if(
        plan.summary().residencyBoundaries.begin(),
        plan.summary().residencyBoundaries.end(), [](const auto& boundary)
        { return boundary.kind == pdg::ResidencyBoundaryKind::Upload; });
    const auto spill = std::find_if(
        plan.summary().residencyBoundaries.begin(),
        plan.summary().residencyBoundaries.end(), [](const auto& boundary)
        { return boundary.kind == pdg::ResidencyBoundaryKind::Spill; });
    ASSERT_NE(upload, plan.summary().residencyBoundaries.end());
    ASSERT_NE(spill, plan.summary().residencyBoundaries.end());
    EXPECT_EQ(estimate.hostToDeviceBytes, upload->bytesPerPoint * 1000U);
    EXPECT_EQ(estimate.deviceToHostBytes, spill->bytesPerPoint * 250U);
    EXPECT_EQ(estimate.packingBytes, 30U * 1000U + 36U * 250U);
    EXPECT_DOUBLE_EQ(estimate.host.stageNanoseconds, 10'000.0);
    EXPECT_DOUBLE_EQ(estimate.device.stageNanoseconds, 1000.0);
}

TEST(PlacementModel, AccountsForDescriptorDeclaredTopologyResults)
{
    pdg::DimensionRegistry orderingDimensions;
    const pdg::Plan ordering = pdg::compilePipeline(
        R"(["in.las",{"type":"filters.sort","dimension":"Z"},
             "out.las"])",
        orderingDimensions);
    pdg::PlacementRequest orderingRequest = uniformRequest(ordering, 1000U);
    orderingRequest.inputRecordBytes = 30U;
    orderingRequest.outputRecordBytes = 36U;
    orderingRequest.stageCosts[1].calibrated = true;
    const pdg::PlacementEstimate orderingEstimate =
        pdg::evaluatePlacement(ordering, orderingRequest, {});
    EXPECT_EQ(orderingEstimate.stageResultBytes,
              1000U * sizeof(std::uint64_t));
    EXPECT_GE(orderingEstimate.deviceToHostBytes,
              orderingEstimate.stageResultBytes);

    pdg::DimensionRegistry robustDimensions;
    const pdg::Plan robust = pdg::compilePipeline(
        R"(["in.las",{"type":"filters.iqr","dimension":"Z"},
             "out.las"])",
        robustDimensions);
    pdg::PlacementRequest robustRequest = uniformRequest(robust, 1000U);
    robustRequest.stageOutputPointCounts = {1000U, 250U, 250U};
    robustRequest.inputRecordBytes = 30U;
    robustRequest.outputRecordBytes = 36U;
    robustRequest.stageCosts[1].calibrated = true;
    const pdg::PlacementEstimate robustEstimate =
        pdg::evaluatePlacement(robust, robustRequest, {});
    EXPECT_EQ(robustEstimate.stageResultBytes, 1000U);

    pdg::DimensionRegistry statsDimensions;
    const pdg::Plan stats = pdg::compilePipeline(
        R"(["in.las",{"type":"filters.stats",
             "dimensions":["X","Y","Z"]},"out.las"])",
        statsDimensions);
    pdg::PlacementRequest statsRequest = uniformRequest(stats, 1000U);
    statsRequest.inputRecordBytes = 30U;
    statsRequest.outputRecordBytes = 36U;
    statsRequest.stageCosts[1].calibrated = true;
    const pdg::PlacementEstimate statsEstimate =
        pdg::evaluatePlacement(stats, statsRequest, {});
    EXPECT_EQ(statsEstimate.stageResultBytes,
              3U * sizeof(pdg::SummaryState));
}

TEST(PlacementModel, SmallColdWorkloadSelectsHostAndLargeSelectsDevice)
{
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(
        R"(["in.las",{"type":"filters.ferry",
             "dimensions":"Intensity=>PointSourceId"},"out.las"])",
        dimensions);
    const pdg::PlacementModelCoefficients coefficients{.cudaStartupNanoseconds =
                                                           10'000.0};

    pdg::PlacementRequest small = uniformRequest(plan, 100U);
    small.inputRecordBytes = 30U;
    small.outputRecordBytes = 36U;
    small.stageCosts[1] = {.hostNanosecondsPerPoint = 20.0,
                           .deviceNanosecondsPerPoint = 1.0,
                           .calibrated = true};
    const pdg::PlacementEstimate host =
        pdg::evaluatePlacement(plan, small, coefficients);
    EXPECT_EQ(host.choice, pdg::PlacementChoice::Host);
    EXPECT_EQ(host.reason, pdg::PlacementReason::HostFasterOrEqual);

    pdg::PlacementRequest large = uniformRequest(plan, 10'000U);
    large.inputRecordBytes = 30U;
    large.outputRecordBytes = 36U;
    large.stageCosts[1] = small.stageCosts[1];
    const pdg::PlacementEstimate device =
        pdg::evaluatePlacement(plan, large, coefficients);
    EXPECT_EQ(device.choice, pdg::PlacementChoice::Device);
    EXPECT_EQ(device.reason, pdg::PlacementReason::DeviceFaster);

    small.cudaContextWarm = true;
    const pdg::PlacementEstimate warm =
        pdg::evaluatePlacement(plan, small, coefficients);
    EXPECT_EQ(warm.choice, pdg::PlacementChoice::Device);
    EXPECT_DOUBLE_EQ(warm.device.startupNanoseconds, 0.0);

    small.cudaContextWarm = false;
    small.stageCosts[1].minimumDevicePointCount = 1000U;
    const pdg::PlacementEstimate outsideEnvelope =
        pdg::evaluatePlacement(plan, small, coefficients);
    EXPECT_FALSE(outsideEnvelope.calibrationEnvelopeSatisfied);
    EXPECT_EQ(outsideEnvelope.choice, pdg::PlacementChoice::Host);
    EXPECT_EQ(outsideEnvelope.reason,
              pdg::PlacementReason::OutsideCalibrationEnvelope);
}

TEST(PlacementModel, FailsClosedForMissingCalibrationLayoutAndBadInputs)
{
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(
        R"(["in.las",{"type":"filters.ferry",
             "dimensions":"Intensity=>PointSourceId"},"out.las"])",
        dimensions);
    pdg::PlacementRequest request = uniformRequest(plan, 100U);
    request.inputRecordBytes = 30U;
    request.outputRecordBytes = 36U;
    pdg::PlacementEstimate estimate = pdg::evaluatePlacement(plan, request, {});
    EXPECT_FALSE(estimate.calibrationComplete);
    EXPECT_EQ(estimate.reason, pdg::PlacementReason::UncalibratedStage);

    request.stageCosts[1].calibrated = true;
    request.inputRecordBytes = 0U;
    estimate = pdg::evaluatePlacement(plan, request, {});
    EXPECT_FALSE(estimate.layoutComplete);
    EXPECT_EQ(estimate.reason, pdg::PlacementReason::MissingRecordLayout);

    request.stageInputPointCounts.pop_back();
    EXPECT_THROW(static_cast<void>(pdg::evaluatePlacement(plan, request, {})),
                 std::invalid_argument);

    request = uniformRequest(plan, (std::numeric_limits<std::size_t>::max)());
    request.inputRecordBytes = 30U;
    request.outputRecordBytes = 36U;
    request.stageCosts[1].calibrated = true;
    EXPECT_THROW(static_cast<void>(pdg::evaluatePlacement(plan, request, {})),
                 std::overflow_error);
}
