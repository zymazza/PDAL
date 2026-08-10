#include <pdg/Cuda.hpp>
#include <pdg/Hybrid.hpp>
#include <pdg/Plan.hpp>

#include "src/pdal/PdgResidentContext.hpp"

#include <io/BufferReader.hpp>
#include <pdal/Dimension.hpp>
#include <pdal/Options.hpp>
#include <pdal/PointTable.hpp>
#include <pdal/PointView.hpp>
#include <pdal/StageFactory.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
class ScopedEnvironment
{
public:
    ScopedEnvironment(const char* name, const char* value) : m_name(name)
    {
        if (const char* prior = std::getenv(name))
            m_prior = prior;
        if (value)
            ::setenv(name, value, 1);
        else
            ::unsetenv(name);
    }

    ~ScopedEnvironment()
    {
        if (m_prior)
            ::setenv(m_name.c_str(), m_prior->c_str(), 1);
        else
            ::unsetenv(m_name.c_str());
    }

private:
    std::string m_name;
    std::optional<std::string> m_prior;
};

using Point = std::array<double, 3>;

bool cudaDeviceAvailable()
{
    try
    {
        return !pdg::cudaDevices().empty();
    }
    catch (const pdg::CudaError&)
    {
        return false;
    }
}

std::size_t boundaryId(const pdg::Plan& plan,
                       pdg::ResidencyBoundaryKind kind)
{
    const auto position =
        std::find_if(plan.summary().residencyBoundaries.begin(),
                     plan.summary().residencyBoundaries.end(),
                     [&](const pdg::ResidencyBoundary& boundary)
                     { return boundary.kind == kind; });
    if (position == plan.summary().residencyBoundaries.end())
        throw std::runtime_error("nndistance test boundary is unavailable");
    return static_cast<std::size_t>(
        std::distance(plan.summary().residencyBoundaries.begin(), position));
}

std::vector<double> runNnDistanceOracle(const std::vector<Point>& points,
                                        std::size_t k)
{
    using pdal::Dimension::Id;
    pdal::PointTable table;
    table.layout()->registerDims({Id::X, Id::Y, Id::Z, Id::NNDistance});
    pdal::PointViewPtr view(new pdal::PointView(table));
    for (pdal::PointId point = 0U; point < points.size(); ++point)
    {
        const Point& value = points.at(static_cast<std::size_t>(point));
        view->setField(Id::X, point, value[0]);
        view->setField(Id::Y, point, value[1]);
        view->setField(Id::Z, point, value[2]);
    }
    pdal::BufferReader reader;
    reader.addView(view);
    pdal::StageFactory factory;
    pdal::Stage* filter = factory.createStage("filters.nndistance");
    if (!filter)
        throw std::runtime_error("nndistance oracle stage is unavailable");
    pdal::Options options;
    options.add("k", k);
    filter->setOptions(options);
    filter->setInput(reader);
    filter->prepare(table);
    static_cast<void>(filter->execute(table));

    std::vector<double> result;
    result.reserve(points.size());
    for (pdal::PointId point = 0U; point < points.size(); ++point)
        result.push_back(view->getFieldAs<double>(Id::NNDistance, point));
    return result;
}

struct ResidentNnDistanceOutcome
{
    std::vector<double> values;
    pdal::pdg_detail::ResidentPhaseSeconds phases;
    pdal::pdg_detail::ResidentManagerPhaseSeconds manager;
};

