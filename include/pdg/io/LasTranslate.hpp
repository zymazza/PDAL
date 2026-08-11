#pragma once

#include <pdg/io/Las.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace pdg::las
{

struct DefaultTranslationMetadata
{
    std::uint16_t creationDayOfYear = 1;
    std::uint16_t creationYear = 1900;
    std::string softwareId;
};

[[nodiscard]] std::string oracleSoftwareId();
[[nodiscard]] bool supportsDefaultTranslation(const FileView& input) noexcept;
[[nodiscard]] std::size_t defaultTranslationSize(const FileView& input);
void translateDefaultInto(const FileView& input,
                          const DefaultTranslationMetadata& metadata,
                          std::span<std::byte> output,
                          std::size_t maximumWorkers = 0);
// Overlays one final standard dimension onto the canonical LAS 1.4 / format 7
// image produced by translateDefaultInto. The narrow first endpoint envelope
// supports only explicitly declared byte overlays; callers must retain pinned
// PDAL for any other writer option, record layout, or cardinality.
void overlayDefaultUserData(std::span<std::byte> canonicalOutput,
                            std::span<const std::uint8_t> values);
void overlayDefaultClassification(std::span<std::byte> canonicalOutput,
                                  std::span<const std::uint8_t> values);
[[nodiscard]] std::vector<std::byte>
translateDefault(const FileView& input,
                 const DefaultTranslationMetadata& metadata,
                 std::size_t maximumWorkers = 0);

} // namespace pdg::las
