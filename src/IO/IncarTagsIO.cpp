#include "Core/dspch.hpp"

#include "IO/IncarTagsIO.hpp"

#include <filesystem>

#include <yaml-cpp/yaml.h>

namespace DefectStudio::IncarTagsIO
{
	namespace
	{
		[[nodiscard]] std::optional<Vasp::IncarTagType> ParseType(const std::string &name)
		{
			using Vasp::IncarTagType;
			if (name == "string")
				return IncarTagType::String;
			if (name == "bool")
				return IncarTagType::Bool;
			if (name == "int")
				return IncarTagType::Int;
			if (name == "float")
				return IncarTagType::Float;
			if (name == "int_array")
				return IncarTagType::IntArray;
			if (name == "float_array")
				return IncarTagType::FloatArray;
			return std::nullopt;
		}
	} // namespace

	bool Load(const Path &file, Vasp::IncarTagDatabase &database, std::string &error)
	{
		try
		{
			const YAML::Node root = YAML::LoadFile(file.Native().string());
			const YAML::Node tags = root["tags"];
			if (!tags.IsMap())
			{
				error = file.String() + ": brak mapy 'tags'";
				return false;
			}
			for (const auto &entry : tags)
			{
				Vasp::IncarTagInfo info;
				info.tag = Vasp::ToUpperAscii(entry.first.as<std::string>());
				const YAML::Node &node = entry.second;
				const std::optional<Vasp::IncarTagType> type = ParseType(node["type"].as<std::string>("string"));
				if (!type)
				{
					error = file.String() + ": " + info.tag + ": nieznany typ";
					return false;
				}
				info.type = *type;
				info.category = node["category"].as<std::string>("Inne");
				info.defaultValue = node["default"].as<std::string>("");
				info.unit = node["unit"].as<std::string>("");
				info.description = node["description"].as<std::string>("");
				for (const auto &allowed : node["allowed"])
					info.allowed.push_back(Vasp::ToUpperAscii(allowed.as<std::string>()));
				database[info.tag] = std::move(info);
			}
			return true;
		}
		catch (const YAML::Exception &exception)
		{
			error = file.String() + ": " + exception.what();
			return false;
		}
	}

	Vasp::IncarTagDatabase LoadDefault(std::string &error)
	{
		Vasp::IncarTagDatabase database;
		const std::filesystem::path base = FileSystem::CurrentPath();
		for (const std::filesystem::path &file :
			{base / "install/app/data/vasp/incar_tags.yaml", base / "install/users/default/vasp/incar_tags.yaml"})
		{
			std::error_code ec;
			if (!std::filesystem::is_regular_file(file, ec))
				continue;
			std::string fileError;
			if (!Load(Path::FromResolved(file), database, fileError))
				error += (error.empty() ? "" : "\n") + fileError;
		}
		if (database.empty() && error.empty())
			error = "nie znaleziono install/app/data/vasp/incar_tags.yaml";
		return database;
	}
} // namespace DefectStudio::IncarTagsIO
