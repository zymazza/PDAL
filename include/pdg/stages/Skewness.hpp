#pragma once

#include <cstddef>
#include <cstdint>

namespace pdg
{

struct SkewnessProgram
{
    std::uint8_t groundClass = 2U;
    std::uint8_t otherClass = 1U;
    bool onlyGround = false;
};

struct SkewnessResult
{
    std::size_t groundPoints = 0U;
    std::size_t otherPoints = 0U;
};

inline constexpr std::size_t SkewnessExactDeviceScratchBytesPerPoint =
    sizeof(double) + sizeof(std::uint64_t);

[[nodiscard]] bool
skewnessProgramValid(const SkewnessProgram& program) noexcept;

[[nodiscard]] bool
skewnessOrderingSizeWithinDeviceEnvelope(std::size_t size) noexcept;

// Applies the pinned Bartels/Wei sequential moment recurrence to values that
// are already in the exact upstream Z order. No reduction, reassociation, or
// device libm operation is permitted in this arithmetic-sensitive finale.
[[nodiscard]] SkewnessResult
classifySkewnessSorted(const double* z, std::uint8_t* classification,
                       std::size_t size, const SkewnessProgram& program);

} // namespace pdg
