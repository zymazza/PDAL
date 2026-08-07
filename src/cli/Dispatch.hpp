#pragma once

#include <span>
#include <string_view>

namespace pdg::cli
{

// The launcher uses this deliberately conservative distinction before either
// PDAL or CUDA code is loaded. Engine means that the existing implementation
// remains responsible for selection, validation, diagnostics, and execution.
enum class DispatchRoute
{
    Oracle,
    Engine
};

// Returns Engine for malformed or otherwise ambiguous pipeline JSON. A parsed
// pipeline is sent directly to the oracle only when none of its top-level
// stages can be handled by the current PDG engine.
[[nodiscard]] DispatchRoute
classifyPipelineForDispatch(std::string_view pipelineJson) noexcept;

// Testable policy for environment variables which can alter PDG dispatch,
// diagnostics, or native execution. PDG_ORACLE_PDAL is deliberately excluded:
// it identifies the same oracle for either route.
[[nodiscard]] bool dispatchEnvironmentRequiresEngine(
    std::span<const std::string_view> presentVariables) noexcept;

[[nodiscard]] std::span<const std::string_view>
dispatchEngineEnvironmentVariables() noexcept;

} // namespace pdg::cli
