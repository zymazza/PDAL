#include <pdg/Plan.hpp>
#include <pdg/stages/Crop.hpp>
#include <pdg/stages/Range.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>
#include <utility>

namespace pdg
{

namespace
{
using Json = nlohmann::json;

bool contains(const std::vector<DimensionId>& values, DimensionId value)
{
    return std::find(values.begin(), values.end(), value) != values.end();
}

void appendUnique(std::vector<DimensionId>& values, DimensionId value)
{
    if (!contains(values, value))
        values.push_back(value);
}

void appendUnique(std::vector<DimensionId>& values,
                  const std::vector<DimensionId>& additions)
{
    for (DimensionId value : additions)
        appendUnique(values, value);
}

void eraseDimensions(std::vector<DimensionId>& values,
                     const std::vector<DimensionId>& removed)
{
    std::erase_if(values,
                  [&](DimensionId value) { return contains(removed, value); });
}

std::string trim(std::string_view value)
{
    std::size_t begin = 0;
    while (begin < value.size() &&
           std::isspace(static_cast<unsigned char>(value[begin])))
        ++begin;
    std::size_t end = value.size();
    while (end > begin &&
           std::isspace(static_cast<unsigned char>(value[end - 1])))
        --end;
    return std::string(value.substr(begin, end - begin));
}

bool validTag(std::string_view tag)
{
    if (tag.empty() || !std::isalpha(static_cast<unsigned char>(tag.front())))
        return false;
    return std::all_of(tag.begin() + 1, tag.end(),
                       [](char character)
                       {
                           const unsigned char value =
                               static_cast<unsigned char>(character);
                           return std::isalnum(value) || character == '_';
                       });
}

bool startsWith(std::string_view value, std::string_view prefix)
{
    return value.starts_with(prefix);
}

std::string lowercase(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](char character)
                   {
                       return static_cast<char>(
                           std::tolower(static_cast<unsigned char>(character)));
                   });
    return text;
}

std::string inferredLasType(std::string_view filename, StageRole role)
{
    const std::string extension =
        lowercase(std::filesystem::path(filename).extension().string());
    if (extension == ".las")
        return role == StageRole::Reader ? "readers.las" : "writers.las";
    return role == StageRole::Reader ? "readers.unknown" : "writers.unknown";
}

bool isUncompressedLasFilename(std::string_view filename)
{
    return lowercase(std::filesystem::path(filename).extension().string()) ==
           ".las";
}

bool hasOnlyOptions(const Json& node,
                    std::initializer_list<std::string_view> supported)
{
    for (const auto& [name, value] : node.items())
    {
        (void)value;
        if (std::find(supported.begin(), supported.end(), name) ==
            supported.end())
            return false;
    }
    return true;
}

StageRole roleFor(std::string_view type, std::size_t index, std::size_t last)
{
    if (startsWith(type, "readers."))
        return StageRole::Reader;
    if (startsWith(type, "writers."))
        return StageRole::Writer;
    if (!type.empty())
        return StageRole::Filter;
    return (index == 0 || index != last) ? StageRole::Reader
                                         : StageRole::Writer;
}

std::string requireString(const Json& value, std::string_view field)
{
    if (!value.is_string())
        throw PlanError("pipeline field '" + std::string(field) +
                        "' must be a string");
    return value.get<std::string>();
}

std::vector<std::string> ferrySpecifications(const Json& node)
{
    const auto position = node.find("dimensions");
    if (position == node.end() || position->is_null())
        return {};

    std::vector<std::string> specifications;
    const auto append = [&](const Json& value)
    {
        const std::string text = requireString(value, "dimensions");
        std::size_t begin = 0;
        while (begin <= text.size())
        {
            const std::size_t comma = text.find(',', begin);
            const std::size_t end =
                comma == std::string::npos ? text.size() : comma;
            const std::string item =
                trim(std::string_view(text).substr(begin, end - begin));
            if (item.empty())
                throw PlanError("filters.ferry contains an empty dimension "
                                "mapping");
            specifications.push_back(item);
            if (comma == std::string::npos)
                break;
            begin = comma + 1;
        }
    };

    if (position->is_array())
        for (const Json& value : *position)
            append(value);
    else
        append(*position);
    return specifications;
}

