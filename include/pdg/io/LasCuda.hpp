#pragma once

#include <pdg/Cuda.hpp>

#include <cstddef>
#include <cstdint>

#if PDG_HAS_CUDA
namespace pdg::las
{

void decodeCoordinatesAsync(const void* interleavedRecords,
                            std::size_t recordStride, std::size_t count,
                            std::int32_t* x, std::int32_t* y, std::int32_t* z,
                            cudaStream_t stream);
void packCoordinatesAsync(const std::int32_t* x, const std::int32_t* y,
                          const std::int32_t* z, std::size_t count,
                          void* interleavedRecords, std::size_t recordStride,
                          cudaStream_t stream);

} // namespace pdg::las
#endif
