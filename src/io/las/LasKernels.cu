#include <pdg/io/LasCuda.hpp>

#include <nvtx3/nvToolsExt.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace pdg::las
{

namespace
{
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

__device__ void storeLe32(std::uint8_t* bytes, std::int32_t signedValue)
{
    const std::uint32_t value = static_cast<std::uint32_t>(signedValue);
    bytes[0] = static_cast<std::uint8_t>(value);
    bytes[1] = static_cast<std::uint8_t>(value >> 8U);
    bytes[2] = static_cast<std::uint8_t>(value >> 16U);
    bytes[3] = static_cast<std::uint8_t>(value >> 24U);
}

__global__ void decodeCoordinatesKernel(const std::uint8_t* records,
                                        std::size_t stride, std::size_t count,
                                        std::int32_t* x, std::int32_t* y,
                                        std::int32_t* z)
{
    const std::size_t thread = static_cast<std::size_t>(blockIdx.x) *
                                   static_cast<std::size_t>(blockDim.x) +
                               static_cast<std::size_t>(threadIdx.x);
    const std::size_t grid = static_cast<std::size_t>(blockDim.x) *
                             static_cast<std::size_t>(gridDim.x);
    for (std::size_t index = thread; index < count; index += grid)
    {
        const std::uint8_t* record = records + index * stride;
        x[index] = loadLe32(record);
        y[index] = loadLe32(record + 4);
        z[index] = loadLe32(record + 8);
    }
}

__global__ void packCoordinatesKernel(const std::int32_t* x,
                                      const std::int32_t* y,
                                      const std::int32_t* z, std::size_t count,
                                      std::uint8_t* records, std::size_t stride)
{
    const std::size_t thread = static_cast<std::size_t>(blockIdx.x) *
                                   static_cast<std::size_t>(blockDim.x) +
                               static_cast<std::size_t>(threadIdx.x);
    const std::size_t grid = static_cast<std::size_t>(blockDim.x) *
                             static_cast<std::size_t>(gridDim.x);
    for (std::size_t index = thread; index < count; index += grid)
    {
        std::uint8_t* record = records + index * stride;
        storeLe32(record, x[index]);
        storeLe32(record + 4, y[index]);
        storeLe32(record + 8, z[index]);
    }
}

int gridSize(std::size_t count)
{
    const std::size_t blocks =
        count / BlockSize + static_cast<std::size_t>(count % BlockSize != 0);
    return static_cast<int>(
        std::min<std::size_t>(blocks, std::numeric_limits<int>::max()));
}

void validate(const void* records, std::size_t stride, std::size_t count,
              const void* x, const void* y, const void* z)
{
    if (stride < 12)
        throw std::invalid_argument("LAS record stride is too small for XYZ");
    if (count > std::numeric_limits<std::size_t>::max() / stride)
        throw std::overflow_error("LAS CUDA record extent overflows size_t");
    if (count && (!records || !x || !y || !z))
        throw std::invalid_argument(
            "LAS CUDA decode/pack received a null pointer");
}
} // unnamed namespace

void decodeCoordinatesAsync(const void* interleavedRecords,
                            std::size_t recordStride, std::size_t count,
                            std::int32_t* x, std::int32_t* y, std::int32_t* z,
                            cudaStream_t stream)
{
    validate(interleavedRecords, recordStride, count, x, y, z);
    if (!count)
        return;
    NvtxRange range("pdg::las::decodeCoordinates");
    decodeCoordinatesKernel<<<gridSize(count), BlockSize, 0, stream>>>(
        static_cast<const std::uint8_t*>(interleavedRecords), recordStride,
        count, x, y, z);
    PDG_CUDA_CHECK(cudaGetLastError());
}

void packCoordinatesAsync(const std::int32_t* x, const std::int32_t* y,
                          const std::int32_t* z, std::size_t count,
                          void* interleavedRecords, std::size_t recordStride,
                          cudaStream_t stream)
{
    validate(interleavedRecords, recordStride, count, x, y, z);
    if (!count)
        return;
    NvtxRange range("pdg::las::packCoordinates");
    packCoordinatesKernel<<<gridSize(count), BlockSize, 0, stream>>>(
        x, y, z, count, static_cast<std::uint8_t*>(interleavedRecords),
        recordStride);
    PDG_CUDA_CHECK(cudaGetLastError());
}

} // namespace pdg::las
