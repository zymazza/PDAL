#include <pdg/Memory.hpp>
#include <pdg/Plan.hpp>
#include <pdg/Version.hpp>
#include <pdg/io/LasFerry.hpp>
#include <pdg/io/LasPointProgram.hpp>
#include <pdg/io/LasTranslate.hpp>
#if PDG_HAS_CUDA
#include <pdg/io/LasTranslateCuda.hpp>
#endif

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
void version()
{
    std::cout << "pdg " << pdg::Version << '\n'
              << "oracle-pdal " << pdg::OracleCommit << '\n'
              << "cuda "
              << (pdg::cudaBackendCompiled() ? "enabled" : "disabled") << '\n';
}

int doctor()
{
    version();
    if (!pdg::cudaBackendCompiled())
        return 0;
    try
    {
        const auto devices = pdg::cudaDevices();
        std::cout << "devices " << devices.size() << '\n';
        for (const auto& device : devices)
            std::cout << device.ordinal << ' ' << device.name << " sm_"
                      << device.computeMajor << device.computeMinor << ' '
                      << device.totalMemory << '\n';
        return devices.empty() ? 2 : 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "cuda unavailable: " << error.what() << '\n';
        return 2;
    }
}

bool hasLasExtension(const std::filesystem::path& path)
{
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char value)
                   { return static_cast<char>(std::tolower(value)); });
    return extension == ".las";
}

std::size_t nativeWorkerLimit()
{
    const char* configured = std::getenv("PDG_NATIVE_WORKERS");
    if (!configured || !*configured)
        return 0;
    const std::string_view text(configured);
    std::size_t value = 0;
    const auto [end, error] =
        std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size() || !value)
        throw std::invalid_argument(
            "PDG_NATIVE_WORKERS must be a positive integer");
    return value;
}

pdg::las::DefaultTranslationMetadata translationMetadata()
{
    std::time_t now;
    std::time(&now);
    std::uint16_t year = 1900;
    std::uint16_t dayOfYear = 1;
    if (const std::tm* utc = std::gmtime(&now))
    {
        year = static_cast<std::uint16_t>(year + utc->tm_year);
        dayOfYear = static_cast<std::uint16_t>(dayOfYear + utc->tm_yday);
    }
    return {dayOfYear, year, pdg::las::oracleSoftwareId()};
}

class MappedInput
{
public:
    explicit MappedInput(const std::filesystem::path& path)
    {
        m_descriptor = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
        if (m_descriptor < 0)
            throw std::system_error(errno, std::generic_category(),
                                    "unable to open native LAS input");
        try
        {
            struct stat status = {};
            if (::fstat(m_descriptor, &status) != 0)
                throw std::system_error(errno, std::generic_category(),
                                        "unable to stat native LAS input");
            if (!S_ISREG(status.st_mode) || status.st_size < 0)
                throw std::runtime_error(
                    "native LAS input is not a regular file");
            const std::uintmax_t fileBytes =
                static_cast<std::uintmax_t>(status.st_size);
            if (fileBytes > std::numeric_limits<std::size_t>::max())
                throw std::overflow_error(
                    "native LAS input exceeds the host address space");
            m_size = static_cast<std::size_t>(fileBytes);
            if (m_size)
            {
                m_data = ::mmap(nullptr, m_size, PROT_READ, MAP_PRIVATE,
                                m_descriptor, 0);
                if (m_data == MAP_FAILED)
                {
                    m_data = nullptr;
                    throw std::system_error(errno, std::generic_category(),
                                            "unable to map native LAS input");
                }
            }
        }
        catch (...)
        {
            reset();
            throw;
        }
    }

    MappedInput(const MappedInput&) = delete;
    MappedInput& operator=(const MappedInput&) = delete;

    ~MappedInput()
    {
        reset();
    }

    [[nodiscard]] std::span<const std::byte> bytes() const noexcept
    {
        return {static_cast<const std::byte*>(m_data), m_size};
    }

private:
    void reset() noexcept
    {
        if (m_data)
        {
            ::munmap(m_data, m_size);
            m_data = nullptr;
        }
        if (m_descriptor >= 0)
        {
            ::close(m_descriptor);
            m_descriptor = -1;
        }
    }

    int m_descriptor = -1;
    void* m_data = nullptr;
    std::size_t m_size = 0;
};

