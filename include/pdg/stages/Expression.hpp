#pragma once

#include <pdg/Expression.hpp>

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace pdg
{

class PointBatch;

struct PredicateProgram
{
    CompiledExpression expression;
    std::vector<DimensionId> reads;
};

[[nodiscard]] PredicateProgram compilePredicate(std::string_view specification,
                                                DimensionRegistry& dimensions);

[[nodiscard]] bool
predicateSupportsExactDevice(const PredicateProgram& program) noexcept;
[[nodiscard]] bool
predicateSupportsExactDevice(const PointBatch& batch,
                             const PredicateProgram& program) noexcept;

// Writes one byte per point (zero rejects, one keeps). Host calls complete
// before returning; device calls enqueue onto the batch allocator's stream.
void evaluatePredicate(PointBatch& batch, const PredicateProgram& program,
                       std::uint8_t* keep, std::size_t maximumHostWorkers = 0);

} // namespace pdg
