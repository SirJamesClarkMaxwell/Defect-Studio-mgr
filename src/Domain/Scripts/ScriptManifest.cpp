#include "Core/dspch.hpp"

#include "Domain/Scripts/ScriptManifest.hpp"

namespace DefectStudio
{
	bool IsKnownScriptParamType(const std::string &type)
	{
		for (const char *known : {"string", "int", "float", "bool", "choice", "folder", "file", "server"})
		{
			if (type == known)
				return true;
		}
		return false;
	}

	std::vector<std::string> BuildScriptArguments(
		const ScriptManifest &manifest,
		const std::map<std::string, std::string> &values,
		const Path &target,
		const Path &outDir)
	{
		std::vector<std::string> arguments;
		if (manifest.target != "none" && !target.Empty())
		{
			arguments.push_back("--target");
			arguments.push_back(target.String());
		}
		arguments.push_back("--out");
		arguments.push_back(outDir.String());

		for (const ScriptParam &param : manifest.params)
		{
			const auto it = values.find(param.name);
			const std::string &value = it != values.end() ? it->second : param.defaultValue;
			if (param.type == "bool")
			{
				if (value == "true")
					arguments.push_back("--" + param.name);
				continue;
			}
			if (value.empty())
				continue;
			arguments.push_back("--" + param.name);
			arguments.push_back(value);
		}
		return arguments;
	}
} // namespace DefectStudio
