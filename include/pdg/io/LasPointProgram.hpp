#pragma once

#include <pdg/Dimension.hpp>
#include <pdg/io/Las.hpp>
#include <pdg/stages/Assign.hpp>

#include <cstddef>
#include <span>

namespace pdg::las
{

// Executes an ordered, fused point program against the canonical format-7
// output produced by translateDefaultInto. The selector is intentionally
// conservative: unsupported input fields and layout conversions remain on
// pinned PDAL.
[[nodiscard]] bool
supportsDefaultPointProgram(const FileView& input, const AssignProgram& program,
                            const DimensionRegistry& dimensions) noexcept;

void applyDefaultPointProgram(std::span<std::byte> canonicalOutput,
                              const FileView& input,
                              const AssignProgram& program,
                              DimensionRegistry& dimensions,
                              std::size_t maximumHostWorkers = 0);

} // namespace pdg::las
