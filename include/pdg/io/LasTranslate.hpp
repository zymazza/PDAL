#pragma once

#include <pdg/io/Las.hpp>

#include <cstddef>
#include <cstdint>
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
[[nodiscard]] std::vector<std::byte>
translateDefault(const FileView& input,
                 const DefaultTranslationMetadata& metadata,
                 std::size_t maximumWorkers = 0);

} // namespace pdg::las
