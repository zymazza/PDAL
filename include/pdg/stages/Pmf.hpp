#pragma once

#include <cstddef>
#include <cstdint>

namespace pdg
{

class PointBatch;

// The first exact device lane uses one bounded global raster. The planner
// preflights this fixed workspace, but it is not yet reusable across stages.
inline constexpr std::size_t PmfExactDeviceMaximumRasterCells = 4096U;
inline constexpr int PmfExactDeviceMaximumMorphologyRadius = 64;
inline constexpr std::size_t PmfExactDeviceMaximumPasses = 64U;
inline constexpr std::size_t PmfExactDeviceMaximumFixedScratchBytes =
    PmfExactDeviceMaximumRasterCells * 96U + 65536U;
inline constexpr std::size_t PmfExactDeviceScratchBytesPerPoint = 1U;

struct PmfProgram
{
    double cellSize = 1.0;
    bool exponential = true;
    double initialDistance = 0.15;
    double maxDistance = 2.5;
    double maxWindowSize = 33.0;
    double slope = 1.0;
    std::uint8_t groundClass = 2U;
    std::uint8_t otherClass = 1U;
    bool onlyGround = false;
};

struct PmfResult
{
    std::size_t rows = 0U;
    std::size_t columns = 0U;
    std::size_t groundPoints = 0U;
    std::size_t nongroundPoints = 0U;
};

[[nodiscard]] bool
pmfProgramWithinExactDeviceEnvelope(const PmfProgram& program) noexcept;

[[nodiscard]] bool pmfSupportsExactDevice(const PointBatch& hostBatch,
                                          const PmfProgram& program) noexcept;

// Reproduces the pinned PMF global-raster phase order, including its distinct
// initial fractional-cell binning and later point-lookup formulas.
[[nodiscard]] PmfResult classifyPmf(PointBatch& batch,
                                    const PmfProgram& program);

} // namespace pdg
