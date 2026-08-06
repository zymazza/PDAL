#include <pdg/Hybrid.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <string_view>

namespace pdg
{

namespace
{
using Json = nlohmann::json;

bool hasOnlyKeys(const Json& stage,
                 std::initializer_list<std::string_view> supported)
{
    for (const auto& [name, value] : stage.items())
    {
        (void)value;
        if (std::find(supported.begin(), supported.end(), name) ==
            supported.end())
            return false;
    }
    return true;
}

bool stringOrStringArray(const Json& value)
{
    if (value.is_string())
        return true;
    if (!value.is_array())
        return false;
    return std::all_of(value.begin(), value.end(),
                       [](const Json& item) { return item.is_string(); });
}

bool eligiblePointStage(const Json& stage)
{
    if (!stage.is_object())
        return false;
    const auto type = stage.find("type");
    if (type == stage.end() || !type->is_string())
        return false;

    const std::string stageType = type->get<std::string>();
    if (stageType == "filters.assign")
    {
        if (!hasOnlyKeys(stage, {"type", "value"}))
            return false;
        const auto value = stage.find("value");
        return value == stage.end() || stringOrStringArray(*value);
    }
    if (stageType == "filters.ferry")
    {
        if (!hasOnlyKeys(stage, {"type", "dimensions"}))
            return false;
        const auto dimensions = stage.find("dimensions");
        return dimensions == stage.end() || stringOrStringArray(*dimensions);
    }
    if (stageType == "filters.expression")
    {
        if (!hasOnlyKeys(stage, {"type", "expression"}))
            return false;
        const auto expression = stage.find("expression");
        return expression != stage.end() && expression->is_string();
    }
    if (stageType == "filters.range")
    {
        if (!hasOnlyKeys(stage, {"type", "limits"}))
            return false;
        const auto limits = stage.find("limits");
        return limits != stage.end() && stringOrStringArray(*limits);
    }
    if (stageType == "filters.crop")
    {
        if (!hasOnlyKeys(stage, {"type", "bounds", "outside"}))
            return false;
        const auto bounds = stage.find("bounds");
        const auto outside = stage.find("outside");
        return bounds != stage.end() && bounds->is_string() &&
               (outside == stage.end() || outside->is_boolean());
    }
    return false;
}

bool startsWith(std::string_view value, std::string_view prefix)
{
    return value.starts_with(prefix);
}

std::string lowercase(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char character)
                   { return static_cast<char>(std::tolower(character)); });
    return value;
}

bool endsWith(std::string_view value, std::string_view suffix)
{
    return value.size() >= suffix.size() && value.ends_with(suffix);
}

bool knownStableReader(std::string_view type)
{
    return type == "readers.las" || type == "readers.bpf" ||
           type == "readers.ply" || type == "readers.pcd" ||
           type == "readers.text";
}

bool knownStableReaderFilename(std::string filename)
{
    filename = lowercase(std::move(filename));
    if (endsWith(filename, ".copc.laz"))
        return false;
    return endsWith(filename, ".las") || endsWith(filename, ".laz") ||
           endsWith(filename, ".bpf") || endsWith(filename, ".ply") ||
           endsWith(filename, ".pcd") || endsWith(filename, ".txt") ||
           endsWith(filename, ".csv");
}

bool exactModeWriter(std::string_view type)
{
    return type == "writers.las";
}

bool exactModeWriterFilename(std::string filename)
{
    filename = lowercase(std::move(filename));
    return endsWith(filename, ".las");
}
} // unnamed namespace

HybridPipelineRewrite rewriteHybridPipeline(std::string_view text)
{
    Json root;
    try
    {
        root = Json::parse(text, nullptr, true, true);
    }
    catch (const Json::parse_error& error)
    {
        throw std::invalid_argument(std::string("invalid pipeline JSON: ") +
                                    error.what());
    }

    Json* pipeline = nullptr;
    if (root.is_array())
        pipeline = &root;
    else if (root.is_object())
    {
        const auto position = root.find("pipeline");
        if (position != root.end())
            pipeline = &*position;
    }
    if (!pipeline || !pipeline->is_array())
        throw std::invalid_argument(
            "pipeline root must be an array or contain a pipeline array");

    HybridPipelineRewrite result;
    Json rewritten = Json::array();
    bool inputOrderProven = false;
    bool singleKnownStableReader = false;
    bool exactWriter = false;
    bool linear = true;
    std::size_t readerCount = 0;
    std::size_t writerCount = 0;
    std::size_t index = 0;
    while (index < pipeline->size())
    {
        if (!eligiblePointStage(pipeline->at(index)))
        {
            const Json& stage = pipeline->at(index);
            if (stage.is_object())
            {
                if (stage.contains("tag") || stage.contains("inputs"))
                    linear = false;
                const auto type = stage.find("type");
                if (type != stage.end() && type->is_string())
                {
                    const std::string name = type->get<std::string>();
                    if (startsWith(name, "readers."))
                    {
                        ++readerCount;
                        const bool stable = knownStableReader(name);
                        singleKnownStableReader = stable && readerCount == 1U;
                        inputOrderProven = singleKnownStableReader;
                    }
                    else if (name == "filters.sort")
                        inputOrderProven = true;
                    else if (startsWith(name, "writers."))
                    {
                        ++writerCount;
                        exactWriter =
                            writerCount == 1U && exactModeWriter(name);
                    }
                }
                else
                    linear = false;
            }
            else if (stage.is_string())
            {
                if (index == 0U)
                {
                    ++readerCount;
                    singleKnownStableReader =
                        knownStableReaderFilename(stage.get<std::string>());
                    inputOrderProven = singleKnownStableReader;
                }
                else if (index + 1U == pipeline->size())
                {
                    ++writerCount;
                    exactWriter =
                        exactModeWriterFilename(stage.get<std::string>());
                }
                else
                {
                    linear = false;
                    inputOrderProven = false;
                }
            }
            else
                linear = false;
            rewritten.push_back(pipeline->at(index));
            ++index;
            continue;
        }

        if (!inputOrderProven)
            result.hasUnstableInputOrderRegion = true;
        Json region = Json::array();
        while (index < pipeline->size() &&
               eligiblePointStage(pipeline->at(index)))
        {
            region.push_back(pipeline->at(index));
            ++index;
        }
        result.fusedStages += region.size();
        ++result.pointProgramRegions;
        rewritten.push_back(
            {{"type", HybridPointProgramStage}, {"program", region.dump()}});
    }

    *pipeline = std::move(rewritten);
    result.json = root.dump();
    result.linearPipeline = linear && readerCount == 1U && writerCount <= 1U;
    result.standardModeRewriteIsExact =
        result.linearPipeline && singleKnownStableReader && writerCount == 1U &&
        exactWriter && !result.hasUnstableInputOrderRegion;
    return result;
}

} // namespace pdg
