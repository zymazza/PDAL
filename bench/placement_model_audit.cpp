#include <pdg/Placement.hpp>
#include <pdg/Plan.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <exception>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using Json = nlohmann::json;

struct Options
{
    std::string calibrationPath;
    bool featuresOnly = false;
    bool suggestModels = false;
};

struct CalibrationCase
{
    std::string id;
    std::string model;
    std::string pipeline;
    std::size_t inputPoints = 0;
    std::size_t outputPoints = 0;
    std::size_t pointCapacity = 0;
    std::size_t inputRecordBytes = 0;
    std::size_t outputRecordBytes = 0;
    std::size_t fallbackRecordBytes = 0;
    std::size_t additionalSynchronizations = 0;
    std::size_t deviceMemoryBudgetBytes =
        (std::numeric_limits<std::size_t>::max)();
    double hostSeconds = 0.0;
    double deviceSeconds = 0.0;
    bool cudaContextWarm = false;
    bool intrinsicSingleLaneExecutor = false;
};

[[nodiscard]] Options parseOptions(int argc, char** argv)
{
    Options options;
    for (int index = 1; index < argc; ++index)
    {
        const std::string_view argument(argv[index]);
        if (argument == "--features-only")
            options.featuresOnly = true;
        else if (argument == "--suggest-models")
            options.suggestModels = true;
        else if (argument == "--calibration" && index + 1 < argc)
            options.calibrationPath = argv[++index];
        else
            throw std::invalid_argument(
                "usage: pdg_placement_audit --calibration FILE "
                "[--features-only|--suggest-models]");
    }
    if (options.calibrationPath.empty())
        throw std::invalid_argument("--calibration is required");
    if (options.featuresOnly && options.suggestModels)
        throw std::invalid_argument(
            "--features-only and --suggest-models are mutually exclusive");
    return options;
}

[[nodiscard]] Json readJson(const std::string& path)
{
    std::ifstream input(path);
    if (!input)
        throw std::runtime_error("unable to open calibration file: " + path);
    Json document;
    input >> document;
    return document;
}

[[nodiscard]] double nonnegativeNumber(const Json& object, std::string_view key)
{
    const double value = object.at(std::string(key)).get<double>();
    if (!(value >= 0.0) || value == (std::numeric_limits<double>::infinity)())
        throw std::invalid_argument("invalid nonnegative calibration value: " +
                                    std::string(key));
    return value;
}

[[nodiscard]] std::size_t optionalSize(const Json& object, std::string_view key,
                                       std::size_t fallback)
{
    const auto position = object.find(std::string(key));
    return position == object.end() ? fallback : position->get<std::size_t>();
}

[[nodiscard]] bool optionalBool(const Json& object, std::string_view key,
                                bool fallback)
{
    const auto position = object.find(std::string(key));
    return position == object.end() ? fallback : position->get<bool>();
}

[[nodiscard]] pdg::PlacementModelCoefficients
parseCoefficients(const Json& document)
{
    const Json& values = document.at("coefficients");
    return {
        .cudaStartupNanoseconds = nonnegativeNumber(values, "cuda_startup_ns"),
        .hostToDeviceNanosecondsPerByte =
            nonnegativeNumber(values, "host_to_device_ns_per_byte"),
        .deviceToHostNanosecondsPerByte =
            nonnegativeNumber(values, "device_to_host_ns_per_byte"),
        .packingNanosecondsPerByte =
            nonnegativeNumber(values, "packing_ns_per_byte"),
        .indexBuildNanosecondsPerByte =
            nonnegativeNumber(values, "index_build_ns_per_byte"),
        .synchronizationNanoseconds =
            nonnegativeNumber(values, "synchronization_ns"),
    };
}

[[nodiscard]] pdg::StagePlacementCost parseStageCost(const Json& document,
                                                     const std::string& key)
{
    const Json& value = document.at("stage_models").at(key);
    pdg::StagePlacementCost result{
        .hostFixedNanoseconds = nonnegativeNumber(value, "host_fixed_ns"),
        .deviceFixedNanoseconds = nonnegativeNumber(value, "device_fixed_ns"),
        .hostNanosecondsPerPoint =
            nonnegativeNumber(value, "host_ns_per_point"),
        .deviceNanosecondsPerPoint =
            nonnegativeNumber(value, "device_ns_per_point"),
        .calibrated = true,
    };
    result.minimumDevicePointCount =
        optionalSize(value, "minimum_device_points", 0U);
    result.maximumDevicePointCount =
        optionalSize(value, "maximum_device_points",
                     (std::numeric_limits<std::size_t>::max)());
    if (result.minimumDevicePointCount > result.maximumDevicePointCount)
        throw std::invalid_argument("invalid stage calibration envelope: " +
                                    key);
    return result;
}

