#pragma once

#include <cstddef>
#include <cstdint>

namespace pdg
{

class PointBatch;

// The first exact device lane uses a global raster and a deterministic direct
// eight-neighbor inpaint. Larger canvases fail closed to the pinned host stage
// until the planner-owned scalable grid workspace is qualified.
inline constexpr std::size_t SmrfExactDeviceMaximumRasterCells = 4096U;
inline constexpr int SmrfExactDeviceMaximumMorphologyRadius = 64;
inline constexpr std::size_t SmrfExactDeviceMaximumFixedScratchBytes =
    SmrfExactDeviceMaximumRasterCells * 128U + 65536U;

struct SmrfProgram
{
    double cell = 1.0;
    double slope = 0.15;
    double window = 18.0;
    double scalar = 1.25;
    double threshold = 0.5;
    double cut = 0.0;
    std::uint8_t groundClass = 2U;
    std::uint8_t otherClass = 1U;
    bool onlyGround = false;
};

struct SmrfResult
{
    std::size_t rows = 0U;
    std::size_t columns = 0U;
    std::size_t groundPoints = 0U;
    std::size_t nongroundPoints = 0U;
};

// The exact primitive consumes logical-double XYZ and an unsigned-byte
// Classification column. Return, ignore, class-bit, and where selection stay
// in the PDAL wrapper so unselected records remain byte-identical.
[[nodiscard]] bool smrfSupportsExactDevice(const PointBatch& hostBatch,
                                           const SmrfProgram& program) noexcept;

// Reproduces the pinned SMRF raster phase order. Host execution is the exact
// reference and device execution uses the same column-major grid contract.
[[nodiscard]] SmrfResult classifySmrf(PointBatch& batch,
                                      const SmrfProgram& program);

} // namespace pdg
