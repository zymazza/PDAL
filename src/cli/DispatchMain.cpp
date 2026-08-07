#include "Dispatch.hpp"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <unistd.h>

namespace
{
std::vector<std::string_view> presentDispatchEnvironment()
{
    const std::span<const std::string_view> variables =
        pdg::cli::dispatchEngineEnvironmentVariables();
    std::vector<std::string_view> present;
    present.reserve(variables.size());
    for (const std::string_view name : variables)
        if (std::getenv(name.data()))
            present.push_back(name);
    return present;
}

std::filesystem::path executablePath(const char* executable)
{
    std::error_code error;
    std::filesystem::path self =
        std::filesystem::read_symlink("/proc/self/exe", error);
    if (error)
        self = std::filesystem::absolute(executable, error);
    return error ? std::filesystem::path{} : self;
}

std::filesystem::path oraclePath(const char* executable)
{
    if (const char* configured = std::getenv("PDG_ORACLE_PDAL");
        configured && *configured)
        return configured;

    const std::filesystem::path self = executablePath(executable);
    if (self.empty())
        return "pdal";
    return self.parent_path() / "pdal";
}

int execProgram(const std::filesystem::path& program, int argc, char** argv,
                std::string_view description, bool replaceArgvZero)
{
    const std::string executable = program.string();
    std::vector<char*> arguments;
    arguments.reserve(static_cast<std::size_t>(argc) + 1U);
    arguments.push_back(replaceArgvZero ? const_cast<char*>(executable.c_str())
                                        : argv[0]);
    for (int index = 1; index < argc; ++index)
        arguments.push_back(argv[index]);
    arguments.push_back(nullptr);

    if (program.has_parent_path())
        ::execv(executable.c_str(), arguments.data());
    else
        ::execvp(executable.c_str(), arguments.data());

    const int error = errno;
    std::cerr << "pdg: unable to execute " << description << ' ' << executable
              << ": " << std::strerror(error) << '\n';
    return error == ENOENT ? 127 : 126;
}

int runOracle(int argc, char** argv)
{
    // Match the original PDG fallback exactly: PDAL receives its resolved
    // executable as argv[0], not the public pdg launcher path.
    return execProgram(oraclePath(argv[0]), argc, argv, "pinned PDAL fallback",
                       true);
}

int runEngine(int argc, char** argv)
{
    const std::filesystem::path self = executablePath(argv[0]);
    const std::filesystem::path engine =
        self.empty() ? std::filesystem::path("pdg-engine")
                     : self.parent_path() / "pdg-engine";
    return execProgram(engine, argc, argv, "PDG engine", false);
}

bool supportedPipelineOptions(int argc, char** argv)
{
    for (int index = 3; index < argc; ++index)
    {
        const std::string_view option(argv[index]);
        if (option == "--stream" || option == "--nostream")
            continue;
        if (option == "--metadata")
        {
            if (++index < argc)
                continue;
            return false;
        }
        if (option.starts_with("--metadata="))
            continue;
        return false;
    }
    return true;
}

std::optional<std::string> readClassifiablePipeline(int argc, char** argv)
{
    if (argc < 3 || !supportedPipelineOptions(argc, argv) ||
        std::string_view(argv[2]) == "--stdin")
        return std::nullopt;

    const std::filesystem::path path(argv[2]);
    std::error_code error;
    constexpr std::uintmax_t MaximumPipelineBytes = 16U * 1024U * 1024U;
    if (!std::filesystem::is_regular_file(path, error) || error ||
        std::filesystem::file_size(path, error) > MaximumPipelineBytes || error)
        return std::nullopt;
    std::ifstream input(path, std::ios::binary);
    if (!input)
        return std::nullopt;
    std::string text((std::istreambuf_iterator<char>(input)),
                     std::istreambuf_iterator<char>());
    if (input.bad())
        return std::nullopt;
    return text;
}

bool commandRequiresEngine(int argc, char** argv)
{
    if (argc < 2)
        return false;
    const std::string_view command(argv[1]);
    if (command == "version" || command == "doctor" || command == "resident" ||
        command == "translate")
        return true;
    if (command != "pipeline")
        return false;

    const std::optional<std::string> pipeline =
        readClassifiablePipeline(argc, argv);
    return !pipeline || pdg::cli::classifyPipelineForDispatch(*pipeline) ==
                            pdg::cli::DispatchRoute::Engine;
}

} // unnamed namespace

int main(int argc, char** argv)
{
    const std::vector<std::string_view> environment =
        presentDispatchEnvironment();
    if (pdg::cli::dispatchEnvironmentRequiresEngine(environment) ||
        commandRequiresEngine(argc, argv))
        return runEngine(argc, argv);
    return runOracle(argc, argv);
}
