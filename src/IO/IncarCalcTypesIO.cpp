#include "Core/dspch.hpp"

#include "IO/IncarCalcTypesIO.hpp"

#include <algorithm>
#include <filesystem>

#include <yaml-cpp/yaml.h>

namespace DefectStudio::IncarCalcTypesIO
{
	namespace
	{
		// A YAML list of allowed values becomes "a|b|c".
		[[nodiscard]] std::string RuleOf(const YAML::Node &node)
		{
			if (!node.IsSequence())
				return node.as<std::string>("*");
			std::string rule;
			for (const auto &value : node)
				rule += (rule.empty() ? "" : "|") + value.as<std::string>();
			return rule;
		}

		[[nodiscard]] Vasp::IncarCalcType ParseType(const YAML::Node &node)
		{
			Vasp::IncarCalcType type;
			type.id = node["id"].as<std::string>();
			type.name = node["name"].as<std::string>(type.id);
			type.description = node["description"].as<std::string>("");
			type.addon = node["addon"].as<bool>(false);
			type.group = node["group"].as<std::string>("");
			for (const auto &entry : node["template"])
				type.templateTags.emplace_back(Vasp::ToUpperAscii(entry.first.as<std::string>()), entry.second.as<std::string>());
			for (const auto &entry : node["require"])
				type.required.push_back({Vasp::ToUpperAscii(entry.first.as<std::string>()), RuleOf(entry.second)});
			return type;
		}
	} // namespace

	bool Load(const Path &file, std::vector<Vasp::IncarCalcType> &types, std::string &error)
	{
		try
		{
			const YAML::Node list = YAML::LoadFile(file.Native().string())["types"];
			if (!list.IsSequence())
			{
				error = file.String() + ": brak listy 'types'";
				return false;
			}
			for (const auto &node : list)
			{
				Vasp::IncarCalcType type = ParseType(node);
				const auto existing = std::find_if(types.begin(), types.end(), [&](const auto &other) { return other.id == type.id; });
				if (existing != types.end())
					*existing = std::move(type);
				else
					types.push_back(std::move(type));
			}
			return true;
		}
		catch (const YAML::Exception &exception)
		{
			error = file.String() + ": " + exception.what();
			return false;
		}
	}

	std::vector<Vasp::IncarCalcType> LoadDefault(std::string &error)
	{
		std::vector<Vasp::IncarCalcType> types;
		const std::filesystem::path base = FileSystem::CurrentPath();
		for (const std::filesystem::path &file :
			{base / "install/app/data/vasp/calc_types.yaml", base / "install/users/default/vasp/calc_types.yaml"})
		{
			std::error_code ec;
			if (!std::filesystem::is_regular_file(file, ec))
				continue;
			std::string fileError;
			if (!Load(Path::FromResolved(file), types, fileError))
				error += (error.empty() ? "" : "\n") + fileError;
		}
		if (types.empty() && error.empty())
			error = "nie znaleziono install/app/data/vasp/calc_types.yaml";
		return types;
	}
} // namespace DefectStudio::IncarCalcTypesIO
