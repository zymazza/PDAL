#pragma once

#include <pdg/Cuda.hpp>
#include <pdg/io/LasTranslate.hpp>

#include <cstddef>
#include <vector>

#if PDG_HAS_CUDA
namespace pdg::las
{

[[nodiscard]] bool
supportsDefaultCudaTranslation(const FileView& input) noexcept;
[[nodiscard]] std::vector<std::byte>
translateDefaultCuda(const FileView& input,
                     const DefaultTranslationMetadata& metadata,
                     std::size_t chunkPoints = 1U << 20U);

} // namespace pdg::las
#endif
