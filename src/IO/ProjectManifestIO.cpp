#include "Core/dspch.hpp"

#include "IO/ProjectManifestIO.hpp"

#include <chrono>

#include <yaml-cpp/yaml.h>

#include "Core/Utils/Path.hpp"
#include "Core/Utils/Time.hpp"
#include "Core/Utils/Uuid.hpp"
#include "IO/TextFileIO.hpp"

namespace DefectStudio
{
	namespace
	{
		[[nodiscard]] std::int64_t NowEpochSeconds()
		{
			return std::chrono::duration_cast<std::chrono::seconds>(Time::Now().time_since_epoch()).count();
		}

		// Paths are stored relative to the project folder, so a moved repo keeps working. A path on another drive
		// stays absolute (lexically_relative gives nothing to go by there).
		[[nodiscard]] std::string StorePath(const Path &path, const Path &projectDirectory)
		{
			if (path.Empty() || !path.Native().is_absolute())
				return path.String();
			const std::filesystem::path relative = path.Native().lexically_relative(projectDirectory.Native());
			return relative.empty() ? path.String() : Path(relative).String();
		}

		// ponytail: new place of an absolute path from a manifest written before the repo moved
		// (C:\Users\...\STUDIA\X -> D:\STUDIA\X): the longest tail (2+ parts) of the old path that exists under an
		// ancestor of the project folder. Wrong only if two ancestors hold the same tail; a "relocate root" dialog is
		// the upgrade.
		[[nodiscard]] Path RebaseMovedPath(const Path &stored, const Path &projectDirectory)
		{
			const std::filesystem::path relative = stored.Native().relative_path();
			const std::vector<std::filesystem::path> parts(relative.begin(), relative.end());
			for (std::size_t first = 0; first + 2 <= parts.size(); ++first)
			{
				std::filesystem::path tail;
				for (std::size_t i = first; i < parts.size(); ++i)
					tail /= parts[i];
				for (std::filesystem::path ancestor = projectDirectory.Native(); !ancestor.empty(); ancestor = ancestor.parent_path())
				{
					if (FileSystem::Exists(ancestor / tail))
						return Path::FromResolved(ancestor / tail);
					if (ancestor == ancestor.parent_path())
						break;
				}
			}
			return stored;
		}

		[[nodiscard]] Path ResolvePath(const std::string &stored, const Path &projectDirectory)
		{
			const Path path(stored);
			if (path.Empty())
				return path;
			if (!path.Native().is_absolute())
			{
				std::filesystem::path joined = (projectDirectory.Native() / path.Native()).lexically_normal();
				if (!joined.has_filename()) // "." (the project folder itself) normalises to "dir\"
					joined = joined.parent_path();
				return Path::FromResolved(joined);
			}
			return FileSystem::Exists(path.Native()) ? path : RebaseMovedPath(path, projectDirectory);
		}

		[[nodiscard]] bool ParseYaml(const std::string &text, const Path &projectDirectory, ProjectManifest &outManifest, std::string &outError)
		{
			try
			{
				const YAML::Node root = YAML::Load(text);
				if (!root || !root.IsMap())
				{
					outError = "manifest.yaml root is not a map";
					return false;
				}

				outManifest.uuid = root["uuid"].as<std::string>("");
				outManifest.name = root["name"].as<std::string>("");
				outManifest.createdAt = root["created_at"].as<std::int64_t>(0);
				outManifest.lastModified = root["last_modified"].as<std::int64_t>(0);
				outManifest.formatVersion = root["format_version"].as<int>(1);
				outManifest.bulkDirectory = ResolvePath(root["bulk_directory"].as<std::string>(""), projectDirectory);
				outManifest.displacementComparisonPath =
					ResolvePath(root["displacement_comparison_path"].as<std::string>(""), projectDirectory);
				outManifest.displacementThresholdAngstrom = root["displacement_threshold_angstrom"].as<float>(0.0f);
				outManifest.materialsLibraryPath = Path(root["materials_library_path"].as<std::string>(""));

				outManifest.irrepLabelOverrides.clear();
				const YAML::Node irrepLabelsNode = root["irrep_labels"];
				if (irrepLabelsNode && irrepLabelsNode.IsSequence())
				{
					for (const YAML::Node &node : irrepLabelsNode)
					{
						if (!node || !node.IsMap())
							continue;
						const std::string irrep = node["irrep"].as<std::string>("");
						const std::string label = node["label"].as<std::string>("");
						if (irrep.empty())
							continue;
						outManifest.irrepLabelOverrides.emplace_back(irrep, label);
					}
				}

				outManifest.roots.clear();
				const YAML::Node rootsNode = root["roots"];
				if (rootsNode && rootsNode.IsSequence())
				{
					for (const YAML::Node &node : rootsNode)
					{
						if (!node || !node.IsMap())
							continue;
						ProjectRootEntry entry;
						entry.id = node["id"].as<std::string>("");
						entry.path = ResolvePath(node["path"].as<std::string>(""), projectDirectory);
						entry.label = node["label"].as<std::string>("");
						if (entry.id.empty() || entry.path.Empty())
							continue;
						outManifest.roots.push_back(std::move(entry));
					}
				}
				return true;
			}
			catch (const std::exception &exception)
			{
				outError = exception.what();
				return false;
			}
		}

