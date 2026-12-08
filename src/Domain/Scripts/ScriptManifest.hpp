#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "Core/Utils/Path.hpp"

namespace DefectStudio
{
	// One parameter of a library script, declared in the YAML block of the script's docstring.
	struct ScriptParam
	{
		std::string name;
		std::string type = "string"; // string | int | float | bool | choice | folder | file
		std::string label;
		std::string defaultValue; // as text; bool: "true"/"false"
		std::optional<double> min;
		std::optional<double> max;
		std::vector<std::string> choices;
	};

	// A library script: a .py file whose docstring starts with a `---` YAML block (task 117).
	struct ScriptManifest
	{
		std::string name;
		std::string description;
		std::string category;
		std::string target = "folder"; // folder | file | none - what --target points at
		std::vector<ScriptParam> params;
		std::vector<std::string> outputs;
		Path path;
	};

	[[nodiscard]] bool IsKnownScriptParamType(const std::string &type);

	// Command-line arguments after the script path:
	// [--target <target>] --out <outDir> then --<name> <value> per param (bool: flag only when true,
	// empty values skipped). Values missing from `values` use the param's default.
	[[nodiscard]] std::vector<std::string> BuildScriptArguments(
		const ScriptManifest &manifest,
		const std::map<std::string, std::string> &values,
		const Path &target,
		const Path &outDir);

	// The --<name> <value> part of BuildScriptArguments only.
	[[nodiscard]] std::vector<std::string> BuildParamArguments(
		const ScriptManifest &manifest, const std::map<std::string, std::string> &values);

	// Builder (S3): one step = one library script with its parameter values. Step k runs on the chain's
	// --target, or on step k-1's output folder when `targetFromPrevious`.
	struct ScriptChainStep
	{
		ScriptManifest manifest;
		std::map<std::string, std::string> values;
		bool targetFromPrevious = false;
	};

	// A plain Python library script (with its own manifest, category "Łańcuchy") that runs the steps in order,
	// each into <out>/<NN>_<stem>/, stopping at the first non-zero exit. The builder generates code; it is not
	// an interpreter - the result opens in the editor like any other script.
	[[nodiscard]] std::string GenerateChainScript(
		const std::string &name, const std::string &description, const std::vector<ScriptChainStep> &steps);
} // namespace DefectStudio
