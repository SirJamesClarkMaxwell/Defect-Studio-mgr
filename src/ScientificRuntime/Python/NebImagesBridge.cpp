#include "Core/dspch.hpp"

#include "ScientificRuntime/Python/NebImagesBridge.hpp"

#include <fstream>

#include <nlohmann/json.hpp>

#include "Core/JobSystem/JobContext.hpp"
#include "Core/Utils/Uuid.hpp"
#include "IO/VaspRunRecordIO.hpp"
#include "ScientificRuntime/Python/PythonErrors.hpp"
#include "ScientificRuntime/Python/ScriptBridgeUtils.hpp"

namespace DefectStudio
{
	namespace
	{
		[[nodiscard]] nlohmann::json ToJson(const glm::dvec3 &v) { return {v.x, v.y, v.z}; }

		[[nodiscard]] glm::dvec3 VecFromJson(const nlohmann::json &value)
		{
			return {value.at(0).get<double>(), value.at(1).get<double>(), value.at(2).get<double>()};
		}

		// The cell rows of the JSON are lattice vectors = glm columns (Neb.hpp convention).
		[[nodiscard]] glm::dmat3 CellFromJson(const nlohmann::json &rows)
		{
			glm::dmat3 cell(1.0);
			for (int i = 0; i < 3; ++i)
				cell[i] = VecFromJson(rows.at(i));
			return cell;
		}

		// Runs neb_images.py on `request`; the parsed JSON result or a StructuredError (script "error" included).
		[[nodiscard]] Result<nlohmann::json> RunNebScript(const ScriptRunner &runner, const nlohmann::json &request)
		{
			const Path requestPath = Path(FileSystem::TempDirectoryPath()) / ("ds_neb_" + ToString(GenerateUuid()) + ".json");
			{
				std::ofstream file(requestPath.Native(), std::ios::binary | std::ios::trunc);
				if (!file)
					return MakePythonExecutionError("Could not write the NEB request.", "Failed to open " + requestPath.String(),
						"Verify the OS temp directory is writable.", "python.neb.temp_write_failed");
				file << request.dump();
			}
			ScriptRunOptions options;
			const PythonExampleScript script = ResolvePythonExampleScript("neb_images.py");
			options.scriptPath = script.scriptPath;
			options.arguments = {requestPath.String()};
			options.workingDirectory = script.workingDirectory;
			options.requireZeroExitCode = false; // failures come back as {"error": ...}
			Result<ScriptRunResult> run = runner.RunFile(options);
			std::error_code removeError;
			FileSystem::Remove(requestPath.Native(), removeError);
			if (!run)
				return run.Error();

			const std::string jsonLine = ExtractJsonLineFromOutput(run->standardOutput);
			try
			{
				nlohmann::json payload = nlohmann::json::parse(jsonLine);
				if (payload.contains("error"))
					return MakePythonExecutionError("NEB: " + payload.at("error").get<std::string>(),
						"neb_images.py: " + payload.at("error").get<std::string>() + "\nstderr: " + run->standardError,
						"Sprawdź folder i struktury końcowe.", "python.neb.script_error");
				return payload;
			}
			catch (const std::exception &exception)
			{
				return MakePythonExecutionError("NEB script returned invalid output.",
					std::string(exception.what()) + "\nstdout: " + run->standardOutput + "\nstderr: " + run->standardError,
					"Verify scripts/python/examples/neb_images.py output contract.", "python.neb.invalid_json");
			}
		}
	} // namespace