class MappedOutput
{
public:
    MappedOutput(const std::filesystem::path& path, std::size_t size,
                 bool& created)
        : m_size(size)
    {
        created = false;
        if (size > static_cast<std::size_t>(std::numeric_limits<off_t>::max()))
            throw std::overflow_error(
                "native LAS output exceeds the file offset domain");
        m_descriptor =
            ::open(path.c_str(),
                   O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0666);
        if (m_descriptor < 0)
            throw std::system_error(errno, std::generic_category(),
                                    "unable to create native LAS output");
        created = true;
        try
        {
            if (::ftruncate(m_descriptor, static_cast<off_t>(size)) != 0)
                throw std::system_error(errno, std::generic_category(),
                                        "unable to size native LAS output");
            m_data = ::mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED,
                            m_descriptor, 0);
            if (m_data == MAP_FAILED)
            {
                m_data = nullptr;
                throw std::system_error(errno, std::generic_category(),
                                        "unable to map native LAS output");
            }
        }
        catch (...)
        {
            reset();
            throw;
        }
    }

    MappedOutput(const MappedOutput&) = delete;
    MappedOutput& operator=(const MappedOutput&) = delete;

    ~MappedOutput()
    {
        reset();
    }

    [[nodiscard]] std::span<std::byte> bytes() noexcept
    {
        return {static_cast<std::byte*>(m_data), m_size};
    }

    void close()
    {
        int failure = 0;
        if (m_data)
        {
            if (::munmap(m_data, m_size) != 0)
                failure = errno;
            m_data = nullptr;
        }
        if (m_descriptor >= 0)
        {
            if (::close(m_descriptor) != 0 && !failure)
                failure = errno;
            m_descriptor = -1;
        }
        if (failure)
            throw std::system_error(failure, std::generic_category(),
                                    "unable to close native LAS output");
    }

private:
    void reset() noexcept
    {
        if (m_data)
        {
            ::munmap(m_data, m_size);
            m_data = nullptr;
        }
        if (m_descriptor >= 0)
        {
            ::close(m_descriptor);
            m_descriptor = -1;
        }
    }

    int m_descriptor = -1;
    void* m_data = nullptr;
    std::size_t m_size;
};

bool writeFileExclusive(const std::filesystem::path& path,
                        std::span<const std::byte> bytes, bool& created)
{
    created = false;
    int descriptor =
        ::open(path.c_str(),
               O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0666);
    if (descriptor < 0)
        return false;
    created = true;
    std::size_t written = 0;
    try
    {
        while (written < bytes.size())
        {
            const std::size_t remaining = bytes.size() - written;
            const std::size_t chunk = std::min(
                remaining,
                static_cast<std::size_t>(std::numeric_limits<ssize_t>::max()));
            const ssize_t result =
                ::write(descriptor, bytes.data() + written, chunk);
            if (result < 0 && errno == EINTR)
                continue;
            if (result <= 0)
                throw std::system_error(result < 0 ? errno : EIO,
                                        std::generic_category(),
                                        "unable to write native LAS output");
            written += static_cast<std::size_t>(result);
        }
        const int closeResult = ::close(descriptor);
        descriptor = -1;
        if (closeResult != 0)
            throw std::system_error(errno, std::generic_category(),
                                    "unable to close native LAS output");
    }
    catch (...)
    {
        if (descriptor >= 0)
            ::close(descriptor);
        throw;
    }
    return true;
}

