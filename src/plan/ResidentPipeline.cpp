#include <pdg/ResidentPipeline.hpp>

#include <pdg/Hybrid.hpp>
#include <pdg/Placement.hpp>
#include <pdg/Plan.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <variant>
#include <vector>

namespace pdg
{
namespace
{
using Json = nlohmann::json;

bool pointProgramPayload(const StagePayload& payload) noexcept
{
    return std::holds_alternative<FerryProgram>(payload) ||
           std::holds_alternative<AssignProgram>(payload) ||
           std::holds_alternative<PredicateProgram>(payload);
}

Json* pipelineArray(Json& root)
{
    if (root.is_array())
        return &root;
    if (!root.is_object())
        return nullptr;
    const auto position = root.find("pipeline");
    return position != root.end() && position->is_array() ? &*position
                                                          : nullptr;
}

ResidentPipelineRewrite unavailable(std::string reason)
{
    ResidentPipelineRewrite result;
    result.reason = std::move(reason);
    return result;
}

Json boundaryMarker(std::size_t id, const ResidencyBoundary& boundary,
                    std::size_t residentRegion)
{
    if (id > (std::numeric_limits<std::uint64_t>::max)() ||
        residentRegion > (std::numeric_limits<std::uint64_t>::max)())
        throw std::overflow_error(
            "resident boundary identifier exceeds uint64");
    return {
        {"type", HybridResidentBoundaryStage},
        {"pdg_boundary_kind",
         boundary.kind == ResidencyBoundaryKind::Upload ? "upload" : "spill"},
        {"pdg_boundary_id", static_cast<std::uint64_t>(id)},
        {"pdg_execution_region", static_cast<std::uint64_t>(residentRegion)},
        {"pdg_requires_full_point_record", boundary.requiresFullPointRecord}};
}
} // unnamed namespace

ResidentPipelineRewrite
rewriteResidentPlacement(std::string_view pipelineJson, const Plan& plan,
                         const PlanPlacementEstimate& placement)
{
    Json root;
    try
    {
        root = Json::parse(pipelineJson, nullptr, true, true);
    }
    catch (const Json::parse_error& error)
    {
        return unavailable(std::string("invalid pipeline JSON: ") +
                           error.what());
    }
    Json* pipeline = pipelineArray(root);
    if (!pipeline)
        return unavailable(
            "pipeline root must be an array or contain a pipeline array");
    if (pipeline->size() != plan.stages().size())
        return unavailable("pipeline stage count differs from placement plan");

    std::vector<bool> selectedStage(plan.stages().size(), false);
    std::vector<bool> selectedRegion(plan.summary().residentRegions, false);
    std::vector<std::size_t> selectedRegionIds;
    std::size_t selectedRegionCount = 0;
    for (const PlacementRegionEstimate& region : placement.regions)
    {
        if (!region.selected)
            continue;
        ++selectedRegionCount;
        if (region.residentRegion >= plan.summary().residentRegions ||
            selectedRegion[region.residentRegion])
            return unavailable(
                "placement selected an unknown or duplicate resident region");
        selectedRegion[region.residentRegion] = true;
        selectedRegionIds.push_back(region.residentRegion);
        for (std::size_t stageId : region.stageIds)
        {
            if (stageId >= selectedStage.size() || selectedStage[stageId])
                return unavailable(
                    "placement selected an invalid or duplicate stage");
            const PlannedStage& stage = plan.stages()[stageId];
            if (!stage.native ||
                stage.preferredResidency != MemoryKind::Device ||
                stage.residentRegion != region.residentRegion)
                return unavailable(
                    "placement selected a stage outside its resident region");
            selectedStage[stageId] = true;
        }
        if (region.stageIds.empty())
            return unavailable("placement selected an empty resident region");
    }
    if (placement.selectedRegionCount != selectedRegionCount)
        return unavailable("placement selected-region count is inconsistent");
    for (const PlannedStage& stage : plan.stages())
        if (stage.residentRegion != NoResidentRegion &&
            stage.residentRegion < selectedRegion.size() &&
            selectedRegion[stage.residentRegion] && stage.native &&
            stage.preferredResidency == MemoryKind::Device &&
            !selectedStage[stage.id])
            return unavailable(
                "placement selected only part of a resident region");

    Json rewritten = Json::array();
    ResidentPipelineRewrite result;
    result.selectedRegions = std::move(selectedRegionIds);
    for (std::size_t index = 0; index < plan.stages().size();)
    {
        for (std::size_t boundaryId = 0;
             boundaryId < plan.summary().residencyBoundaries.size();
             ++boundaryId)
        {
            const ResidencyBoundary& boundary =
                plan.summary().residencyBoundaries[boundaryId];
            if (boundary.consumer != index)
                continue;
            const std::size_t deviceStage =
                boundary.kind == ResidencyBoundaryKind::Upload
                    ? boundary.consumer
                    : boundary.producer;
            if (deviceStage >= selectedStage.size() ||
                !selectedStage[deviceStage])
                continue;
            const PlannedStage& stage = plan.stages()[deviceStage];
            if (stage.residentRegion == NoResidentRegion)
                return unavailable(
                    "selected boundary has no resident execution region");
            if (boundary.consumers.size() != 1U ||
                boundary.consumers.front() != boundary.consumer)
                return unavailable(
                    "selected boundary has unsupported branching topology");
            rewritten.push_back(
                boundaryMarker(boundaryId, boundary, stage.residentRegion));
        }

        if (!selectedStage[index])
        {
            rewritten.push_back(pipeline->at(index));
            ++index;
            continue;
        }

        const std::size_t region = plan.stages()[index].residentRegion;
        const std::size_t begin = index;
        std::size_t declaredCardinalityChanges = 0U;
        Json program = Json::array();
        while (index < plan.stages().size() && selectedStage[index] &&
               plan.stages()[index].residentRegion == region)
        {
            const PlannedStage& stage = plan.stages()[index];
            if (!pointProgramPayload(stage.payload))
                return unavailable(
                    "selected resident region has no point-program executor");
            if (stage.descriptor.fusion.hasWhere ||
                stage.descriptor.fusion.whereMerge !=
                    WhereMergeMode::NotApplicable)
                return unavailable("selected resident stage declares "
                                   "conditional where semantics");
            if (!stage.descriptor.fusion.pure ||
                !stage.descriptor.fusion.deterministicSafe ||
                stage.descriptor.mutatesCoordinates)
                return unavailable(
                    "selected resident point program is outside the exact "
                    "cardinality-preserving context envelope");
            // A cardinality change is legal only when it is declared by the
            // descriptor contract, executes a pure order-preserving predicate
            // payload, and appears at most once in the region. Descriptors,
            // not stage names, own this decision.
            if (stage.descriptor.fusion.cardinalityPreserving ==
                std::holds_alternative<PredicateProgram>(stage.payload))
                return unavailable(
                    "selected resident point program is outside the exact "
                    "cardinality-preserving context envelope");
            if (!stage.descriptor.fusion.cardinalityPreserving)
            {
                if (!stage.descriptor.preservesOrder)
                    return unavailable(
                        "selected resident cardinality change does not "
                        "declare stable order");
                if (++declaredCardinalityChanges > 1U)
                    return unavailable(
                        "selected resident region declares more than one "
                        "cardinality change");
            }
            if (!pipeline->at(index).is_object())
                return unavailable(
                    "selected point-program stage is not an object");
            program.push_back(pipeline->at(index));
            result.selectedStageIds.push_back(index);
            ++index;
        }
        if (index < plan.stages().size() && selectedStage[index] &&
            plan.stages()[index].residentRegion != region)
            return unavailable("selected resident regions overlap");
        if (region > (std::numeric_limits<std::uint64_t>::max)())
            return unavailable("resident region identifier exceeds uint64");
        rewritten.push_back(
            {{"type", HybridPointProgramStage},
             {"program", program.dump()},
             {"pdg_plan_cuda", true},
             {"pdg_resident_context", true},
             {"pdg_execution_region", static_cast<std::uint64_t>(region)}});
        ++result.pointProgramRegions;

        // Maximal regions in the currently executable linear topology are
        // contiguous. A selected stage from this same region appearing later
        // would imply a graph shape this materializer cannot preserve.
        for (std::size_t remaining = index; remaining < plan.stages().size();
             ++remaining)
            if (selectedStage[remaining] &&
                plan.stages()[remaining].residentRegion == region)
                return unavailable(
                    "selected resident region is not contiguous");
        if (index == begin)
            throw std::logic_error("empty selected resident region");
    }

    *pipeline = std::move(rewritten);
    result.json = root.dump();
    result.executable = true;
    return result;
}

} // namespace pdg
