#include "Core/dspch.hpp"

#include "IO/ScriptManifestIO.hpp"

#include <algorithm>
#include <map>

#include <yaml-cpp/yaml.h>

#include "IO/TextFileIO.hpp"

namespace DefectStudio::ScriptManifestIO
{
	namespace
	{
		[[nodiscard]] StructuredError MakeManifestError(const Path &path, const std::string &detail)
		{
			return StructuredError(ErrorCategory::Validation, Severity::Error,
				"Niepoprawny manifest skryptu: " + path.filename().string(), detail,
				"Popraw blok YAML między liniami --- na początku docstringu skryptu.",
				path.String(), "io.script_manifest.invalid");
		}

		// The text between the opening `---` line (first thing in the module docstring) and the
		// closing `---` line, plus the 1-based file line of its first line; nullopt = no manifest.
		[[nodiscard]] std::optional<std::pair<std::string, int>> ExtractYamlBlock(std::string_view text)
		{
			std::size_t quote = text.find("\"\"\"");
			const std::size_t single = text.find("'''");
			if (quote == std::string_view::npos || (single != std::string_view::npos && single < quote))
				quote = single;
			if (quote == std::string_view::npos)
				return std::nullopt;

			std::size_t cursor = quote + 3;
			while (cursor < text.size() && (text[cursor] == ' ' || text[cursor] == '\r' || text[cursor] == '\n'))
				++cursor;
			if (text.substr(cursor, 3) != "---")
				return std::nullopt;
			std::size_t blockStart = text.find('\n', cursor);
			if (blockStart == std::string_view::npos)
				return std::nullopt;
			++blockStart;

			std::size_t lineStart = blockStart;
			while (lineStart < text.size())
			{
				std::size_t lineEnd = text.find('\n', lineStart);
				if (lineEnd == std::string_view::npos)
					lineEnd = text.size();
				std::string_view line = text.substr(lineStart, lineEnd - lineStart);
				if (!line.empty() && line.back() == '\r')
					line.remove_suffix(1);
				if (line == "---")
				{
					const int firstLine = 1 + static_cast<int>(std::count(text.begin(), text.begin() + blockStart, '\n'));
					return std::pair{std::string(text.substr(blockStart, lineStart - blockStart)), firstLine};
				}
				lineStart = lineEnd + 1;
			}
			return std::nullopt;
		}

		[[nodiscard]] std::string ScalarOr(const YAML::Node &node, const char *key, const std::string &fallback = {})
		{
			const YAML::Node value = node[key];
			return value && value.IsScalar() ? value.as<std::string>() : fallback;
		}
	} // namespace

	Result<std::optional<ScriptManifest>> Parse(std::string_view fileText, const Path &path)
	{
		const std::optional<std::pair<std::string, int>> block = ExtractYamlBlock(fileText);
		if (!block.has_value())
			return std::optional<ScriptManifest>{};

		try
		{
			const YAML::Node root = YAML::Load(block->first);
			if (!root.IsMap())
				return MakeManifestError(path, "The manifest block is not a YAML mapping.");

			ScriptManifest manifest;
			manifest.path = path;
			manifest.name = ScalarOr(root, "name", path.Native().stem().string());
			manifest.description = ScalarOr(root, "description");
			manifest.category = ScalarOr(root, "category", "Inne");
			manifest.target = ScalarOr(root, "target", "folder");
			if (manifest.target != "folder" && manifest.target != "file" && manifest.target != "none")
				return MakeManifestError(path, "target must be folder, file or none, got '" + manifest.target + "'.");
			if (const YAML::Node outputs = root["outputs"]; outputs && outputs.IsSequence())
				for (const YAML::Node &output : outputs)
					manifest.outputs.push_back(output.as<std::string>());

			if (const YAML::Node params = root["params"]; params)
			{
				if (!params.IsSequence())
					return MakeManifestError(path, "params must be a list.");
				for (const YAML::Node &node : params)
				{
					ScriptParam param;
					param.name = ScalarOr(node, "name");
					if (param.name.empty())
						return MakeManifestError(path, "Every param needs a name (line " +
							std::to_string(block->second + node.Mark().line) + ").");
					param.type = ScalarOr(node, "type", "string");
					if (!IsKnownScriptParamType(param.type))
						return MakeManifestError(path, "Unknown type '" + param.type + "' of param '" + param.name + "'.");
					param.label = ScalarOr(node, "label", param.name);
					param.defaultValue = ScalarOr(node, "default");
					if (const YAML::Node min = node["min"]; min)
						param.min = min.as<double>();
					if (const YAML::Node max = node["max"]; max)
						param.max = max.as<double>();
					if (const YAML::Node choices = node["choices"]; choices && choices.IsSequence())
						for (const YAML::Node &choice : choices)
							param.choices.push_back(choice.as<std::string>());
					if (param.type == "choice" && param.choices.empty())
						return MakeManifestError(path, "Param '" + param.name + "' of type choice has no choices.");
					manifest.params.push_back(std::move(param));
				}
			}
			return std::optional<ScriptManifest>{std::move(manifest)};
		}
		catch (const YAML::Exception &exception)
		{
			const int line = block->second + std::max(exception.mark.line, 0);
			return MakeManifestError(path, "YAML error at line " + std::to_string(line) + ": " + exception.msg);
		}
	}

	std::vector<ScriptManifest> ScanLibrary(const std::vector<Path> &directories, std::vector<std::string> *errors)
	{
		std::map<std::string, ScriptManifest> byStem;
		for (const Path &directory : directories)
		{
			std::error_code ec;
			if (!std::filesystem::is_directory(directory.Native(), ec))
				continue;
			for (const auto &entry : std::filesystem::directory_iterator(directory.Native(), ec))
			{
				if (!entry.is_regular_file() || entry.path().extension() != ".py")
					continue;
				const Path file = Path::FromResolved(entry.path());
				std::string text;
				std::string error;
				if (!TextFileIO::Load(file, text, error))
				{
					if (errors != nullptr)
						errors->push_back(file.String() + ": " + error);
					continue;
				}
				Result<std::optional<ScriptManifest>> parsed = Parse(text, file);
				if (!parsed)
				{
					if (errors != nullptr)
						errors->push_back(parsed.Error().technicalDetails);
					continue;
				}
				if (parsed->has_value())
					byStem[entry.path().stem().string()] = std::move(**parsed);
			}
		}

		std::vector<ScriptManifest> manifests;
		for (auto &[stem, manifest] : byStem)
			manifests.push_back(std::move(manifest));
		std::sort(manifests.begin(), manifests.end(), [](const ScriptManifest &a, const ScriptManifest &b) {
			return a.category != b.category ? a.category < b.category : a.name < b.name;
		});
		return manifests;
	}
} // namespace DefectStudio::ScriptManifestIO
