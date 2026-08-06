#include <pdg/Memory.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <stdexcept>

TEST(HostMemoryResource, AllocatesAlignedOwnedMemory)
{
    pdg::HostMemoryResource memory;
    EXPECT_EQ(memory.nativeStreamHandle(), nullptr);
    auto allocation = memory.allocate(4096, 64);
    ASSERT_NE(allocation->data(), nullptr);
    EXPECT_EQ(allocation->size(), 4096U);
    EXPECT_EQ(allocation->kind(), pdg::MemoryKind::Host);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(allocation->data()) % 64U, 0U);
}

TEST(HostMemoryResource, HandlesZeroAndRejectsBadAlignment)
{
    pdg::HostMemoryResource memory;
    const auto empty = memory.allocate(0, 1);
    EXPECT_EQ(empty->data(), nullptr);
    EXPECT_EQ(empty->size(), 0U);
    EXPECT_THROW(static_cast<void>(memory.allocate(1, 24)),
                 std::invalid_argument);
}
