#include "LasChunkDecoder.hpp"

#include "pdg/io/Las.hpp"

#include <lazperf/readers.hpp>

#include <cstring>
#include <limits>
#include <sstream>
#include <string>

namespace pdg::las
{
namespace
{

// lazperf's reader takes a mutable buffer even though it only reads from it, so
// the mapped view is copied once. That copy is exactly the cost this first
// correctness-first slice accepts; the chunk-parallel follow-up decodes from
// the mapped bytes directly.
std::vector<char> mutableCopy(std::span<const std::byte> bytes)
{
    std::vector<char> copy(bytes.size());
    if (!bytes.empty())
        std::memcpy(copy.data(), bytes.data(), bytes.size());
    return copy;
}

} // unnamed namespace

std::vector<std::byte> decodeCompressedPointRecords(const FileView& view)
{
    const Header& header = view.header();
    if (!header.compressed)
        throw Error("LAZ decode requires a compressed LAS file");
    if (!header.pointRecordLength)
        throw Error("LAZ decode requires a nonzero point record length");

    std::vector<char> source = mutableCopy(view.bytes());
    lazperf::reader::mem_file file(source.data(), source.size());

    const std::uint64_t declared = header.pointCount;
    if (file.pointCount() != declared)
    {
        std::ostringstream message;
        message << "LAZ point count " << file.pointCount()
                << " does not match the LAS header's " << declared;
        throw Error(message.str());
    }

    const std::size_t recordBytes = header.pointRecordLength;
    if (declared > (std::numeric_limits<std::size_t>::max)() / recordBytes)
        throw Error("LAZ decode size overflows the address space");

    // lazperf writes one point at a time into a caller-owned record buffer, so
    // the destination is sized up front and filled in file order. Point order
    // is the file's own order and is never reordered here: downstream exactness
    // depends on it.
    std::vector<std::byte> decoded(static_cast<std::size_t>(declared) *
                                   recordBytes);
    char* out = reinterpret_cast<char*>(decoded.data());
    for (std::uint64_t point = 0U; point < declared; ++point)
    {
        file.readPoint(out);
        out += recordBytes;
    }

    if (static_cast<std::size_t>(out - reinterpret_cast<char*>(decoded.data()))
        != decoded.size())
        throw Error("LAZ decode produced an unexpected byte count");
    return decoded;
}

} // namespace pdg::las