std::vector<std::string> assignSpecifications(const Json& node)
{
    const auto position = node.find("value");
    if (position == node.end() || position->is_null())
        return {};

    std::vector<std::string> specifications;
    const auto append = [&](const Json& value)
    { specifications.push_back(requireString(value, "value")); };
    if (position->is_array())
        for (const Json& value : *position)
            append(value);
    else
        append(*position);
    return specifications;
}

std::vector<std::string> rangeSpecifications(const Json& node)
{
    const auto position = node.find("limits");
    if (position == node.end() || position->is_null())
        return {};

    std::vector<std::string> specifications;
    const auto append = [&](const Json& value)
    { specifications.push_back(requireString(value, "limits")); };
    if (position->is_array())
        for (const Json& value : *position)
            append(value);
    else
        append(*position);
    return specifications;
}

std::string cropBounds(const Json& node)
{
    const auto position = node.find("bounds");
    if (position == node.end() || !position->is_string())
        throw PlanError(
            "filters.crop native execution requires one bounds string");
    return position->get<std::string>();
}

bool cropOutside(const Json& node)
{
    const auto position = node.find("outside");
    if (position == node.end())
        return false;
    if (!position->is_boolean())
        throw PlanError("filters.crop outside must be a boolean");
    return position->get<bool>();
}

FerryProgram compileFerry(const Json& node, DimensionRegistry& dimensions,
                          StageDescriptor& descriptor)
{
    FerryProgram program;
    std::set<std::uint32_t> destinations;
    for (const std::string& specification : ferrySpecifications(node))
    {
        const std::size_t separator = specification.find('=');
        if (separator == std::string::npos)
            throw PlanError("invalid filters.ferry mapping '" + specification +
                            "'; expected source=>destination");
        std::string sourceName =
            trim(std::string_view(specification).substr(0, separator));
        std::string destinationName =
            trim(std::string_view(specification).substr(separator + 1));
        if (!destinationName.empty() && destinationName.front() == '>')
        {
            destinationName.erase(destinationName.begin());
            destinationName = trim(destinationName);
        }
        if (destinationName.empty() ||
            destinationName.find('=') != std::string::npos)
            throw PlanError("invalid filters.ferry mapping '" + specification +
                            "'");

        const DimensionDefinition* source = nullptr;
        if (!sourceName.empty())
        {
            source = dimensions.find(sourceName);
            if (!source)
                throw PlanError("filters.ferry source dimension does not "
                                "exist: " +
                                sourceName);
        }

        const DimensionDefinition* destination =
            dimensions.find(destinationName);
        const bool destinationCreated = !destination;
        if (!destination)
            destination = &dimensions.registerCustom(
                destinationName, source ? source->type : DimensionType::Double);
        if (source && source->id == destination->id)
            throw PlanError(
                "filters.ferry cannot copy a dimension to itself: " +
                sourceName);
        if (!destinations.insert(destination->id.value()).second)
            throw PlanError("filters.ferry has duplicate destination: " +
                            destinationName);

        program.copies.push_back({source != nullptr,
                                  source ? source->id : DimensionId{},
                                  destination->id, destinationCreated});
        if (source)
            appendUnique(descriptor.reads, source->id);
        if (!destinationCreated)
            appendUnique(descriptor.reads, destination->id);
        appendUnique(descriptor.writes, destination->id);
    }
    const DimensionId x(StandardDimension::X);
    const DimensionId y(StandardDimension::Y);
    const DimensionId z(StandardDimension::Z);
    descriptor.mutatesCoordinates = contains(descriptor.writes, x) ||
                                    contains(descriptor.writes, y) ||
                                    contains(descriptor.writes, z);
    return program;
}

AssignProgram compileAssign(const Json& node, DimensionRegistry& dimensions,
                            StageDescriptor& descriptor)
{
    AssignProgram program;
    try
    {
        const std::vector<std::string> specifications =
            assignSpecifications(node);
        program = compileAssignments(specifications, dimensions);
    }
    catch (const ExpressionError& error)
    {
        throw PlanError(std::string("invalid filters.assign expression: ") +
                        error.what());
    }

    descriptor.reads = program.reads;
    descriptor.writes = program.writes;
    const DimensionId x(StandardDimension::X);
    const DimensionId y(StandardDimension::Y);
    const DimensionId z(StandardDimension::Z);
    descriptor.mutatesCoordinates = contains(descriptor.writes, x) ||
                                    contains(descriptor.writes, y) ||
                                    contains(descriptor.writes, z);
    return program;
}

