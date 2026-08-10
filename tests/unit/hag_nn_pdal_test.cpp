#include <pdg/Cuda.hpp>
#include <pdg/ExecutionStats.hpp>
#include <pdg/Hybrid.hpp>
#include <pdg/Memory.hpp>
#include <pdg/Plan.hpp>

#include "src/pdal/PdgNeighborhood.hpp"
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
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <limits>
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

struct HagPoint
{
    double x;
    double y;
    double z;
    std::uint8_t classification;
};

struct NeighborhoodColumns
{
    std::vector<double> hag;
    std::vector<double> nnDistance;
};

std::vector<double> runHag(const std::string& stageName,
                           const std::vector<HagPoint>& points,
                           std::uint64_t count = 1U,
                           std::uint8_t groundClass = 2U)
{
    using pdal::Dimension::Id;
    pdal::PointTable table;
    table.layout()->registerDims(
        {Id::X, Id::Y, Id::Z, Id::Classification, Id::HeightAboveGround});
    pdal::PointViewPtr view(new pdal::PointView(table));
    for (pdal::PointId point = 0U; point < points.size(); ++point)
    {
        const HagPoint& value = points[static_cast<std::size_t>(point)];
        view->setField(Id::X, point, value.x);
        view->setField(Id::Y, point, value.y);
        view->setField(Id::Z, point, value.z);
        view->setField(Id::Classification, point, value.classification);
    }
    pdal::BufferReader reader;
    reader.addView(view);
    pdal::StageFactory factory;
    pdal::Stage* filter = factory.createStage(stageName);
    if (!filter)
        throw std::runtime_error("HAG NN test stage is unavailable");
    pdal::Options options;
    options.add("count", count);
    if (groundClass != 2U)
        options.add("class", static_cast<unsigned int>(groundClass));
    filter->setOptions(options);
    filter->setInput(reader);
    filter->prepare(table);
    static_cast<void>(filter->execute(table));

    std::vector<double> result;
    result.reserve(points.size());
    for (pdal::PointId point = 0U; point < points.size(); ++point)
        result.push_back(
            view->getFieldAs<double>(Id::HeightAboveGround, point));
    return result;
}

NeighborhoodColumns
runHostNeighborhoodChain(const std::vector<HagPoint>& points, bool hagFirst)
{
    using pdal::Dimension::Id;
    pdal::PointTable table;
    table.layout()->registerDims({Id::X, Id::Y, Id::Z, Id::Classification,
                                  Id::HeightAboveGround, Id::NNDistance});
    pdal::PointViewPtr view(new pdal::PointView(table));
    for (pdal::PointId point = 0U; point < points.size(); ++point)
    {
        const HagPoint& value = points.at(static_cast<std::size_t>(point));
        view->setField(Id::X, point, value.x);
        view->setField(Id::Y, point, value.y);
        view->setField(Id::Z, point, value.z);
        view->setField(Id::Classification, point, value.classification);
    }

    pdal::BufferReader reader;
    reader.addView(view);
    pdal::StageFactory factory;
    pdal::Stage* hag = factory.createStage("filters.hag_nn");
    pdal::Stage* nn = factory.createStage("filters.nndistance");
    if (!hag || !nn)
        throw std::runtime_error(
            "neighborhood chain test stage is unavailable");
    pdal::Options hagOptions;
    hagOptions.add("count", 1U);
    hag->setOptions(hagOptions);
    pdal::Options nnOptions;
    nnOptions.add("k", 3U);
    nn->setOptions(nnOptions);
    pdal::Stage* first = hagFirst ? hag : nn;
    pdal::Stage* second = hagFirst ? nn : hag;
    first->setInput(reader);
    second->setInput(*first);
    second->prepare(table);
    static_cast<void>(second->execute(table));

    NeighborhoodColumns result;
    result.hag.reserve(points.size());
    result.nnDistance.reserve(points.size());
    for (pdal::PointId point = 0U; point < points.size(); ++point)
    {
        result.hag.push_back(
            view->getFieldAs<double>(Id::HeightAboveGround, point));
        result.nnDistance.push_back(
            view->getFieldAs<double>(Id::NNDistance, point));
    }
    return result;
}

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