bool tryNativeTranslate(int argc, char** argv)
{
    if (argc != 4 || std::string_view(argv[1]) != "translate" ||
        std::getenv("PDG_DISABLE_NATIVE"))
        return false;
#if !PDG_HAS_CUDA
    if (std::getenv("PDG_REQUIRE_CUDA_TRANSLATE"))
        return false;
#endif

    const std::filesystem::path inputPath(argv[2]);
    const std::filesystem::path outputPath(argv[3]);
    if (!hasLasExtension(inputPath) || !hasLasExtension(outputPath))
        return false;
    std::error_code error;
    if (std::filesystem::exists(outputPath, error) || error)
        return false;

    std::filesystem::path temporaryPath;
    bool temporaryOwned = false;
    try
    {
        const MappedInput mappedInput(inputPath);
        const pdg::las::FileView input(mappedInput.bytes());
        if (!pdg::las::supportsDefaultTranslation(input))
            return false;

        const pdg::las::DefaultTranslationMetadata metadata =
            translationMetadata();
        std::vector<std::byte> output;
#if PDG_HAS_CUDA
        const bool requireCuda = std::getenv("PDG_REQUIRE_CUDA_TRANSLATE");
        if ((std::getenv("PDG_EXPERIMENTAL_CUDA_TRANSLATE") || requireCuda) &&
            pdg::las::supportsDefaultCudaTranslation(input))
        {
            try
            {
                output = pdg::las::translateDefaultCuda(input, metadata);
            }
            catch (const pdg::CudaError&)
            {
                if (requireCuda)
                    throw;
                // Until the GPU performance gate is decided, an unavailable
                // device or runtime falls through to the exact native host
                // path.
            }
        }
        if (requireCuda && output.empty())
            throw pdg::las::Error(
                "requested input is outside the exact CUDA envelope");
#endif
        temporaryPath = outputPath;
        temporaryPath += ".pdg-native-" + std::to_string(::getpid());
        if (std::filesystem::exists(temporaryPath, error) || error)
            return false;
        if (output.empty())
        {
            MappedOutput mappedOutput(temporaryPath,
                                      pdg::las::defaultTranslationSize(input),
                                      temporaryOwned);
            pdg::las::translateDefaultInto(
                input, metadata, mappedOutput.bytes(), nativeWorkerLimit());
            mappedOutput.close();
        }
        else if (!writeFileExclusive(temporaryPath, output, temporaryOwned))
            return false;
        if (::link(temporaryPath.c_str(), outputPath.c_str()) != 0)
            throw std::system_error(errno, std::generic_category(),
                                    "unable to publish native LAS output");
        if (::unlink(temporaryPath.c_str()) == 0)
            temporaryOwned = false;
        return true;
    }
    catch (...)
    {
        if (temporaryOwned)
        {
            std::error_code ignored;
            std::filesystem::remove(temporaryPath, ignored);
        }
        return false;
    }
}

