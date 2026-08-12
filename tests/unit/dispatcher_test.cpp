#include "src/cli/Dispatch.hpp"

#include <gtest/gtest.h>

#include <array>
#include <string>
#include <string_view>

namespace
{

using pdg::cli::DispatchRoute;

TEST(Dispatcher, DirectRoutesOnlyParsedOpaquePipelines)
{
    EXPECT_EQ(pdg::cli::classifyPipelineForDispatch(
                  R"(["input.e57", {"type":"filters.opaque_plugin"},
                      "output.las"])"),
              DispatchRoute::Oracle);
    EXPECT_EQ(pdg::cli::classifyPipelineForDispatch(
                  R"({"pipeline":[{"type":"readers.las","filename":"in.las"},
                      {"type":"writers.copc","filename":"out.copc.laz"}]})"),
              DispatchRoute::Oracle);
}

TEST(Dispatcher, KeepsPlausibleNativeLasPipelinesInEngine)
{
    // A LAS reader and writer with a filter between them keeps its engine
    // route: a filter is what every accelerated shape has.
    EXPECT_EQ(pdg::cli::classifyPipelineForDispatch(
                  R"(["input.LAS", {"type":"filters.normal","knn":8},
                      "output.las"])"),
              DispatchRoute::Engine);
    EXPECT_EQ(pdg::cli::classifyPipelineForDispatch(
                  R"({"pipeline":[{"type":"readers.las","filename":"in.las"},
                      {"type":"filters.sort","dimension":"X"},
                      {"type":"writers.las","filename":"out.las"}]})"),
              DispatchRoute::Engine);
}

// B0197/D0219: a bare LAS reader-to-writer pipeline goes straight to the
// oracle. No `pipeline` route accelerates it -- the automatic resident attempt
// declines at plan compilation in 0.17 ms, `tryNativePipeline` requires three
// stages, and the engine ends at `runOracle` anyway -- so routing it through
// the engine loads an 11 MB image and 76 shared libraries to hand the work
// straight back, a measured ~15-17 ms.
TEST(Dispatcher, SendsBareLasTranslateStraightToTheOracle)
{
    EXPECT_EQ(
        pdg::cli::classifyPipelineForDispatch(R"(["input.LAS", "output.las"])"),
        DispatchRoute::Oracle);
    EXPECT_EQ(pdg::cli::classifyPipelineForDispatch(
                  R"({"pipeline":[{"type":"readers.las","filename":"in.las"},
                      {"type":"writers.las","filename":"out.las"}]})"),
              DispatchRoute::Oracle);
    // Three stages are not a bare translate even when the middle stage is
    // unknown to the classifier.
    EXPECT_EQ(pdg::cli::classifyPipelineForDispatch(
                  R"({"pipeline":[{"type":"readers.las","filename":"in.las"},
                      {"type":"filters.ferry","dimensions":"X=>CopyX"},
                      {"type":"writers.las","filename":"out.las"}]})"),
              DispatchRoute::Engine);
}

TEST(Dispatcher, RoutesMalformedAndAmbiguousPipelinesToEngine)
{
    EXPECT_EQ(pdg::cli::classifyPipelineForDispatch("{"),
              DispatchRoute::Engine);
    EXPECT_EQ(pdg::cli::classifyPipelineForDispatch(R"({"pipeline":{}})"),
              DispatchRoute::Engine);
    EXPECT_EQ(pdg::cli::classifyPipelineForDispatch(
                  R"([{"filename":"input.las"}, "output.las"])"),
              DispatchRoute::Engine);
}

TEST(Dispatcher, RoutesEveryCurrentCandidateStageToEngine)
{
    constexpr std::array<std::string_view, 31> Stages{
        "filters.approximatecoplanar",
        "filters.assign",
        "filters.colorinterp",
        "filters.covariancefeatures",
        "filters.crop",
        "filters.decimation",
        "filters.divider",
        "filters.eigenvalues",
        "filters.expression",
        "filters.expressionstats",
        "filters.ferry",
        "filters.groupby",
        "filters.head",
        "filters.info",
        "filters.iqr",
        "filters.locate",
        "filters.mad",
        "filters.merge",
        "filters.mortonorder",
        "filters.nndistance",
        "filters.normal",
        "filters.outlier",
        "filters.radialdensity",
        "filters.randomize",
        "filters.range",
        "filters.returns",
        "filters.sort",
        "filters.splitter",
        "filters.stats",
        "filters.tail",
        "filters.transformation",
    };
    for (const std::string_view stage : Stages)
    {
        const std::string pipeline =
            std::string("{\"pipeline\":[\"input.las\",{\"type\":\"") +
            std::string(stage) + "\"},\"output.las\"]}";
        EXPECT_EQ(pdg::cli::classifyPipelineForDispatch(pipeline),
                  DispatchRoute::Engine)
            << stage;
    }
}

TEST(Dispatcher, KeepsExpressionStatisticsInEngineBelowAndAtThreshold)
{
    constexpr std::string_view Below = R"({"pipeline":[
      {"type":"readers.las","filename":"below.las"},
      {"type":"filters.expressionstats","dimension":"Classification",
       "expressions":["Classification == 1","Classification == 2"]},
      {"type":"writers.las","filename":"below-out.las"}]})";
    constexpr std::string_view At = R"({"pipeline":[
      {"type":"readers.las","filename":"at.las"},
      {"type":"filters.expressionstats","dimension":"Classification",
       "expressions":["Classification == 1","Classification == 2"]},
      {"type":"writers.las","filename":"at-out.las"}]})";
    EXPECT_EQ(pdg::cli::classifyPipelineForDispatch(Below),
              DispatchRoute::Engine);
    EXPECT_EQ(pdg::cli::classifyPipelineForDispatch(At), DispatchRoute::Engine);
}

TEST(Dispatcher, OverridesRemainInEngine)
{
    const std::span<const std::string_view> variables =
        pdg::cli::dispatchEngineEnvironmentVariables();
    ASSERT_FALSE(variables.empty());
    for (const std::string_view variable : variables)
        EXPECT_TRUE(
            pdg::cli::dispatchEnvironmentRequiresEngine({&variable, 1U}))
            << variable;

    for (const std::string_view variable :
         {"PDG_REQUIRE_AUTOMATIC_APPROXIMATECOPLANAR_CUDA",
          "PDG_REQUIRE_APPROXIMATECOPLANAR_HOST_FALLBACK",
          "PDG_TEST_APPROXIMATECOPLANAR_RECOVERABLE_CUDA_FAILURE"})
    {
        const std::array<std::string_view, 1> environment{variable};
        EXPECT_TRUE(pdg::cli::dispatchEnvironmentRequiresEngine(environment))
            << variable;
    }

    constexpr std::array<std::string_view, 1> OracleOnly{"PDG_ORACLE_PDAL"};
    EXPECT_FALSE(pdg::cli::dispatchEnvironmentRequiresEngine(OracleOnly));
}

} // unnamed namespace
