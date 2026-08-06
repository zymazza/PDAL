#include <pdg/Cuda.hpp>
#include <pdg/Memory.hpp>
#include <pdg/PointBatch.hpp>
#include <pdg/stages/Assign.hpp>

#include <gtest/gtest.h>

#include <cuda_runtime_api.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace
{
pdg::CoordinateEncoding cudaAssignCoordinates()
{
    return {{0.001, 0.001, 0.001}, {500000.0, 4800000.0, 100.0}};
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

void copyToDevice(pdg::PointBatch& device, const pdg::PointBatch& host,
                  pdg::DimensionId id)
{
    const pdg::ColumnInfo& column = host.columnInfo(id);
    const std::size_t bytes =
        host.size() * pdg::dimensionTypeSize(column.physicalType);
    const auto stream = static_cast<cudaStream_t>(device.nativeStreamHandle());
    PDG_CUDA_CHECK(cudaMemcpyAsync(device.rawData(id), host.rawData(id), bytes,
                                   cudaMemcpyHostToDevice, stream));
}

void expectDeviceColumnEqualsHost(const pdg::PointBatch& device,
                                  const pdg::PointBatch& host,
                                  pdg::DimensionId id)
{
    const pdg::ColumnInfo& column = host.columnInfo(id);
    const std::size_t bytes =
        host.size() * pdg::dimensionTypeSize(column.physicalType);
    std::vector<std::byte> actual(bytes);
    const auto stream = static_cast<cudaStream_t>(device.nativeStreamHandle());
    PDG_CUDA_CHECK(cudaMemcpyAsync(actual.data(), device.rawData(id), bytes,
                                   cudaMemcpyDeviceToHost, stream));
    PDG_CUDA_CHECK(cudaStreamSynchronize(stream));
    const auto* expected = static_cast<const std::byte*>(host.rawData(id));
    const auto mismatch = std::mismatch(actual.begin(), actual.end(), expected);
    EXPECT_EQ(mismatch.first, actual.end())
        << "dimension " << id.value() << ", first differing byte "
        << static_cast<std::size_t>(mismatch.first - actual.begin());
}
} // unnamed namespace

TEST(CudaAssign, OrderedArithmeticAndLogicalProgramMatchesHostBytes)
{
    if (!cudaDeviceAvailable())
        GTEST_SKIP() << "no CUDA device is available";

    constexpr std::size_t Count = 65537;
    pdg::DimensionRegistry dimensions;
    const pdg::DimensionId source =
        dimensions.registerCustom("Source", pdg::DimensionType::Double).id;
    const pdg::DimensionId denominator =
        dimensions.registerCustom("Denominator", pdg::DimensionType::Double).id;
    const pdg::DimensionId middle =
        dimensions.registerCustom("Middle", pdg::DimensionType::Double).id;
    const pdg::DimensionId destination =
        dimensions.registerCustom("Destination", pdg::DimensionType::Signed32)
            .id;
    const pdg::DimensionId divide =
        dimensions.registerCustom("Divide", pdg::DimensionType::Double).id;
    const pdg::DimensionId flag =
        dimensions.registerCustom("AssignFlag", pdg::DimensionType::Unsigned8)
            .id;
    const std::vector<std::string> specifications = {
        "Middle = Source * 7 - 3", "Destination = Middle / 2",
        "AssignFlag = 1 WHERE Destination >= -100 && Destination <= 100",
        "Divide = Source / Denominator", "AssignFlag = 2 WHERE isnan(Divide)"};
    const pdg::AssignProgram program =
        pdg::compileAssignments(specifications, dimensions);
    ASSERT_TRUE(pdg::assignSupportsExactDevice(program));

    pdg::HostMemoryResource hostMemory;
    auto deviceMemory = pdg::makeCudaMemoryResource(32U * 1024U * 1024U);
    pdg::PointBatch host(Count, cudaAssignCoordinates(), dimensions,
                         hostMemory);
    pdg::PointBatch device(Count, cudaAssignCoordinates(), dimensions,
                           *deviceMemory);
    for (pdg::PointBatch* batch : {&host, &device})
    {
        batch->materialize(source);
        batch->materialize(denominator);
        batch->setSize(Count);
    }
    for (std::size_t index = 0; index < Count; ++index)
    {
        const std::int64_t centered =
            static_cast<std::int64_t>((index * 7919U) % 10000U) - 5000;
        host.data<double>(source)[index] = static_cast<double>(centered) / 8.0;
        host.data<double>(denominator)[index] =
            index % 17U == 0 ? 0.0 : static_cast<double>(index % 13U + 1U);
    }
    copyToDevice(device, host, source);
    copyToDevice(device, host, denominator);

    pdg::executeAssign(host, program, 1);
    pdg::executeAssign(device, program);
    for (pdg::DimensionId id : {middle, destination, divide, flag})
        expectDeviceColumnEqualsHost(device, host, id);
}

TEST(CudaAssign, PreservesProgramOrderAcrossLaunchChunks)
{
    if (!cudaDeviceAvailable())
        GTEST_SKIP() << "no CUDA device is available";

    constexpr std::size_t Count = 32769;
    constexpr std::size_t AssignmentCount = 19;
    pdg::DimensionRegistry dimensions;
    const pdg::DimensionId source =
        dimensions.registerCustom("Source", pdg::DimensionType::Signed32).id;
    std::array<pdg::DimensionId, AssignmentCount> chain;
    std::vector<std::string> specifications;
    specifications.reserve(AssignmentCount);
    for (std::size_t index = 0; index < AssignmentCount; ++index)
    {
        const std::string name = "Chain" + std::to_string(index);
        chain[index] =
            dimensions.registerCustom(name, pdg::DimensionType::Signed32).id;
        specifications.push_back(name + " = " +
                                 (index == 0
                                      ? std::string("Source")
                                      : "Chain" + std::to_string(index - 1U)) +
                                 " + 1");
    }
    const pdg::AssignProgram program =
        pdg::compileAssignments(specifications, dimensions);
    ASSERT_TRUE(pdg::assignSupportsExactDevice(program));

    pdg::HostMemoryResource hostMemory;
    auto deviceMemory = pdg::makeCudaMemoryResource(16U * 1024U * 1024U);
    pdg::PointBatch host(Count, cudaAssignCoordinates(), dimensions,
                         hostMemory);
    pdg::PointBatch device(Count, cudaAssignCoordinates(), dimensions,
                           *deviceMemory);
    for (pdg::PointBatch* batch : {&host, &device})
    {
        batch->materialize(source);
        batch->setSize(Count);
    }
    for (std::size_t index = 0; index < Count; ++index)
        host.data<std::int32_t>(source)[index] =
            static_cast<std::int32_t>(index % 10000U) - 5000;
    copyToDevice(device, host, source);

    pdg::executeAssign(host, program, 1);
    pdg::executeAssign(device, program);
    expectDeviceColumnEqualsHost(device, host, chain.back());
}

TEST(CudaAssign, SpecialDoubleValuesMatchHostBitForBit)
{
    if (!cudaDeviceAvailable())
        GTEST_SKIP() << "no CUDA device is available";

    constexpr std::size_t Count = 4097;
    pdg::DimensionRegistry dimensions;
    const pdg::DimensionId source =
        dimensions.registerCustom("Source", pdg::DimensionType::Double).id;
    const std::array<std::string, 5> destinationNames = {
        "Copied", "Negated", "Added", "Multiplied", "Divided"};
    std::array<pdg::DimensionId, destinationNames.size()> destinations;
    for (std::size_t index = 0; index < destinationNames.size(); ++index)
        destinations[index] = dimensions
                                  .registerCustom(destinationNames[index],
                                                  pdg::DimensionType::Double)
                                  .id;
    const pdg::DimensionId flag =
        dimensions.registerCustom("AssignFlag", pdg::DimensionType::Unsigned8)
            .id;
    const std::vector<std::string> specifications = {
        "Copied = Source",
        "Negated = -Source",
        "Added = Source + 1",
        "Multiplied = Source * -2",
        "Divided = Source / 3",
        "AssignFlag = 1 WHERE isnan(Source) || Source == highest() || Source "
        "== lowest()"};
    const pdg::AssignProgram program =
        pdg::compileAssignments(specifications, dimensions);
    ASSERT_TRUE(pdg::assignSupportsExactDevice(program));

    pdg::HostMemoryResource hostMemory;
    auto deviceMemory = pdg::makeCudaMemoryResource(8U * 1024U * 1024U);
    pdg::PointBatch host(Count, cudaAssignCoordinates(), dimensions,
                         hostMemory);
    pdg::PointBatch device(Count, cudaAssignCoordinates(), dimensions,
                           *deviceMemory);
    for (pdg::PointBatch* batch : {&host, &device})
    {
        batch->materialize(source);
        batch->setSize(Count);
    }
    constexpr std::array<std::uint64_t, 11> ValueBits = {
        0x0000000000000000ULL, 0x8000000000000000ULL, 0x0000000000000001ULL,
        0x8000000000000001ULL, 0x7fefffffffffffffULL, 0xffefffffffffffffULL,
        0x7ff0000000000000ULL, 0xfff0000000000000ULL, 0x7ff8000000001234ULL,
        0xfff8000000005678ULL, 0x7ff0000000001234ULL};
    for (std::size_t index = 0; index < Count; ++index)
        host.data<double>(source)[index] =
            std::bit_cast<double>(ValueBits[index % ValueBits.size()]);
    copyToDevice(device, host, source);

    pdg::executeAssign(host, program, 1);
    pdg::executeAssign(device, program);
    for (pdg::DimensionId destination : destinations)
        expectDeviceColumnEqualsHost(device, host, destination);
    expectDeviceColumnEqualsHost(device, host, flag);
}

TEST(CudaAssign, RejectsOperationsOutsideExactDeviceEnvelope)
{
    pdg::DimensionRegistry dimensions;
    dimensions.registerCustom("Source", pdg::DimensionType::Double);
    const std::vector<std::string> specifications = {"Result = sqrt(Source)"};
    const pdg::AssignProgram program =
        pdg::compileAssignments(specifications, dimensions);
    EXPECT_FALSE(pdg::assignSupportsExactDevice(program));

    if (!cudaDeviceAvailable())
        GTEST_SKIP() << "no CUDA device is available";
    auto memory = pdg::makeCudaMemoryResource();
    pdg::PointBatch batch(0, cudaAssignCoordinates(), dimensions, *memory);
    EXPECT_THROW(pdg::executeAssign(batch, program), std::invalid_argument);
}
