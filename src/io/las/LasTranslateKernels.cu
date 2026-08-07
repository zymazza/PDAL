#include <pdg/Compaction.hpp>
#include <pdg/Cuda.hpp>
#include <pdg/Memory.hpp>
#include <pdg/PointBatch.hpp>
#include <pdg/io/LasCuda.hpp>
#include <pdg/io/LasPointProgram.hpp>
#include <pdg/io/LasTranslateCuda.hpp>

#include <nvtx3/nvToolsExt.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace pdg::las
{

namespace
{
static_assert(std::endian::native == std::endian::little,
              "PDG v1 supports little-endian x86_64 hosts only");
static_assert(sizeof(unsigned long long) == sizeof(std::uint64_t));

constexpr std::size_t OutputHeaderBytes = 375;
constexpr std::size_t OutputPointBytes = 36;
constexpr double OutputScale = 0.01;
constexpr int BlockSize = 256;

class NvtxRange
{
public:
    explicit NvtxRange(const char* name)
    {
        nvtxRangePushA(name);
    }

    ~NvtxRange()
    {
        nvtxRangePop();
    }
};

struct RawSummary
{
    std::int32_t minimum[3];
    std::int32_t maximum[3];
    unsigned long long returns[15];
};

struct HostSummary
{
    bool populated = false;
    std::array<double, 3> minimum{};
    std::array<double, 3> maximum{};
    std::array<std::uint64_t, 15> returns{};

    void merge(const RawSummary& other, bool hasPoints)
    {
        if (hasPoints && !populated)
        {
            for (std::size_t axis = 0; axis < 3; ++axis)
            {
                minimum[axis] =
                    static_cast<double>(other.minimum[axis]) * OutputScale;
                maximum[axis] =
                    static_cast<double>(other.maximum[axis]) * OutputScale;
            }
            populated = true;
        }
        else if (hasPoints)
        {
            for (std::size_t axis = 0; axis < 3; ++axis)
            {
                minimum[axis] = std::min(
                    minimum[axis],
                    static_cast<double>(other.minimum[axis]) * OutputScale);
                maximum[axis] = std::max(
                    maximum[axis],
                    static_cast<double>(other.maximum[axis]) * OutputScale);
            }
        }
        for (std::size_t index = 0; index < returns.size(); ++index)
            returns[index] += static_cast<std::uint64_t>(other.returns[index]);
    }
};

template <typename T>
void write(std::span<std::byte> bytes, std::size_t offset, T value)
{
    if (offset > bytes.size() || bytes.size() - offset < sizeof(T))
        throw Error("CUDA LAS translation exceeded its output buffer");
    std::memcpy(bytes.data() + offset, &value, sizeof(T));
}

void writeString(std::span<std::byte> bytes, std::size_t offset,
                 std::size_t length, std::string_view value)
{
    if (offset > bytes.size() || bytes.size() - offset < length)
        throw Error("CUDA LAS translation exceeded its output header");
    const std::size_t copied = std::min(length, value.size());
    std::memcpy(bytes.data() + offset, value.data(), copied);
}

void writeHeader(std::span<std::byte> output, std::uint64_t pointCount,
                 const HostSummary& summary,
                 const DefaultTranslationMetadata& metadata)
{
    writeString(output, 0, 4, "LASF");
    write<std::uint16_t>(output, 6, 1U << 4U);
    write<std::uint8_t>(output, 24, 1);
    write<std::uint8_t>(output, 25, 4);
    writeString(output, 26, 32, "PDAL");
    writeString(output, 58, 32, metadata.softwareId);
    write(output, 90, metadata.creationDayOfYear);
    write(output, 92, metadata.creationYear);
    write<std::uint16_t>(output, 94, OutputHeaderBytes);
    write<std::uint32_t>(output, 96, OutputHeaderBytes);
    write<std::uint8_t>(output, 104, 7);
    write<std::uint16_t>(output, 105, OutputPointBytes);
    for (std::size_t axis = 0; axis < 3; ++axis)
    {
        write(output, 131 + axis * sizeof(double), OutputScale);
        write<double>(output, 155 + axis * sizeof(double), 0.0);
        const double minimum = summary.populated ? summary.minimum[axis] : 0.0;
        const double maximum = summary.populated ? summary.maximum[axis] : 0.0;
        write(output, 179 + axis * 16U, maximum);
        write(output, 187 + axis * 16U, minimum);
    }
    write(output, 247, pointCount);
    for (std::size_t index = 0; index < summary.returns.size(); ++index)
        write(output, 255 + index * sizeof(std::uint64_t),
              summary.returns[index]);
}

__device__ std::uint16_t loadLe16(const std::uint8_t* bytes)
{
    return static_cast<std::uint16_t>(bytes[0]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[1])
                                      << 8U);
}

__device__ std::int16_t loadLeSigned16(const std::uint8_t* bytes)
{
    const std::uint16_t value = loadLe16(bytes);
    if (value <= 0x7fffU)
        return static_cast<std::int16_t>(value);
    return static_cast<std::int16_t>(
        -1 - static_cast<std::int32_t>(0xffffU - value));
}

__device__ std::int32_t loadLe32(const std::uint8_t* bytes)
{
    const std::uint32_t value = static_cast<std::uint32_t>(bytes[0]) |
                                (static_cast<std::uint32_t>(bytes[1]) << 8U) |
                                (static_cast<std::uint32_t>(bytes[2]) << 16U) |
                                (static_cast<std::uint32_t>(bytes[3]) << 24U);
    if (value <= 0x7fffffffU)
        return static_cast<std::int32_t>(value);
    return -1 - static_cast<std::int32_t>(0xffffffffU - value);
}

__device__ void storeLe16(std::uint8_t* bytes, std::uint16_t value)
{
    bytes[0] = static_cast<std::uint8_t>(value);
    bytes[1] = static_cast<std::uint8_t>(value >> 8U);
}

__device__ void storeLeSigned16(std::uint8_t* bytes, std::int16_t value)
{
    storeLe16(bytes, static_cast<std::uint16_t>(value));
}

__device__ void storeLe32(std::uint8_t* bytes, std::int32_t signedValue)
{
    const std::uint32_t value = static_cast<std::uint32_t>(signedValue);
    bytes[0] = static_cast<std::uint8_t>(value);
    bytes[1] = static_cast<std::uint8_t>(value >> 8U);
    bytes[2] = static_cast<std::uint8_t>(value >> 16U);
    bytes[3] = static_cast<std::uint8_t>(value >> 24U);
}

template <std::size_t Length>
__device__ void copyBytes(std::uint8_t* output, const std::uint8_t* input)
{
#pragma unroll
    for (std::size_t index = 0; index < Length; ++index)
        output[index] = input[index];
}

template <std::size_t Length> __device__ void zeroBytes(std::uint8_t* output)
{
#pragma unroll
    for (std::size_t index = 0; index < Length; ++index)
        output[index] = 0;
}

__device__ std::int16_t legacyScanAngle(std::uint8_t encoded)
{
    const int rank = encoded <= 127U ? static_cast<int>(encoded)
                                     : static_cast<int>(encoded) - 256;
    const int scaled = rank * 500;
    return static_cast<std::int16_t>(scaled >= 0 ? (scaled + 1) / 3
                                                 : (scaled - 1) / 3);
}

__device__ void translatePoint(const std::uint8_t* input,
                               std::uint8_t inputFormat, std::uint8_t* output,
                               RawSummary* summary)
{
    const std::int32_t x = loadLe32(input);
    const std::int32_t y = loadLe32(input + 4);
    const std::int32_t z = loadLe32(input + 8);
    storeLe32(output, x);
    storeLe32(output + 4, y);
    storeLe32(output + 8, z);
    copyBytes<2>(output + 12, input + 12);

    std::uint8_t returnNumber;
    if (inputFormat <= 3)
    {
        const std::uint8_t returns = input[14];
        const std::uint8_t classification = input[15];
        returnNumber = returns & 0x07U;
        const std::uint8_t numberOfReturns = (returns >> 3U) & 0x07U;
        output[14] = static_cast<std::uint8_t>(
            returnNumber | static_cast<std::uint8_t>(numberOfReturns << 4U));
        std::uint8_t outputClassification = classification & 0x1fU;
        std::uint8_t overlap = 0;
        if (outputClassification == 12U)
        {
            outputClassification = 0;
            overlap = 1;
        }
        output[15] = static_cast<std::uint8_t>(
            ((classification >> 5U) & 0x01U) |
            (((classification >> 6U) & 0x01U) << 1U) |
            (((classification >> 7U) & 0x01U) << 2U) | (overlap << 3U) |
            (((returns >> 6U) & 0x01U) << 6U) |
            (((returns >> 7U) & 0x01U) << 7U));
        output[16] = outputClassification;
        output[17] = input[17];
        storeLeSigned16(output + 18, legacyScanAngle(input[16]));
        copyBytes<2>(output + 20, input + 18);
        if (inputFormat == 1 || inputFormat == 3)
            copyBytes<8>(output + 22, input + 20);
        else
            zeroBytes<8>(output + 22);
        const std::size_t colorOffset = inputFormat == 2   ? 20
                                        : inputFormat == 3 ? 28
                                                           : 0;
        if (colorOffset)
            copyBytes<6>(output + 30, input + colorOffset);
        else
            zeroBytes<6>(output + 30);
    }
    else
    {
        returnNumber = input[14] & 0x0fU;
        output[14] = input[14];
        output[15] = input[15];
        output[16] = input[16];
        output[17] = input[17];
        storeLeSigned16(output + 18, loadLeSigned16(input + 18));
        copyBytes<2>(output + 20, input + 20);
        copyBytes<8>(output + 22, input + 22);
        if (inputFormat == 7 || inputFormat == 8)
            copyBytes<6>(output + 30, input + 30);
        else
            zeroBytes<6>(output + 30);
    }

    atomicMin(summary->minimum, x);
    atomicMin(summary->minimum + 1, y);
    atomicMin(summary->minimum + 2, z);
    atomicMax(summary->maximum, x);
    atomicMax(summary->maximum + 1, y);
    atomicMax(summary->maximum + 2, z);
    if (returnNumber >= 1U && returnNumber <= 15U)
        atomicAdd(summary->returns + returnNumber - 1U, 1ULL);
}

__global__ void translateKernel(const std::uint8_t* input,
                                std::size_t inputStride,
                                std::uint8_t inputFormat,
                                std::size_t pointCount, std::uint8_t* output,
                                RawSummary* summary)
{
    const std::size_t thread = static_cast<std::size_t>(blockIdx.x) *
                                   static_cast<std::size_t>(blockDim.x) +
                               static_cast<std::size_t>(threadIdx.x);
    const std::size_t grid = static_cast<std::size_t>(blockDim.x) *
                             static_cast<std::size_t>(gridDim.x);
    for (std::size_t index = thread; index < pointCount; index += grid)
        translatePoint(input + index * inputStride, inputFormat,
                       output + index * OutputPointBytes, summary);
}

__global__ void summarizeReturnNumbersKernel(const std::uint8_t* values,
                                             std::size_t pointCount,
                                             RawSummary* summary)
{
    const std::size_t thread = static_cast<std::size_t>(blockIdx.x) *
                                   static_cast<std::size_t>(blockDim.x) +
                               static_cast<std::size_t>(threadIdx.x);
    const std::size_t grid = static_cast<std::size_t>(blockDim.x) *
                             static_cast<std::size_t>(gridDim.x);
    for (std::size_t index = thread; index < pointCount; index += grid)
    {
        const std::uint8_t value = values[index];
        if (value >= 1U && value <= 15U)
            atomicAdd(summary->returns + value - 1U, 1ULL);
    }
}

__global__ void initializeIndexesKernel(std::uint64_t* indexes,
                                        std::size_t pointCount)
{
    const std::size_t thread = static_cast<std::size_t>(blockIdx.x) *
                                   static_cast<std::size_t>(blockDim.x) +
                               static_cast<std::size_t>(threadIdx.x);
    const std::size_t grid = static_cast<std::size_t>(blockDim.x) *
                             static_cast<std::size_t>(gridDim.x);
    for (std::size_t index = thread; index < pointCount; index += grid)
        indexes[index] = index;
}

__global__ void gatherCanonicalRecordsKernel(const std::uint8_t* input,
                                             const std::uint64_t* indexes,
                                             std::size_t pointCount,
                                             std::uint8_t* output)
{
    const std::size_t thread = static_cast<std::size_t>(blockIdx.x) *
                                   static_cast<std::size_t>(blockDim.x) +
                               static_cast<std::size_t>(threadIdx.x);
    const std::size_t grid = static_cast<std::size_t>(blockDim.x) *
                             static_cast<std::size_t>(gridDim.x);
    for (std::size_t point = thread; point < pointCount; point += grid)
    {
        const std::uint8_t* source =
            input + static_cast<std::size_t>(indexes[point]) * OutputPointBytes;
        std::uint8_t* destination = output + point * OutputPointBytes;
        copyBytes<OutputPointBytes>(destination, source);
    }
}

__global__ void summarizeCanonicalRecordsKernel(const std::uint8_t* records,
                                                std::size_t pointCount,
                                                RawSummary* summary)
{
    const std::size_t thread = static_cast<std::size_t>(blockIdx.x) *
                                   static_cast<std::size_t>(blockDim.x) +
                               static_cast<std::size_t>(threadIdx.x);
    const std::size_t grid = static_cast<std::size_t>(blockDim.x) *
                             static_cast<std::size_t>(gridDim.x);
    for (std::size_t point = thread; point < pointCount; point += grid)
    {
        const std::uint8_t* record = records + point * OutputPointBytes;
        const std::int32_t x = loadLe32(record);
        const std::int32_t y = loadLe32(record + 4);
        const std::int32_t z = loadLe32(record + 8);
        atomicMin(summary->minimum, x);
        atomicMin(summary->minimum + 1, y);
        atomicMin(summary->minimum + 2, z);
        atomicMax(summary->maximum, x);
        atomicMax(summary->maximum + 1, y);
        atomicMax(summary->maximum + 2, z);
        const std::uint8_t returnNumber = record[14] & 0x0fU;
        if (returnNumber >= 1U && returnNumber <= 15U)
            atomicAdd(summary->returns + returnNumber - 1U, 1ULL);
    }
}

int gridSize(std::size_t count)
{
    const std::size_t blocks =
        count / BlockSize + static_cast<std::size_t>(count % BlockSize != 0);
    return static_cast<int>(
        std::min<std::size_t>(blocks, std::numeric_limits<int>::max()));
}

std::size_t checkedProduct(std::size_t count, std::size_t stride,
                           const char* description)
{
    if (count > std::numeric_limits<std::size_t>::max() / stride)
        throw Error(description);
    return count * stride;
}

std::size_t checkedAdd(std::size_t left, std::size_t right,
                       const char* description)
{
    if (left > std::numeric_limits<std::size_t>::max() - right)
        throw Error(description);
    return left + right;
}

RawSummary initialSummary()
{
    RawSummary summary{};
    for (std::size_t axis = 0; axis < 3; ++axis)
    {
        summary.minimum[axis] = std::numeric_limits<std::int32_t>::max();
        summary.maximum[axis] = std::numeric_limits<std::int32_t>::lowest();
    }
    return summary;
}
} // unnamed namespace