[[nodiscard]] bool
sameCoefficients(const pdg::PlacementModelCoefficients& left,
                 const pdg::PlacementModelCoefficients& right) noexcept
{
    return left.cudaStartupNanoseconds == right.cudaStartupNanoseconds &&
           left.hostToDeviceNanosecondsPerByte ==
               right.hostToDeviceNanosecondsPerByte &&
           left.deviceToHostNanosecondsPerByte ==
               right.deviceToHostNanosecondsPerByte &&
           left.packingNanosecondsPerByte == right.packingNanosecondsPerByte &&
           left.indexBuildNanosecondsPerByte ==
               right.indexBuildNanosecondsPerByte &&
           left.synchronizationNanoseconds == right.synchronizationNanoseconds;
}

[[nodiscard]] bool sameStageCost(const pdg::StagePlacementCost& left,
                                 const pdg::StagePlacementCost& right) noexcept
{
    return left.hostFixedNanoseconds == right.hostFixedNanoseconds &&
           left.deviceFixedNanoseconds == right.deviceFixedNanoseconds &&
           left.hostNanosecondsPerPoint == right.hostNanosecondsPerPoint &&
           left.deviceNanosecondsPerPoint == right.deviceNanosecondsPerPoint &&
           left.minimumDevicePointCount == right.minimumDevicePointCount &&
           left.maximumDevicePointCount == right.maximumDevicePointCount &&
           left.calibrated == right.calibrated;
}

[[nodiscard]] CalibrationCase parseCase(const Json& document, const Json& value)
{
    CalibrationCase result;
    result.id = value.at("id").get<std::string>();
    result.model = value.at("model").get<std::string>();
    const Json& pipeline = value.at("pipeline");
    result.pipeline =
        pipeline.is_string()
            ? document.at("pipelines").at(pipeline.get<std::string>()).dump()
            : pipeline.dump();
    result.inputPoints = value.at("input_points").get<std::size_t>();
    result.outputPoints =
        optionalSize(value, "output_points", result.inputPoints);
    result.pointCapacity =
        optionalSize(value, "point_capacity", result.inputPoints);
    result.inputRecordBytes = value.at("input_record_bytes").get<std::size_t>();
    result.outputRecordBytes =
        value.at("output_record_bytes").get<std::size_t>();
    result.fallbackRecordBytes =
        optionalSize(value, "fallback_record_bytes", 0U);
    result.additionalSynchronizations =
        optionalSize(value, "additional_synchronizations", 0U);
    result.deviceMemoryBudgetBytes =
        optionalSize(value, "device_memory_budget_bytes",
                     (std::numeric_limits<std::size_t>::max)());
    result.hostSeconds = nonnegativeNumber(value, "host_seconds");
    result.deviceSeconds = nonnegativeNumber(value, "device_seconds");
    result.cudaContextWarm = optionalBool(value, "cuda_context_warm", false);
    result.intrinsicSingleLaneExecutor =
        optionalBool(value, "intrinsic_single_lane_executor", false);
    if (result.inputPoints == 0U || result.pointCapacity == 0U)
        throw std::invalid_argument(
            "placement calibration counts must be positive");
    return result;
}

[[nodiscard]] bool deviceStage(const pdg::PlannedStage& stage)
{
    return stage.native && stage.preferredResidency == pdg::MemoryKind::Device;
}

