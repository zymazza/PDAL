#include <pdg/RuntimePlacement.hpp>

#include <pdg/Plan.hpp>

#include <algorithm>
#include <cstddef>
#include <exception>
#include <string_view>
#include <vector>

namespace pdg
{
namespace
{
RuntimePlacementResult unavailable(RuntimePlacementUnavailableReason reason)
{
    RuntimePlacementResult result;
    result.unavailableReason = reason;
    return result;
}

bool isExactProfile(const PlacementCalibrationProfile& profile) noexcept
{
    return placementCalibrationFor(profile.device) == &profile;
}

bool isLinearSingleReaderSingleWriter(const Plan& plan) noexcept
{
    const std::vector<PlannedStage>& stages = plan.stages();
    if (stages.size() < 2U || stages.front().role != StageRole::Reader ||
        stages.back().role != StageRole::Writer)
        return false;
    for (std::size_t index = 0U; index < stages.size(); ++index)
    {
        const PlannedStage& stage = stages[index];
        if (index == 0U)
        {
            if (!stage.inputs.empty())
                return false;
            continue;
        }
        if (stage.inputs.size() != 1U || stage.inputs.front() != index - 1U)
            return false;
        if (index + 1U < stages.size() && stage.role != StageRole::Filter)
            return false;
    }
    return true;
}

bool validFacts(const Plan& plan, const RuntimePlacementFacts& facts) noexcept
{
    const std::size_t stageCount = plan.stages().size();
    return facts.inputRecordBytes != 0U && facts.outputRecordBytes != 0U &&
           facts.fallbackRecordBytes != 0U && facts.tilePointCapacity != 0U &&
           facts.deviceMemoryBudgetBytes != 0U &&
           facts.stageScratchBytes.size() == stageCount &&
           facts.stageAdditionalSynchronizations.size() == stageCount;
}

} // unnamed namespace

RuntimePlacementResult buildRuntimePlacement(
    const Plan& plan, const RuntimePlacementFacts& facts,
    const PlacementCalibrationProfile& profile)
{
    if (!isExactProfile(profile))
        return unavailable(RuntimePlacementUnavailableReason::ProfileNotExact);
    if (!validFacts(plan, facts))
        return unavailable(
            RuntimePlacementUnavailableReason::InvalidRuntimeFacts);
    if (!isLinearSingleReaderSingleWriter(plan))
        return unavailable(RuntimePlacementUnavailableReason::UnsupportedTopology);

    const std::vector<PlannedStage>& stages = plan.stages();
    for (std::size_t index = 1U; index + 1U < stages.size(); ++index)
        if (!stages[index].descriptor.fusion.cardinalityPreserving)
            return unavailable(
                RuntimePlacementUnavailableReason::NonCardinalityPreservingStage);

    std::vector<std::string_view> regionModels(
        plan.summary().residentRegions, std::string_view{});
    bool hasDeviceCandidate = false;
    for (const PlannedStage& stage : stages)
    {
        if (!stage.native || stage.preferredResidency != MemoryKind::Device)
            continue;
        hasDeviceCandidate = true;
        if (stage.residentRegion == NoResidentRegion ||
            stage.residentRegion >= regionModels.size() ||
            stage.descriptor.placementModel.empty())
            return unavailable(
                RuntimePlacementUnavailableReason::MissingCalibrationModel);
        std::string_view& model = regionModels[stage.residentRegion];
        if (!model.empty() && model != stage.descriptor.placementModel)
            return unavailable(
                RuntimePlacementUnavailableReason::MixedCalibrationModels);
        model = stage.descriptor.placementModel;
    }
    if (!hasDeviceCandidate)
        return unavailable(RuntimePlacementUnavailableReason::NoDeviceCandidate);

    RuntimePlacementResult result;
    result.unavailableReason = RuntimePlacementUnavailableReason::None;
    result.request.stageInputPointCounts.assign(stages.size(),
                                                facts.inputPointCount);
    result.request.stageOutputPointCounts.assign(stages.size(),
                                                 facts.inputPointCount);
    result.request.stageInputPointCounts.front() = 0U;
    const std::size_t capacity =
        (std::min)(facts.inputPointCount, facts.tilePointCapacity);
    result.request.stagePointCapacities.assign(stages.size(), capacity);
    result.request.stageScratchBytes = facts.stageScratchBytes;
    result.request.stageAdditionalSynchronizations =
        facts.stageAdditionalSynchronizations;
    result.request.inputRecordBytes = facts.inputRecordBytes;
    result.request.outputRecordBytes = facts.outputRecordBytes;
    result.request.fallbackRecordBytes = facts.fallbackRecordBytes;
    result.request.deviceMemoryBudgetBytes = facts.deviceMemoryBudgetBytes;
    result.request.additionalSynchronizations = facts.additionalSynchronizations;
    result.request.cudaContextWarm = facts.cudaContextWarm;

    for (std::size_t region = 0U; region < regionModels.size(); ++region)
    {
        if (regionModels[region].empty())
            return unavailable(
                RuntimePlacementUnavailableReason::MissingCalibrationModel);
        if (!placementStageCalibration(profile, regionModels[region]))
            return unavailable(
                RuntimePlacementUnavailableReason::UnknownCalibrationModel);
        result.regionCalibrations.push_back(
            {.residentRegion = region, .model = regionModels[region]});
    }
    if (!applyPlacementRegionCalibrations(plan, profile,
                                          result.regionCalibrations,
                                          result.request))
        return unavailable(RuntimePlacementUnavailableReason::UnknownCalibrationModel);

    try
    {
        result.estimate =
            evaluatePlanPlacement(plan, result.request, profile.coefficients);
    }
    catch (const std::exception&)
    {
        return unavailable(RuntimePlacementUnavailableReason::EvaluationFailed);
    }
    return result;
}

} // namespace pdg