bool supportsDefaultCudaTranslation(const FileView& input) noexcept
{
    if (!supportsDefaultTranslation(input))
        return false;
    const Header& header = input.header();
    for (std::size_t axis = 0; axis < 3; ++axis)
        if (header.scale[axis] != OutputScale || header.offset[axis] != 0.0)
            return false;
    return true;
}

bool supportsDefaultCudaPointProgram(
    const FileView& input, const AssignProgram& program,
    const DimensionRegistry& dimensions) noexcept
{
    OrderedPointProgram ordered;
    ordered.operations.emplace_back(program);
    ordered.reads = program.reads;
    ordered.writes = program.writes;
    return supportsDefaultCudaPointProgram(input, ordered, dimensions);
}

bool supportsDefaultCudaPointProgram(
    const FileView& input, const OrderedPointProgram& program,
    const DimensionRegistry& dimensions) noexcept
{
    try
    {
        if (!supportsDefaultCudaTranslation(input) ||
            !supportsDefaultPointProgram(input, program, dimensions))
            return false;

        DimensionRegistry& mutableDimensions =
            const_cast<DimensionRegistry&>(dimensions);
        HostMemoryResource memory;
        PointBatch layout(
            0,
            CoordinateEncoding{{OutputScale, OutputScale, OutputScale},
                               {0.0, 0.0, 0.0}},
            mutableDimensions, memory);
        std::vector<DimensionId> touched = program.reads;
        const auto appendTouched = [&](DimensionId id)
        {
            if (std::find(touched.begin(), touched.end(), id) == touched.end())
                touched.push_back(id);
        };
        for (DimensionId id : program.writes)
            appendTouched(id);
        for (const PointOperation& operation : program.operations)
        {
            if (const auto* assignments =
                    std::get_if<AssignProgram>(&operation))
            {
                for (DimensionId id : assignments->reads)
                    appendTouched(id);
                for (DimensionId id : assignments->writes)
                    appendTouched(id);
            }
            else if (const auto* predicate =
                         std::get_if<PredicateProgram>(&operation))
                for (DimensionId id : predicate->reads)
                    appendTouched(id);
        }
        for (DimensionId id : touched)
            layout.materialize(id);

        for (const PointOperation& operation : program.operations)
        {
            if (const auto* assignments =
                    std::get_if<AssignProgram>(&operation))
            {
                if (!assignSupportsExactDevice(layout, *assignments))
                    return false;
            }
            else if (const auto* predicate =
                         std::get_if<PredicateProgram>(&operation))
            {
                if (!predicateSupportsExactDevice(layout, *predicate))
                    return false;
            }
            else if (!ordinalSupportsMode(std::get<OrdinalProgram>(operation),
                                          program.ordinalMode))
                return false;
        }

        std::uint64_t ordinalInputTotal = input.header().pointCount;
        bool dataDependentCount = false;
        for (const PointOperation& operation : program.operations)
        {
            if (std::holds_alternative<PredicateProgram>(operation))
            {
                dataDependentCount = true;
                continue;
            }
            const auto* ordinal = std::get_if<OrdinalProgram>(&operation);
            if (!ordinal)
                continue;
            if (program.ordinalMode == OrdinalMode::Standard)
            {
                if (dataDependentCount || (ordinal->kind == OrdinalKind::Tail &&
                                           ordinal->count > ordinalInputTotal))
                    return false;
                static_cast<void>(makeOrdinalState(
                    *ordinal, program.ordinalMode, ordinalInputTotal));
                ordinalInputTotal =
                    ordinalStandardOutputCount(*ordinal, ordinalInputTotal);
            }
        }
        return true;
    }
    catch (...)
    {
        return false;
    }
}