[[nodiscard]] pdg::PlacementRequest
makeRequest(const pdg::Plan& plan, const CalibrationCase& calibrationCase)
{
    pdg::PlacementRequest request;
    const std::size_t count = plan.stages().size();
    request.stageInputPointCounts.resize(count);
    request.stageOutputPointCounts.resize(count);
    request.stagePointCapacities.resize(count);
    request.stageScratchBytes.assign(count, 0U);
    request.stageCosts.resize(count);

    std::size_t currentPoints = calibrationCase.inputPoints;
    bool outputCardinalityApplied = false;
    for (std::size_t index = 0; index < count; ++index)
    {
        const pdg::PlannedStage& stage = plan.stages()[index];
        request.stageInputPointCounts[index] =
            stage.role == pdg::StageRole::Reader ? 0U : currentPoints;
        if (stage.role == pdg::StageRole::Reader)
            currentPoints = calibrationCase.inputPoints;
        else if (stage.role == pdg::StageRole::Filter &&
                 !stage.descriptor.fusion.cardinalityPreserving &&
                 !outputCardinalityApplied)
        {
            currentPoints = calibrationCase.outputPoints;
            outputCardinalityApplied = true;
        }
        request.stageOutputPointCounts[index] = currentPoints;
        request.stagePointCapacities[index] = calibrationCase.pointCapacity;
        if (deviceStage(stage))
            request.stageCosts[index].calibrated = true;
    }
    if (std::none_of(plan.stages().begin(), plan.stages().end(), deviceStage))
        throw std::invalid_argument("calibration case has no device stage: " +
                                    calibrationCase.id);

    request.inputRecordBytes = calibrationCase.inputRecordBytes;
    request.outputRecordBytes = calibrationCase.outputRecordBytes;
    request.fallbackRecordBytes = calibrationCase.fallbackRecordBytes;
    request.deviceMemoryBudgetBytes = calibrationCase.deviceMemoryBudgetBytes;
    request.additionalSynchronizations =
        calibrationCase.additionalSynchronizations;
    request.cudaContextWarm = calibrationCase.cudaContextWarm;
    if (calibrationCase.intrinsicSingleLaneExecutor)
    {
        if ((calibrationCase.model != "radiusassign-direct" &&
             calibrationCase.model != "outlier-nndistance-direct-compose" &&
             calibrationCase.model !=
                 "radius-outlier-radialdensity-direct-compose" &&
             calibrationCase.model != "skewness-direct-compose" &&
             calibrationCase.model != "hag-nn-count1-direct-compose" &&
             calibrationCase.model != "hag-delaunay-count3-direct-compose" &&
             calibrationCase.model != "sort-direct-compose") ||
            calibrationCase.pointCapacity != calibrationCase.inputPoints)
            throw std::invalid_argument(
                "intrinsic single-lane calibration case has wrong shape: " +
                calibrationCase.id);
        request.executorLaneCount = 1U;
        request.intrinsicSingleLaneExecutor = true;
        const bool directSort = calibrationCase.model == "sort-direct-compose";
        const bool directSkewness =
            calibrationCase.model == "skewness-direct-compose";
        const bool directHagNn =
            calibrationCase.model == "hag-nn-count1-direct-compose";
        const bool directHagDelaunay =
            calibrationCase.model == "hag-delaunay-count3-direct-compose";
        const bool directPermutation = directSort || directSkewness;
        if (directPermutation || directHagNn || directHagDelaunay)
        {
            if (count != 3U ||
                calibrationCase.inputPoints >
                    (std::numeric_limits<std::size_t>::max)() /
                        (directHagNn
                             ? pdg::HagNnCountOneExactDevicePeakBytesPerPoint
                         : directHagDelaunay
                             ? pdg::
                                   HagDelaunayCountThreeExactDevicePeakBytesPerPoint
                         : directSkewness
                             ? pdg::SkewnessExactDevicePeakBytesPerPoint
                             : pdg::OrderingExactDevicePeakBytesPerPoint))
                throw std::invalid_argument(
                    "direct whole-view calibration memory overflows: " +
                    calibrationCase.id);
            request.stageScratchBytes[1U] =
                calibrationCase.inputPoints *
                (directHagNn ? pdg::HagNnCountOneExactDeviceScratchBytesPerPoint
                 : directHagDelaunay
                     ? pdg::HagDelaunayCountThreeExactDeviceScratchBytesPerPoint
                 : directSkewness
                     ? pdg::SkewnessExactDeviceScratchBytesPerPoint
                     : pdg::OrderingExactDeviceScratchBytesPerPoint);
            request.executorUntiledDeviceBytes =
                calibrationCase.inputPoints *
                (directHagNn ? pdg::HagNnCountOneExactDevicePeakBytesPerPoint
                 : directHagDelaunay
                     ? pdg::HagDelaunayCountThreeExactDevicePeakBytesPerPoint
                 : directSkewness ? pdg::SkewnessExactDevicePeakBytesPerPoint
                                  : pdg::OrderingExactDevicePeakBytesPerPoint);
            request.executorPeakDeviceBytes =
                request.executorUntiledDeviceBytes;
        }
        for (std::size_t boundaryId = 0U;
             boundaryId < plan.summary().residencyBoundaries.size();
             ++boundaryId)
        {
            const pdg::ResidencyBoundary& boundary =
                plan.summary().residencyBoundaries[boundaryId];
            std::size_t transferBytesPerPoint = boundary.bytesPerPoint;
            if (directSkewness)
                transferBytesPerPoint = sizeof(double);
            else if (directSort &&
                     boundary.kind == pdg::ResidencyBoundaryKind::Spill)
                transferBytesPerPoint = sizeof(std::uint64_t);
            request.boundaryExecutionFacts.push_back(
                {.boundaryId = boundaryId,
                 .transferBytesPerPoint = transferBytesPerPoint,
                 .packingBytesPerPoint = 0U,
                 .deviceStagingBytesPerPoint =
                     calibrationCase.inputRecordBytes});
        }
    }
    return request;
}