ResidentNnDistanceOutcome
runResidentNnDistance(const std::vector<Point>& points, bool enableStats)
{
    constexpr std::size_t K = 3U;
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(
        R"(["in.las",{"type":"filters.nndistance","k":3},"out.las"])",
        dimensions);
    const std::size_t region = plan.stages().at(1U).residentRegion;
    if (region == pdg::NoResidentRegion)
        throw std::runtime_error("nndistance resident region is unavailable");
    const std::size_t upload =
        boundaryId(plan, pdg::ResidencyBoundaryKind::Upload);
    const std::size_t spill =
        boundaryId(plan, pdg::ResidencyBoundaryKind::Spill);

    using pdal::Dimension::Id;
    pdal::PointTable table;
    table.layout()->registerDims({Id::X, Id::Y, Id::Z, Id::NNDistance});
    pdal::PointViewPtr view(new pdal::PointView(table));
    for (pdal::PointId point = 0U; point < points.size(); ++point)
    {
        const Point& value = points.at(static_cast<std::size_t>(point));
        view->setField(Id::X, point, value[0]);
        view->setField(Id::Y, point, value[1]);
        view->setField(Id::Z, point, value[2]);
    }

    pdal::pdg_detail::ResidentExecutionScope scope(
        plan, dimensions, 64U * 1024U * 1024U, 64U);
    const std::array selectedRegions{region};
    scope.preflight(*table.layout(), view->size(), selectedRegions);
    pdal::pdg_detail::ResidentExecutionContext& context = scope.context();
    const auto managerStarted = std::chrono::steady_clock::now();
    EXPECT_EQ(context.managerDetailAccumulator(), nullptr);
    if (enableStats)
    {
        context.beginManagerPhaseTiming(managerStarted, managerStarted);
        EXPECT_NE(context.managerDetailAccumulator(), nullptr);
    }
    context.enterBoundary(
        *view, upload, pdal::pdg_detail::ResidentBoundaryDirection::Upload,
        region,
        plan.summary().residencyBoundaries.at(upload).requiresFullPointRecord);

    pdal::BufferReader reader;
    reader.addView(view);
    pdal::StageFactory factory;
    pdal::Stage* filter =
        factory.createStage(std::string(pdg::HybridNnDistanceStage));
    if (!filter)
        throw std::runtime_error("resident nndistance stage is unavailable");
    pdal::Options options;
    options.add("k", K);
    options.add("pdg_region_id", static_cast<std::uint64_t>(region + 1U));
    options.add("pdg_region_neighbors", static_cast<std::uint32_t>(K + 1U));
    options.add("pdg_region_last", true);
    options.add("pdg_resident_context", true);
    options.add("pdg_execution_region", static_cast<std::uint64_t>(region));
    filter->setOptions(options);
    filter->setInput(reader);
    filter->prepare(table);
    static_cast<void>(filter->execute(table));
    context.enterBoundary(
        *view, spill, pdal::pdg_detail::ResidentBoundaryDirection::Spill,
        region,
        plan.summary().residencyBoundaries.at(spill).requiresFullPointRecord);

    ResidentNnDistanceOutcome outcome;
    outcome.phases = context.phaseSeconds();
    if (enableStats)
        outcome.manager =
            context.finishManagerPhaseTiming(std::chrono::steady_clock::now());
    outcome.values.reserve(points.size());
    for (pdal::PointId point = 0U; point < points.size(); ++point)
        outcome.values.push_back(
            view->getFieldAs<double>(Id::NNDistance, point));
    return outcome;
}
} // unnamed namespace

TEST(PdgNnDistanceFilter, ForcedIncompleteRowsRepairExactlyAndOnlyWithStats)
{
    if (!cudaDeviceAvailable())
        GTEST_SKIP() << "no CUDA device is available";

    // The distant point cannot prove three neighbors in a one-shell grid
    // search. The exact path must repair it with upstream's KD3 ordering.
    const std::vector<Point> points{{0.0, 0.0, 30.0},
                                    {5001.0, 0.0, 10.0},
                                    {5002.0, 0.0, 11.0},
                                    {5003.0, 0.0, 12.0}};
    const std::vector<double> expected = runNnDistanceOracle(points, 3U);
    ScopedEnvironment shellBudget("PDG_KNN_DEVICE_SHELL_BUDGET", "1");
    ScopedEnvironment forceGrid("PDG_FORCE_UNIFORM_GRID", "1");
    ScopedEnvironment forceBvh("PDG_FORCE_MORTON_BVH", nullptr);

    const ResidentNnDistanceOutcome ordinary =
        runResidentNnDistance(points, false);
    EXPECT_EQ(ordinary.values, expected);
    EXPECT_EQ(ordinary.phases.incompleteRepairRows, 0U);
    EXPECT_EQ(ordinary.phases.repairedRows, 0U);
    EXPECT_EQ(ordinary.phases.exactHostRepair, 0.0);

    const ResidentNnDistanceOutcome observed =
        runResidentNnDistance(points, true);
    EXPECT_EQ(observed.values, expected);
    EXPECT_GT(observed.phases.incompleteRepairRows, 0U);
    EXPECT_EQ(observed.phases.repairedRows,
              observed.phases.incompleteRepairRows);
    EXPECT_GT(observed.phases.exactHostRepair, 0.0);
    ASSERT_TRUE(observed.manager.complete);
    EXPECT_GT(observed.manager.detail.nnDistance.statusScanAndRepair, 0.0);
    EXPECT_GE(observed.manager.detail.nnDistance.statusScanAndRepair,
              observed.phases.exactHostRepair);
}