std::size_t boundaryId(const pdg::Plan& plan, pdg::ResidencyBoundaryKind kind)
{
    const auto position =
        std::find_if(plan.summary().residencyBoundaries.begin(),
                     plan.summary().residencyBoundaries.end(),
                     [&](const pdg::ResidencyBoundary& boundary)
                     { return boundary.kind == kind; });
    EXPECT_NE(position, plan.summary().residencyBoundaries.end());
    return static_cast<std::size_t>(
        std::distance(plan.summary().residencyBoundaries.begin(), position));
}
} // unnamed namespace

TEST(PdgHagNnFilter, HostFallbackMatchesPinnedUpstreamForCountTwo)
{
    const std::vector<HagPoint> points{{0.0, 0.0, 10.0, 2U},
                                       {1.0, 0.0, 100.0, 1U},
                                       {4.0, 0.0, 14.0, 2U},
                                       {8.0, 0.0, 200.0, 1U},
                                       {10.0, 0.0, 20.0, 2U}};
    ScopedEnvironment disableCuda("PDG_DISABLE_CUDA_HYBRID", "1");
    ScopedEnvironment experimentalCuda("PDG_EXPERIMENTAL_CUDA_HYBRID", nullptr);
    ScopedEnvironment requireCuda("PDG_REQUIRE_CUDA_HYBRID", nullptr);
    EXPECT_EQ(runHag(std::string(pdg::HybridHagNnStage), points, 2U),
              runHag("filters.hag_nn", points, 2U));
}

TEST(PdgHagNnFilter, CountOneCudaMatchesPinnedUpstreamExactly)
{
    if (!cudaDeviceAvailable())
        GTEST_SKIP() << "no CUDA device is available";
    const std::vector<HagPoint> points{{0.0, 0.0, 10.0, 2U},
                                       {1.0, 0.0, 100.0, 1U},
                                       {4.0, 0.0, 14.0, 2U},
                                       {8.0, 0.0, 200.0, 1U},
                                       {10.0, 0.0, 20.0, 2U}};
    ScopedEnvironment disableCuda("PDG_DISABLE_CUDA_HYBRID", nullptr);
    ScopedEnvironment experimentalCuda("PDG_EXPERIMENTAL_CUDA_HYBRID", nullptr);
    ScopedEnvironment requireCuda("PDG_REQUIRE_CUDA_HYBRID", "1");
    EXPECT_EQ(runHag(std::string(pdg::HybridHagNnStage), points),
              runHag("filters.hag_nn", points));
}

TEST(PdgHagNnFilter, EqualDistanceGroundTieFallsBackBeforePublication)
{
    if (!cudaDeviceAvailable())
        GTEST_SKIP() << "no CUDA device is available";
    const std::vector<HagPoint> points{
        {0.0, 0.0, 10.0, 2U}, {2.0, 0.0, 20.0, 2U}, {1.0, 0.0, 100.0, 1U}};
    ScopedEnvironment disableCuda("PDG_DISABLE_CUDA_HYBRID", nullptr);
    ScopedEnvironment experimentalCuda("PDG_EXPERIMENTAL_CUDA_HYBRID", "1");
    ScopedEnvironment requireCuda("PDG_REQUIRE_CUDA_HYBRID", nullptr);
    for (const bool bvh : {false, true})
    {
        SCOPED_TRACE(bvh ? "MortonBvh" : "UniformGrid");
        ScopedEnvironment forceGrid("PDG_FORCE_UNIFORM_GRID",
                                    bvh ? nullptr : "1");
        ScopedEnvironment forceBvh("PDG_FORCE_MORTON_BVH", bvh ? "1" : nullptr);
        ScopedEnvironment requireTie("PDG_REQUIRE_HAG_NN_TIE_FALLBACK", "1");
        EXPECT_EQ(runHag(std::string(pdg::HybridHagNnStage), points),
                  runHag("filters.hag_nn", points));
    }
}

