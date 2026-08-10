#include <pdg/Cuda.hpp>
#include <pdg/PointBatch.hpp>
#include <pdg/stages/Pmf.hpp>

#include <cub/device/device_reduce.cuh>
#include <cuda_runtime.h>
#include <nvtx3/nvToolsExt.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace pdg
{
namespace
{
constexpr int BlockSize = 256;
constexpr DimensionId X(StandardDimension::X);
constexpr DimensionId Y(StandardDimension::Y);
constexpr DimensionId Z(StandardDimension::Z);
constexpr DimensionId Classification(StandardDimension::Classification);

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

struct DeviceFrame
{
    double minimumX;
    double minimumY;
    std::size_t rows;
    std::size_t columns;
};

struct PmfPass
{
    int radius;
    double threshold;
};

unsigned int launchBlocks(std::size_t size)
{
    const std::size_t natural =
        (size - 1U) / static_cast<std::size_t>(BlockSize) + 1U;
    return static_cast<unsigned int>(
        (std::min)(natural, static_cast<std::size_t>(65535)));
}

template <typename T>
std::unique_ptr<Allocation> allocate(PointBatch& batch, std::size_t count)
{
    if (count && count > (std::numeric_limits<std::size_t>::max)() / sizeof(T))
        throw std::overflow_error("CUDA PMF allocation size overflows");
    return batch.memoryResource().allocate(count * sizeof(T), alignof(T));
}

template <typename T> T* pointer(const std::unique_ptr<Allocation>& allocation)
{
    return static_cast<T*>(allocation->data());
}

__device__ std::size_t threadIndex()
{
    return static_cast<std::size_t>(blockIdx.x) * blockDim.x + threadIdx.x;
}

__device__ std::size_t gridStride()
{
    return static_cast<std::size_t>(blockDim.x) * gridDim.x;
}

__global__ void initializeDoubleKernel(double* values, std::size_t size,
                                       double value)
{
    for (std::size_t index = threadIndex(); index < size; index += gridStride())
        values[index] = value;
}

__device__ void atomicMinimum(double* address, double value)
{
    auto* bits = reinterpret_cast<unsigned long long*>(address);
    unsigned long long observed = atomicCAS(bits, 0ULL, 0ULL);
    while (true)
    {
        const double current =
            __longlong_as_double(static_cast<long long>(observed));
        if (!isnan(current) && !(value < current))
            return;
        const unsigned long long desired =
            static_cast<unsigned long long>(__double_as_longlong(value));
        const unsigned long long previous = atomicCAS(bits, observed, desired);
        if (previous == observed)
            return;
        observed = previous;
    }
}

__device__ bool initialRasterCell(double x, double y, const DeviceFrame& frame,
                                  double cellSize, std::size_t& index)
{
    const double columnValue =
        __ddiv_rn(floor(__dsub_rn(x, frame.minimumX)), cellSize);
    const double rowValue =
        __ddiv_rn(floor(__dsub_rn(y, frame.minimumY)), cellSize);
    if (columnValue < 0.0 || rowValue < 0.0 ||
        columnValue >= static_cast<double>(frame.columns) ||
        rowValue >= static_cast<double>(frame.rows))
        return false;
    index = static_cast<std::size_t>(columnValue) * frame.rows +
            static_cast<std::size_t>(rowValue);
    return true;
}

__device__ bool lookupRasterCell(double x, double y, const DeviceFrame& frame,
                                 double cellSize, std::size_t& index)
{
    const double columnValue =
        floor(__ddiv_rn(__dsub_rn(x, frame.minimumX), cellSize));
    const double rowValue =
        floor(__ddiv_rn(__dsub_rn(y, frame.minimumY), cellSize));
    if (columnValue < 0.0 || rowValue < 0.0 ||
        columnValue >= static_cast<double>(frame.columns) ||
        rowValue >= static_cast<double>(frame.rows))
        return false;
    index = static_cast<std::size_t>(columnValue) * frame.rows +
            static_cast<std::size_t>(rowValue);
    return true;
}

__global__ void minimumRasterKernel(const double* x, const double* y,
                                    const double* z, std::size_t pointCount,
                                    DeviceFrame frame, double cellSize,
                                    double* minimum, int* invalidFrame)
{
    for (std::size_t point = threadIndex(); point < pointCount;
         point += gridStride())
    {
        std::size_t index = 0U;
        if (!initialRasterCell(x[point], y[point], frame, cellSize, index))
        {
            atomicExch(invalidFrame, 1);
            continue;
        }
        atomicMinimum(minimum + index, z[point]);
    }
}

__global__ void validateLookupKernel(const double* x, const double* y,
                                     std::size_t pointCount, DeviceFrame frame,
                                     double cellSize, int* invalidFrame)
{
    for (std::size_t point = threadIndex(); point < pointCount;
         point += gridStride())
    {
        std::size_t index = 0U;
        if (!lookupRasterCell(x[point], y[point], frame, cellSize, index))
            atomicExch(invalidFrame, 1);
    }
}

__global__ void minimumSourceKernel(const double* x, const double* y,
                                    const double* z, std::size_t pointCount,
                                    DeviceFrame frame, double cellSize,
                                    const double* minimum,
                                    unsigned int* sourcePoint)
{
    for (std::size_t point = threadIndex(); point < pointCount;
         point += gridStride())
    {
        std::size_t index = 0U;
        if (initialRasterCell(x[point], y[point], frame, cellSize, index) &&
            z[point] == minimum[index])
            atomicMin(sourcePoint + index, static_cast<unsigned int>(point));
    }
}

__global__ void materializeMinimumKernel(const double* z,
                                         const unsigned int* sourcePoint,
                                         std::size_t size, double* minimum)
{
    for (std::size_t cell = threadIndex(); cell < size; cell += gridStride())
    {
        const unsigned int point = sourcePoint[cell];
        if (point != 0xffffffffU)
            minimum[cell] = z[point];
    }
}

__global__ void fillNearestKernel(const double* source, DeviceFrame frame,
                                  double* output)
{
    const std::size_t size = frame.rows * frame.columns;
    for (std::size_t cell = threadIndex(); cell < size; cell += gridStride())
    {
        if (!isnan(source[cell]))
        {
            output[cell] = source[cell];
            continue;
        }
        const std::size_t column = cell / frame.rows;
        const std::size_t row = cell % frame.rows;
        unsigned long long bestDistance = 0xffffffffffffffffULL;
        std::size_t bestCell = 0U;
        for (std::size_t candidate = 0U; candidate < size; ++candidate)
        {
            if (isnan(source[candidate]))
                continue;
            const std::size_t sourceColumn = candidate / frame.rows;
            const std::size_t sourceRow = candidate % frame.rows;
            const unsigned long long deltaColumn = column > sourceColumn
                                                       ? column - sourceColumn
                                                       : sourceColumn - column;
            const unsigned long long deltaRow =
                row > sourceRow ? row - sourceRow : sourceRow - row;
            const unsigned long long distance =
                deltaColumn * deltaColumn + deltaRow * deltaRow;
            if (distance < bestDistance)
            {
                bestDistance = distance;
                bestCell = candidate;
            }
        }
        output[cell] = source[bestCell];
    }
}

__global__ void morphKernel(const double* input, std::size_t rows,
                            std::size_t columns, bool dilation, double* output)
{
    const std::size_t size = rows * columns;
    for (std::size_t cell = threadIndex(); cell < size; cell += gridStride())
    {
        const std::size_t column = cell / rows;
        const std::size_t row = cell % rows;
        double result = input[cell];
        const auto include = [&](double value)
        {
            if ((dilation && value > result) || (!dilation && value < result))
                result = value;
        };
        if (row > 0U)
            include(input[cell - 1U]);
        if (row + 1U < rows)
            include(input[cell + 1U]);
        if (column > 0U)
            include(input[cell - rows]);
        if (column + 1U < columns)
            include(input[cell + rows]);
        output[cell] = result;
    }
}

__global__ void initializeGroundKernel(std::uint8_t* ground,
                                       std::size_t pointCount)
{
    for (std::size_t point = threadIndex(); point < pointCount;
         point += gridStride())
        ground[point] = 1U;
}

__global__ void filterGroundKernel(const double* x, const double* y,
                                   const double* z, std::uint8_t* ground,
                                   std::size_t pointCount, DeviceFrame frame,
                                   double cellSize, const double* surface,
                                   double threshold, int* invalidFrame)
{
    for (std::size_t point = threadIndex(); point < pointCount;
         point += gridStride())
    {
        if (!ground[point])
            continue;
        std::size_t index = 0U;
        if (!lookupRasterCell(x[point], y[point], frame, cellSize, index))
        {
            atomicExch(invalidFrame, 1);
            ground[point] = 0U;
            continue;
        }
        if (!(__dsub_rn(z[point], surface[index]) < threshold))
            ground[point] = 0U;
    }
}

__global__ void classifyKernel(std::uint8_t* classification,
                               const std::uint8_t* ground,
                               std::size_t pointCount, std::uint8_t groundClass,
                               std::uint8_t otherClass, bool onlyGround,
                               unsigned long long* counts)
{
    for (std::size_t point = threadIndex(); point < pointCount;
         point += gridStride())
    {
        if (ground[point])
        {
            classification[point] = groundClass;
            atomicAdd(counts, 1ULL);
        }
        else
        {
            if (!onlyGround)
                classification[point] = otherClass;
            atomicAdd(counts + 1U, 1ULL);
        }
    }
}

std::unique_ptr<Allocation> copyDoubles(PointBatch& batch, const double* source,
                                        std::size_t size)
{
    std::unique_ptr<Allocation> output = allocate<double>(batch, size);
    const cudaStream_t stream =
        static_cast<cudaStream_t>(batch.nativeStreamHandle());
    PDG_CUDA_CHECK(cudaMemcpyAsync(output->data(), source,
                                   size * sizeof(double),
                                   cudaMemcpyDeviceToDevice, stream));
    return output;
}

std::unique_ptr<Allocation> morphology(PointBatch& batch, const double* input,
                                       const DeviceFrame& frame, int iterations,
                                       bool dilation)
{
    const std::size_t size = frame.rows * frame.columns;
    std::unique_ptr<Allocation> current = copyDoubles(batch, input, size);
    std::unique_ptr<Allocation> next = allocate<double>(batch, size);
    const cudaStream_t stream =
        static_cast<cudaStream_t>(batch.nativeStreamHandle());
    for (int iteration = 0; iteration < iterations; ++iteration)
    {
        morphKernel<<<launchBlocks(size), BlockSize, 0, stream>>>(
            pointer<double>(current), frame.rows, frame.columns, dilation,
            pointer<double>(next));
        PDG_CUDA_CHECK(cudaGetLastError());
        current.swap(next);
    }
    return current;
}

std::vector<PmfPass> makeSchedule(const PmfProgram& program)
{
    std::vector<PmfPass> passes;
    double previousWindow = 0.0;
    for (std::size_t iteration = 0U; previousWindow < program.maxWindowSize;
         ++iteration)
    {
        if (iteration >= PmfExactDeviceMaximumPasses)
            throw std::invalid_argument(
                "CUDA PMF pass count exceeds the exact device envelope");
        const double window =
            program.exponential
                ? program.cellSize *
                      (2.0 * std::pow(2.0, static_cast<int>(iteration)) + 1.0)
                : program.cellSize *
                      (2.0 * static_cast<double>((iteration + 1U) * 2U) + 1.0);
        double threshold = program.initialDistance;
        if (iteration != 0U)
            threshold =
                program.slope * (window - previousWindow) * program.cellSize +
                program.initialDistance;
        if (threshold > program.maxDistance)
            threshold = program.maxDistance;
        const int radius = static_cast<int>(0.5 * (window - 1.0));
        if (radius > PmfExactDeviceMaximumMorphologyRadius)
            throw std::invalid_argument(
                "CUDA PMF radius exceeds the exact device envelope");
        passes.push_back({radius, threshold});
        previousWindow = window;
    }
    return passes;
}

DeviceFrame reduceFrame(PointBatch& batch, double cellSize)
{
    const int count = static_cast<int>(batch.size());
    std::unique_ptr<Allocation> results = allocate<double>(batch, 4U);
    auto* output = pointer<double>(results);
    const cudaStream_t stream =
        static_cast<cudaStream_t>(batch.nativeStreamHandle());
    std::size_t minimumBytes = 0U;
    std::size_t maximumBytes = 0U;
    PDG_CUDA_CHECK(cub::DeviceReduce::Min(
        nullptr, minimumBytes, batch.data<double>(X), output, count, stream));
    PDG_CUDA_CHECK(cub::DeviceReduce::Max(nullptr, maximumBytes,
                                          batch.data<double>(X), output + 1U,
                                          count, stream));
    const std::size_t temporaryBytes = (std::max)(minimumBytes, maximumBytes);
    std::unique_ptr<Allocation> temporary = batch.memoryResource().allocate(
        temporaryBytes, alignof(std::max_align_t));
    minimumBytes = temporaryBytes;
    PDG_CUDA_CHECK(cub::DeviceReduce::Min(temporary->data(), minimumBytes,
                                          batch.data<double>(X), output, count,
                                          stream));
    maximumBytes = temporaryBytes;
    PDG_CUDA_CHECK(cub::DeviceReduce::Max(temporary->data(), maximumBytes,
                                          batch.data<double>(X), output + 1U,
                                          count, stream));
    minimumBytes = temporaryBytes;
    PDG_CUDA_CHECK(cub::DeviceReduce::Min(temporary->data(), minimumBytes,
                                          batch.data<double>(Y), output + 2U,
                                          count, stream));
    maximumBytes = temporaryBytes;
    PDG_CUDA_CHECK(cub::DeviceReduce::Max(temporary->data(), maximumBytes,
                                          batch.data<double>(Y), output + 3U,
                                          count, stream));
    double host[4]{};
    PDG_CUDA_CHECK(cudaMemcpyAsync(host, output, sizeof(host),
                                   cudaMemcpyDeviceToHost, stream));
    PDG_CUDA_CHECK(cudaStreamSynchronize(stream));

    const double columnsValue = (host[1] - host[0]) / cellSize + 1.0;
    const double rowsValue = (host[3] - host[2]) / cellSize + 1.0;
    if (!std::isfinite(columnsValue) || !std::isfinite(rowsValue) ||
        columnsValue < 1.0 || rowsValue < 1.0 ||
        columnsValue > static_cast<double>(PmfExactDeviceMaximumRasterCells) ||
        rowsValue > static_cast<double>(PmfExactDeviceMaximumRasterCells))
        throw std::invalid_argument("CUDA PMF raster dimensions are invalid");
    const DeviceFrame frame{host[0], host[2],
                            static_cast<std::size_t>(rowsValue),
                            static_cast<std::size_t>(columnsValue)};
    if (frame.rows > PmfExactDeviceMaximumRasterCells / frame.columns)
        throw std::invalid_argument(
            "CUDA PMF raster exceeds the exact device envelope");
    return frame;
}
} // unnamed namespace

PmfResult classifyPmfDevice(PointBatch& batch, const PmfProgram& program)
{
    if (batch.memoryKind() != MemoryKind::Device)
        throw std::invalid_argument("CUDA PMF requires a device batch");
    // CUB's reduction overload below accepts a signed-int item count.
    if (batch.size() >
        static_cast<std::size_t>((std::numeric_limits<int>::max)()))
        throw std::invalid_argument(
            "CUDA PMF point count exceeds the exact device envelope");
    if (!pmfProgramWithinExactDeviceEnvelope(program))
        throw std::invalid_argument(
            "CUDA PMF program exceeds the exact device envelope");
    const std::vector<PmfPass> passes = makeSchedule(program);

    NvtxRange range("pdg::filters.pmf");
    const DeviceFrame frame = reduceFrame(batch, program.cellSize);
    const std::size_t size = frame.rows * frame.columns;
    const cudaStream_t stream =
        static_cast<cudaStream_t>(batch.nativeStreamHandle());

    std::unique_ptr<Allocation> sparseMinimum = allocate<double>(batch, size);
    std::unique_ptr<Allocation> invalidFrame = allocate<int>(batch, 1U);
    PDG_CUDA_CHECK(
        cudaMemsetAsync(invalidFrame->data(), 0, sizeof(int), stream));
    initializeDoubleKernel<<<launchBlocks(size), BlockSize, 0, stream>>>(
        pointer<double>(sparseMinimum), size,
        std::numeric_limits<double>::quiet_NaN());
    PDG_CUDA_CHECK(cudaGetLastError());
    minimumRasterKernel<<<launchBlocks(batch.size()), BlockSize, 0, stream>>>(
        batch.data<double>(X), batch.data<double>(Y), batch.data<double>(Z),
        batch.size(), frame, program.cellSize, pointer<double>(sparseMinimum),
        pointer<int>(invalidFrame));
    PDG_CUDA_CHECK(cudaGetLastError());
    validateLookupKernel<<<launchBlocks(batch.size()), BlockSize, 0, stream>>>(
        batch.data<double>(X), batch.data<double>(Y), batch.size(), frame,
        program.cellSize, pointer<int>(invalidFrame));
    PDG_CUDA_CHECK(cudaGetLastError());
    std::unique_ptr<Allocation> minimumSource =
        allocate<unsigned int>(batch, size);
    PDG_CUDA_CHECK(cudaMemsetAsync(minimumSource->data(), 0xff,
                                   size * sizeof(unsigned int), stream));
    minimumSourceKernel<<<launchBlocks(batch.size()), BlockSize, 0, stream>>>(
        batch.data<double>(X), batch.data<double>(Y), batch.data<double>(Z),
        batch.size(), frame, program.cellSize, pointer<double>(sparseMinimum),
        pointer<unsigned int>(minimumSource));
    PDG_CUDA_CHECK(cudaGetLastError());
    materializeMinimumKernel<<<launchBlocks(size), BlockSize, 0, stream>>>(
        batch.data<double>(Z), pointer<unsigned int>(minimumSource), size,
        pointer<double>(sparseMinimum));
    PDG_CUDA_CHECK(cudaGetLastError());
    int invalidFrameHost = 0;
    PDG_CUDA_CHECK(cudaMemcpyAsync(&invalidFrameHost, invalidFrame->data(),
                                   sizeof(invalidFrameHost),
                                   cudaMemcpyDeviceToHost, stream));
    PDG_CUDA_CHECK(cudaStreamSynchronize(stream));
    if (invalidFrameHost != 0)
        throw std::out_of_range("CUDA PMF point lies outside its raster frame");

    std::unique_ptr<Allocation> minimum = allocate<double>(batch, size);
    fillNearestKernel<<<launchBlocks(size), BlockSize, 0, stream>>>(
        pointer<double>(sparseMinimum), frame, pointer<double>(minimum));
    PDG_CUDA_CHECK(cudaGetLastError());
    std::unique_ptr<Allocation> ground =
        allocate<std::uint8_t>(batch, batch.size());
    initializeGroundKernel<<<launchBlocks(batch.size()), BlockSize, 0,
                             stream>>>(pointer<std::uint8_t>(ground),
                                       batch.size());
    PDG_CUDA_CHECK(cudaGetLastError());

    for (const PmfPass& pass : passes)
    {
        minimum = morphology(batch, pointer<double>(minimum), frame,
                             pass.radius, false);
        minimum = morphology(batch, pointer<double>(minimum), frame,
                             pass.radius, true);
        filterGroundKernel<<<launchBlocks(batch.size()), BlockSize, 0,
                             stream>>>(
            batch.data<double>(X), batch.data<double>(Y), batch.data<double>(Z),
            pointer<std::uint8_t>(ground), batch.size(), frame,
            program.cellSize, pointer<double>(minimum), pass.threshold,
            pointer<int>(invalidFrame));
        PDG_CUDA_CHECK(cudaGetLastError());
    }

    std::unique_ptr<Allocation> counts =
        allocate<unsigned long long>(batch, 2U);
    PDG_CUDA_CHECK(cudaMemsetAsync(counts->data(), 0,
                                   2U * sizeof(unsigned long long), stream));
    classifyKernel<<<launchBlocks(batch.size()), BlockSize, 0, stream>>>(
        batch.data<std::uint8_t>(Classification), pointer<std::uint8_t>(ground),
        batch.size(), program.groundClass, program.otherClass,
        program.onlyGround, pointer<unsigned long long>(counts));
    PDG_CUDA_CHECK(cudaGetLastError());
    unsigned long long hostCounts[2]{};
    PDG_CUDA_CHECK(cudaMemcpyAsync(hostCounts, counts->data(),
                                   sizeof(hostCounts), cudaMemcpyDeviceToHost,
                                   stream));
    PDG_CUDA_CHECK(cudaMemcpyAsync(&invalidFrameHost, invalidFrame->data(),
                                   sizeof(invalidFrameHost),
                                   cudaMemcpyDeviceToHost, stream));
    PDG_CUDA_CHECK(cudaStreamSynchronize(stream));
    if (invalidFrameHost != 0)
        throw std::out_of_range("CUDA PMF point lies outside its raster frame");
    return {frame.rows, frame.columns, static_cast<std::size_t>(hostCounts[0]),
            static_cast<std::size_t>(hostCounts[1])};
}

} // namespace pdg