bool preferDefaultCudaPointProgram(std::uint64_t pointCount,
                                   const AssignProgram& program) noexcept
{
    // The RTX 4090 crossover matrix showed a 19.5% win at 16M points for the
    // smallest measured shape below. Keep automatic selection inside that
    // measured envelope; explicit experimental/required modes remain wider.
    constexpr std::uint64_t MinimumPoints = 16'000'000;
    constexpr std::size_t MinimumAssignments = 5;
    constexpr std::size_t MinimumInstructions = 28;
    constexpr std::size_t MaximumWrites = 5;
    constexpr std::size_t MaximumTouchedDimensions = 6;
    if (pointCount < MinimumPoints ||
        program.assignments.size() < MinimumAssignments ||
        program.writes.size() > MaximumWrites)
        return false;

    std::size_t instructionCount = 0;
    for (const PointAssignment& assignment : program.assignments)
    {
        const std::size_t count = assignment.value.instructions.size() +
                                  assignment.condition.instructions.size();
        instructionCount =
            std::min(MinimumInstructions, instructionCount + count);
    }
    if (instructionCount < MinimumInstructions)
        return false;

    std::size_t touchedDimensions = program.reads.size();
    for (auto write = program.writes.begin(); write != program.writes.end();
         ++write)
    {
        if (std::find(program.reads.begin(), program.reads.end(), *write) ==
                program.reads.end() &&
            std::find(program.writes.begin(), write, *write) == write)
            ++touchedDimensions;
    }
    return touchedDimensions <= MaximumTouchedDimensions;
}