PredicateProgram compileExpression(const Json& node,
                                   DimensionRegistry& dimensions,
                                   StageDescriptor& descriptor)
{
    const auto position = node.find("expression");
    if (position == node.end() || !position->is_string())
        throw PlanError(
            "filters.expression native execution requires one expression");
    PredicateProgram program;
    try
    {
        program = compilePredicate(position->get<std::string>(), dimensions);
    }
    catch (const ExpressionError& error)
    {
        throw PlanError(std::string("invalid filters.expression predicate: ") +
                        error.what());
    }
    descriptor.reads = program.reads;
    descriptor.preservesOrder = true;
    return program;
}

PredicateProgram compileRange(const Json& node, DimensionRegistry& dimensions,
                              StageDescriptor& descriptor)
{
    PredicateProgram program;
    try
    {
        program = compileRangePredicate(rangeSpecifications(node), dimensions);
    }
    catch (const ExpressionError& error)
    {
        throw PlanError(std::string("invalid filters.range limits: ") +
                        error.what());
    }
    descriptor.reads = program.reads;
    descriptor.preservesOrder = true;
    return program;
}

PredicateProgram compileCrop(const Json& node, DimensionRegistry& dimensions,
                             StageDescriptor& descriptor)
{
    PredicateProgram program;
    try
    {
        program = compileCropPredicate(cropBounds(node), cropOutside(node),
                                       dimensions);
    }
    catch (const ExpressionError& error)
    {
        throw PlanError(std::string("invalid filters.crop bounds: ") +
                        error.what());
    }
    descriptor.reads = program.reads;
    descriptor.preservesOrder = true;
    return program;
}

std::vector<std::size_t>
specifiedInputs(const Json& node,
                const std::unordered_map<std::string, std::size_t>& tags)
{
    const auto position = node.find("inputs");
    if (position == node.end() || position->is_null())
        return {};
    std::vector<std::size_t> inputs;
    const auto append = [&](const Json& value)
    {
        const std::string tag = requireString(value, "inputs");
        const auto found = tags.find(tag);
        if (found == tags.end())
            throw PlanError("pipeline input references an undefined tag: " +
                            tag);
        inputs.push_back(found->second);
    };
    if (position->is_array())
        for (const Json& value : *position)
            append(value);
    else
        append(*position);
    return inputs;
}

std::string stageTag(const Json& node)
{
    const auto position = node.find("tag");
    if (position == node.end() || position->is_null())
        return {};
    const std::string tag = requireString(*position, "tag");
    if (!validTag(tag))
        throw PlanError("invalid pipeline stage tag: " + tag);
    return tag;
}

std::size_t physicalBytes(const DimensionDefinition& definition)
{
    const DimensionId x(StandardDimension::X);
    const DimensionId y(StandardDimension::Y);
    const DimensionId z(StandardDimension::Z);
    if (definition.id == x || definition.id == y || definition.id == z)
        return sizeof(std::int32_t);
    return dimensionTypeSize(definition.type);
}

void finishPlan(std::vector<PlannedStage>& stages,
                DimensionRegistry& dimensions, PlanSummary& summary)
{
    for (const PlannedStage& stage : stages)
    {
        appendUnique(summary.touchedDimensions, stage.descriptor.reads);
        appendUnique(summary.touchedDimensions, stage.descriptor.writes);
        summary.maximumRadius =
            std::max(summary.maximumRadius, stage.descriptor.maximumRadius);
    }

    for (PlannedStage& stage : stages)
    {
        if (stage.role == StageRole::Reader)
            stage.descriptor.writes = summary.touchedDimensions;
        else if (stage.role == StageRole::Writer)
            stage.descriptor.reads = summary.touchedDimensions;
    }

    std::vector<std::vector<std::size_t>> consumers(stages.size());
    for (const PlannedStage& stage : stages)
        for (std::size_t input : stage.inputs)
            consumers.at(input).push_back(stage.id);

    for (std::size_t reverse = stages.size(); reverse-- > 0;)
    {
        PlannedStage& stage = stages[reverse];
        for (std::size_t consumer : consumers[stage.id])
            appendUnique(stage.liveAfter, stages[consumer].liveBefore);
        stage.liveBefore = stage.liveAfter;
        eraseDimensions(stage.liveBefore, stage.descriptor.writes);
        appendUnique(stage.liveBefore, stage.descriptor.reads);
    }

    for (const PlannedStage& stage : stages)
        for (std::size_t input : stage.inputs)
            if (stages[input].preferredResidency != stage.preferredResidency)
                ++summary.hostDeviceTransfers;

    for (DimensionId id : summary.touchedDimensions)
        summary.bytesPerPoint += physicalBytes(dimensions.require(id));
}
} // unnamed namespace

