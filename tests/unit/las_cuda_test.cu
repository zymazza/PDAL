#include <pdg/Cuda.hpp>
#include <pdg/Memory.hpp>
#include <pdg/io/Las.hpp>
#include <pdg/io/LasCuda.hpp>
#include <pdg/io/LasTranslate.hpp>
#include <pdg/io/LasTranslateCuda.hpp>

#include <gtest/gtest.h>

#include <cuda_runtime_api.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <type_traits>
#include <vector>

namespace
{
std::vector<std::byte> readCudaFixture(const std::string& relative)
{
    const std::filesystem::path path =
        std::filesystem::path(PDG_TEST_DATA_DIR) / relative;
    std::ifstream input(path, std::ios::binary);
    if (!input)
        throw std::runtime_error("unable to open fixture: " + path.string());
    const std::vector<char> characters((std::istreambuf_iterator<char>(input)),
                                       std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(characters.size());
    for (std::size_t index = 0; index < characters.size(); ++index)
        bytes[index] = static_cast<std::byte>(characters[index]);
    return bytes;
}

template <typename T>
void writeCudaValue(std::vector<std::byte>& bytes, std::size_t offset, T value)
{
    static_assert(std::is_trivially_copyable_v<T>);
    if (offset > bytes.size() || bytes.size() - offset < sizeof(T))
        throw std::out_of_range("synthetic CUDA LAS write exceeds buffer");
    std::memcpy(bytes.data() + offset, &value, sizeof(T));
}

std::vector<std::byte> syntheticCudaLas(std::uint8_t pointFormat,
                                        std::size_t pointCount)
{
    const bool extended = pointFormat >= 6;
    const std::size_t headerBytes = extended ? 375 : 227;
    const std::size_t basePointBytes =
        pdg::las::minimumPointRecordLength(pointFormat);
    constexpr std::size_t ExtraPointBytes = 3;
    const std::size_t pointBytes = basePointBytes + ExtraPointBytes;
    std::vector<std::byte> bytes(headerBytes + pointCount * pointBytes);
    bytes[0] = std::byte{'L'};
    bytes[1] = std::byte{'A'};
    bytes[2] = std::byte{'S'};
    bytes[3] = std::byte{'F'};
    if (extended)
        writeCudaValue<std::uint16_t>(bytes, 6, 1U << 4U);
    writeCudaValue<std::uint8_t>(bytes, 24, 1);
    writeCudaValue<std::uint8_t>(bytes, 25, extended ? 4 : 2);
    writeCudaValue<std::uint16_t>(bytes, 94,
                                  static_cast<std::uint16_t>(headerBytes));
    writeCudaValue<std::uint32_t>(bytes, 96,
                                  static_cast<std::uint32_t>(headerBytes));
    writeCudaValue(bytes, 104, pointFormat);
    writeCudaValue<std::uint16_t>(bytes, 105,
                                  static_cast<std::uint16_t>(pointBytes));
    if (extended)
        writeCudaValue<std::uint64_t>(bytes, 247, pointCount);
    else
        writeCudaValue<std::uint32_t>(bytes, 107,
                                      static_cast<std::uint32_t>(pointCount));
    for (std::size_t axis = 0; axis < 3; ++axis)
        writeCudaValue<double>(bytes, 131 + axis * sizeof(double), 0.01);

    for (std::size_t index = 0; index < pointCount; ++index)
    {
        const std::size_t record = headerBytes + index * pointBytes;
        const std::int32_t coordinate =
            static_cast<std::int32_t>(index % 100003U) - 50001;
        writeCudaValue(bytes, record, coordinate);
        writeCudaValue(bytes, record + 4, -coordinate);
        writeCudaValue(bytes, record + 8,
                       static_cast<std::int32_t>((index * 65521U) % 200003U) -
                           100001);
        writeCudaValue<std::uint16_t>(bytes, record + 12,
                                      static_cast<std::uint16_t>(index * 257U));
        if (pointFormat <= 3)
        {
            const std::uint8_t returnNumber =
                static_cast<std::uint8_t>(index % 5U + 1U);
            const std::uint8_t numberOfReturns = static_cast<std::uint8_t>(
                std::max<std::size_t>(returnNumber, index % 5U + 1U));
            writeCudaValue<std::uint8_t>(
                bytes, record + 14,
                static_cast<std::uint8_t>(returnNumber |
                                          (numberOfReturns << 3U) |
                                          (((index >> 1U) & 1U) << 6U) |
                                          (((index >> 2U) & 1U) << 7U)));
            const std::uint8_t classification =
                static_cast<std::uint8_t>(index % 97U == 0 ? 12 : index % 32U);
            writeCudaValue<std::uint8_t>(
                bytes, record + 15,
                static_cast<std::uint8_t>(classification |
                                          (((index >> 3U) & 1U) << 5U) |
                                          (((index >> 4U) & 1U) << 6U) |
                                          (((index >> 5U) & 1U) << 7U)));
            writeCudaValue<std::int8_t>(
                bytes, record + 16,
                static_cast<std::int8_t>(static_cast<int>(index % 256U) - 128));
            writeCudaValue<std::uint8_t>(
                bytes, record + 17, static_cast<std::uint8_t>(index * 29U));
            writeCudaValue<std::uint16_t>(
                bytes, record + 18, static_cast<std::uint16_t>(index * 313U));
            if (pointFormat == 1 || pointFormat == 3)
                writeCudaValue<std::uint64_t>(bytes, record + 20,
                                              0x7ff8000000000000ULL | index);
            const std::size_t colorOffset = pointFormat == 2   ? 20
                                            : pointFormat == 3 ? 28
                                                               : 0;
            if (colorOffset)
                for (std::size_t channel = 0; channel < 3; ++channel)
                    writeCudaValue<std::uint16_t>(
                        bytes, record + colorOffset + channel * 2U,
                        static_cast<std::uint16_t>(index * (channel + 11U)));
        }
        else
        {
            const std::uint8_t returnNumber =
                static_cast<std::uint8_t>(index % 15U + 1U);
            const std::uint8_t numberOfReturns = static_cast<std::uint8_t>(
                std::max<std::size_t>(returnNumber, index % 15U + 1U));
            writeCudaValue<std::uint8_t>(
                bytes, record + 14,
                static_cast<std::uint8_t>(returnNumber |
                                          (numberOfReturns << 4U)));
            writeCudaValue<std::uint8_t>(
                bytes, record + 15, static_cast<std::uint8_t>(index * 73U));
            writeCudaValue<std::uint8_t>(
                bytes, record + 16, static_cast<std::uint8_t>(index * 67U));
            writeCudaValue<std::uint8_t>(
                bytes, record + 17, static_cast<std::uint8_t>(index * 29U));
            writeCudaValue<std::int16_t>(
                bytes, record + 18,
                static_cast<std::int16_t>(
                    static_cast<int>((index * 40503U) & 0xffffU) - 32768));
            writeCudaValue<std::uint16_t>(
                bytes, record + 20, static_cast<std::uint16_t>(index * 313U));
            writeCudaValue<std::uint64_t>(bytes, record + 22,
                                          0x7ff8000000000000ULL | index);
            if (pointFormat == 7 || pointFormat == 8)
                for (std::size_t channel = 0; channel < 3; ++channel)
                    writeCudaValue<std::uint16_t>(
                        bytes, record + 30 + channel * 2U,
                        static_cast<std::uint16_t>(index * (channel + 11U)));
            if (pointFormat == 8)
                writeCudaValue<std::uint16_t>(
                    bytes, record + 36,
                    static_cast<std::uint16_t>(index * 719U));
        }
        for (std::size_t extra = 0; extra < ExtraPointBytes; ++extra)
            bytes[record + basePointBytes + extra] =
                static_cast<std::byte>((index * 31U + extra * 17U) & 0xffU);
    }
    return bytes;
}
} // unnamed namespace

TEST(CudaLasPointIo, RejectsInvalidLaunchArgumentsWithoutADriver)
{
    EXPECT_THROW(pdg::las::decodeCoordinatesAsync(nullptr, 11, 0, nullptr,
                                                  nullptr, nullptr, nullptr),
                 std::invalid_argument);
    EXPECT_THROW(pdg::las::decodeCoordinatesAsync(nullptr, 12, 1, nullptr,
                                                  nullptr, nullptr, nullptr),
                 std::invalid_argument);
    EXPECT_NO_THROW(pdg::las::decodeCoordinatesAsync(
        nullptr, 12, 0, nullptr, nullptr, nullptr, nullptr));
}

TEST(CudaMemoryResource, ValidatesPinnedAllocationsWithoutADriver)
{
    auto memory = pdg::makeCudaPinnedMemoryResource();
    EXPECT_EQ(memory->kind(), pdg::MemoryKind::PinnedHost);
    EXPECT_EQ(memory->nativeStreamHandle(), nullptr);
    EXPECT_THROW(static_cast<void>(memory->allocate(1, 3)),
                 std::invalid_argument);
    EXPECT_THROW(static_cast<void>(memory->allocate(1, 512)),
                 std::invalid_argument);
    const auto empty = memory->allocate(0, alignof(std::max_align_t));
    EXPECT_EQ(empty->data(), nullptr);
    EXPECT_EQ(empty->size(), 0U);
    EXPECT_EQ(empty->kind(), pdg::MemoryKind::PinnedHost);
}

TEST(CudaLasTranslation, EmptyOutputMatchesHostWithoutADriver)
{
    const auto bytes = syntheticCudaLas(7, 0);
    const pdg::las::FileView file(bytes);
    const pdg::las::DefaultTranslationMetadata metadata{
        1, 2024, pdg::las::oracleSoftwareId()};
    const auto expected = pdg::las::translateDefault(file, metadata, 1);
    const auto actual = pdg::las::translateDefaultCuda(file, metadata, 257);
    EXPECT_EQ(actual, expected);
    EXPECT_THROW(
        static_cast<void>(pdg::las::translateDefaultCuda(file, metadata, 0)),
        std::invalid_argument);
}

TEST(CudaLasPointIo, CoordinateRoundTripIsByteExact)
{
    try
    {
        if (pdg::cudaDevices().empty())
            GTEST_SKIP() << "no CUDA device is available";
    }
    catch (const pdg::CudaError& error)
    {
        GTEST_SKIP() << "CUDA runtime is unavailable: " << error.what();
    }

    const auto bytes = readCudaFixture("las/simple.las");
    const pdg::las::FileView file(bytes);
    const std::size_t count =
        static_cast<std::size_t>(file.header().pointCount);
    const std::size_t stride = file.header().pointRecordLength;
    const std::size_t recordBytes = count * stride;
    const auto recordsBegin = bytes.begin() + file.header().pointDataOffset;
    const std::vector<std::byte> expected(recordsBegin,
                                          recordsBegin + recordBytes);
    std::vector<std::byte> actual(recordBytes);

    auto memory = pdg::makeCudaMemoryResource(64U * 1024U * 1024U);
    EXPECT_THROW(static_cast<void>(memory->allocate(1, 3)),
                 std::invalid_argument);
    auto records = memory->allocate(recordBytes, alignof(std::max_align_t));
    auto x =
        memory->allocate(count * sizeof(std::int32_t), alignof(std::int32_t));
    auto y =
        memory->allocate(count * sizeof(std::int32_t), alignof(std::int32_t));
    auto z =
        memory->allocate(count * sizeof(std::int32_t), alignof(std::int32_t));
    const auto stream = static_cast<cudaStream_t>(memory->nativeStreamHandle());

    PDG_CUDA_CHECK(cudaMemcpyAsync(records->data(), expected.data(),
                                   recordBytes, cudaMemcpyHostToDevice,
                                   stream));
    pdg::las::decodeCoordinatesAsync(
        records->data(), stride, count, static_cast<std::int32_t*>(x->data()),
        static_cast<std::int32_t*>(y->data()),
        static_cast<std::int32_t*>(z->data()), stream);
    pdg::las::packCoordinatesAsync(static_cast<const std::int32_t*>(x->data()),
                                   static_cast<const std::int32_t*>(y->data()),
                                   static_cast<const std::int32_t*>(z->data()),
                                   count, records->data(), stride, stream);
    PDG_CUDA_CHECK(cudaMemcpyAsync(actual.data(), records->data(), recordBytes,
                                   cudaMemcpyDeviceToHost, stream));
    PDG_CUDA_CHECK(cudaStreamSynchronize(stream));

    EXPECT_EQ(actual, expected);
}

TEST(CudaLasTranslation, CompleteOutputMatchesExactHostPath)
{
    try
    {
        if (pdg::cudaDevices().empty())
            GTEST_SKIP() << "no CUDA device is available";
    }
    catch (const pdg::CudaError& error)
    {
        GTEST_SKIP() << "CUDA runtime is unavailable: " << error.what();
    }

    const auto bytes = readCudaFixture("las/simple.las");
    const pdg::las::FileView file(bytes);
    ASSERT_TRUE(pdg::las::supportsDefaultCudaTranslation(file));
    const pdg::las::DefaultTranslationMetadata metadata{
        1, 2024, pdg::las::oracleSoftwareId()};
    const auto expected = pdg::las::translateDefault(file, metadata, 1);
    const auto actual = pdg::las::translateDefaultCuda(file, metadata, 257);
    EXPECT_EQ(actual, expected);
}

TEST(CudaLasTranslation, SupportedFormatMatrixMatchesHostAcrossChunks)
{
    try
    {
        if (pdg::cudaDevices().empty())
            GTEST_SKIP() << "no CUDA device is available";
    }
    catch (const pdg::CudaError& error)
    {
        GTEST_SKIP() << "CUDA runtime is unavailable: " << error.what();
    }

    constexpr std::array<std::uint8_t, 7> Formats{0, 1, 2, 3, 6, 7, 8};
    const pdg::las::DefaultTranslationMetadata metadata{
        1, 2024, pdg::las::oracleSoftwareId()};
    for (const std::uint8_t pointFormat : Formats)
    {
        SCOPED_TRACE(static_cast<int>(pointFormat));
        const auto bytes = syntheticCudaLas(pointFormat, 65537);
        const pdg::las::FileView file(bytes);
        ASSERT_TRUE(pdg::las::supportsDefaultCudaTranslation(file));
        const auto expected = pdg::las::translateDefault(file, metadata, 1);
        const auto actual =
            pdg::las::translateDefaultCuda(file, metadata, 4093);
        EXPECT_EQ(actual, expected);
    }
}