[[nodiscard]] const char* choiceName(pdg::PlacementChoice choice)
{
    return choice == pdg::PlacementChoice::Device ? "device" : "host";
}

int run(const Options& options)
{
    const Json document = readJson(options.calibrationPath);
    if (document.at("schema") != "pdg-placement-calibration-v1")
        throw std::invalid_argument("unsupported placement calibration schema");
    const Json& device = document.at("device");
    const pdg::PlacementDeviceKey deviceKey{
        .name = device.at("name").get_ref<const std::string&>(),
        .computeCapability =
            device.at("compute_capability").get_ref<const std::string&>(),
        .driverVersion = device.at("driver").get_ref<const std::string&>(),
        .cudaToolkitVersion = device.at("cuda").get_ref<const std::string&>()};
    const pdg::PlacementCalibrationProfile* profile =
        pdg::placementCalibrationFor(deviceKey);
    if (!profile)
        throw std::invalid_argument(
            "calibration device has no embedded placement profile");
    if (profile->id != document.at("calibration_id").get<std::string>())
        throw std::invalid_argument(
            "embedded placement profile id differs from calibration record");
    const pdg::PlacementModelCoefficients parsedCoefficients =
        parseCoefficients(document);
    if (!sameCoefficients(profile->coefficients, parsedCoefficients))
        throw std::invalid_argument(
            "embedded placement coefficients differ from calibration record");
    if (profile->stageModels.size() != document.at("stage_models").size())
        throw std::invalid_argument("embedded placement stage-model count "
                                    "differs from calibration record");
    for (const auto& [name, unused] : document.at("stage_models").items())
    {
        static_cast<void>(unused);
        const pdg::StagePlacementCost* embedded =
            pdg::placementStageCalibration(*profile, name);
        if (!embedded ||
            !sameStageCost(*embedded, parseStageCost(document, name)))
            throw std::invalid_argument("embedded placement stage model "
                                        "differs from calibration record: " +
                                        name);
    }
    const pdg::PlacementModelCoefficients& coefficients = profile->coefficients;
    const double minimumAccuracy =
        nonnegativeNumber(document, "minimum_accuracy");

    std::size_t correct = 0U;
    std::size_t total = 0U;
    std::map<std::string, std::vector<std::pair<double, double>>> modelSamples;
    std::cout << std::fixed << std::setprecision(6);
    for (const Json& value : document.at("cases"))
    {
        const CalibrationCase calibrationCase = parseCase(document, value);
        pdg::DimensionRegistry dimensions;
        const pdg::Plan plan =
            pdg::compilePipeline(calibrationCase.pipeline, dimensions);
        const bool withoutStageModel =
            options.featuresOnly || options.suggestModels;
        const pdg::PlacementRequest planRequest =
            makeRequest(plan, calibrationCase);
        pdg::PlacementRequest calibratedRequest = planRequest;
        if (!withoutStageModel)
        {
            if (plan.summary().residentRegions != 1U)
                throw std::invalid_argument("single-model calibration case has "
                                            "multiple resident regions: " +
                                            calibrationCase.id);
            const pdg::PlacementRegionCalibration calibration{
                .residentRegion = 0U, .model = calibrationCase.model};
            if (!pdg::applyPlacementRegionCalibrations(
                    plan, *profile, std::span(&calibration, 1U),
                    calibratedRequest))
                throw std::invalid_argument("calibration case references an "
                                            "unknown embedded stage model: " +
                                            calibrationCase.model);
        }
        const pdg::PlacementEstimate estimate =
            pdg::evaluatePlacement(plan, calibratedRequest, coefficients);
        const pdg::PlanPlacementEstimate planEstimate =
            pdg::evaluatePlanPlacement(plan, calibratedRequest, coefficients);
        const pdg::PlacementChoice measured =
            calibrationCase.deviceSeconds < calibrationCase.hostSeconds
                ? pdg::PlacementChoice::Device
                : pdg::PlacementChoice::Host;
        if (options.suggestModels)
        {
            const double measuredDeltaNanoseconds =
                (calibrationCase.deviceSeconds - calibrationCase.hostSeconds) *
                1'000'000'000.0;
            modelSamples[calibrationCase.model].emplace_back(
                static_cast<double>(calibrationCase.inputPoints),
                measuredDeltaNanoseconds - estimate.device.totalNanoseconds);
            continue;
        }
        if (!options.featuresOnly)
        {
            ++total;
            if (planEstimate.choice == measured)
                ++correct;
        }
        const std::size_t hostToDeviceBytes =
            options.featuresOnly ? estimate.hostToDeviceBytes
                                 : planEstimate.hostToDeviceBytes;
        const std::size_t deviceToHostBytes =
            options.featuresOnly ? estimate.deviceToHostBytes
                                 : planEstimate.deviceToHostBytes;
        const std::size_t packingBytes = options.featuresOnly
                                             ? estimate.packingBytes
                                             : planEstimate.packingBytes;
        const std::size_t indexBuildBytes = options.featuresOnly
                                                ? estimate.indexBuildBytes
                                                : planEstimate.indexBuildBytes;
        const std::size_t synchronizationCount =
            options.featuresOnly ? estimate.synchronizationCount
                                 : planEstimate.synchronizationCount;
        const double hostNanoseconds =
            options.featuresOnly
                ? estimate.host.totalNanoseconds
                : planEstimate.allHostPlacement.totalNanoseconds;
        const double selectedNanoseconds =
            options.featuresOnly
                ? estimate.device.totalNanoseconds
                : planEstimate.selectedPlacement.totalNanoseconds;
        std::cout << calibrationCase.id << '\t' << calibrationCase.model << '\t'
                  << calibrationCase.inputPoints << '\t' << hostToDeviceBytes
                  << '\t' << deviceToHostBytes << '\t' << packingBytes << '\t'
                  << indexBuildBytes << '\t' << synchronizationCount << '\t'
                  << hostNanoseconds / 1'000'000'000.0 << '\t'
                  << selectedNanoseconds / 1'000'000'000.0;
        if (!options.featuresOnly)
            std::cout << '\t' << choiceName(measured) << '\t'
                      << choiceName(planEstimate.choice) << '\t'
                      << (planEstimate.choice == measured ? "match" : "MISS");
        std::cout << '\n';
    }
    if (options.suggestModels)
    {
        std::cout << std::setprecision(12);
        for (const auto& [name, samples] : modelSamples)
        {
            double intercept = 0.0;
            double slope = 0.0;
            if (samples.size() == 1U)
                slope = samples.front().second / samples.front().first;
            else
            {
                double sumX = 0.0;
                double sumY = 0.0;
                double sumXX = 0.0;
                double sumXY = 0.0;
                for (const auto& [points, residual] : samples)
                {
                    sumX += points;
                    sumY += residual;
                    sumXX += points * points;
                    sumXY += points * residual;
                }
                const double count = static_cast<double>(samples.size());
                const double denominator = count * sumXX - sumX * sumX;
                if (denominator == 0.0)
                    throw std::invalid_argument(
                        "placement model calibration has duplicate counts: " +
                        name);
                slope = (count * sumXY - sumX * sumY) / denominator;
                intercept = (sumY - slope * sumX) / count;
            }
            std::cout << name << '\t' << (intercept < 0.0 ? -intercept : 0.0)
                      << '\t' << (intercept > 0.0 ? intercept : 0.0) << '\t'
                      << (slope < 0.0 ? -slope : 0.0) << '\t'
                      << (slope > 0.0 ? slope : 0.0) << '\n';
        }
        return 0;
    }
    if (options.featuresOnly)
        return 0;
    const double accuracy =
        total == 0U ? 0.0
                    : static_cast<double>(correct) / static_cast<double>(total);
    std::cout << "accuracy\t" << correct << '/' << total << '\t' << accuracy
              << '\n';
    if (accuracy < minimumAccuracy)
        return 2;
    return 0;
}
} // unnamed namespace

int main(int argc, char** argv)
{
    try
    {
        return run(parseOptions(argc, argv));
    }
    catch (const std::exception& error)
    {
        std::cerr << "pdg_placement_audit: " << error.what() << '\n';
        return 1;
    }
}