bool tryNativePipeline(int argc, char** argv)
{
    if (argc != 3 || std::string_view(argv[1]) != "pipeline" ||
        std::getenv("PDG_DISABLE_NATIVE"))
        return false;

    const std::filesystem::path pipelinePath(argv[2]);
    std::error_code error;
    constexpr std::uintmax_t MaximumPipelineBytes = 16U * 1024U * 1024U;
    if (!std::filesystem::is_regular_file(pipelinePath, error) || error ||
        std::filesystem::file_size(pipelinePath, error) >
            MaximumPipelineBytes ||
        error)
        return false;
    std::ifstream pipelineInput(pipelinePath, std::ios::binary);
    if (!pipelineInput)
        return false;
    const std::string pipelineText(
        (std::istreambuf_iterator<char>(pipelineInput)),
        std::istreambuf_iterator<char>());
    if (pipelineInput.bad())
        return false;

    std::filesystem::path temporaryPath;
    bool temporaryOwned = false;
    try
    {
        pdg::DimensionRegistry dimensions;
        const pdg::Plan plan = pdg::compilePipeline(pipelineText, dimensions);
        const auto& stages = plan.stages();
        if (!plan.summary().allStagesNative || stages.size() < 3 ||
            stages[0].role != pdg::StageRole::Reader ||
            stages[0].descriptor.type != "readers.las" ||
            !stages[0].inputs.empty() ||
            stages.back().role != pdg::StageRole::Writer ||
            stages.back().descriptor.type != "writers.las")
            return false;
        for (std::size_t index = 1; index < stages.size(); ++index)
        {
            if (stages[index].inputs != std::vector<std::size_t>{index - 1U})
                return false;
            if (index + 1U < stages.size() &&
                (stages[index].role != pdg::StageRole::Filter ||
                 (stages[index].descriptor.type != "filters.ferry" &&
                  stages[index].descriptor.type != "filters.assign")))
                return false;
        }
        const auto* reader =
            std::get_if<pdg::FileStagePlan>(&stages[0].payload);
        const auto* writer =
            std::get_if<pdg::FileStagePlan>(&stages.back().payload);
        if (!reader || !writer)
            return false;

        const std::filesystem::path inputPath(reader->filename);
        const std::filesystem::path outputPath(writer->filename);
        if (!hasLasExtension(inputPath) || !hasLasExtension(outputPath) ||
            std::filesystem::exists(outputPath, error) || error)
            return false;

        const MappedInput mappedInput(inputPath);
        const pdg::las::FileView input(mappedInput.bytes());
        pdg::AssignProgram fusedProgram;
        for (std::size_t index = 1; index + 1U < stages.size(); ++index)
        {
            if (const auto* ferry =
                    std::get_if<pdg::FerryProgram>(&stages[index].payload))
            {
                if (!pdg::las::supportsDefaultFerry(input, *ferry, dimensions))
                    return false;
                pdg::appendFerry(fusedProgram, *ferry);
            }
            else if (const auto* assignment = std::get_if<pdg::AssignProgram>(
                         &stages[index].payload))
                pdg::appendAssignments(fusedProgram, *assignment);
            else
                return false;
        }
        if (!pdg::las::supportsDefaultPointProgram(input, fusedProgram,
                                                   dimensions))
            return false;

        temporaryPath = outputPath;
        temporaryPath += ".pdg-native-" + std::to_string(::getpid());
        if (std::filesystem::exists(temporaryPath, error) || error)
            return false;
        MappedOutput mappedOutput(temporaryPath,
                                  pdg::las::defaultTranslationSize(input),
                                  temporaryOwned);
        pdg::las::translateDefaultInto(input, translationMetadata(),
                                       mappedOutput.bytes(),
                                       nativeWorkerLimit());
        pdg::las::applyDefaultPointProgram(mappedOutput.bytes(), input,
                                           fusedProgram, dimensions,
                                           nativeWorkerLimit());
        mappedOutput.close();
        if (::link(temporaryPath.c_str(), outputPath.c_str()) != 0)
            throw std::system_error(errno, std::generic_category(),
                                    "unable to publish native LAS output");
        if (::unlink(temporaryPath.c_str()) == 0)
            temporaryOwned = false;
        return true;
    }
    catch (...)
    {
        if (temporaryOwned)
        {
            std::error_code ignored;
            std::filesystem::remove(temporaryPath, ignored);
        }
        return false;
    }
}

std::filesystem::path oraclePath(const char* executable)
{
    if (const char* configured = std::getenv("PDG_ORACLE_PDAL");
        configured && *configured)
        return configured;

    std::error_code error;
    std::filesystem::path self =
        std::filesystem::read_symlink("/proc/self/exe", error);
    if (error)
        self = std::filesystem::absolute(executable, error);
    if (error || self.empty())
        return "pdal";
    return self.parent_path() / "pdal";
}

int runOracle(int argc, char** argv)
{
    const std::filesystem::path oracle = oraclePath(argv[0]);
    const std::string program = oracle.string();
    std::vector<char*> arguments;
    arguments.reserve(static_cast<std::size_t>(argc) + 1U);
    arguments.push_back(const_cast<char*>(program.c_str()));
    for (int index = 1; index < argc; ++index)
        arguments.push_back(argv[index]);
    arguments.push_back(nullptr);

    if (oracle.has_parent_path())
        ::execv(program.c_str(), arguments.data());
    else
        ::execvp(program.c_str(), arguments.data());

    const int error = errno;
    std::cerr << "pdg: unable to execute pinned PDAL fallback " << program
              << ": " << std::strerror(error) << '\n';
    return error == ENOENT ? 127 : 126;
}
} // unnamed namespace

int main(int argc, char** argv)
{
    const std::string_view command = argc > 1 ? argv[1] : "";
    if (command == "version")
    {
        version();
        return 0;
    }
    if (command == "doctor")
        return doctor();

    if (tryNativeTranslate(argc, argv))
        return 0;
    if (tryNativePipeline(argc, argv))
        return 0;
    if (std::getenv("PDG_REQUIRE_CUDA_TRANSLATE"))
    {
        std::cerr << "pdg: required exact CUDA translation path was not used\n";
        return 124;
    }
    if (std::getenv("PDG_REQUIRE_NATIVE"))
    {
        std::cerr << "pdg: requested command is outside the proven native "
                     "compatibility envelope\n";
        return 125;
    }

    return runOracle(argc, argv);
}
