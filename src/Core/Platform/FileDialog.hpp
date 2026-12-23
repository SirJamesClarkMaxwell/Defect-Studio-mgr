#pragma once

#include <optional>

#include "Core/Diagnostics/StructuredError.hpp"
#include "Core/Utils/Path.hpp"

namespace DefectStudio::Platform
{
	// nullopt = user cancelled (not an error). StructuredError = dialog/init failure.
	[[nodiscard]] Result<std::optional<Path>> PickFolder(const Path &defaultPath = {});

	// nullopt = user cancelled (not an error). StructuredError = dialog/init failure.
	// defaultName should include the extension (e.g. "structure_export.png").
	[[nodiscard]] Result<std::optional<Path>> PickSaveFile(
		const Path &defaultDirectory,
		const std::string &defaultName,
		const std::string &filterName,
		const std::string &filterExtension);

	// nullopt = user cancelled (not an error). StructuredError = dialog/init failure.
	// An empty filterExtension lists every file (extensionless VASP outputs).
	[[nodiscard]] Result<std::optional<Path>> PickOpenFile(
		const Path &defaultDirectory,
		const std::string &filterName,
		const std::string &filterExtension);
	// The next Pick* call returns `path` at once instead of opening a dialog (remote control: an agent
	// answers the dialog its own request opens); nullopt forgets an unused answer. Main thread only.
	void AnswerNextDialog(std::optional<Path> path);
} // namespace DefectStudio::Platform