TEST(PdgHagNnFilter, IncompleteUniformGridSearchFallsBackBeforePublication)
{
    if (!cudaDeviceAvailable())
        GTEST_SKIP() << "no CUDA device is available";
    const std::vector<HagPoint> points{{0.0, 0.0, 20.0, 1U},
                                       {5001.0, 0.0, 10.0, 2U}};
    ScopedEnvironment disableCuda("PDG_DISABLE_CUDA_HYBRID", nullptr);
    ScopedEnvironment experimentalCuda("PDG_EXPERIMENTAL_CUDA_HYBRID", "1");
    ScopedEnvironment requireCuda("PDG_REQUIRE_CUDA_HYBRID", nullptr);
    ScopedEnvironment forceGrid("PDG_FORCE_UNIFORM_GRID", "1");
    ScopedEnvironment forceBvh("PDG_FORCE_MORTON_BVH", nullptr);
    ScopedEnvironment shellBudget("PDG_KNN_DEVICE_SHELL_BUDGET", "1");
    ScopedEnvironment requireFallback("PDG_REQUIRE_HAG_NN_HOST_FALLBACK", "1");
    EXPECT_EQ(runHag(std::string(pdg::HybridHagNnStage), points),
              runHag("filters.hag_nn", points));
}

TEST(PdgHagNnFilter, ExecutesThroughPlannerSelectedResidentLifecycle)
{
    if (!cudaDeviceAvailable())
        GTEST_SKIP() << "no CUDA device is available";
    constexpr std::string_view Pipeline = R"([
      {"type":"readers.las","filename":"in.las"},
      {"type":"filters.hag_nn","count":1},
      {"type":"writers.las","filename":"out.las"}])";
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(Pipeline, dimensions);
    ASSERT_EQ(plan.summary().residentRegions, 1U);
    const std::size_t region = plan.stages().at(1U).residentRegion;
    ASSERT_NE(region, pdg::NoResidentRegion);
    const std::size_t upload =
        boundaryId(plan, pdg::ResidencyBoundaryKind::Upload);
    const std::size_t spill =
        boundaryId(plan, pdg::ResidencyBoundaryKind::Spill);

    const std::vector<HagPoint> points{{0.0, 0.0, 10.0, 2U},
                                       {1.0, 0.0, 100.0, 1U},
                                       {4.0, 0.0, 14.0, 2U},
                                       {8.0, 0.0, 200.0, 1U},
                                       {10.0, 0.0, 20.0, 2U}};
    const std::vector<double> expected = runHag("filters.hag_nn", points);
    using pdal::Dimension::Id;
    pdal::PointTable table;
    table.layout()->registerDims(
        {Id::X, Id::Y, Id::Z, Id::Classification, Id::HeightAboveGround});
    pdal::PointViewPtr view(new pdal::PointView(table));
    for (pdal::PointId point = 0U; point < points.size(); ++point)
    {
        const HagPoint& value = points[static_cast<std::size_t>(point)];
        view->setField(Id::X, point, value.x);
        view->setField(Id::Y, point, value.y);
        view->setField(Id::Z, point, value.z);
        view->setField(Id::Classification, point, value.classification);
    }

    constexpr std::size_t Budget = 64U * 1024U * 1024U;
    pdal::pdg_detail::ResidentExecutionScope scope(plan, dimensions, Budget,
                                                   64U);
    const std::array selectedRegions{region};
    scope.preflight(*table.layout(), view->size(), selectedRegions);
    pdal::pdg_detail::ResidentExecutionContext& context = scope.context();
    context.enterBoundary(
        *view, upload, pdal::pdg_detail::ResidentBoundaryDirection::Upload,
        region,
        plan.summary().residencyBoundaries.at(upload).requiresFullPointRecord);

    pdal::BufferReader reader;
    reader.addView(view);
    pdal::StageFactory factory;
    pdal::Stage* filter =
        factory.createStage(std::string(pdg::HybridHagNnStage));
    ASSERT_NE(filter, nullptr);
    pdal::Options options;
    options.add("pdg_region_id", static_cast<std::uint64_t>(region + 1U));
    options.add("pdg_region_neighbors", 1U);
    options.add("pdg_region_dimensions", 2U);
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

    for (pdal::PointId point = 0U; point < points.size(); ++point)
        EXPECT_EQ(view->getFieldAs<double>(Id::HeightAboveGround, point),
                  expected.at(static_cast<std::size_t>(point)));
}

