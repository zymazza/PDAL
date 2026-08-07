#pragma once

#include <pdg/Dimension.hpp>
#include <pdg/Memory.hpp>
#include <pdg/stages/Assign.hpp>
#include <pdg/stages/ColorMap.hpp>
#include <pdg/stages/Expression.hpp>
#include <pdg/stages/Ferry.hpp>
#include <pdg/stages/Grouping.hpp>
#include <pdg/stages/Locate.hpp>
#include <pdg/stages/Metadata.hpp>
#include <pdg/stages/Morton.hpp>
#include <pdg/stages/Neighborhood.hpp>
#include <pdg/stages/Ordering.hpp>
#include <pdg/stages/Ordinal.hpp>
#include <pdg/stages/Partition.hpp>
#include <pdg/stages/Robust.hpp>
#include <pdg/stages/Summary.hpp>
#include <pdg/stages/Transformation.hpp>

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace pdg
{

class PlanError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

enum class StageKind
{
    Pointwise,
    Knn,
    Grid,
    Global,
    Split,
    Cpu
};

enum class StageRole
{
    Reader,
    Filter,
    Writer
};

enum class IndexKind
{
    None,
    Radius,
    Knn
};

struct IndexRequest
{
    IndexKind kind = IndexKind::None;
    double radius = 0.0;
    std::uint32_t neighbors = 0;
};

struct StageDescriptor
{
    std::string type;
    StageKind kind = StageKind::Cpu;
    std::vector<DimensionId> reads;
    std::vector<DimensionId> writes;
    IndexRequest index;
    double maximumRadius = 0.0;
    bool mutatesCoordinates = false;
    bool preservesOrder = true;
};

struct FileStagePlan
{
    std::string filename;
};

struct FallbackStagePlan
{
    std::string optionsJson;
};

using StagePayload =
    std::variant<FileStagePlan, FerryProgram, AssignProgram, PredicateProgram,
                 OrdinalProgram, LocateProgram, TransformationProgram,
                 RobustProgram, OrderingProgram, MortonProgram, GroupByProgram,
                 ReturnsProgram, MergeProgram, DividerProgram, SplitterProgram,
                 ColorinterpProgram, StatsProgram, InfoProgram,
                 ExpressionStatsProgram, OutlierProgram, RadialDensityProgram,
                 NnDistanceProgram, NormalProgram, ApproximateCoplanarProgram,
                 EigenvaluesProgram, CovarianceFeaturesProgram,
                 FallbackStagePlan>;

struct PlannedStage
{
    std::size_t id = 0;
    std::string tag;
    std::vector<std::size_t> inputs;
    StageRole role = StageRole::Filter;
    StageDescriptor descriptor;
    StagePayload payload;
    MemoryKind preferredResidency = MemoryKind::Host;
    std::vector<DimensionId> liveBefore;
    std::vector<DimensionId> liveAfter;
    bool native = false;
};

struct PlanSummary
{
    std::vector<DimensionId> touchedDimensions;
    std::size_t bytesPerPoint = 0;
    std::size_t indexBytesPerPoint = 0;
    std::size_t hostDeviceTransfers = 0;
    std::size_t indexBuilds = 0;
    double maximumRadius = 0.0;
    bool allStagesNative = false;
    std::vector<std::string> fallbackReasons;
};

class Plan
{
public:
    Plan(std::vector<PlannedStage> stages, PlanSummary summary);

    [[nodiscard]] const std::vector<PlannedStage>& stages() const noexcept;
    [[nodiscard]] const PlanSummary& summary() const noexcept;
    [[nodiscard]] std::size_t
    estimatedDeviceBytes(std::size_t pointCapacity) const;

private:
    std::vector<PlannedStage> m_stages;
    PlanSummary m_summary;
};

struct PlannerOptions
{
    bool strict = false;
};

[[nodiscard]] Plan compilePipeline(std::string_view json,
                                   DimensionRegistry& dimensions,
                                   PlannerOptions options = {});

} // namespace pdg
