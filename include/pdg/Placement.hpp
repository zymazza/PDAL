#pragma once

#include <cstddef>
#include <limits>
#include <vector>

namespace pdg
{

class Plan;

enum class PlacementChoice
{
    Host,
    Device
};

enum class PlacementReason
{
    DeviceFaster,
    HostFasterOrEqual,
    DeviceMemoryBudgetExceeded,
    UncalibratedStage,
    OutsideCalibrationEnvelope,
    MissingRecordLayout,
    NoDeviceStages
};

// Infrastructure coefficients are supplied from an append-only calibration
// record. The model deliberately has no fitting or autotuning behavior.
struct PlacementModelCoefficients
{
    double cudaStartupNanoseconds = 0.0;
    double hostToDeviceNanosecondsPerByte = 0.0;
    double deviceToHostNanosecondsPerByte = 0.0;
    double packingNanosecondsPerByte = 0.0;
    double indexBuildNanosecondsPerByte = 0.0;
    double synchronizationNanoseconds = 0.0;
};

// Stage coefficients remain descriptor/catalog calibration data rather than
// planner case analysis. Fixed terms are per stage invocation; point terms
// are charged against the declared input cardinality.
struct StagePlacementCost
{
    double hostFixedNanoseconds = 0.0;
    double deviceFixedNanoseconds = 0.0;
    double hostNanosecondsPerPoint = 0.0;
    double deviceNanosecondsPerPoint = 0.0;
    std::size_t minimumDevicePointCount = 0;
    std::size_t maximumDevicePointCount =
        (std::numeric_limits<std::size_t>::max)();
    bool calibrated = false;
};

struct PlacementRequest
{
    // One entry per planned stage. Inputs are point visits; outputs drive
    // downstream transfer/cardinality. Capacity bounds device working sets
    // and may be smaller than total cardinality for a tiled stage.
    std::vector<std::size_t> stageInputPointCounts;
    std::vector<std::size_t> stageOutputPointCounts;
    std::vector<std::size_t> stagePointCapacities;
    std::vector<std::size_t> stageScratchBytes;
    std::vector<StagePlacementCost> stageCosts;
    std::size_t inputRecordBytes = 0;
    std::size_t outputRecordBytes = 0;
    std::size_t fallbackRecordBytes = 0;
    std::size_t deviceMemoryBudgetBytes =
        (std::numeric_limits<std::size_t>::max)();
    std::size_t additionalSynchronizations = 0;
    bool cudaContextWarm = false;
};

struct PlacementCostBreakdown
{
    double stageNanoseconds = 0.0;
    double startupNanoseconds = 0.0;
    double transferNanoseconds = 0.0;
    double packingNanoseconds = 0.0;
    double indexBuildNanoseconds = 0.0;
    double synchronizationNanoseconds = 0.0;
    double totalNanoseconds = 0.0;
};

struct PlacementEstimate
{
    PlacementChoice choice = PlacementChoice::Host;
    PlacementReason reason = PlacementReason::NoDeviceStages;
    PlacementCostBreakdown host;
    PlacementCostBreakdown device;
    std::size_t hostToDeviceBytes = 0;
    std::size_t deviceToHostBytes = 0;
    std::size_t packingBytes = 0;
    std::size_t indexBuildBytes = 0;
    std::size_t stageResultBytes = 0;
    std::size_t synchronizationCount = 0;
    std::size_t peakDeviceBytes = 0;
    bool calibrationComplete = false;
    bool calibrationEnvelopeSatisfied = false;
    bool layoutComplete = false;
    bool deviceMemoryFeasible = false;
};

[[nodiscard]] PlacementEstimate
evaluatePlacement(const Plan& plan, const PlacementRequest& request,
                  const PlacementModelCoefficients& coefficients);

} // namespace pdg