TEST(PdgHagNnFilter, ResidentProductFeedsDownstreamAssignmentBridge)
{
    if (!cudaDeviceAvailable())
        GTEST_SKIP() << "no CUDA device is available";
    constexpr std::string_view Pipeline = R"([
      {"type":"readers.las","filename":"in.las"},
      {"type":"filters.hag_nn","count":1},
      {"type":"filters.assign","value":"UserData = HeightAboveGround"},
      {"type":"writers.las","filename":"out.las"}])";
    pdg::DimensionRegistry dimensions;
    const pdg::Plan plan = pdg::compilePipeline(Pipeline, dimensions);
    ASSERT_EQ(plan.summary().residentRegions, 1U);
    const std::size_t region = plan.stages().at(1U).residentRegion;
    const std::size_t upload =
        boundaryId(plan, pdg::ResidencyBoundaryKind::Upload);
    const std::size_t spill =
        boundaryId(plan, pdg::ResidencyBoundaryKind::Spill);

    const auto& assignment =
        std::get<pdg::AssignProgram>(plan.stages().at(2U).payload);
    struct Fixture
    {
        const char* name;
        std::vector<HagPoint> points;
        bool requireTieFallback;
    };
    const std::array fixtures{
        Fixture{
            "unique",
            {{0.0, 0.0, 10.0, 2U}, {1.0, 0.0, 15.0, 1U}, {4.0, 0.0, 14.0, 2U}},
            false},
        Fixture{
            "equal-distance tie",
            {{0.0, 0.0, 10.0, 2U}, {2.0, 0.0, 20.0, 2U}, {1.0, 0.0, 100.0, 1U}},
            true},
        Fixture{
            "no ground", {{0.0, 0.0, 10.0, 1U}, {1.0, 0.0, 15.0, 1U}}, false},
        Fixture{"nonfinite query",
                {{0.0, 0.0, 10.0, 2U},
                 {4.0, 0.0, 14.0, 2U},
                 {(std::numeric_limits<double>::quiet_NaN)(), 0.0, 20.0, 1U}},
                false},
        Fixture{"empty", {}, false},
    };
    using pdal::Dimension::Id;
    for (const Fixture& fixture : fixtures)
    {
        SCOPED_TRACE(fixture.name);
        const std::vector<double> expected =
            runHag("filters.hag_nn", fixture.points);
        pdal::PointTable table;
        table.layout()->registerDims({Id::X, Id::Y, Id::Z, Id::Classification,
                                      Id::HeightAboveGround, Id::UserData});
        pdal::PointViewPtr view(new pdal::PointView(table));
        for (pdal::PointId point = 0U; point < fixture.points.size(); ++point)
        {
            const HagPoint& value =
                fixture.points.at(static_cast<std::size_t>(point));
            view->setField(Id::X, point, value.x);
            view->setField(Id::Y, point, value.y);
            view->setField(Id::Z, point, value.z);
            view->setField(Id::Classification, point, value.classification);
            view->setField(Id::UserData, point, std::uint8_t{0U});
        }

        pdal::pdg_detail::ResidentExecutionScope scope(
            plan, dimensions, 64U * 1024U * 1024U, 64U);
        const std::array selectedRegions{region};
        scope.preflight(*table.layout(), view->size(), selectedRegions);
        pdal::pdg_detail::ResidentExecutionContext& context = scope.context();
        context.enterBoundary(
            *view, upload, pdal::pdg_detail::ResidentBoundaryDirection::Upload,
            region,
            plan.summary()
                .residencyBoundaries.at(upload)
                .requiresFullPointRecord);

        pdal::BufferReader reader;
        reader.addView(view);
        pdal::StageFactory factory;
        pdal::Stage* filter =
            factory.createStage(std::string(pdg::HybridHagNnStage));
        ASSERT_NE(filter, nullptr);
        pdal::Options options;
        options.add("pdg_region_id", static_cast<std::uint64_t>(region + 1U));
        options.add("pdg_region_neighbors", 1U);
        options.add("pdg_region_dimensions", 2U);
        options.add("pdg_region_last", false);
        options.add("pdg_resident_context", true);
        options.add("pdg_execution_region", static_cast<std::uint64_t>(region));
        filter->setOptions(options);
        filter->setInput(reader);
        filter->prepare(table);
        ScopedEnvironment requireTie("PDG_REQUIRE_HAG_NN_TIE_FALLBACK",
                                     fixture.requireTieFallback ? "1"
                                                                : nullptr);
        static_cast<void>(filter->execute(table));

        pdal::pdg_detail::CudaNeighborhoodRegion bridge;
        bridge.id = static_cast<std::uint64_t>(region + 1U);
        bridge.dimensions = 2U;
        bridge.last = true;
        ScopedEnvironment requireReuse("PDG_REQUIRE_NEIGHBORHOOD_COLUMN_REUSE",
                                       fixture.points.empty() ? nullptr : "1");
        ASSERT_TRUE(pdal::pdg_detail::tryCudaResidentAssignments(
            *view, bridge, assignment, /*requireCuda=*/true));
        context.endDelegatedRegion(*view, region);
        context.enterBoundary(
            *view, spill, pdal::pdg_detail::ResidentBoundaryDirection::Spill,
            region,
            plan.summary()
                .residencyBoundaries.at(spill)
                .requiresFullPointRecord);

        for (pdal::PointId point = 0U; point < fixture.points.size(); ++point)
        {
            const double hag = expected.at(static_cast<std::size_t>(point));
            EXPECT_EQ(view->getFieldAs<double>(Id::HeightAboveGround, point),
                      hag);
            EXPECT_EQ(view->getFieldAs<std::uint8_t>(Id::UserData, point),
                      static_cast<std::uint8_t>(hag));
        }
    }
}