Plan::Plan(std::vector<PlannedStage> stages, PlanSummary summary)
    : m_stages(std::move(stages)), m_summary(std::move(summary))
{
}

const std::vector<PlannedStage>& Plan::stages() const noexcept
{
    return m_stages;
}

const PlanSummary& Plan::summary() const noexcept
{
    return m_summary;
}

std::size_t Plan::estimatedDeviceBytes(std::size_t pointCapacity) const
{
    if (m_summary.bytesPerPoint &&
        pointCapacity >
            std::numeric_limits<std::size_t>::max() / m_summary.bytesPerPoint)
        throw std::overflow_error("pipeline device-memory estimate overflows");
    return pointCapacity * m_summary.bytesPerPoint;
}

Plan compilePipeline(std::string_view text, DimensionRegistry& dimensions,
                     PlannerOptions options)
{
    Json root;
    try
    {
        root = Json::parse(text, nullptr, true, true);
    }
    catch (const Json::parse_error& error)
    {
        throw PlanError(std::string("invalid pipeline JSON: ") + error.what());
    }

    const Json* pipeline = nullptr;
    if (root.is_array())
        pipeline = &root;
    else if (root.is_object())
    {
        const auto position = root.find("pipeline");
        if (position != root.end())
            pipeline = &*position;
    }
    if (!pipeline || !pipeline->is_array())
        throw PlanError("pipeline root must be an array or contain a pipeline "
                        "array");
    if (pipeline->empty())
        throw PlanError("pipeline must contain at least one stage");

    std::vector<PlannedStage> stages;
    std::vector<std::size_t> frontier;
    std::unordered_map<std::string, std::size_t> tags;
    PlanSummary summary;
    summary.allStagesNative = true;
    const std::size_t last = pipeline->size() - 1;

    for (std::size_t index = 0; index < pipeline->size(); ++index)
    {
        const Json& sourceNode = pipeline->at(index);
        Json node;
        std::string filename;
        std::string type;
        if (sourceNode.is_string())
            filename = sourceNode.get<std::string>();
        else if (sourceNode.is_object())
        {
            node = sourceNode;
            if (const auto position = node.find("type");
                position != node.end() && !position->is_null())
                type = requireString(*position, "type");
            if (const auto position = node.find("filename");
                position != node.end() && !position->is_null())
                filename = requireString(*position, "filename");
        }
        else
            throw PlanError("pipeline stages must be strings or objects");

        PlannedStage stage;
        stage.id = stages.size();
        stage.tag = sourceNode.is_object() ? stageTag(node) : std::string{};
        if (!stage.tag.empty() && tags.contains(stage.tag))
            throw PlanError("duplicate pipeline stage tag: " + stage.tag);
        stage.role = roleFor(type, index, last);
        if (type.empty())
            type = inferredLasType(filename, stage.role);
        stage.descriptor.type = type;

        const std::vector<std::size_t> explicitInputs =
            sourceNode.is_object() ? specifiedInputs(node, tags)
                                   : std::vector<std::size_t>{};
        if (stage.role == StageRole::Reader)
        {
            if (!explicitInputs.empty())
                throw PlanError("reader stages cannot specify inputs");
        }
        else
        {
            stage.inputs = explicitInputs.empty() ? frontier : explicitInputs;
            if (stage.inputs.empty())
                throw PlanError("non-reader stage has no input");
        }

        if (stage.role == StageRole::Reader || stage.role == StageRole::Writer)
        {
            stage.descriptor.kind = StageKind::Cpu;
            stage.preferredResidency = MemoryKind::Host;
            const bool supportedOptions =
                hasOnlyOptions(node, {"type", "filename", "tag", "inputs"});
            stage.native = (type == "readers.las" || type == "writers.las") &&
                           !filename.empty() &&
                           isUncompressedLasFilename(filename) &&
                           supportedOptions;
            stage.payload = FileStagePlan{filename};
        }
        else if (type == "filters.ferry")
        {
            stage.descriptor.kind = StageKind::Pointwise;
            stage.preferredResidency = MemoryKind::Device;
            const bool supportedOptions =
                hasOnlyOptions(node, {"type", "tag", "inputs", "dimensions"});
            if (supportedOptions)
            {
                stage.payload =
                    compileFerry(node, dimensions, stage.descriptor);
                stage.native = true;
            }
            else
                stage.payload = FallbackStagePlan{sourceNode.dump()};
        }
        else if (type == "filters.assign")
        {
            stage.descriptor.kind = StageKind::Pointwise;
            const bool supportedOptions =
                hasOnlyOptions(node, {"type", "tag", "inputs", "value"});
            if (supportedOptions)
            {
                stage.payload =
                    compileAssign(node, dimensions, stage.descriptor);
                stage.preferredResidency =
                    assignSupportsExactDevice(
                        std::get<AssignProgram>(stage.payload))
                        ? MemoryKind::Device
                        : MemoryKind::Host;
                stage.native = true;
            }
            else
            {
                stage.preferredResidency = MemoryKind::Host;
                stage.payload = FallbackStagePlan{sourceNode.dump()};
            }
        }
        else if (type == "filters.expression")
        {
            stage.descriptor.kind = StageKind::Split;
            const bool supportedOptions =
                hasOnlyOptions(node, {"type", "tag", "inputs", "expression"}) &&
                node.contains("expression") &&
                node.at("expression").is_string();
            if (supportedOptions)
            {
                stage.payload =
                    compileExpression(node, dimensions, stage.descriptor);
                stage.preferredResidency =
                    predicateSupportsExactDevice(
                        std::get<PredicateProgram>(stage.payload))
                        ? MemoryKind::Device
                        : MemoryKind::Host;
                stage.native = true;
            }
            else
            {
                stage.preferredResidency = MemoryKind::Host;
                stage.payload = FallbackStagePlan{sourceNode.dump()};
            }
        }
        else if (type == "filters.range")
        {
            stage.descriptor.kind = StageKind::Split;
            const bool supportedOptions =
                hasOnlyOptions(node, {"type", "tag", "inputs", "limits"}) &&
                node.contains("limits") &&
                (node.at("limits").is_string() ||
                 (node.at("limits").is_array() &&
                  std::all_of(node.at("limits").begin(),
                              node.at("limits").end(), [](const Json& value)
                              { return value.is_string(); })));
            if (supportedOptions)
            {
                stage.payload =
                    compileRange(node, dimensions, stage.descriptor);
                stage.preferredResidency =
                    predicateSupportsExactDevice(
                        std::get<PredicateProgram>(stage.payload))
                        ? MemoryKind::Device
                        : MemoryKind::Host;
                stage.native = true;
            }
            else
            {
                stage.preferredResidency = MemoryKind::Host;
                stage.payload = FallbackStagePlan{sourceNode.dump()};
            }
        }
        else if (type == "filters.crop")
        {
            stage.descriptor.kind = StageKind::Split;
            const bool supportedOptions =
                hasOnlyOptions(
                    node, {"type", "tag", "inputs", "bounds", "outside"}) &&
                node.contains("bounds") && node.at("bounds").is_string() &&
                (!node.contains("outside") || node.at("outside").is_boolean());
            if (supportedOptions)
            {
                stage.payload = compileCrop(node, dimensions, stage.descriptor);
                stage.preferredResidency =
                    predicateSupportsExactDevice(
                        std::get<PredicateProgram>(stage.payload))
                        ? MemoryKind::Device
                        : MemoryKind::Host;
                stage.native = true;
            }
            else
            {
                stage.preferredResidency = MemoryKind::Host;
                stage.payload = FallbackStagePlan{sourceNode.dump()};
            }
        }
        else
        {
            stage.descriptor.kind = StageKind::Cpu;
            stage.preferredResidency = MemoryKind::Host;
            stage.payload = FallbackStagePlan{sourceNode.dump()};
        }

        if (!stage.native)
        {
            summary.allStagesNative = false;
            summary.fallbackReasons.push_back("stage " +
                                              std::to_string(stage.id) +
                                              " is not native: " + type);
            if (options.strict)
                throw PlanError(summary.fallbackReasons.back());
        }

        stages.push_back(std::move(stage));
        if (!stages.back().tag.empty())
            tags.emplace(stages.back().tag, stages.back().id);
        if (stages.back().role == StageRole::Reader)
            frontier.push_back(stages.back().id);
        else
            frontier = {stages.back().id};
    }

    finishPlan(stages, dimensions, summary);
    return Plan(std::move(stages), std::move(summary));
}

} // namespace pdg
