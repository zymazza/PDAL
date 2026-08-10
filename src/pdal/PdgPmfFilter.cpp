#include <pdg/Cuda.hpp>
#include <pdg/Hybrid.hpp>
#include <pdg/Memory.hpp>
#include <pdg/PointBatch.hpp>
#include <pdg/stages/Pmf.hpp>

#include "PdgResidentContext.hpp"

#include <pdal/Filter.hpp>
#include <pdal/PointView.hpp>
#include <pdal/StageFactory.hpp>
#include <pdal/util/ProgramArgs.hpp>
#include <pdal/util/Utils.hpp>

#if PDG_HAS_CUDA
#include <cuda_runtime_api.h>
#endif

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace pdal
{

class PdgPmfFilter final : public Filter
{
public:
    std::string getName() const override
    {
        return "filters.pmf";
    }

private:
    void addArgs(ProgramArgs& args) override
    {
        args.add("cell_size", "Cell size", m_program.cellSize, 1.0);
        args.add("exponential", "Exponential growth of window size?",
                 m_program.exponential, true);
        args.add("initial_distance", "Initial distance",
                 m_program.initialDistance, 0.15);
        args.add("returns", "Include only returns?", m_returns,
                 {"last", "only"});
        args.add("max_distance", "Maximum distance", m_program.maxDistance,
                 2.5);
        args.add("max_window_size", "Maximum window size",
                 m_program.maxWindowSize, 33.0);
        args.add("slope", "Slope", m_program.slope, 1.0);
        args.add("ground_class", "Classification value of ground points.",
                 m_program.groundClass, std::uint8_t(2));
        args.add("other_class", "Classification value of non-ground points.",
                 m_program.otherClass, std::uint8_t(1));
        args.add("only_ground",
                 "Only modify classifications of detected ground points.",
                 m_program.onlyGround, false);
        args.add("pdg_resident_context",
                 "Internal planner-owned resident execution marker",
                 m_residentContext, false)
            .setHidden();
        args.add("pdg_execution_region",
                 "Internal planner-owned execution region identifier",
                 m_executionRegion, std::uint64_t(0))
            .setHidden();
    }

    void addDimensions(PointLayoutPtr layout) override
    {
        layout->registerDim(Dimension::Id::Classification);
    }

    void prepared(PointTableRef table) override
    {
        if (m_program.groundClass == m_program.otherClass &&
            !m_program.onlyGround)
            throwError("Ground and non-ground class cannot beequal when "
                       "only_ground is false.");

        for (std::string& value : m_returns)
        {
            Utils::trim(value);
            if (value != "first" && value != "intermediate" &&
                value != "last" && value != "only")
                throwError("Unrecognized 'returns' value: '" + value + "'.");
        }

        PointLayoutPtr layout(table.layout());
        m_returnDimensionsPresent =
            layout->hasDim(Dimension::Id::ReturnNumber) &&
            layout->hasDim(Dimension::Id::NumberOfReturns);
        if (!m_returns.empty() && !m_returnDimensionsPresent)
        {
            log()->get(LogLevel::Warning)
                << "Could not find ReturnNumber and NumberOfReturns. "
                   "Skipping segmentation of last returns and proceeding "
                   "with all returns.\n";
            m_returns.clear();
        }
    }

    bool returnSelected(std::uint8_t number, std::uint8_t count) const noexcept
    {
        if (m_returns.empty())
            return true;
        for (const std::string& value : m_returns)
        {
            if ((value == "first" && number == 1U && count > 1U) ||
                (value == "intermediate" && number > 1U && number < count) ||
                (value == "last" && number == count && count > 1U) ||
                (value == "only" && count == 1U))
                return true;
        }
        return false;
    }

    std::vector<PointId> selectedPoints(PointView& view)
    {
        bool numberOneZero = false;
        bool returnOneZero = false;
        bool numberAllZero = true;
        bool returnAllZero = true;
        if (m_returnDimensionsPresent)
            for (PointId point = 0U; point < view.size(); ++point)
            {
                const std::uint8_t count = view.getFieldAs<std::uint8_t>(
                    Dimension::Id::NumberOfReturns, point);
                const std::uint8_t number = view.getFieldAs<std::uint8_t>(
                    Dimension::Id::ReturnNumber, point);
                numberOneZero = numberOneZero || count == 0U;
                returnOneZero = returnOneZero || number == 0U;
                numberAllZero = numberAllZero && count == 0U;
                returnAllZero = returnAllZero && number == 0U;
            }

        if ((numberOneZero || returnOneZero) &&
            !(numberAllZero && returnAllZero))
            throwError("Some NumberOfReturns or ReturnNumber values were 0, "
                       "but not all. Check that all values in the input file "
                       "are >= 1.");

        const bool allZero = numberAllZero && returnAllZero;
        if (allZero)
            log()->get(LogLevel::Warning)
                << "Both NumberOfReturns and ReturnNumber are filled with "
                   "0's. Proceeding without any further return filtering.\n";

        std::vector<PointId> selected;
        selected.reserve(static_cast<std::size_t>(view.size()));
        for (PointId point = 0U; point < view.size(); ++point)
        {
            if (allZero ||
                returnSelected(view.getFieldAs<std::uint8_t>(
                                   Dimension::Id::ReturnNumber, point),
                               view.getFieldAs<std::uint8_t>(
                                   Dimension::Id::NumberOfReturns, point)))
                selected.push_back(point);
        }
        return selected;
    }

    void filter(PointView& view) override
    {
        std::vector<PointId> selected = selectedPoints(view);
        if (selected.empty())
            throwError("No returns to process.");
        if (m_residentContext)
            pdg_detail::requireResidentExecutionContext().beginDelegatedRegion(
                view, static_cast<std::size_t>(m_executionRegion));

        const bool requireCuda =
            m_residentContext || std::getenv("PDG_REQUIRE_CUDA_HYBRID");
        const bool requestCuda =
            !std::getenv("PDG_DISABLE_CUDA_HYBRID") &&
            (requireCuda || std::getenv("PDG_EXPERIMENTAL_CUDA_HYBRID"));
        pdg::DimensionRegistry dimensions;
        std::unique_ptr<pdg::MemoryResource> memory;
#if PDG_HAS_CUDA
        if (requestCuda)
            memory = pdg::makeCudaPinnedMemoryResource();
        else
#endif
            memory = std::make_unique<pdg::HostMemoryResource>();
        const pdg::CoordinateEncoding coordinates({1.0, 1.0, 1.0},
                                                  {0.0, 0.0, 0.0});
        pdg::PointBatch batch(selected.size(), coordinates, dimensions,
                              *memory);
        const pdg::DimensionId xId(pdg::StandardDimension::X);
        const pdg::DimensionId yId(pdg::StandardDimension::Y);
        const pdg::DimensionId zId(pdg::StandardDimension::Z);
        const pdg::DimensionId classificationId(
            pdg::StandardDimension::Classification);
        batch.materialize(xId, pdg::DimensionType::Double);
        batch.materialize(yId, pdg::DimensionType::Double);
        batch.materialize(zId, pdg::DimensionType::Double);
        batch.materialize(classificationId, pdg::DimensionType::Unsigned8);
        batch.setSize(selected.size());
        double* x = batch.data<double>(xId);
        double* y = batch.data<double>(yId);
        double* z = batch.data<double>(zId);
        std::uint8_t* classification =
            batch.data<std::uint8_t>(classificationId);
        for (std::size_t index = 0U; index < selected.size(); ++index)
        {
            const PointId point = selected[index];
            x[index] = view.getFieldAs<double>(Dimension::Id::X, point);
            y[index] = view.getFieldAs<double>(Dimension::Id::Y, point);
            z[index] = view.getFieldAs<double>(Dimension::Id::Z, point);
            classification[index] = view.getFieldAs<std::uint8_t>(
                Dimension::Id::Classification, point);
        }

        pdg::PmfResult result;
        bool usedCuda = false;
#if PDG_HAS_CUDA
        if (requestCuda && !pdg::cudaDevices().empty() &&
            pdg::pmfSupportsExactDevice(batch, m_program))
        {
            try
            {
                std::unique_ptr<pdg::MemoryResource> deviceMemory =
                    pdg::makeCudaMemoryResource();
                pdg::PointBatch device(selected.size(), coordinates, dimensions,
                                       *deviceMemory);
                for (const auto [id, type] :
                     {std::pair{xId, pdg::DimensionType::Double},
                      std::pair{yId, pdg::DimensionType::Double},
                      std::pair{zId, pdg::DimensionType::Double}, std::pair {
                          classificationId,
                          pdg::DimensionType::Unsigned8
                      }})
                    device.materialize(id, type);
                device.setSize(selected.size());
                const cudaStream_t stream =
                    static_cast<cudaStream_t>(device.nativeStreamHandle());
                for (const auto [id, bytes] :
                     {std::pair{xId, selected.size() * sizeof(double)},
                      std::pair{yId, selected.size() * sizeof(double)},
                      std::pair{zId, selected.size() * sizeof(double)},
                      std::pair {
                          classificationId,
                          selected.size() * sizeof(std::uint8_t)
                      }})
                    PDG_CUDA_CHECK(
                        cudaMemcpyAsync(device.rawData(id), batch.rawData(id),
                                        bytes, cudaMemcpyHostToDevice, stream));
                result = pdg::classifyPmf(device, m_program);
                PDG_CUDA_CHECK(
                    cudaMemcpyAsync(batch.rawData(classificationId),
                                    device.rawData(classificationId),
                                    selected.size() * sizeof(std::uint8_t),
                                    cudaMemcpyDeviceToHost, stream));
                PDG_CUDA_CHECK(cudaStreamSynchronize(stream));
                usedCuda = true;
            }
            catch (const pdg::CudaError&)
            {
                if (requireCuda)
                    throw;
            }
        }
#else
        static_cast<void>(requestCuda);
#endif
        if (requireCuda && !usedCuda)
            throwError(
                m_residentContext
                    ? "planner-selected resident pmf path was not used"
                    : "required exact CUDA hybrid pmf path was not used");
        if (!usedCuda)
            result = pdg::classifyPmf(batch, m_program);
        for (std::size_t index = 0U; index < selected.size(); ++index)
            view.setField(Dimension::Id::Classification, selected[index],
                          classification[index]);
        log()->get(LogLevel::Debug2)
            << "Labeled " << result.groundPoints << " ground returns!\n";
        if (m_residentContext)
        {
            pdg_detail::ResidentExecutionContext& context =
                pdg_detail::requireResidentExecutionContext();
            context.endDelegatedRegion(
                view, static_cast<std::size_t>(m_executionRegion));
        }
    }

    pdg::PmfProgram m_program;
    StringList m_returns;
    bool m_returnDimensionsPresent = false;
    bool m_residentContext = false;
    std::uint64_t m_executionRegion = 0U;
};

static StaticPluginInfo const s_info{
    std::string(pdg::HybridPmfStage),
    "Internal exact PDG progressive morphological filter", ""};

CREATE_STATIC_STAGE(PdgPmfFilter, s_info)

} // namespace pdal
