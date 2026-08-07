#pragma once

#include <pdg/Placement.hpp>

#include <cstddef>
#include <vector>

namespace pdg
{

class Plan;

// Reasons the runtime adapter refuses to build a placement request.  This is
// intentionally separate from PlacementReason: these failures mean the
// runtime facts cannot faithfully be represented by the calibrated linear
// model, so evaluation is not attempted.
enum class RuntimePlacementUnavailableReason
{
    None,
    ProfileNotExact,
    InvalidRuntimeFacts,
    UnsupportedTopology,
    NonCardinalityPreservingStage,
    MissingCalibrationModel,
    MixedCalibrationModels,
    OutsideCalibrationEnvelope,
    UnknownCalibrationModel,
    NoDeviceCandidate,
    EvaluationFailed
};

// These facts come from the runtime reader/layout and scheduler, never from
// heuristic inspection of pipeline JSON.  inputPointCount is the exact total
// cardinality.  tilePointCapacity is the bounded per-tile capacity used for
// every cardinality-preserving stage's VRAM estimate.
struct RuntimePlacementFacts
{
    std::size_t inputPointCount = 0;
    std::size_t inputRecordBytes = 0;
    std::size_t outputRecordBytes = 0;
    std::size_t fallbackRecordBytes = 0;
    std::size_t tilePointCapacity = 0;
    std::vector<std::size_t> stageScratchBytes;
    std::vector<std::size_t> stageAdditionalSynchronizations;
    std::vector<PlacementBoundaryExecutionFact> boundaryExecutionFacts;
    std::size_t executorLaneCount = 0;
    std::size_t additionalSynchronizations = 0;
    std::size_t deviceMemoryBudgetBytes = 0;
    bool cudaContextWarm = false;
};

struct RuntimePlacementResult
{
    RuntimePlacementUnavailableReason unavailableReason =
        RuntimePlacementUnavailableReason::NoDeviceCandidate;
    PlacementRequest request;
    std::vector<PlacementRegionCalibration> regionCalibrations;
    PlanPlacementEstimate estimate;

    [[nodiscard]] bool available() const noexcept
    {
        return unavailableReason == RuntimePlacementUnavailableReason::None;
    }
};

// Builds the first bounded runtime request shape: one ordered reader-to-writer
// chain with exact unchanged cardinality through every filter. profile must be
// the exact core profile returned by placementCalibrationFor(), not a caller
// copy or a partial hardware match. This adapter evaluates the calibrated
// model but does not certify that a caller's executor matches that calibration.
// All failures are typed and imply host execution; this function never launches
// CUDA work.
[[nodiscard]] RuntimePlacementResult
buildRuntimePlacement(const Plan& plan, const RuntimePlacementFacts& facts,
                      const PlacementCalibrationProfile& profile);

} // namespace pdg
