#pragma once

namespace pdg::cli
{

// Runs the explicit PDG-only resident execution command. Unlike `pipeline`,
// this command is outside the byte-compatible PDAL CLI namespace and may emit
// a requested placement/execution statistics document.
[[nodiscard]] int runResidentPipeline(int argc, char** argv);

} // namespace pdg::cli
