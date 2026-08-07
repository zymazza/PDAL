#include <pdg/Placement.hpp>

#include <pdg/Plan.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <vector>

namespace pdg
{
namespace
{
std::size_t checkedAdd(std::size_t left, std::size_t right, const char* message)
{
    if (left > (std::numeric_limits<std::size_t>::max)() - right)
        throw std::overflow_error(message);
    return left + right;
}

std::size_t checkedProduct(std::size_t left, std::size_t right,
                           const char* message)
{
    if (left && right > (std::numeric_limits<std::size_t>::max)() / left)
        throw std::overflow_error(message);
    return left * right;
}

void validateCoefficient(double value)
{
    if (!std::isfinite(value) || value < 0.0)
        throw std::invalid_argument(
            "placement coefficients must be finite and nonnegative");
}

double checkedCost(double units, double coefficient)
{
    const double result = units * coefficient;
    if (!std::isfinite(result))
        throw std::overflow_error("placement cost estimate overflows");
    return result;
}

void addCost(double& destination, double value)
{
    destination += value;
    if (!std::isfinite(destination))
        throw std::overflow_error("placement cost estimate overflows");
}

bool isDeviceStage(const PlannedStage& stage) noexcept
{
    return stage.native && stage.preferredResidency == MemoryKind::Device;
}
} // unnamed namespace

PlacementEstimate
evaluatePlacement(const Plan& plan, const PlacementRequest& request,
                  const PlacementModelCoefficients& coefficients)
{
    const std::size_t stageCount = plan.stages().size();
    if (request.stageInputPointCounts.size() != stageCount ||
        request.stageOutputPointCounts.size() != stageCount ||
        request.stageCosts.size() != stageCount ||
        (!request.stagePointCapacities.empty() &&
         request.stagePointCapacities.size() != stageCount) ||
        (!request.stageScratchBytes.empty() &&
         request.stageScratchBytes.size() != stageCount))
        throw std::invalid_argument(
            "placement request vectors must match the plan stage count");

    for (double value : {
             coefficients.cudaStartupNanoseconds,
             coefficients.hostToDeviceNanosecondsPerByte,
             coefficients.deviceToHostNanosecondsPerByte,
             coefficients.packingNanosecondsPerByte,
             coefficients.indexBuildNanosecondsPerByte,
             coefficients.synchronizationNanoseconds,
         })
        validateCoefficient(value);

    PlacementEstimate estimate;
    estimate.calibrationComplete = true;
    estimate.calibrationEnvelopeSatisfied = true;
    estimate.layoutComplete = true;
    std::vector<std::size_t> packingStagingBytes(stageCount, 0U);
    bool hasDeviceStage = false;

    for (std::size_t index = 0; index < stageCount; ++index)
    {
        const PlannedStage& stage = plan.stages()[index];
        const StagePlacementCost& cost = request.stageCosts[index];
        for (double value : {
                 cost.hostFixedNanoseconds,
                 cost.deviceFixedNanoseconds,
                 cost.hostNanosecondsPerPoint,
                 cost.deviceNanosecondsPerPoint,
             })
            validateCoefficient(value);
        if (!isDeviceStage(stage))
            continue;

        hasDeviceStage = true;
        estimate.calibrationComplete =
            estimate.calibrationComplete && cost.calibrated;
        estimate.calibrationEnvelopeSatisfied =
            estimate.calibrationEnvelopeSatisfied &&
            request.stageInputPointCounts[index] >=
                cost.minimumDevicePointCount &&
            request.stageInputPointCounts[index] <=
                cost.maximumDevicePointCount;
        addCost(estimate.host.stageNanoseconds,
                cost.hostFixedNanoseconds +
                    checkedCost(static_cast<double>(
                                    request.stageInputPointCounts[index]),
                                cost.hostNanosecondsPerPoint));
        addCost(estimate.device.stageNanoseconds,
                cost.deviceFixedNanoseconds +
                    checkedCost(static_cast<double>(
                                    request.stageInputPointCounts[index]),
                                cost.deviceNanosecondsPerPoint));

        const std::size_t indexBytes =
            checkedProduct(stage.deviceIndexBuildBytesPerPoint,
                           request.stageInputPointCounts[index],
                           "placement index-build byte estimate overflows");
        estimate.indexBuildBytes =
            checkedAdd(estimate.indexBuildBytes, indexBytes,
                       "placement index-build byte estimate overflows");
    }

    for (const ResidencyBoundary& boundary : plan.summary().residencyBoundaries)
    {
        const std::size_t points =
            request.stageOutputPointCounts.at(boundary.producer);
        std::size_t transferBytes =
            checkedProduct(boundary.bytesPerPoint, points,
                           "placement transfer byte estimate overflows");
        std::size_t recordBytes = 0U;
        std::size_t stagingStage = boundary.producer;
        if (boundary.requiresFullPointRecord)
        {
            recordBytes = request.fallbackRecordBytes;
            estimate.layoutComplete =
                estimate.layoutComplete && recordBytes != 0U;
            transferBytes = checkedAdd(
                transferBytes,
                checkedProduct(
                    recordBytes, points,
                    "placement fallback transfer estimate overflows"),
                "placement fallback transfer estimate overflows");
            if (boundary.kind == ResidencyBoundaryKind::Upload)
                stagingStage = boundary.consumer;
        }
        else if (boundary.kind == ResidencyBoundaryKind::Upload &&
                 plan.stages()[boundary.producer].role == StageRole::Reader)
        {
            recordBytes = request.inputRecordBytes;
            estimate.layoutComplete =
                estimate.layoutComplete && recordBytes != 0U;
            stagingStage = boundary.consumer;
        }
        else if (boundary.kind == ResidencyBoundaryKind::Spill &&
                 std::any_of(boundary.consumers.begin(),
                             boundary.consumers.end(),
                             [&](std::size_t consumer)
                             {
                                 return plan.stages()[consumer].role ==
                                        StageRole::Writer;
                             }))
        {
            recordBytes = request.outputRecordBytes;
            estimate.layoutComplete =
                estimate.layoutComplete && recordBytes != 0U;
        }

        if (boundary.kind == ResidencyBoundaryKind::Upload)
            estimate.hostToDeviceBytes =
                checkedAdd(estimate.hostToDeviceBytes, transferBytes,
                           "placement host-to-device byte estimate overflows");
        else
        {
            const PlannedStage& producer = plan.stages()[boundary.producer];
            const std::size_t pointResultBytes = checkedProduct(
                producer.descriptor.deviceToHostBytesPerInputPoint,
                request.stageInputPointCounts[boundary.producer],
                "placement stage-result byte estimate overflows");
            const std::size_t resultBytes = checkedAdd(
                pointResultBytes,
                producer.descriptor.deviceToHostFixedBytes,
                "placement stage-result byte estimate overflows");
            estimate.stageResultBytes = checkedAdd(
                estimate.stageResultBytes, resultBytes,
                "placement stage-result byte estimate overflows");
            transferBytes = checkedAdd(
                transferBytes, resultBytes,
                "placement device-to-host byte estimate overflows");
            estimate.deviceToHostBytes =
                checkedAdd(estimate.deviceToHostBytes, transferBytes,
                           "placement device-to-host byte estimate overflows");
        }

        if (recordBytes)
        {
            estimate.packingBytes = checkedAdd(
                estimate.packingBytes,
                checkedProduct(recordBytes, points,
                               "placement packing byte estimate overflows"),
                "placement packing byte estimate overflows");
            const std::size_t capacity =
                request.stagePointCapacities.empty()
                    ? (std::max)(request.stageInputPointCounts[stagingStage],
                                 request.stageOutputPointCounts[stagingStage])
                    : request.stagePointCapacities[stagingStage];
            packingStagingBytes[stagingStage] = checkedAdd(
                packingStagingBytes[stagingStage],
                checkedProduct(recordBytes, capacity,
                               "placement packing staging estimate overflows"),
                "placement packing staging estimate overflows");
        }
    }

    estimate.synchronizationCount = checkedAdd(
        plan.summary().hostDeviceTransfers, request.additionalSynchronizations,
        "placement synchronization count overflows");

    for (std::size_t index = 0; index < stageCount; ++index)
    {
        const PlannedStage& stage = plan.stages()[index];
        if (!isDeviceStage(stage))
            continue;
        const std::size_t capacity =
            request.stagePointCapacities.empty()
                ? (std::max)(request.stageInputPointCounts[index],
                             request.stageOutputPointCounts[index])
                : request.stagePointCapacities[index];
        const std::size_t residentBytesPerPoint = checkedAdd(
            stage.deviceColumnBytesPerPoint, stage.deviceIndexBytesPerPoint,
            "placement resident byte estimate overflows");
        std::size_t stageBytes =
            checkedProduct(residentBytesPerPoint, capacity,
                           "placement resident byte estimate overflows");
        stageBytes = checkedAdd(
            stageBytes,
            checkedProduct(
                stage.descriptor.deviceToHostBytesPerInputPoint, capacity,
                "placement stage-result memory estimate overflows"),
            "placement stage-result memory estimate overflows");
        stageBytes = checkedAdd(
            stageBytes, stage.descriptor.deviceToHostFixedBytes,
            "placement stage-result memory estimate overflows");
        if (!request.stageScratchBytes.empty())
            stageBytes =
                checkedAdd(stageBytes, request.stageScratchBytes[index],
                           "placement scratch byte estimate overflows");
        stageBytes = checkedAdd(stageBytes, packingStagingBytes[index],
                                "placement staging byte estimate overflows");
        estimate.peakDeviceBytes =
            (std::max)(estimate.peakDeviceBytes, stageBytes);
    }
    estimate.deviceMemoryFeasible =
        hasDeviceStage &&
        estimate.peakDeviceBytes <= request.deviceMemoryBudgetBytes;

    if (hasDeviceStage && !request.cudaContextWarm)
        estimate.device.startupNanoseconds =
            coefficients.cudaStartupNanoseconds;
    estimate.device.transferNanoseconds =
        checkedCost(static_cast<double>(estimate.hostToDeviceBytes),
                    coefficients.hostToDeviceNanosecondsPerByte) +
        checkedCost(static_cast<double>(estimate.deviceToHostBytes),
                    coefficients.deviceToHostNanosecondsPerByte);
    estimate.device.packingNanoseconds =
        checkedCost(static_cast<double>(estimate.packingBytes),
                    coefficients.packingNanosecondsPerByte);
    estimate.device.indexBuildNanoseconds =
        checkedCost(static_cast<double>(estimate.indexBuildBytes),
                    coefficients.indexBuildNanosecondsPerByte);
    estimate.device.synchronizationNanoseconds =
        checkedCost(static_cast<double>(estimate.synchronizationCount),
                    coefficients.synchronizationNanoseconds);

    estimate.host.totalNanoseconds = estimate.host.stageNanoseconds;
    for (double term : {
             estimate.device.stageNanoseconds,
             estimate.device.startupNanoseconds,
             estimate.device.transferNanoseconds,
             estimate.device.packingNanoseconds,
             estimate.device.indexBuildNanoseconds,
             estimate.device.synchronizationNanoseconds,
         })
        addCost(estimate.device.totalNanoseconds, term);

    if (!hasDeviceStage)
    {
        estimate.calibrationComplete = false;
        estimate.calibrationEnvelopeSatisfied = false;
        estimate.deviceMemoryFeasible = false;
        estimate.reason = PlacementReason::NoDeviceStages;
    }
    else if (!estimate.calibrationComplete)
        estimate.reason = PlacementReason::UncalibratedStage;
    else if (!estimate.calibrationEnvelopeSatisfied)
        estimate.reason = PlacementReason::OutsideCalibrationEnvelope;
    else if (!estimate.layoutComplete)
        estimate.reason = PlacementReason::MissingRecordLayout;
    else if (!estimate.deviceMemoryFeasible)
        estimate.reason = PlacementReason::DeviceMemoryBudgetExceeded;
    else if (estimate.device.totalNanoseconds < estimate.host.totalNanoseconds)
    {
        estimate.choice = PlacementChoice::Device;
        estimate.reason = PlacementReason::DeviceFaster;
    }
    else
        estimate.reason = PlacementReason::HostFasterOrEqual;
    return estimate;
}

} // namespace pdg
