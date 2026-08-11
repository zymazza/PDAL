#pragma once

#include <pdg/Dimension.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace pdg
{

class PointBatch;

enum class OrderingDirection : std::uint8_t
{
    Ascending,
    Descending
};

enum class OrderingAlgorithm : std::uint8_t
{
    Normal,
    Stable
};

struct OrderingProgram
{
    // PDAL applies these passes from first to last. For more than one
    // dimension the first pass is std::sort and every later pass is stable,
    // making the final listed dimension the primary key.
    std::vector<DimensionId> dimensions;
    OrderingDirection direction = OrderingDirection::Ascending;
    OrderingAlgorithm algorithm = OrderingAlgorithm::Normal;
};

struct OrderingResult
{
    // Normal single-key and multi-key CUDA sorting is exact only when the
    // final key has no comparator-equivalent ties. The device implementation
    // reports that data-dependent condition after sorting.
    bool exact = true;
};

// The bounded whole-view exact lane stages one binary64 key and retains one
// uint64 output-position -> input-position permutation on device.
inline constexpr std::size_t OrderingExactDeviceScratchBytesPerPoint =
    sizeof(double) + sizeof(std::uint64_t);

// Checks the static CUDA envelope. A successful check may still produce
// OrderingResult::exact == false when a normal/multi-key final dimension has
// ties; callers must then retain the host result.
[[nodiscard]] bool
orderingMaySupportExactDevice(const PointBatch& hostBatch,
                              const OrderingProgram& program) noexcept;

// Writes output-position -> input-position indices into permutation. The
// pointer belongs to the same memory domain as batch. Host execution exactly
// reproduces PDAL's std::sort/stable_sort pass sequence.
[[nodiscard]] OrderingResult orderPoints(PointBatch& batch,
                                         const OrderingProgram& program,
                                         std::uint64_t* permutation);

} // namespace pdg
