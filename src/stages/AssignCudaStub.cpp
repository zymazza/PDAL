#include <pdg/PointBatch.hpp>
#include <pdg/stages/Assign.hpp>

#include <stdexcept>

namespace pdg
{

void executeAssignDevice(PointBatch&, const AssignProgram&)
{
    throw std::runtime_error("PDG was built without CUDA assignment support");
}

} // namespace pdg
