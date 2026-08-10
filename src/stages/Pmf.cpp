/******************************************************************************
 * PMF compatibility implementation derived from PDAL's BSD-licensed
 * filters.pmf and MathUtils morphology code.
 * Copyright (c) 2015-2017, 2020 Bradley J Chambers
 * Copyright (c) 2026 PDAL-GPU contributors
 ******************************************************************************/

#include <pdg/PointBatch.hpp>
#include <pdg/stages/Pmf.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

namespace pdg
{
namespace
{
constexpr DimensionId X(StandardDimension::X);
constexpr DimensionId Y(StandardDimension::Y);
constexpr DimensionId Z(StandardDimension::Z);
constexpr DimensionId Classification(StandardDimension::Classification);

struct RasterFrame
{
    double minimumX = 0.0;
    double minimumY = 0.0;
    std::size_t rows = 0U;
    std::size_t columns = 0U;

    [[nodiscard]] std::size_t size() const noexcept
    {
        return rows * columns;
    }
};

struct PmfPass
{
    int radius = 0;
    double threshold = 0.0;
};

bool programValid(const PmfProgram& program) noexcept
{
    return std::isfinite(program.cellSize) && program.cellSize > 0.0 &&
           std::isfinite(program.initialDistance) &&
           std::isfinite(program.maxDistance) &&
           std::isfinite(program.maxWindowSize) &&
           program.maxWindowSize >= 0.0 && std::isfinite(program.slope) &&
           (program.onlyGround || program.groundClass != program.otherClass);
}

bool makeSchedule(const PmfProgram& program, std::vector<PmfPass>& passes,
                  bool bounded) noexcept
{
    if (!programValid(program))
        return false;
    double previousWindow = 0.0;
    for (std::size_t iteration = 0U; previousWindow < program.maxWindowSize;
         ++iteration)
    {
        if (bounded && iteration >= PmfExactDeviceMaximumPasses)
            return false;
        if (iteration >
            static_cast<std::size_t>((std::numeric_limits<int>::max)()))
            return false;
        double window = 0.0;
        if (program.exponential)
            window = program.cellSize *
                     (2.0 * std::pow(2.0, static_cast<int>(iteration)) + 1.0);
        else
            window = program.cellSize *
                     (2.0 * static_cast<double>((iteration + 1U) * 2U) + 1.0);
        if (!std::isfinite(window) || window <= previousWindow)
            return false;

        double threshold = program.initialDistance;
        if (iteration != 0U)
            threshold =
                program.slope * (window - previousWindow) * program.cellSize +
                program.initialDistance;
        if (threshold > program.maxDistance)
            threshold = program.maxDistance;
        if (!std::isfinite(threshold))
            return false;

        const double radiusValue = 0.5 * (window - 1.0);
        if (!std::isfinite(radiusValue) ||
            radiusValue >
                static_cast<double>((std::numeric_limits<int>::max)()) ||
            radiusValue <
                static_cast<double>((std::numeric_limits<int>::min)()))
            return false;
        const int radius = static_cast<int>(radiusValue);
        if (bounded && radius > PmfExactDeviceMaximumMorphologyRadius)
            return false;
        try
        {
            passes.push_back({radius, threshold});
        }
        catch (const std::exception&)
        {
            return false;
        }
        previousWindow = window;
    }
    return true;
}

RasterFrame frameFor(const PointBatch& batch, const PmfProgram& program)
{
    const double* x = batch.data<double>(X);
    const double* y = batch.data<double>(Y);
    double minimumX = x[0];
    double maximumX = x[0];
    double minimumY = y[0];
    double maximumY = y[0];
    for (std::size_t point = 1U; point < batch.size(); ++point)
    {
        minimumX = (std::min)(minimumX, x[point]);
        maximumX = (std::max)(maximumX, x[point]);
        minimumY = (std::min)(minimumY, y[point]);
        maximumY = (std::max)(maximumY, y[point]);
    }
    const double columns = (maximumX - minimumX) / program.cellSize + 1.0;
    const double rows = (maximumY - minimumY) / program.cellSize + 1.0;
    if (!std::isfinite(columns) || !std::isfinite(rows) || columns < 1.0 ||
        rows < 1.0 ||
        columns > static_cast<double>((std::numeric_limits<int>::max)()) ||
        rows > static_cast<double>((std::numeric_limits<int>::max)()))
        throw std::invalid_argument("PMF raster dimensions are invalid");
    RasterFrame frame{minimumX, minimumY, static_cast<std::size_t>(rows),
                      static_cast<std::size_t>(columns)};
    if (frame.columns != 0U &&
        frame.rows > (std::numeric_limits<std::size_t>::max)() / frame.columns)
        throw std::overflow_error("PMF raster cell count overflows");
    return frame;
}

std::size_t initialRasterCell(double x, double y, const RasterFrame& frame,
                              double cellSize)
{
    // This deliberately preserves upstream PMF's parenthesis placement.
    const double columnValue = std::floor(x - frame.minimumX) / cellSize;
    const double rowValue = std::floor(y - frame.minimumY) / cellSize;
    if (!std::isfinite(columnValue) || !std::isfinite(rowValue) ||
        columnValue < 0.0 || rowValue < 0.0 ||
        columnValue >= static_cast<double>(frame.columns) ||
        rowValue >= static_cast<double>(frame.rows))
        throw std::out_of_range("PMF point lies outside its initial raster");
    return static_cast<std::size_t>(columnValue) * frame.rows +
           static_cast<std::size_t>(rowValue);
}

std::size_t lookupRasterCell(double x, double y, const RasterFrame& frame,
                             double cellSize)
{
    const double columnValue = std::floor((x - frame.minimumX) / cellSize);
    const double rowValue = std::floor((y - frame.minimumY) / cellSize);
    if (!std::isfinite(columnValue) || !std::isfinite(rowValue) ||
        columnValue < 0.0 || rowValue < 0.0 ||
        columnValue >= static_cast<double>(frame.columns) ||
        rowValue >= static_cast<double>(frame.rows))
        throw std::out_of_range("PMF point lies outside its lookup raster");
    return static_cast<std::size_t>(columnValue) * frame.rows +
           static_cast<std::size_t>(rowValue);
}

void fillNearest(std::vector<double>& values, const RasterFrame& frame)
{
    std::vector<std::size_t> valid;
    valid.reserve(values.size());
    for (std::size_t cell = 0U; cell < values.size(); ++cell)
        if (!std::isnan(values[cell]))
            valid.push_back(cell);
    if (valid.empty())
        return;

    std::vector<double> output = values;
    for (std::size_t cell = 0U; cell < values.size(); ++cell)
    {
        if (!std::isnan(values[cell]))
            continue;
        const std::size_t column = cell / frame.rows;
        const std::size_t row = cell % frame.rows;
        std::uint64_t bestDistance =
            (std::numeric_limits<std::uint64_t>::max)();
        std::size_t bestCell = valid.front();
        for (std::size_t source : valid)
        {
            const std::size_t sourceColumn = source / frame.rows;
            const std::size_t sourceRow = source % frame.rows;
            const std::uint64_t deltaColumn = column > sourceColumn
                                                  ? column - sourceColumn
                                                  : sourceColumn - column;
            const std::uint64_t deltaRow =
                row > sourceRow ? row - sourceRow : sourceRow - row;
            const std::uint64_t distance =
                deltaColumn * deltaColumn + deltaRow * deltaRow;
            if (distance < bestDistance)
            {
                bestDistance = distance;
                bestCell = source;
            }
        }
        output[cell] = values[bestCell];
    }
    values.swap(output);
}

void dilateDiamond(std::vector<double>& data, std::size_t rows,
                   std::size_t columns, int iterations)
{
    std::vector<double> output(data.size(),
                               std::numeric_limits<double>::lowest());
    std::array<std::size_t, 5> neighbors{};
    for (int iteration = 0; iteration < iterations; ++iteration)
    {
        for (std::size_t column = 0U; column < columns; ++column)
        {
            const std::size_t offset = column * rows;
            for (std::size_t row = 0U; row < rows; ++row)
            {
                std::size_t count = 0U;
                neighbors[count++] = offset + row;
                if (row > 0U)
                    neighbors[count++] = offset + row - 1U;
                if (row + 1U < rows)
                    neighbors[count++] = offset + row + 1U;
                if (column > 0U)
                    neighbors[count++] = offset + row - rows;
                if (column + 1U < columns)
                    neighbors[count++] = offset + row + rows;
                for (std::size_t index = 0U; index < count; ++index)
                    if (data[neighbors[index]] > output[offset + row])
                        output[offset + row] = data[neighbors[index]];
            }
        }
        data.swap(output);
    }
}

void erodeDiamond(std::vector<double>& data, std::size_t rows,
                  std::size_t columns, int iterations)
{
    std::vector<double> output(data.size(),
                               (std::numeric_limits<double>::max)());
    std::array<std::size_t, 5> neighbors{};
    for (int iteration = 0; iteration < iterations; ++iteration)
    {
        for (std::size_t column = 0U; column < columns; ++column)
        {
            const std::size_t offset = column * rows;
            for (std::size_t row = 0U; row < rows; ++row)
            {
                std::size_t count = 0U;
                neighbors[count++] = offset + row;
                if (row > 0U)
                    neighbors[count++] = offset + row - 1U;
                if (row + 1U < rows)
                    neighbors[count++] = offset + row + 1U;
                if (column > 0U)
                    neighbors[count++] = offset + row - rows;
                if (column + 1U < columns)
                    neighbors[count++] = offset + row + rows;
                for (std::size_t index = 0U; index < count; ++index)
                    if (data[neighbors[index]] < output[offset + row])
                        output[offset + row] = data[neighbors[index]];
            }
        }
        data.swap(output);
    }
}

PmfResult classifyHost(PointBatch& batch, const PmfProgram& program)
{
    const RasterFrame frame = frameFor(batch, program);
    const double* x = batch.data<double>(X);
    const double* y = batch.data<double>(Y);
    const double* z = batch.data<double>(Z);
    auto* classification = batch.data<std::uint8_t>(Classification);

    std::vector<double> minimum(frame.size(),
                                std::numeric_limits<double>::quiet_NaN());
    for (std::size_t point = 0U; point < batch.size(); ++point)
    {
        const std::size_t cell =
            initialRasterCell(x[point], y[point], frame, program.cellSize);
        if (std::isnan(minimum[cell]) || z[point] < minimum[cell])
            minimum[cell] = z[point];
    }
    fillNearest(minimum, frame);

    std::vector<PmfPass> passes;
    if (!makeSchedule(program, passes, false))
        throw std::invalid_argument("invalid PMF window schedule");
    std::vector<std::uint8_t> ground(batch.size(), std::uint8_t{1U});
    if (!program.onlyGround)
        std::fill(classification, classification + batch.size(),
                  program.otherClass);
    for (const PmfPass& pass : passes)
    {
        erodeDiamond(minimum, frame.rows, frame.columns, pass.radius);
        dilateDiamond(minimum, frame.rows, frame.columns, pass.radius);
        for (std::size_t point = 0U; point < batch.size(); ++point)
        {
            if (!ground[point])
                continue;
            const std::size_t cell =
                lookupRasterCell(x[point], y[point], frame, program.cellSize);
            if (!((z[point] - minimum[cell]) < pass.threshold))
                ground[point] = 0U;
        }
    }

    PmfResult result{frame.rows, frame.columns, 0U, 0U};
    for (std::size_t point = 0U; point < batch.size(); ++point)
    {
        if (ground[point])
        {
            classification[point] = program.groundClass;
            ++result.groundPoints;
        }
        else
            ++result.nongroundPoints;
    }
    return result;
}
} // unnamed namespace

PmfResult classifyPmfDevice(PointBatch& batch, const PmfProgram& program);

bool pmfProgramWithinExactDeviceEnvelope(const PmfProgram& program) noexcept
{
    std::vector<PmfPass> passes;
    return makeSchedule(program, passes, true);
}

bool pmfSupportsExactDevice(const PointBatch& hostBatch,
                            const PmfProgram& program) noexcept
{
    if (!pmfProgramWithinExactDeviceEnvelope(program) ||
        (hostBatch.memoryKind() != MemoryKind::Host &&
         hostBatch.memoryKind() != MemoryKind::PinnedHost) ||
        !hostBatch.size() || !hostBatch.has(X) || !hostBatch.has(Y) ||
        !hostBatch.has(Z) || !hostBatch.has(Classification))
        return false;
    try
    {
        if (hostBatch.columnInfo(X).physicalType != DimensionType::Double ||
            hostBatch.columnInfo(Y).physicalType != DimensionType::Double ||
            hostBatch.columnInfo(Z).physicalType != DimensionType::Double ||
            hostBatch.columnInfo(Classification).physicalType !=
                DimensionType::Unsigned8)
            return false;
        const double* x = hostBatch.data<double>(X);
        const double* y = hostBatch.data<double>(Y);
        const double* z = hostBatch.data<double>(Z);
        for (std::size_t point = 0U; point < hostBatch.size(); ++point)
            if (!std::isfinite(x[point]) || !std::isfinite(y[point]) ||
                !std::isfinite(z[point]))
                return false;
        const RasterFrame frame = frameFor(hostBatch, program);
        if (frame.size() > PmfExactDeviceMaximumRasterCells ||
            hostBatch.size() > static_cast<std::size_t>(
                                   (std::numeric_limits<int>::max)()))
            return false;
        for (std::size_t point = 0U; point < hostBatch.size(); ++point)
        {
            static_cast<void>(
                initialRasterCell(x[point], y[point], frame, program.cellSize));
            static_cast<void>(
                lookupRasterCell(x[point], y[point], frame, program.cellSize));
        }
        return true;
    }
    catch (const std::exception&)
    {
        return false;
    }
}

PmfResult classifyPmf(PointBatch& batch, const PmfProgram& program)
{
    if (!programValid(program))
        throw std::invalid_argument("invalid PMF program");
    if (!batch.size())
        throw std::invalid_argument("PMF requires a nonempty point batch");
    if (!batch.has(X) || !batch.has(Y) || !batch.has(Z) ||
        !batch.has(Classification))
        throw std::invalid_argument("PMF input columns are not materialized");
    if (batch.columnInfo(X).physicalType != DimensionType::Double ||
        batch.columnInfo(Y).physicalType != DimensionType::Double ||
        batch.columnInfo(Z).physicalType != DimensionType::Double ||
        batch.columnInfo(Classification).physicalType !=
            DimensionType::Unsigned8)
        throw std::invalid_argument("PMF input columns have invalid types");
    if (batch.memoryKind() == MemoryKind::Device)
        return classifyPmfDevice(batch, program);
    if (batch.memoryKind() != MemoryKind::Host &&
        batch.memoryKind() != MemoryKind::PinnedHost)
        throw std::invalid_argument("unsupported PMF memory kind");
    return classifyHost(batch, program);
}

} // namespace pdg
