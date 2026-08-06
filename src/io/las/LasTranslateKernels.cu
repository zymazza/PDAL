#include <pdg/Cuda.hpp>
#include <pdg/Memory.hpp>
#include <pdg/io/LasTranslateCuda.hpp>

#include <nvtx3/nvToolsExt.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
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

std::vector<std::byte>
translateDefaultCuda(const FileView& input,
                     const DefaultTranslationMetadata& metadata,
                     std::size_t chunkPoints)
{
    if (!supportsDefaultCudaTranslation(input))
        throw Error("LAS input is outside the exact CUDA translation envelope");
    if (!chunkPoints)
        throw std::invalid_argument("CUDA LAS translation chunk size is zero");

    const std::uint64_t count = input.header().pointCount;
    if (count > (std::numeric_limits<std::size_t>::max() - OutputHeaderBytes) /
                    OutputPointBytes)
        throw Error("CUDA LAS translation output size overflows size_t");
    std::vector<std::byte> output(
        OutputHeaderBytes + static_cast<std::size_t>(count) * OutputPointBytes);
    if (!count)
    {
        writeHeader(output, count, {}, metadata);
        return output;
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

    auto pinnedMemory = makeCudaPinnedMemoryResource();
    auto pinnedInput =
        pinnedMemory->allocate(inputCapacity, alignof(std::max_align_t));
    auto pinnedOutput =
        pinnedMemory->allocate(outputCapacity, alignof(std::max_align_t));
    auto pinnedSummary =
        pinnedMemory->allocate(sizeof(RawSummary), alignof(RawSummary));

    const std::size_t deviceCapacity = checkedAdd(
        checkedAdd(inputCapacity, outputCapacity,
                   "CUDA LAS translation device size overflows size_t"),
        sizeof(RawSummary),
        "CUDA LAS translation device size overflows size_t");
    auto deviceMemory = makeCudaMemoryResource(deviceCapacity);
    auto deviceInput =
        deviceMemory->allocate(inputCapacity, alignof(std::max_align_t));
    auto deviceOutput =
        deviceMemory->allocate(outputCapacity, alignof(std::max_align_t));
    auto deviceSummary =
        deviceMemory->allocate(sizeof(RawSummary), alignof(RawSummary));
    const auto stream =
        static_cast<cudaStream_t>(deviceMemory->nativeStreamHandle());

    HostSummary summary;
    NvtxRange range("pdg::las::translateDefaultCuda");
    for (std::size_t first = 0; first < pointCount; first += chunkPoints)
    {
        const std::size_t chunkCount =
            std::min(chunkPoints, pointCount - first);
        const std::size_t inputBytes = chunkCount * inputStride;
        const std::size_t outputBytes = chunkCount * OutputPointBytes;
        const std::byte* source = input.bytes().data() +
                                  input.header().pointDataOffset +
                                  first * inputStride;
        std::memcpy(pinnedInput->data(), source, inputBytes);
        *static_cast<RawSummary*>(pinnedSummary->data()) = initialSummary();

        PDG_CUDA_CHECK(cudaMemcpyAsync(deviceInput->data(), pinnedInput->data(),
                                       inputBytes, cudaMemcpyHostToDevice,
                                       stream));
        PDG_CUDA_CHECK(cudaMemcpyAsync(
            deviceSummary->data(), pinnedSummary->data(), sizeof(RawSummary),
            cudaMemcpyHostToDevice, stream));
        translateKernel<<<gridSize(chunkCount), BlockSize, 0, stream>>>(
            static_cast<const std::uint8_t*>(deviceInput->data()), inputStride,
            input.header().pointFormat, chunkCount,
            static_cast<std::uint8_t*>(deviceOutput->data()),
            static_cast<RawSummary*>(deviceSummary->data()));
        PDG_CUDA_CHECK(cudaGetLastError());
        PDG_CUDA_CHECK(cudaMemcpyAsync(pinnedOutput->data(),
                                       deviceOutput->data(), outputBytes,
                                       cudaMemcpyDeviceToHost, stream));
        PDG_CUDA_CHECK(cudaMemcpyAsync(
            pinnedSummary->data(), deviceSummary->data(), sizeof(RawSummary),
            cudaMemcpyDeviceToHost, stream));
        PDG_CUDA_CHECK(cudaStreamSynchronize(stream));

        std::memcpy(output.data() + OutputHeaderBytes +
                        first * OutputPointBytes,
                    pinnedOutput->data(), outputBytes);
        summary.merge(*static_cast<const RawSummary*>(pinnedSummary->data()),
                      chunkCount != 0);
    }
    writeHeader(output, count, summary, metadata);
    return output;
}

} // namespace pdg::las