TEST(PdgHagNnFilter, ResidentLifecycleRebuildsAcrossTwoAndThreeDimensions)
{
    if (!cudaDeviceAvailable())
        GTEST_SKIP() << "no CUDA device is available";
    struct Fixture
    {
        const char* name;
        bool hagFirst;
        bool requireTieFallback;
        std::vector<HagPoint> points;
    };
    const std::array fixtures{
        Fixture{"HAG tie then 3D nndistance",
                true,
                true,
                {{0.0, 0.0, 10.0, 2U},
                 {2.0, 0.0, 20.0, 2U},
                 {1.0, 0.0, 100.0, 1U},
                 {0.0, 3.0, 30.0, 1U},
                 {5.0, 4.0, 40.0, 1U}}},
        Fixture{"HAG no-ground repair then 3D nndistance",
                true,
                false,
                {{0.0, 0.0, 10.0, 1U},
                 {2.0, 0.0, 20.0, 1U},
                 {1.0, 0.0, 100.0, 1U},
                 {0.0, 3.0, 30.0, 1U},
                 {5.0, 4.0, 40.0, 1U}}},
        Fixture{"3D nndistance then HAG tie",
                false,
                true,
                {{0.0, 0.0, 10.0, 2U},
                 {2.0, 0.0, 20.0, 2U},
                 {1.0, 0.0, 100.0, 1U},
                 {0.0, 3.0, 30.0, 1U},
                 {5.0, 4.0, 40.0, 1U}}},
    };
    using pdal::Dimension::Id;
    for (const Fixture& fixture : fixtures)
    {
        SCOPED_TRACE(fixture.name);
        const NeighborhoodColumns expected =
            runHostNeighborhoodChain(fixture.points, fixture.hagFirst);
        const std::string pipeline =
            fixture.hagFirst
                ? R"(["in.las",{"type":"filters.hag_nn","count":1},{"type":"filters.nndistance","k":3},"out.las"] )"
                : R"(["in.las",{"type":"filters.nndistance","k":3},{"type":"filters.hag_nn","count":1},"out.las"] )";
        pdg::DimensionRegistry dimensions;
        const pdg::Plan plan = pdg::compilePipeline(pipeline, dimensions);
        ASSERT_EQ(plan.summary().residentRegions, 1U);
        ASSERT_EQ(plan.summary().indexBuilds, 2U);
        const std::size_t region = plan.stages().at(1U).residentRegion;
        ASSERT_EQ(region, plan.stages().at(2U).residentRegion);
        const std::size_t upload =
            boundaryId(plan, pdg::ResidencyBoundaryKind::Upload);
        const std::size_t spill =
            boundaryId(plan, pdg::ResidencyBoundaryKind::Spill);

        pdal::PointTable table;
        table.layout()->registerDims({Id::X, Id::Y, Id::Z, Id::Classification,
                                      Id::HeightAboveGround, Id::NNDistance});
        pdal::PointViewPtr view(new pdal::PointView(table));
        for (pdal::PointId point = 0U; point < fixture.points.size(); ++point)
        {
            const HagPoint& value =
                fixture.points.at(static_cast<std::size_t>(point));
            view->setField(Id::X, point, value.x);
            view->setField(Id::Y, point, value.y);
            view->setField(Id::Z, point, value.z);
            view->setField(Id::Classification, point, value.classification);
        }

        pdg::ExecutionObservationScope observation;
        pdal::pdg_detail::ResidentExecutionScope scope(
            plan, dimensions, 64U * 1024U * 1024U, 64U);
        const std::array selectedRegions{region};
        scope.preflight(*table.layout(), view->size(), selectedRegions);
        pdal::pdg_detail::ResidentExecutionContext& context = scope.context();
        context.enterBoundary(
            *view, upload, pdal::pdg_detail::ResidentBoundaryDirection::Upload,
            region,
            plan.summary()
                .residencyBoundaries.at(upload)
                .requiresFullPointRecord);

        pdal::BufferReader reader;
        reader.addView(view);
        pdal::StageFactory factory;
        pdal::Stage* hag =
            factory.createStage(std::string(pdg::HybridHagNnStage));
        pdal::Stage* nn =
            factory.createStage(std::string(pdg::HybridNnDistanceStage));
        ASSERT_NE(hag, nullptr);
        ASSERT_NE(nn, nullptr);
        pdal::Options hagOptions;
        hagOptions.add("count", 1U);
        hagOptions.add("pdg_region_id",
                       static_cast<std::uint64_t>(region + 1U));
        hagOptions.add("pdg_region_neighbors", 4U);
        hagOptions.add("pdg_region_dimensions", 2U);
        hagOptions.add("pdg_region_last", !fixture.hagFirst);
        hagOptions.add("pdg_resident_context", true);
        hagOptions.add("pdg_execution_region",
                       static_cast<std::uint64_t>(region));
        hag->setOptions(hagOptions);
        pdal::Options nnOptions;
        nnOptions.add("k", 3U);
        nnOptions.add("pdg_region_id", static_cast<std::uint64_t>(region + 1U));
        nnOptions.add("pdg_region_neighbors", 4U);
        nnOptions.add("pdg_region_last", fixture.hagFirst);
        nnOptions.add("pdg_resident_context", true);
        nnOptions.add("pdg_execution_region",
                      static_cast<std::uint64_t>(region));
        nn->setOptions(nnOptions);
        pdal::Stage* first = fixture.hagFirst ? hag : nn;
        pdal::Stage* second = fixture.hagFirst ? nn : hag;
        first->setInput(reader);
        second->setInput(*first);
        second->prepare(table);
        ScopedEnvironment requireTie("PDG_REQUIRE_HAG_NN_TIE_FALLBACK",
                                     fixture.requireTieFallback ? "1"
                                                                : nullptr);
        static_cast<void>(second->execute(table));
        context.enterBoundary(
            *view, spill, pdal::pdg_detail::ResidentBoundaryDirection::Spill,
            region,
            plan.summary()
                .residencyBoundaries.at(spill)
                .requiresFullPointRecord);

        const pdg::ExecutionStatsSnapshot stats = observation.snapshot();
        EXPECT_EQ(stats
                      .totals[static_cast<std::size_t>(
                          pdg::ExecutionEventKind::IndexBuild)]
                      .count,
                  2U);
        for (pdal::PointId point = 0U; point < fixture.points.size(); ++point)
        {
            const std::size_t row = static_cast<std::size_t>(point);
            EXPECT_EQ(view->getFieldAs<double>(Id::HeightAboveGround, point),
                      expected.hag.at(row));
            EXPECT_EQ(view->getFieldAs<double>(Id::NNDistance, point),
                      expected.nnDistance.at(row));
        }
    }
}