		[[nodiscard]] bool SerializeYaml(const ProjectManifest &manifest, const Path &projectDirectory, std::string &outText, std::string &outError)
		{
			try
			{
				YAML::Emitter emit;
				emit << YAML::BeginMap;
				emit << YAML::Key << "uuid" << YAML::Value << manifest.uuid;
				emit << YAML::Key << "name" << YAML::Value << manifest.name;
				emit << YAML::Key << "created_at" << YAML::Value << manifest.createdAt;
				emit << YAML::Key << "last_modified" << YAML::Value << manifest.lastModified;
				emit << YAML::Key << "format_version" << YAML::Value << manifest.formatVersion;
				emit << YAML::Key << "bulk_directory" << YAML::Value << StorePath(manifest.bulkDirectory, projectDirectory);
				emit << YAML::Key << "displacement_comparison_path" << YAML::Value << StorePath(manifest.displacementComparisonPath, projectDirectory);
				emit << YAML::Key << "displacement_threshold_angstrom" << YAML::Value << manifest.displacementThresholdAngstrom;
				emit << YAML::Key << "materials_library_path" << YAML::Value << manifest.materialsLibraryPath.String();
				emit << YAML::Key << "roots" << YAML::Value << YAML::BeginSeq;
				for (const ProjectRootEntry &entry : manifest.roots)
				{
					emit << YAML::BeginMap;
					emit << YAML::Key << "id" << YAML::Value << entry.id;
					emit << YAML::Key << "path" << YAML::Value << StorePath(entry.path, projectDirectory);
					emit << YAML::Key << "label" << YAML::Value << entry.label;
					emit << YAML::EndMap;
				}
				emit << YAML::EndSeq;
				emit << YAML::Key << "irrep_labels" << YAML::Value << YAML::BeginSeq;
				for (const auto &[irrep, label] : manifest.irrepLabelOverrides)
				{
					emit << YAML::BeginMap;
					emit << YAML::Key << "irrep" << YAML::Value << irrep;
					emit << YAML::Key << "label" << YAML::Value << label;
					emit << YAML::EndMap;
				}
				emit << YAML::EndSeq;
				emit << YAML::EndMap;
				outText = emit.c_str();
				return true;
			}
			catch (const std::exception &exception)
			{
				outError = exception.what();
				return false;
			}
		}
	} // namespace

	Path ProjectManifestIO::ManifestPath(const Path &projectDirectory)
	{
		return projectDirectory / "manifest.yaml";
	}

	ProjectManifest ProjectManifestIO::CreateNew(const std::string &name)
	{
		ProjectManifest manifest;
		manifest.uuid = ToString(GenerateUuid());
		manifest.name = name;
		manifest.createdAt = NowEpochSeconds();
		manifest.lastModified = manifest.createdAt;
		manifest.formatVersion = 1;
		manifest.materialsLibraryPath = Path("materials/materials.db");
		return manifest;
	}

	bool ProjectManifestIO::Load(const Path &projectDirectory, ProjectManifest &outManifest, std::string &outError)
	{
		ZoneScopedN("IO.ProjectManifest.Load");
		std::string text;
		if (!TextFileIO::Load(ManifestPath(projectDirectory), text, outError))
			return false;
		return ParseYaml(text, projectDirectory, outManifest, outError);
	}

	bool ProjectManifestIO::Save(const Path &projectDirectory, ProjectManifest &manifest, std::string &outError)
	{
		ZoneScopedN("IO.ProjectManifest.Save");
		manifest.lastModified = NowEpochSeconds();
		std::string text;
		if (!SerializeYaml(manifest, projectDirectory, text, outError))
			return false;
		return TextFileIO::Save(ManifestPath(projectDirectory), text, outError);
	}
} // namespace DefectStudio
