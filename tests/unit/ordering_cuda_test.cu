#include <pdg/Cuda.hpp>
#include <pdg/Memory.hpp>
#include <pdg/PointBatch.hpp>
#include <pdg/stages/Ordering.hpp>

#include <gtest/gtest.h>

#include <cuda_runtime_api.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace
{
bool orderingDeviceAvailable()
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

TEST(CudaOrdering, StableAndUniqueNormalOrdersMatchHost)
{
    if (!orderingDeviceAvailable())
        GTEST_SKIP() << "no CUDA device is available";

    constexpr std::size_t Count = 131103;
    pdg::DimensionRegistry dimensions;
    const auto& repeated =
        dimensions.registerCustom("Repeated", pdg::DimensionType::Signed32);
    const auto& unique =
        dimensions.registerCustom("Unique", pdg::DimensionType::Double);
    const pdg::CoordinateEncoding coordinates({1.0, 1.0, 1.0}, {0.0, 0.0, 0.0});
    pdg::HostMemoryResource hostMemory;
    std::unique_ptr<pdg::MemoryResource> deviceMemory =
        pdg::makeCudaMemoryResource(96U * 1024U * 1024U);
    pdg::PointBatch host(Count, coordinates, dimensions, hostMemory);
    pdg::PointBatch device(Count, coordinates, dimensions, *deviceMemory);
    for (pdg::PointBatch* batch : {&host, &device})
    {
        batch->materialize(repeated.id, pdg::DimensionType::Signed32);
        batch->materialize(unique.id, pdg::DimensionType::Double);
        batch->setSize(Count);
    }
    auto repeatedValues = host.hostSpan<std::int32_t>(repeated.id);
    auto uniqueValues = host.hostSpan<double>(unique.id);
    for (std::size_t point = 0; point < Count; ++point)
    {
        repeatedValues[point] =
            static_cast<std::int32_t>((point * 7919U) % 257U);
        uniqueValues[point] =
            static_cast<double>((point * 7919U) % 262147U) + 0.25;
    }

    const cudaStream_t stream =
        static_cast<cudaStream_t>(device.nativeStreamHandle());
    PDG_CUDA_CHECK(cudaMemcpyAsync(
        device.rawData(repeated.id), host.rawData(repeated.id),
        Count * sizeof(std::int32_t), cudaMemcpyHostToDevice, stream));
    PDG_CUDA_CHECK(cudaMemcpyAsync(
        device.rawData(unique.id), host.rawData(unique.id),
        Count * sizeof(double), cudaMemcpyHostToDevice, stream));
    std::unique_ptr<pdg::Allocation> devicePermutation = deviceMemory->allocate(
        Count * sizeof(std::uint64_t), alignof(std::uint64_t));

    const auto compare = [&](const pdg::OrderingProgram& program)
    {
        std::vector<std::uint64_t> expected(Count);
        std::vector<std::uint64_t> actual(Count);
        ASSERT_TRUE(pdg::orderPoints(host, program, expected.data()).exact);
        const pdg::OrderingResult result = pdg::orderPoints(
            device, program,
            static_cast<std::uint64_t*>(devicePermutation->data()));
        ASSERT_TRUE(result.exact);
        PDG_CUDA_CHECK(cudaMemcpyAsync(actual.data(), devicePermutation->data(),
                                       Count * sizeof(std::uint64_t),
                                       cudaMemcpyDeviceToHost, stream));
        PDG_CUDA_CHECK(cudaStreamSynchronize(stream));
        EXPECT_EQ(actual, expected);
    };

    pdg::OrderingProgram stable;
    stable.dimensions = {repeated.id};
    stable.algorithm = pdg::OrderingAlgorithm::Stable;
    compare(stable);

    pdg::OrderingProgram normal;
    normal.dimensions = {unique.id};
    normal.direction = pdg::OrderingDirection::Descending;
    compare(normal);

    pdg::OrderingProgram multi;
    multi.dimensions = {repeated.id, unique.id};
    compare(multi);
}

TEST(CudaOrdering, ReportsNormalTieEnvelopeBeforePublication)
{
    if (!orderingDeviceAvailable())
        GTEST_SKIP() << "no CUDA device is available";

    pdg::DimensionRegistry dimensions;
    const auto& key =
        dimensions.registerCustom("Key", pdg::DimensionType::Unsigned16);
    std::unique_ptr<pdg::MemoryResource> deviceMemory =
        pdg::makeCudaMemoryResource();
    pdg::PointBatch device(
        4, pdg::CoordinateEncoding({1.0, 1.0, 1.0}, {0.0, 0.0, 0.0}),
        dimensions, *deviceMemory);
    device.materialize(key.id, pdg::DimensionType::Unsigned16);
    device.setSize(4);
    const std::uint16_t values[] = {2, 1, 2, 0};
    const cudaStream_t stream =
        static_cast<cudaStream_t>(device.nativeStreamHandle());
    PDG_CUDA_CHECK(cudaMemcpyAsync(device.rawData(key.id), values,
                                   sizeof(values), cudaMemcpyHostToDevice,
                                   stream));
    std::unique_ptr<pdg::Allocation> permutation = deviceMemory->allocate(
        4 * sizeof(std::uint64_t), alignof(std::uint64_t));
    pdg::OrderingProgram program;
    program.dimensions = {key.id};
    EXPECT_FALSE(
        pdg::orderPoints(device, program,
                         static_cast<std::uint64_t*>(permutation->data()))
            .exact);
}

TEST(CudaOrdering, ReportsSignedZeroComparatorTieBeforePublication)
{
    if (!orderingDeviceAvailable())
        GTEST_SKIP() << "no CUDA device is available";

    pdg::DimensionRegistry dimensions;
    const auto& key =
        dimensions.registerCustom("Key", pdg::DimensionType::Double);
    std::unique_ptr<pdg::MemoryResource> deviceMemory =
        pdg::makeCudaMemoryResource();
    pdg::PointBatch device(
        4, pdg::CoordinateEncoding({1.0, 1.0, 1.0}, {0.0, 0.0, 0.0}),
        dimensions, *deviceMemory);
    device.materialize(key.id, pdg::DimensionType::Double);
    device.setSize(4);
    const double values[] = {2.0, +0.0, -0.0, 1.0};
    const cudaStream_t stream =
        static_cast<cudaStream_t>(device.nativeStreamHandle());
    PDG_CUDA_CHECK(cudaMemcpyAsync(device.rawData(key.id), values,
                                   sizeof(values), cudaMemcpyHostToDevice,
                                   stream));
    std::unique_ptr<pdg::Allocation> permutation = deviceMemory->allocate(
        4 * sizeof(std::uint64_t), alignof(std::uint64_t));
    pdg::OrderingProgram program;
    program.dimensions = {key.id};
    EXPECT_FALSE(
        pdg::orderPoints(device, program,
                         static_cast<std::uint64_t*>(permutation->data()))
            .exact);
}
} // unnamed namespace