namespace
{
void appendUnique(std::vector<DimensionId>& dimensions, DimensionId dimension)
{
    if (std::find(dimensions.begin(), dimensions.end(), dimension) ==
        dimensions.end())
        dimensions.push_back(dimension);
}

struct CudaLane
{
    std::unique_ptr<MemoryResource> pinnedMemory;
    std::unique_ptr<Allocation> pinnedInput;
    std::unique_ptr<Allocation> pinnedOutput;
    std::unique_ptr<Allocation> pinnedSummary;
    std::unique_ptr<MemoryResource> deviceMemory;
    std::unique_ptr<Allocation> deviceInput;
    std::unique_ptr<Allocation> deviceOutput;
    std::unique_ptr<Allocation> deviceSummary;
    std::unique_ptr<PointBatch> batch;
    cudaStream_t stream = nullptr;
    std::size_t first = 0;
    std::size_t count = 0;
    bool pending = false;
};

void translateDefaultCudaIntoImpl(const FileView& input,
                                  const DefaultTranslationMetadata& metadata,
                                  const AssignProgram* program,
                                  DimensionRegistry* dimensions,
                                  std::span<std::byte> output,
                                  const CudaTranslationSink* sink,
                                  std::size_t chunkPoints)
{
    if (program)
    {
        if (!dimensions ||
            !supportsDefaultCudaPointProgram(input, *program, *dimensions))
            throw Error("LAS point program is outside the exact CUDA envelope");
    }
    else if (!supportsDefaultCudaTranslation(input))
        throw Error("LAS input is outside the exact CUDA translation envelope");
    if (!chunkPoints)
        throw std::invalid_argument("CUDA LAS translation chunk size is zero");

    const std::uint64_t count = input.header().pointCount;
    if (count > (std::numeric_limits<std::size_t>::max() - OutputHeaderBytes) /
                    OutputPointBytes)
        throw Error("CUDA LAS translation output size overflows size_t");
    const std::size_t expectedOutputBytes =
        OutputHeaderBytes + static_cast<std::size_t>(count) * OutputPointBytes;
    if (sink && !*sink)
        throw std::invalid_argument("CUDA LAS translation sink is empty");
    if (!sink && output.size() != expectedOutputBytes)
        throw Error("CUDA LAS translation output has the wrong size");
    std::array<std::byte, OutputHeaderBytes> streamedHeader{};
    std::span<std::byte> header = sink ? std::span<std::byte>(streamedHeader)
                                       : output.first(OutputHeaderBytes);
    std::fill(header.begin(), header.end(), std::byte{});
    if (!count)
    {
        writeHeader(header, count, {}, metadata);
        if (sink)
            (*sink)(0, header);
        return;
    }

    const std::size_t pointCount = static_cast<std::size_t>(count);
    chunkPoints = std::min(chunkPoints, pointCount);
    const std::size_t inputStride = input.header().pointRecordLength;
    const std::size_t inputCapacity = checkedProduct(
        chunkPoints, inputStride,
        "CUDA LAS translation input staging size overflows size_t");
    const std::size_t outputCapacity = checkedProduct(
        chunkPoints, OutputPointBytes,
        "CUDA LAS translation output staging size overflows size_t");

    std::vector<DimensionId> touched;
    std::vector<DimensionId> decoded;
    std::vector<DimensionId> packed;
    std::size_t columnCapacity = 0;
    bool writesReturnNumber = false;
    if (program)
    {
        touched = program->reads;
        for (const DimensionId dimension : program->writes)
            appendUnique(touched, dimension);
        for (const DimensionId dimension : touched)
        {
            const DimensionDefinition& definition =
                dimensions->require(dimension);
            if (definition.standard)
                decoded.push_back(dimension);
            const DimensionType physicalType =
                dimension == DimensionId(StandardDimension::X) ||
                        dimension == DimensionId(StandardDimension::Y) ||
                        dimension == DimensionId(StandardDimension::Z)
                    ? DimensionType::Signed32
                    : definition.type;
            columnCapacity = checkedAdd(
                columnCapacity,
                checkedProduct(
                    chunkPoints, dimensionTypeSize(physicalType),
                    "CUDA point-program column size overflows size_t"),
                "CUDA point-program columns overflow size_t");
        }
        for (const DimensionId dimension : program->writes)
        {
            if (dimensions->require(dimension).standard)
                appendUnique(packed, dimension);
            writesReturnNumber =
                writesReturnNumber ||
                dimension == DimensionId(StandardDimension::ReturnNumber);
        }
    }

    std::size_t deviceCapacity = checkedAdd(
        checkedAdd(inputCapacity, outputCapacity,
                   "CUDA LAS translation device size overflows size_t"),
        sizeof(RawSummary),
        "CUDA LAS translation device size overflows size_t");
    deviceCapacity =
        checkedAdd(deviceCapacity, columnCapacity,
                   "CUDA LAS point-program device size overflows size_t");

    const auto makeLane = [&]()
    {
        auto lane = std::make_unique<CudaLane>();
        lane->pinnedMemory = makeCudaPinnedMemoryResource();
        lane->pinnedInput = lane->pinnedMemory->allocate(
            inputCapacity, alignof(std::max_align_t));
        lane->pinnedOutput = lane->pinnedMemory->allocate(
            outputCapacity, alignof(std::max_align_t));
        lane->pinnedSummary = lane->pinnedMemory->allocate(sizeof(RawSummary),
                                                           alignof(RawSummary));
        lane->deviceMemory = makeCudaMemoryResource(deviceCapacity);
        lane->deviceInput = lane->deviceMemory->allocate(
            inputCapacity, alignof(std::max_align_t));
        lane->deviceOutput = lane->deviceMemory->allocate(
            outputCapacity, alignof(std::max_align_t));
        lane->deviceSummary = lane->deviceMemory->allocate(sizeof(RawSummary),
                                                           alignof(RawSummary));
        lane->stream =
            static_cast<cudaStream_t>(lane->deviceMemory->nativeStreamHandle());
        if (program)
        {
            lane->batch = std::make_unique<PointBatch>(
                chunkPoints,
                CoordinateEncoding{{OutputScale, OutputScale, OutputScale},
                                   {0.0, 0.0, 0.0}},
                *dimensions, *lane->deviceMemory);
            for (const DimensionId dimension : touched)
                lane->batch->materialize(dimension);
        }
        return lane;
    };

    const std::size_t laneCount = program && pointCount > chunkPoints ? 2U : 1U;
    std::vector<std::unique_ptr<CudaLane>> lanes;
    lanes.reserve(laneCount);
    for (std::size_t lane = 0; lane < laneCount; ++lane)
        lanes.push_back(makeLane());

    HostSummary summary;
    const auto finish = [&](CudaLane& lane)
    {
        if (!lane.pending)
            return;
        PDG_CUDA_CHECK(cudaStreamSynchronize(lane.stream));
        const std::size_t offset =
            OutputHeaderBytes + lane.first * OutputPointBytes;
        const std::span<const std::byte> chunk(
            static_cast<const std::byte*>(lane.pinnedOutput->data()),
            lane.count * OutputPointBytes);
        if (sink)
            (*sink)(offset, chunk);
        else
            std::memcpy(output.data() + offset, chunk.data(), chunk.size());
        summary.merge(
            *static_cast<const RawSummary*>(lane.pinnedSummary->data()),
            lane.count != 0);
        lane.pending = false;
    };

    NvtxRange range(program ? "pdg::las::translateDefaultPointProgramCuda"
                            : "pdg::las::translateDefaultCuda");
    std::size_t sequence = 0;
    for (std::size_t first = 0; first < pointCount; first += chunkPoints)
    {
        CudaLane& lane = *lanes[sequence % laneCount];
        finish(lane);
        const std::size_t chunkCount =
            std::min(chunkPoints, pointCount - first);
        const std::size_t inputBytes = chunkCount * inputStride;
        const std::size_t outputBytes = chunkCount * OutputPointBytes;
        const std::byte* source = input.bytes().data() +
                                  input.header().pointDataOffset +
                                  first * inputStride;
        std::memcpy(lane.pinnedInput->data(), source, inputBytes);
        *static_cast<RawSummary*>(lane.pinnedSummary->data()) =
            initialSummary();

        PDG_CUDA_CHECK(cudaMemcpyAsync(lane.deviceInput->data(),
                                       lane.pinnedInput->data(), inputBytes,
                                       cudaMemcpyHostToDevice, lane.stream));
        PDG_CUDA_CHECK(cudaMemcpyAsync(
            lane.deviceSummary->data(), lane.pinnedSummary->data(),
            sizeof(RawSummary), cudaMemcpyHostToDevice, lane.stream));
        translateKernel<<<gridSize(chunkCount), BlockSize, 0, lane.stream>>>(
            static_cast<const std::uint8_t*>(lane.deviceInput->data()),
            inputStride, input.header().pointFormat, chunkCount,
            static_cast<std::uint8_t*>(lane.deviceOutput->data()),
            static_cast<RawSummary*>(lane.deviceSummary->data()));
        PDG_CUDA_CHECK(cudaGetLastError());
        if (program)
        {
            lane.batch->setSize(chunkCount);
            decodeCanonicalColumnsAsync(lane.deviceOutput->data(), chunkCount,
                                        *lane.batch, decoded, lane.stream);
            executeAssign(*lane.batch, *program);
            if (writesReturnNumber)
            {
                constexpr std::size_t ReturnsOffset =
                    offsetof(RawSummary, returns);
                PDG_CUDA_CHECK(cudaMemsetAsync(
                    static_cast<std::byte*>(lane.deviceSummary->data()) +
                        ReturnsOffset,
                    0, sizeof(RawSummary::returns), lane.stream));
                summarizeReturnNumbersKernel<<<gridSize(chunkCount), BlockSize,
                                               0, lane.stream>>>(
                    lane.batch->data<std::uint8_t>(
                        DimensionId(StandardDimension::ReturnNumber)),
                    chunkCount,
                    static_cast<RawSummary*>(lane.deviceSummary->data()));
                PDG_CUDA_CHECK(cudaGetLastError());
            }
            packCanonicalColumnsAsync(*lane.batch, packed, chunkCount,
                                      lane.deviceOutput->data(), lane.stream);
        }
        PDG_CUDA_CHECK(cudaMemcpyAsync(lane.pinnedOutput->data(),
                                       lane.deviceOutput->data(), outputBytes,
                                       cudaMemcpyDeviceToHost, lane.stream));
        PDG_CUDA_CHECK(cudaMemcpyAsync(
            lane.pinnedSummary->data(), lane.deviceSummary->data(),
            sizeof(RawSummary), cudaMemcpyDeviceToHost, lane.stream));
        lane.first = first;
        lane.count = chunkCount;
        lane.pending = true;
        ++sequence;
    }
    for (const auto& lane : lanes)
        finish(*lane);
    writeHeader(header, count, summary, metadata);
    if (sink)
        (*sink)(0, header);
}

struct OrderedCudaLane
{
    std::unique_ptr<MemoryResource> pinnedMemory;
    std::unique_ptr<Allocation> pinnedInput;
    std::unique_ptr<Allocation> pinnedOutput;
    std::unique_ptr<Allocation> pinnedSummary;
    std::unique_ptr<MemoryResource> deviceMemory;
    std::unique_ptr<Allocation> deviceInput;
    std::unique_ptr<Allocation> deviceCanonical;
    std::unique_ptr<Allocation> deviceFiltered;
    std::unique_ptr<Allocation> deviceSummary;
    std::unique_ptr<Allocation> deviceKeep;
    std::unique_ptr<PointBatch> firstBatch;
    std::unique_ptr<PointBatch> secondBatch;
    cudaStream_t stream = nullptr;
    std::size_t sequence = 0;
    std::size_t count = 0;
    bool pending = false;
};

std::uint64_t translateDefaultOrderedCudaToSinkImpl(
    const FileView& input, const DefaultTranslationMetadata& metadata,
    const OrderedPointProgram& program, DimensionRegistry& dimensions,
    const CudaTranslationSink& sink, std::size_t chunkPoints)
{
    if (!supportsDefaultCudaPointProgram(input, program, dimensions))
        throw Error("ordered LAS point program is outside the exact CUDA "
                    "envelope");
    if (!sink)
        throw std::invalid_argument("CUDA LAS translation sink is empty");
    if (!chunkPoints)
        throw std::invalid_argument("CUDA LAS translation chunk size is zero");

    const std::uint64_t inputCount = input.header().pointCount;
    std::array<std::byte, OutputHeaderBytes> header{};
    if (!inputCount)
    {
        writeHeader(header, 0, {}, metadata);
        sink(0, header);
        return 0;
    }
    if (inputCount > std::numeric_limits<std::size_t>::max())
        throw Error("CUDA LAS point count exceeds size_t");

    const std::size_t pointCount = static_cast<std::size_t>(inputCount);
    chunkPoints = std::min(chunkPoints, pointCount);
    const std::size_t inputStride = input.header().pointRecordLength;
    const std::size_t inputCapacity =
        checkedProduct(chunkPoints, inputStride,
                       "ordered CUDA LAS input staging size overflows size_t");
    const std::size_t outputCapacity =
        checkedProduct(chunkPoints, OutputPointBytes,
                       "ordered CUDA LAS output staging size overflows size_t");

    std::vector<DimensionId> touched = program.reads;
    std::vector<DimensionId> written = program.writes;
    for (DimensionId id : written)
        appendUnique(touched, id);
    bool hasPredicate = false;
    bool hasOrdinal = false;
    for (const PointOperation& operation : program.operations)
    {
        if (const auto* assignments = std::get_if<AssignProgram>(&operation))
        {
            for (DimensionId id : assignments->reads)
                appendUnique(touched, id);
            for (DimensionId id : assignments->writes)
            {
                appendUnique(touched, id);
                appendUnique(written, id);
            }
        }
        else if (const auto* predicate =
                     std::get_if<PredicateProgram>(&operation))
        {
            hasPredicate = true;
            for (DimensionId id : predicate->reads)
                appendUnique(touched, id);
        }
        else
        {
            hasPredicate = true;
            hasOrdinal = true;
        }
    }

    std::vector<DimensionId> decoded;
    std::vector<DimensionId> packed;
    for (DimensionId id : touched)
        if (dimensions.require(id).standard)
            decoded.push_back(id);
    for (DimensionId id : written)
        if (dimensions.require(id).standard)
            appendUnique(packed, id);

    std::string indexName = "PdgInternalOriginalIndex";
    std::size_t indexSuffix = 0;
    while (dimensions.find(indexName))
        indexName = "PdgInternalOriginalIndex" + std::to_string(++indexSuffix);
    const DimensionId indexId =
        dimensions.registerCustom(indexName, DimensionType::Unsigned64).id;
    std::vector<DimensionId> compacted = touched;
    appendUnique(compacted, indexId);

    std::size_t columnCapacity = 0;
    for (DimensionId id : compacted)
    {
        const DimensionDefinition& definition = dimensions.require(id);
        const DimensionType physicalType =
            id == DimensionId(StandardDimension::X) ||
                    id == DimensionId(StandardDimension::Y) ||
                    id == DimensionId(StandardDimension::Z)
                ? DimensionType::Signed32
                : definition.type;
        columnCapacity = checkedAdd(
            columnCapacity,
            checkedProduct(chunkPoints, dimensionTypeSize(physicalType),
                           "ordered CUDA point-program column size overflows "
                           "size_t"),
            "ordered CUDA point-program columns overflow size_t");
    }
    if (hasPredicate)
        columnCapacity = checkedProduct(
            columnCapacity, 2,
            "ordered CUDA point-program double-buffer size overflows size_t");

    std::size_t deviceCapacity = checkedAdd(
        checkedAdd(inputCapacity, outputCapacity,
                   "ordered CUDA LAS device size overflows size_t"),
        outputCapacity, "ordered CUDA LAS device size overflows size_t");
    deviceCapacity =
        checkedAdd(deviceCapacity, sizeof(RawSummary),
                   "ordered CUDA LAS device size overflows size_t");
    deviceCapacity =
        checkedAdd(deviceCapacity, columnCapacity,
                   "ordered CUDA point-program device size overflows size_t");
    if (hasPredicate)
        deviceCapacity =
            checkedAdd(deviceCapacity, chunkPoints,
                       "ordered CUDA predicate storage overflows size_t");

    const auto makeLane = [&]()
    {
        auto lane = std::make_unique<OrderedCudaLane>();
        lane->pinnedMemory = makeCudaPinnedMemoryResource();
        lane->pinnedInput = lane->pinnedMemory->allocate(
            inputCapacity, alignof(std::max_align_t));
        lane->pinnedOutput = lane->pinnedMemory->allocate(
            outputCapacity, alignof(std::max_align_t));
        lane->pinnedSummary = lane->pinnedMemory->allocate(sizeof(RawSummary),
                                                           alignof(RawSummary));
        lane->deviceMemory = makeCudaMemoryResource(deviceCapacity);
        lane->deviceInput = lane->deviceMemory->allocate(
            inputCapacity, alignof(std::max_align_t));
        lane->deviceCanonical = lane->deviceMemory->allocate(
            outputCapacity, alignof(std::max_align_t));
        lane->deviceFiltered = lane->deviceMemory->allocate(
            outputCapacity, alignof(std::max_align_t));
        lane->deviceSummary = lane->deviceMemory->allocate(sizeof(RawSummary),
                                                           alignof(RawSummary));
        if (hasPredicate)
            lane->deviceKeep = lane->deviceMemory->allocate(
                chunkPoints, alignof(std::uint8_t));
        lane->stream =
            static_cast<cudaStream_t>(lane->deviceMemory->nativeStreamHandle());
        lane->firstBatch = std::make_unique<PointBatch>(
            chunkPoints,
            CoordinateEncoding{{OutputScale, OutputScale, OutputScale},
                               {0.0, 0.0, 0.0}},
            dimensions, *lane->deviceMemory);
        for (DimensionId id : compacted)
            lane->firstBatch->materialize(id);
        if (hasPredicate)
        {
            lane->secondBatch = std::make_unique<PointBatch>(
                chunkPoints,
                CoordinateEncoding{{OutputScale, OutputScale, OutputScale},
                                   {0.0, 0.0, 0.0}},
                dimensions, *lane->deviceMemory);
            for (DimensionId id : compacted)
                lane->secondBatch->materialize(id);
        }
        return lane;
    };

    const std::size_t laneCount =
        !hasOrdinal && pointCount > chunkPoints ? 2U : 1U;
    std::vector<std::unique_ptr<OrderedCudaLane>> lanes;
    lanes.reserve(laneCount);
    for (std::size_t lane = 0; lane < laneCount; ++lane)
        lanes.push_back(makeLane());

    HostSummary summary;
    std::vector<std::optional<OrdinalState>> ordinalStates(
        program.operations.size());
    std::uint64_t ordinalInputTotal = inputCount;
    bool dataDependentCount = false;
    for (std::size_t index = 0; index < program.operations.size(); ++index)
    {
        const PointOperation& operation = program.operations[index];
        if (std::holds_alternative<PredicateProgram>(operation))
        {
            dataDependentCount = true;
            continue;
        }
        const auto* ordinal = std::get_if<OrdinalProgram>(&operation);
        if (!ordinal)
            continue;
        if (program.ordinalMode == OrdinalMode::Standard && dataDependentCount)
            throw Error("standard ordinal stage follows a data-dependent "
                        "predicate inside the direct CUDA region");
        ordinalStates[index] =
            makeOrdinalState(*ordinal, program.ordinalMode, ordinalInputTotal);
        if (program.ordinalMode == OrdinalMode::Standard)
            ordinalInputTotal =
                ordinalStandardOutputCount(*ordinal, ordinalInputTotal);
    }
    std::uint64_t emittedPointCount = 0;
    const auto finish = [&](OrderedCudaLane& lane)
    {
        if (!lane.pending)
            return;
        PDG_CUDA_CHECK(cudaStreamSynchronize(lane.stream));
        const std::size_t emitted = static_cast<std::size_t>(emittedPointCount);
        const std::size_t offset =
            OutputHeaderBytes + emitted * OutputPointBytes;
        const std::span<const std::byte> chunk(
            static_cast<const std::byte*>(lane.pinnedOutput->data()),
            lane.count * OutputPointBytes);
        sink(offset, chunk);
        summary.merge(
            *static_cast<const RawSummary*>(lane.pinnedSummary->data()),
            lane.count != 0);
        emittedPointCount += lane.count;
        lane.pending = false;
    };

    NvtxRange range("pdg::las::translateDefaultOrderedPointProgramCuda");
    std::size_t sequence = 0;
    for (std::size_t first = 0; first < pointCount; first += chunkPoints)
    {
        OrderedCudaLane& lane = *lanes[sequence % laneCount];
        finish(lane);
        const std::size_t chunkCount =
            std::min(chunkPoints, pointCount - first);
        const std::size_t inputBytes = chunkCount * inputStride;
        const std::byte* source = input.bytes().data() +
                                  input.header().pointDataOffset +
                                  first * inputStride;
        std::memcpy(lane.pinnedInput->data(), source, inputBytes);
        *static_cast<RawSummary*>(lane.pinnedSummary->data()) =
            initialSummary();

        PDG_CUDA_CHECK(cudaMemcpyAsync(lane.deviceInput->data(),
                                       lane.pinnedInput->data(), inputBytes,
                                       cudaMemcpyHostToDevice, lane.stream));
        PDG_CUDA_CHECK(cudaMemcpyAsync(
            lane.deviceSummary->data(), lane.pinnedSummary->data(),
            sizeof(RawSummary), cudaMemcpyHostToDevice, lane.stream));
        translateKernel<<<gridSize(chunkCount), BlockSize, 0, lane.stream>>>(
            static_cast<const std::uint8_t*>(lane.deviceInput->data()),
            inputStride, input.header().pointFormat, chunkCount,
            static_cast<std::uint8_t*>(lane.deviceCanonical->data()),
            static_cast<RawSummary*>(lane.deviceSummary->data()));
        PDG_CUDA_CHECK(cudaGetLastError());

        PointBatch* active = lane.firstBatch.get();
        PointBatch* spare = lane.secondBatch.get();
        active->setSize(chunkCount);
        decodeCanonicalColumnsAsync(lane.deviceCanonical->data(), chunkCount,
                                    *active, decoded, lane.stream);
        initializeIndexesKernel<<<gridSize(chunkCount), BlockSize, 0,
                                  lane.stream>>>(
            active->data<std::uint64_t>(indexId), chunkCount);
        PDG_CUDA_CHECK(cudaGetLastError());
        for (std::size_t operationIndex = 0;
             operationIndex < program.operations.size(); ++operationIndex)
        {
            const PointOperation& operation =
                program.operations[operationIndex];
            if (const auto* assignments =
                    std::get_if<AssignProgram>(&operation))
                executeAssign(*active, *assignments);
            else if (const auto* predicate =
                         std::get_if<PredicateProgram>(&operation))
            {
                auto* keep =
                    static_cast<std::uint8_t*>(lane.deviceKeep->data());
                evaluatePredicate(*active, *predicate, keep);
                static_cast<void>(
                    compactPointBatch(*active, *spare, compacted, keep));
                std::swap(active, spare);
            }
            else
            {
                if (!ordinalStates[operationIndex])
                    throw Error("ordered CUDA ordinal state is missing");
                auto* keep =
                    static_cast<std::uint8_t*>(lane.deviceKeep->data());
                evaluateOrdinal(*active, std::get<OrdinalProgram>(operation),
                                *ordinalStates[operationIndex], keep);
                static_cast<void>(
                    compactPointBatch(*active, *spare, compacted, keep));
                std::swap(active, spare);
            }
        }

        if (active->size())
        {
            gatherCanonicalRecordsKernel<<<gridSize(active->size()), BlockSize,
                                           0, lane.stream>>>(
                static_cast<const std::uint8_t*>(lane.deviceCanonical->data()),
                active->data<std::uint64_t>(indexId), active->size(),
                static_cast<std::uint8_t*>(lane.deviceFiltered->data()));
            PDG_CUDA_CHECK(cudaGetLastError());
            packCanonicalColumnsAsync(*active, packed, active->size(),
                                      lane.deviceFiltered->data(), lane.stream);
        }

        *static_cast<RawSummary*>(lane.pinnedSummary->data()) =
            initialSummary();
        PDG_CUDA_CHECK(cudaMemcpyAsync(
            lane.deviceSummary->data(), lane.pinnedSummary->data(),
            sizeof(RawSummary), cudaMemcpyHostToDevice, lane.stream));
        if (active->size())
        {
            summarizeCanonicalRecordsKernel<<<gridSize(active->size()),
                                              BlockSize, 0, lane.stream>>>(
                static_cast<const std::uint8_t*>(lane.deviceFiltered->data()),
                active->size(),
                static_cast<RawSummary*>(lane.deviceSummary->data()));
            PDG_CUDA_CHECK(cudaGetLastError());
            PDG_CUDA_CHECK(cudaMemcpyAsync(
                lane.pinnedOutput->data(), lane.deviceFiltered->data(),
                active->size() * OutputPointBytes, cudaMemcpyDeviceToHost,
                lane.stream));
        }
        PDG_CUDA_CHECK(cudaMemcpyAsync(
            lane.pinnedSummary->data(), lane.deviceSummary->data(),
            sizeof(RawSummary), cudaMemcpyDeviceToHost, lane.stream));
        lane.sequence = sequence;
        lane.count = active->size();
        lane.pending = true;
        ++sequence;
    }

    std::vector<OrderedCudaLane*> pending;
    for (const auto& lane : lanes)
        if (lane->pending)
            pending.push_back(lane.get());
    std::sort(pending.begin(), pending.end(),
              [](const OrderedCudaLane* left, const OrderedCudaLane* right)
              { return left->sequence < right->sequence; });
    for (OrderedCudaLane* lane : pending)
        finish(*lane);

    writeHeader(header, emittedPointCount, summary, metadata);
    sink(0, header);
    return emittedPointCount;
}
} // unnamed namespace

