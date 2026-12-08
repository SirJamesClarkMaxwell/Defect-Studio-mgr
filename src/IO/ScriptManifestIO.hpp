#pragma once

#include <optional>
#include <string_view>
#include <vector>

#include "Core/Diagnostics/StructuredError.hpp"
#include "Core/Utils/Path.hpp"
#include "Domain/Scripts/ScriptManifest.hpp"

namespace DefectStudio::ScriptManifestIO
{
	// The YAML block between `---` lines at the start of the script's module docstring.
	// nullopt = the file has no manifest (not a library script); error = malformed YAML or schema
	// (message names the YAML line).
	[[nodiscard]] Result<std::optional<ScriptManifest>> Parse(std::string_view fileText, const Path &path);

	// Every `*.py` with a manifest in `directories` (not recursive). A later directory overrides an
	// earlier one by file stem (user library over the repo examples). Files whose manifest fails to
	// parse are reported in `errors` and skipped. Sorted by category, then name.
	[[nodiscard]] std::vector<ScriptManifest> ScanLibrary(
		const std::vector<Path> &directories, std::vector<std::string> *errors = nullptr);
} // namespace DefectStudio::ScriptManifestIO
