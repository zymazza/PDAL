#include <pdg/Memory.hpp>

#include <algorithm>
#include <cstddef>
#include <new>
#include <stdexcept>

namespace pdg
{

namespace
{
bool isPowerOfTwo(std::size_t value)
{
    return value != 0 && (value & (value - 1)) == 0;
}

class HostAllocation final : public Allocation
{
public:
    HostAllocation(std::size_t bytes, std::size_t alignment)
        : m_size(bytes), m_alignment(alignment)
    {
        if (bytes)
            m_data = ::operator new(bytes, std::align_val_t(alignment));
    }

    ~HostAllocation() override
    {
        if (m_data)
            ::operator delete(m_data, std::align_val_t(m_alignment));
    }

    void* data() noexcept override
    {
        return m_data;
    }

    const void* data() const noexcept override
    {
        return m_data;
    }

    std::size_t size() const noexcept override
    {
        return m_size;
    }

    MemoryKind kind() const noexcept override
    {
        return MemoryKind::Host;
    }

private:
    void* m_data = nullptr;
    std::size_t m_size;
    std::size_t m_alignment;
};
} // unnamed namespace

std::unique_ptr<Allocation> HostMemoryResource::allocate(std::size_t bytes,
                                                         std::size_t alignment)
{
    alignment = std::max(alignment, alignof(std::max_align_t));
    if (!isPowerOfTwo(alignment))
        throw std::invalid_argument(
            "allocation alignment must be a power of two");
    return std::make_unique<HostAllocation>(bytes, alignment);
}

MemoryKind HostMemoryResource::kind() const noexcept
{
    return MemoryKind::Host;
}

void* HostMemoryResource::nativeStreamHandle() const noexcept
{
    return nullptr;
}

} // namespace pdg