std::vector<std::byte>
translateDefaultCuda(const FileView& input,
                     const DefaultTranslationMetadata& metadata,
                     std::size_t chunkPoints)
{
    std::vector<std::byte> output(defaultTranslationSize(input));
    translateDefaultCudaIntoImpl(input, metadata, nullptr, nullptr, output,
                                 nullptr, chunkPoints);
    return output;
}

void translateDefaultCudaInto(const FileView& input,
                              const DefaultTranslationMetadata& metadata,
                              std::span<std::byte> output,
                              std::size_t chunkPoints)
{
    translateDefaultCudaIntoImpl(input, metadata, nullptr, nullptr, output,
                                 nullptr, chunkPoints);
}

std::vector<std::byte> translateDefaultPointProgramCuda(
    const FileView& input, const DefaultTranslationMetadata& metadata,
    const AssignProgram& program, DimensionRegistry& dimensions,
    std::size_t chunkPoints)
{
    std::vector<std::byte> output(defaultTranslationSize(input));
    translateDefaultCudaIntoImpl(input, metadata, &program, &dimensions, output,
                                 nullptr, chunkPoints);
    return output;
}

void translateDefaultPointProgramCudaInto(
    const FileView& input, const DefaultTranslationMetadata& metadata,
    const AssignProgram& program, DimensionRegistry& dimensions,
    std::span<std::byte> output, std::size_t chunkPoints)
{
    translateDefaultCudaIntoImpl(input, metadata, &program, &dimensions, output,
                                 nullptr, chunkPoints);
}

void translateDefaultPointProgramCudaToSink(
    const FileView& input, const DefaultTranslationMetadata& metadata,
    const AssignProgram& program, DimensionRegistry& dimensions,
    const CudaTranslationSink& sink, std::size_t chunkPoints)
{
    translateDefaultCudaIntoImpl(input, metadata, &program, &dimensions, {},
                                 &sink, chunkPoints);
}

std::uint64_t translateDefaultOrderedPointProgramCudaToSink(
    const FileView& input, const DefaultTranslationMetadata& metadata,
    const OrderedPointProgram& program, DimensionRegistry& dimensions,
    const CudaTranslationSink& sink, std::size_t chunkPoints)
{
    return translateDefaultOrderedCudaToSinkImpl(input, metadata, program,
                                                 dimensions, sink, chunkPoints);
}

} // namespace pdg::las
