#include <pdg/Cuda.hpp>
#include <pdg/PointBatch.hpp>
#include <pdg/stages/Neighborhood.hpp>

#include <cuda_runtime_api.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace pdg
{
namespace
{
constexpr unsigned int BlockSize = 256U;

constexpr DimensionId NormalX(StandardDimension::NormalX);
constexpr DimensionId NormalY(StandardDimension::NormalY);
constexpr DimensionId NormalZ(StandardDimension::NormalZ);
constexpr DimensionId Curvature(StandardDimension::Curvature);
constexpr DimensionId Eigenvalue0(StandardDimension::Eigenvalue0);
constexpr DimensionId Eigenvalue1(StandardDimension::Eigenvalue1);
constexpr DimensionId Eigenvalue2(StandardDimension::Eigenvalue2);
constexpr DimensionId Coplanar(StandardDimension::Coplanar);
constexpr DimensionId Linearity(StandardDimension::Linearity);
constexpr DimensionId Planarity(StandardDimension::Planarity);
constexpr DimensionId Scattering(StandardDimension::Scattering);
constexpr DimensionId Verticality(StandardDimension::Verticality);
constexpr DimensionId Anisotropy(StandardDimension::Anisotropy);
constexpr DimensionId EigenvalueSum(StandardDimension::EigenvalueSum);
constexpr DimensionId SurfaceVariation(StandardDimension::SurfaceVariation);
constexpr DimensionId
    DemantkeVerticality(StandardDimension::DemantkeVerticality);
constexpr DimensionId X(StandardDimension::X);
constexpr DimensionId Y(StandardDimension::Y);
constexpr DimensionId Z(StandardDimension::Z);
constexpr DimensionId HeightAboveGround(StandardDimension::HeightAboveGround);

constexpr std::uint32_t SupportedCovarianceFeatures =
    CovarianceLinearity | CovariancePlanarity | CovarianceScattering |
    CovarianceVerticality | CovarianceAnisotropy | CovarianceEigenvalueSum |
    CovarianceSurfaceVariation | CovarianceDemantkeVerticality;

unsigned int launchBlocks(std::size_t size)
{
    const std::size_t blocks = (size + BlockSize - 1U) / BlockSize;
    if (blocks > std::numeric_limits<unsigned int>::max())
        throw std::overflow_error("CUDA neighborhood launch grid overflow");
    return static_cast<unsigned int>(blocks);
}

void validateDeviceProjection(const PointBatch& batch,
                              const EigenSystem3d* systems,
                              const std::uint8_t* status)
{
    if (batch.memoryKind() != MemoryKind::Device)
        throw std::invalid_argument(
            "neighborhood columns require a device point batch");
    if (batch.size() && (!systems || !status))
        throw std::invalid_argument(
            "neighborhood columns require device eigensystem and status "
            "buffers");
}

__global__ void normalKernel(std::size_t size, const EigenSystem3d* systems,
                             const std::uint8_t* status, bool alwaysUp,
                             double* normalX, double* normalY, double* normalZ,
                             double* curvature)
{
    for (std::size_t point = blockIdx.x * blockDim.x + threadIdx.x;
         point < size; point += gridDim.x * blockDim.x)
    {
        if (status[point] != KnnExact)
            continue;
        const EigenSystem3d& system = systems[point];
        double nx = system.vectors[0];
        double ny = system.vectors[3];
        double nz = system.vectors[6];
        if (alwaysUp && nz < 0.0)
        {
            nx = -nx;
            ny = -ny;
            nz = -nz;
        }
        const double sum =
            system.values[0] + system.values[1] + system.values[2];
        normalX[point] = nx;
        normalY[point] = ny;
        normalZ[point] = nz;
        curvature[point] = sum ? ::fabs(system.values[0] / sum) : 0.0;
    }
}

__global__ void eigenvalueKernel(std::size_t size, const EigenSystem3d* systems,
                                 const std::uint8_t* status, bool normalize,
                                 double* value0, double* value1, double* value2)
{
    for (std::size_t point = blockIdx.x * blockDim.x + threadIdx.x;
         point < size; point += gridDim.x * blockDim.x)
    {
        if (status[point] != KnnExact)
            continue;
        double first = systems[point].values[0];
        double second = systems[point].values[1];
        double third = systems[point].values[2];
        if (normalize)
        {
            const double sum = first + second + third;
            first /= sum;
            second /= sum;
            third /= sum;
        }
        value0[point] = first;
        value1[point] = second;
        value2[point] = third;
    }
}

__global__ void approximateCoplanarKernel(std::size_t size,
                                          const EigenSystem3d* systems,
                                          const std::uint8_t* status,
                                          double threshold1, double threshold2,
                                          std::uint8_t* coplanar)
{
    for (std::size_t point = blockIdx.x * blockDim.x + threadIdx.x;
         point < size; point += gridDim.x * blockDim.x)
    {
        if (status[point] != KnnExact)
            continue;
        const EigenSystem3d& system = systems[point];
        const bool label =
            system.values[1] > __dmul_rn(threshold1, system.values[0]) &&
            __dmul_rn(threshold2, system.values[1]) > system.values[2];
        coplanar[point] = label ? 1U : 0U;
    }
}

__global__ void hagNnKernel(
    std::size_t size, const double* x, const double* y, const double* z,
    const std::uint8_t* groundMask, const std::uint32_t* nearestPointIds,
    const double* squaredDistances, const std::uint8_t* status,
    std::uint32_t neighbors, std::uint32_t groundCount,
    double maximumDistanceSquared, bool allowExtrapolation, double minimumX,
    double minimumY, double maximumX, double maximumY, double* hag)
{
    for (std::size_t point = blockIdx.x * blockDim.x + threadIdx.x;
         point < size; point += gridDim.x * blockDim.x)
    {
        if (groundMask[point] != 0U)
        {
            hag[point] = 0.0;
            continue;
        }
        if (status[point] != KnnExact)
            continue;
        const std::size_t row = point * static_cast<std::size_t>(neighbors);
        const std::uint32_t nearest = nearestPointIds[row];
        if (nearest == 0xffffffffU)
            continue;

        const double x0 = x[point];
        const double y0 = y[point];
        const double z0 = z[point];
        double groundZ = z0;
        if (neighbors == 1U || groundCount == 1U ||
            (x0 == x[nearest] && y0 == y[nearest]))
            groundZ = z[nearest];
        else if (!allowExtrapolation && (x0 < minimumX || x0 > maximumX ||
                                         y0 < minimumY || y0 > maximumY))
            groundZ = z0;
        else
        {
            double weights = 0.0;
            double accumulatedZ = 0.0;
            const std::uint32_t available =
                groundCount < neighbors ? groundCount : neighbors;
            for (std::uint32_t item = 0U; item < available; ++item)
            {
                const double squaredDistance = squaredDistances[row + item];
                if (maximumDistanceSquared > 0.0 &&
                    squaredDistance > maximumDistanceSquared)
                    break;
                const double weight = __ddiv_rn(1.0, squaredDistance);
                weights = __dadd_rn(weights, weight);
                accumulatedZ = __dadd_rn(
                    accumulatedZ,
                    __dmul_rn(weight, z[nearestPointIds[row + item]]));
            }
            if (weights != 0.0)
                groundZ = __ddiv_rn(accumulatedZ, weights);
        }
        hag[point] = __dsub_rn(z0, groundZ);
    }
}

struct CovarianceColumns
{
    double* linearity = nullptr;
    double* planarity = nullptr;
    double* scattering = nullptr;
    double* verticality = nullptr;
    double* anisotropy = nullptr;
    double* eigenvalueSum = nullptr;
    double* surfaceVariation = nullptr;
    double* demantkeVerticality = nullptr;
};

__global__ void
covarianceFeatureKernel(std::size_t size, const EigenSystem3d* systems,
                        std::uint8_t* status, EigenvalueMode mode,
                        std::uint32_t features, CovarianceColumns columns)
{
    for (std::size_t point = blockIdx.x * blockDim.x + threadIdx.x;
         point < size; point += gridDim.x * blockDim.x)
    {
        if (status[point] != KnnExact)
            continue;
        const EigenSystem3d& system = systems[point];
        double lambda0 = system.values[2] < 0.0 ? 0.0 : system.values[2];
        double lambda1 = system.values[1] < 0.0 ? 0.0 : system.values[1];
        double lambda2 = system.values[0] < 0.0 ? 0.0 : system.values[0];
        const double sum = lambda0 + lambda1 + lambda2;
        if (lambda0 == 0.0)
        {
            status[point] =
                static_cast<std::uint8_t>(status[point] | KnnFeatureInvalid);
            continue;
        }
        if (mode == EigenvalueMode::Sqrt)
        {
            lambda0 = ::sqrt(lambda0);
            lambda1 = ::sqrt(lambda1);
            lambda2 = ::sqrt(lambda2);
        }
        else if (mode == EigenvalueMode::Normalized)
        {
            lambda0 /= sum;
            lambda1 /= sum;
            lambda2 /= sum;
        }

        if ((features & CovarianceLinearity) != 0U)
            columns.linearity[point] = (lambda0 - lambda1) / lambda0;
        if ((features & CovariancePlanarity) != 0U)
            columns.planarity[point] = (lambda1 - lambda2) / lambda0;
        if ((features & CovarianceScattering) != 0U)
            columns.scattering[point] = lambda2 / lambda0;
        if ((features & CovarianceVerticality) != 0U)
        {
            double unary[3];
            double norm = 0.0;
            for (std::size_t axis = 0; axis < 3U; ++axis)
            {
                unary[axis] = lambda0 * ::fabs(system.vectors[axis * 3U + 2U]) +
                              lambda1 * ::fabs(system.vectors[axis * 3U + 1U]) +
                              lambda2 * ::fabs(system.vectors[axis * 3U]);
                norm += unary[axis] * unary[axis];
            }
            norm = ::sqrt(norm);
            columns.verticality[point] = unary[2] / norm;
        }
        if ((features & CovarianceEigenvalueSum) != 0U)
            columns.eigenvalueSum[point] = sum;
        if ((features & CovarianceAnisotropy) != 0U)
            columns.anisotropy[point] = (lambda0 - lambda2) / lambda0;
        if ((features & CovarianceSurfaceVariation) != 0U)
            columns.surfaceVariation[point] = lambda2 / sum;
        if ((features & CovarianceDemantkeVerticality) != 0U)
            columns.demantkeVerticality[point] =
                1.0 - ::fabs(system.vectors[6]);
    }
}

double* materializeDouble(PointBatch& batch, DimensionId dimension)
{
    batch.materialize(dimension, DimensionType::Double);
    return batch.data<double>(dimension);
}

std::uint8_t* materializeUnsigned8(PointBatch& batch, DimensionId dimension)
{
    batch.materialize(dimension, DimensionType::Unsigned8);
    return batch.data<std::uint8_t>(dimension);
}
} // unnamed namespace

void projectNormalColumns(PointBatch& batch, const EigenSystem3d* systems,
                          const std::uint8_t* status,
                          const NormalProgram& program)
{
    validateDeviceProjection(batch, systems, status);
    double* normalX = materializeDouble(batch, NormalX);
    double* normalY = materializeDouble(batch, NormalY);
    double* normalZ = materializeDouble(batch, NormalZ);
    double* curvature = materializeDouble(batch, Curvature);
    if (!batch.size())
        return;
    const cudaStream_t stream =
        static_cast<cudaStream_t>(batch.nativeStreamHandle());
    normalKernel<<<launchBlocks(batch.size()), BlockSize, 0, stream>>>(
        batch.size(), systems, status, program.alwaysUp, normalX, normalY,
        normalZ, curvature);
    PDG_CUDA_CHECK(cudaGetLastError());
}

void projectEigenvalueColumns(PointBatch& batch, const EigenSystem3d* systems,
                              const std::uint8_t* status,
                              const EigenvaluesProgram& program)
{
    validateDeviceProjection(batch, systems, status);
    double* value0 = materializeDouble(batch, Eigenvalue0);
    double* value1 = materializeDouble(batch, Eigenvalue1);
    double* value2 = materializeDouble(batch, Eigenvalue2);
    if (!batch.size())
        return;
    const cudaStream_t stream =
        static_cast<cudaStream_t>(batch.nativeStreamHandle());
    eigenvalueKernel<<<launchBlocks(batch.size()), BlockSize, 0, stream>>>(
        batch.size(), systems, status, program.normalize, value0, value1,
        value2);
    PDG_CUDA_CHECK(cudaGetLastError());
}

void projectApproximateCoplanarColumn(PointBatch& batch,
                                      const EigenSystem3d* systems,
                                      const std::uint8_t* status,
                                      const ApproximateCoplanarProgram& program)
{
    validateDeviceProjection(batch, systems, status);
    std::uint8_t* coplanar = materializeUnsigned8(batch, Coplanar);
    if (!batch.size())
        return;
    const cudaStream_t stream =
        static_cast<cudaStream_t>(batch.nativeStreamHandle());
    approximateCoplanarKernel<<<launchBlocks(batch.size()), BlockSize, 0,
                                stream>>>(batch.size(), systems, status,
                                          program.threshold1,
                                          program.threshold2, coplanar);
    PDG_CUDA_CHECK(cudaGetLastError());
}

void projectCovarianceFeatureColumns(PointBatch& batch,
                                     const EigenSystem3d* systems,
                                     std::uint8_t* status,
                                     const CovarianceFeaturesProgram& program)
{
    validateDeviceProjection(batch, systems, status);
    if ((program.features & ~SupportedCovarianceFeatures) != 0U)
        throw std::invalid_argument(
            "unsupported CUDA covariance feature selection");
    if (program.mode != EigenvalueMode::Raw &&
        program.mode != EigenvalueMode::Sqrt &&
        program.mode != EigenvalueMode::Normalized)
        throw std::invalid_argument("invalid CUDA covariance feature mode");

    CovarianceColumns columns;
    if ((program.features & CovarianceLinearity) != 0U)
        columns.linearity = materializeDouble(batch, Linearity);
    if ((program.features & CovariancePlanarity) != 0U)
        columns.planarity = materializeDouble(batch, Planarity);
    if ((program.features & CovarianceScattering) != 0U)
        columns.scattering = materializeDouble(batch, Scattering);
    if ((program.features & CovarianceVerticality) != 0U)
        columns.verticality = materializeDouble(batch, Verticality);
    if ((program.features & CovarianceAnisotropy) != 0U)
        columns.anisotropy = materializeDouble(batch, Anisotropy);
    if ((program.features & CovarianceEigenvalueSum) != 0U)
        columns.eigenvalueSum = materializeDouble(batch, EigenvalueSum);
    if ((program.features & CovarianceSurfaceVariation) != 0U)
        columns.surfaceVariation = materializeDouble(batch, SurfaceVariation);
    if ((program.features & CovarianceDemantkeVerticality) != 0U)
        columns.demantkeVerticality =
            materializeDouble(batch, DemantkeVerticality);
    if (!batch.size())
        return;

    const cudaStream_t stream =
        static_cast<cudaStream_t>(batch.nativeStreamHandle());
    covarianceFeatureKernel<<<launchBlocks(batch.size()), BlockSize, 0,
                              stream>>>(
        batch.size(), systems, status, program.mode, program.features, columns);
    PDG_CUDA_CHECK(cudaGetLastError());
}

void projectHagNnColumn(PointBatch& batch, const std::uint8_t* groundMask,
                        const std::uint32_t* nearestPointIds,
                        const double* squaredDistances,
                        const std::uint8_t* status, std::uint32_t neighbors,
                        std::uint32_t groundCount,
                        double maximumDistanceSquared, bool allowExtrapolation,
                        double minimumX, double minimumY, double maximumX,
                        double maximumY)
{
    if (batch.memoryKind() != MemoryKind::Device)
        throw std::invalid_argument(
            "HAG nearest projection requires a device point batch");
    if (!batch.has(X) || !batch.has(Y) || !batch.has(Z) ||
        batch.columnInfo(X).physicalType != DimensionType::Double ||
        batch.columnInfo(Y).physicalType != DimensionType::Double ||
        batch.columnInfo(Z).physicalType != DimensionType::Double)
        throw std::invalid_argument("HAG projection requires binary64 XYZ");
    if (neighbors < 1U || neighbors > 2U || groundCount == 0U ||
        groundCount > batch.size())
        throw std::invalid_argument(
            "HAG projection requires a bounded ground-neighbor request");
    if (batch.size() &&
        (!groundMask || !nearestPointIds || !squaredDistances || !status))
        throw std::invalid_argument(
            "HAG projection requires device masks, ids, distances, and status");
    double* hag = materializeDouble(batch, HeightAboveGround);
    if (!batch.size())
        return;
    const cudaStream_t stream =
        static_cast<cudaStream_t>(batch.nativeStreamHandle());
    hagNnKernel<<<launchBlocks(batch.size()), BlockSize, 0, stream>>>(
        batch.size(), batch.data<double>(X), batch.data<double>(Y),
        batch.data<double>(Z), groundMask, nearestPointIds, squaredDistances,
        status, neighbors, groundCount, maximumDistanceSquared,
        allowExtrapolation, minimumX, minimumY, maximumX, maximumY, hag);
    PDG_CUDA_CHECK(cudaGetLastError());
}

} // namespace pdg
