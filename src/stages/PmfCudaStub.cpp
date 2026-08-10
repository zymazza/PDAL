#include <pdg/PointBatch.hpp>
#include <pdg/stages/Pmf.hpp>

#include <stdexcept>

namespace pdg
{

PmfResult classifyPmfDevice(PointBatch&, const PmfProgram&)
{
    throw std::runtime_error("CUDA PMF support is not available");
}

} // namespace pdg
