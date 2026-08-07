#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace pdg
{

enum class MemoryKind
{
    Host,
    PinnedHost,
    Device
};

class Allocation
{
public:
    virtual ~Allocation() = default;
    [[nodiscard]] virtual void* data() noexcept = 0;
    [[nodiscard]] virtual const void* data() const noexcept = 0;
    [[nodiscard]] virtual std::size_t size() const noexcept = 0;
    [[nodiscard]] virtual MemoryKind kind() const noexcept = 0;
};

class MemoryResource
{
public:
    virtual ~MemoryResource() = default;
    [[nodiscard]] virtual std::unique_ptr<Allocation>
    allocate(std::size_t bytes, std::size_t alignment) = 0;
    [[nodiscard]] virtual MemoryKind kind() const noexcept = 0;
    [[nodiscard]] virtual void* nativeStreamHandle() const noexcept = 0;
};

class HostMemoryResource final : public MemoryResource
{
public:
    [[nodiscard]] std::unique_ptr<Allocation>
    allocate(std::size_t bytes, std::size_t alignment) override;
    [[nodiscard]] MemoryKind kind() const noexcept override;
    [[nodiscard]] void* nativeStreamHandle() const noexcept override;
};

struct CudaDeviceSummary
{
    int ordinal = -1;
    std::string name;
    int computeMajor = 0;
    int computeMinor = 0;
    std::size_t totalMemory = 0;
    bool memoryPoolsSupported = false;
};

[[nodiscard]] bool cudaBackendCompiled() noexcept;
[[nodiscard]] int cudaCompiledToolkitVersion() noexcept;
[[nodiscard]] int cudaRuntimeVersion();
[[nodiscard]] int cudaDriverVersion();
[[nodiscard]] std::vector<CudaDeviceSummary> cudaDevices();
[[nodiscard]] std::unique_ptr<MemoryResource>
makeCudaMemoryResource(std::size_t releaseThresholdBytes = 0);
[[nodiscard]] std::unique_ptr<MemoryResource> makeCudaPinnedMemoryResource();

} // namespace pdg