	Result<std::vector<Diffusion::NebImage>> NebImagesBridge::ReadImages(const Path &folder) const
	{
		Result<nlohmann::json> payload = RunNebScript(m_ScriptRunner, {{"op", "read"}, {"folder", folder.Utf8()}});
		if (!payload)
			return payload.Error();
		std::vector<Diffusion::NebImage> images;
		try
		{
			for (const nlohmann::json &entry : payload->at("images"))
			{
				Diffusion::NebImage &image = images.emplace_back();
				image.index = entry.at("index").get<int>();
				image.cell = CellFromJson(entry.at("cell"));
				image.species = entry.at("symbols").get<std::vector<std::string>>();
				for (const nlohmann::json &position : entry.at("positions"))
					image.cartesian.push_back(VecFromJson(position));
				// ponytail: one OUTCAR head/tail read per image on this worker; fine for ~10 images on a mount.
				const Path imageDirectory = Path::FromUtf8(entry.at("source").get<std::string>()).parent_path();
				image.energy = VaspRunRecordIO::Read(imageDirectory).totalEnergy;
			}
		}
		catch (const std::exception &exception)
		{
			return MakePythonExecutionError("NEB images could not be parsed.", exception.what(),
				"Verify scripts/python/examples/neb_images.py output contract.", "python.neb.invalid_json");
		}
		return images;
	}

	Result<std::vector<std::vector<glm::dvec3>>> NebImagesBridge::BuildImages(const NebBuildRequest &request) const
	{
		nlohmann::json cell = nlohmann::json::array();
		for (int i = 0; i < 3; ++i)
			cell.push_back(ToJson(request.cell[i]));
		nlohmann::json images = nlohmann::json::array();
		for (const auto &image : request.images)
		{
			nlohmann::json positions = nlohmann::json::array();
			for (const glm::dvec3 &position : image)
				positions.push_back(ToJson(position));
			images.push_back(std::move(positions));
		}
		nlohmann::json json = {{"op", "build"}, {"cell", cell}, {"symbols", request.species}, {"images", images},
			{"idpp", request.idpp}, {"fixed", request.fixedAtoms}};
		if (!request.outputDirectory.Empty())
			json["out"] = request.outputDirectory.Utf8();
		if (!request.provenanceJson.empty())
			json["provenance"] = nlohmann::json::parse(request.provenanceJson, nullptr, false);

		Result<nlohmann::json> payload = RunNebScript(m_ScriptRunner, json);
		if (!payload)
			return payload.Error();
		std::vector<std::vector<glm::dvec3>> result;
		try
		{
			for (const nlohmann::json &image : payload->at("images"))
			{
				auto &positions = result.emplace_back();
				for (const nlohmann::json &position : image)
					positions.push_back(VecFromJson(position));
			}
		}
		catch (const std::exception &exception)
		{
			return MakePythonExecutionError("NEB images could not be parsed.", exception.what(),
				"Verify scripts/python/examples/neb_images.py output contract.", "python.neb.invalid_json");
		}
		return result;
	}

	NebImagesJob::NebImagesJob(Path folder) : m_Folder(std::move(folder)) {}
	NebImagesJob::NebImagesJob(NebBuildRequest request) : m_Folder(request.outputDirectory), m_Build(std::move(request)) {}

	std::string NebImagesJob::GetName() const
	{
		return (IsRead() ? "NEB: wczytaj " : "NEB: obrazy ") + m_Folder.String();
	}

	void NebImagesJob::Execute(JobContext &context)
	{
		ZoneScopedN("Python.NebImagesJob.Execute");
		context.SetStage("neb-images");
		context.SetProgress(0.0f, 1.0f);
		if (IsRead())
		{
			Result<std::vector<Diffusion::NebImage>> images = m_Bridge.ReadImages(m_Folder);
			if (!images)
				throw std::runtime_error(images.Error().userMessage + "\n" + images.Error().technicalDetails);
			m_Images = std::move(images).Value();
		}
		else
		{
			Result<std::vector<std::vector<glm::dvec3>>> built = m_Bridge.BuildImages(*m_Build);
			if (!built)
				throw std::runtime_error(built.Error().userMessage + "\n" + built.Error().technicalDetails);
			m_Built = std::move(built).Value();
		}
		context.SetProgress(1.0f, 1.0f);
	}
} // namespace DefectStudio
