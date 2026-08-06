#pragma once

#include <pdg/Dimension.hpp>

#include <cstddef>
#include <vector>

namespace pdg
{

class PointBatch;

struct FerryCopy
{
    bool hasSource = false;
    DimensionId source;
    DimensionId destination;
    bool destinationCreated = false;
};

struct FerryProgram
{
    std::vector<FerryCopy> copies;
};

// Host and pinned-host batches complete before returning. Device batches are
// enqueued on the batch allocator's stream and preserve program order.
void executeFerry(PointBatch& batch, const FerryProgram& program,
                  std::size_t maximumHostWorkers = 0);

} // namespace pdg
