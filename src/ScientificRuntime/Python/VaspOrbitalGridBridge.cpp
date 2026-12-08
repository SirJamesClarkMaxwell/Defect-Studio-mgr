#include "Core/dspch.hpp"

#include "ScientificRuntime/Python/VaspOrbitalGridBridge.hpp"

#include <nlohmann/json.hpp>

#include "Core/Logging/Logger.hpp"
#include "Core/Utils/Time.hpp"
#include "ScientificRuntime/Python/PythonErrors.hpp"
#include "ScientificRuntime/Python/ScriptBridgeUtils.hpp"

namespace DefectStudio
{
	namespace
	{
		[[nodiscard]] StructuredError MakePuntukasUnavailableError(const std::string &technicalDetails)
		{
			return MakePythonUnavailableError(
				"puntukas is not installed.",
				technicalDetails,
				R"(Install it into the app's Python environment: uv pip install -e "C:\Users\fzabi\puntukas_tools2[symmetry]")",
				"python.puntukas.not_installed");
		}

		// One grid item of the loader's JSON (single payload or one entry of the batch "grids" list).
		// Throws on a schema error; returns the read error of the grid file as a Result error.
		[[nodiscard]] Result<VaspOrbitalGridData> ParseOrbitalGridItem(const nlohmann::json &item)
		{
			VaspOrbitalGridData data;

			const std::vector<int> dims = item.at("dims").get<std::vector<int>>();
			if (dims.size() != 3)
				throw std::runtime_error("Expected \"dims\" to have exactly 3 entries.");
			data.dimensions = glm::ivec3(dims[0], dims[1], dims[2]);

			const std::vector<std::vector<float>> cellRows =
				item.at("cell").get<std::vector<std::vector<float>>>();
			if (cellRows.size() != 3)
				throw std::runtime_error("Expected \"cell\" to have exactly 3 rows.");
			for (int row = 0; row < 3; ++row)
				data.cell[row] = glm::vec3(cellRows[row][0], cellRows[row][1], cellRows[row][2]);

			data.energy = item.at("energy").get<float>();
			data.occupation = item.at("occupation").get<float>();

			const Path gridPath(item.at("gridPath").get<std::string>());
			const std::size_t expectedCount =
				static_cast<std::size_t>(data.dimensions.x) *
				static_cast<std::size_t>(data.dimensions.y) *
				static_cast<std::size_t>(data.dimensions.z);

			Result<std::vector<float>> gridResult = ReadFloat32GridFile(gridPath, expectedCount);
			// A cached grid (keepGrid) belongs to the volumetric cache - only temp files are deleted.
			if (!item.value("keepGrid", false))
				FileSystem::Remove(gridPath);
			if (!gridResult)
				return gridResult.Error();
			data.values = std::move(gridResult).Value();
			return data;
		}

		[[nodiscard]] Result<std::string> RunOrbitalScript(
			const ScriptRunner &runner, const char *scriptName, std::vector<std::string> arguments)
		{
			ScriptRunOptions options;
			const PythonExampleScript script = ResolvePythonExampleScript(scriptName);
			options.scriptPath = script.scriptPath;
			options.arguments = std::move(arguments);
			options.workingDirectory = script.workingDirectory;

			Result<ScriptRunResult> runResult = runner.RunFile(options);
			if (!runResult)
			{
				const StructuredError &error = runResult.Error();
				if (error.technicalDetails.find("puntukas_not_installed") != std::string::npos)
					return MakePuntukasUnavailableError(error.technicalDetails);
				return error;
			}

			std::string jsonLine = ExtractJsonLineFromOutput(runResult->standardOutput);
			if (jsonLine.empty())
			{
				return MakePythonExecutionError(
					"Orbital grid loader returned no output.",
					"Expected JSON metadata in stdout but received an empty payload.",
					std::string("Verify scripts/python/examples/") + scriptName + " output contract.",
					"python.vasp_orbital_grid.empty_output");
			}
			return jsonLine;
		}

		[[nodiscard]] StructuredError MakeInvalidJsonError(const std::exception &exception, const std::string &jsonLine)
		{
			return MakePythonExecutionError(
				"Orbital grid loader output parsing failed.",
				std::string("JSON parse/schema error: ") + exception.what() + "\nPayload: " + jsonLine,
				"Ensure the bridge script prints exactly one JSON line with grid metadata.",
				"python.vasp_orbital_grid.invalid_json");
		}
	} // namespace

	Result<VaspOrbitalGridData> VaspOrbitalGridBridge::LoadOrbitalGrid(
		const Path &calculationDirectory,
		int spinChannel,
		int kpointIndex,
		int bandIndex) const
	{
		if (calculationDirectory.Empty())
		{
			return MakePythonExecutionError(
				"Orbital grid load request is incomplete.",
				"Expected calculationDirectory to be set.",
				"Provide a valid calculation directory (containing WAVECAR) before invoking the bridge.",
				"python.vasp_orbital_grid.request_incomplete");
		}

		const auto startTime = Time::NowSteady();
		DS_LOG_DEBUG("VaspOrbitalGridBridge: loading orbital grid from {} (spin={}, kpoint={}, band={})",
			calculationDirectory.String(), spinChannel, kpointIndex, bandIndex);
		Result<std::string> jsonLine = RunOrbitalScript(m_ScriptRunner, "vasp_orbital_grid_load.py",
			{calculationDirectory.String(), std::to_string(spinChannel), std::to_string(kpointIndex),
				std::to_string(bandIndex)});
		if (!jsonLine)
			return jsonLine.Error();

		try
		{
			Result<VaspOrbitalGridData> data = ParseOrbitalGridItem(nlohmann::json::parse(*jsonLine));
			if (data)
			{
				const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
					Time::NowSteady() - startTime).count();
				DS_LOG_DEBUG("VaspOrbitalGridBridge: parsed {}x{}x{} orbital grid in {} ms",
					data->dimensions.x, data->dimensions.y, data->dimensions.z, elapsedMs);
			}
			return data;
		}
		catch (const std::exception &exception)
		{
			return MakeInvalidJsonError(exception, *jsonLine);
		}
	}

	Result<std::vector<VaspOrbitalGridBatchItem>> VaspOrbitalGridBridge::LoadOrbitalGrids(
		const Path &calculationDirectory, int kpointIndex,
		const std::vector<std::pair<int, int>> &spinBandPairs) const
	{
		if (calculationDirectory.Empty() || spinBandPairs.empty())
		{
			return MakePythonExecutionError(
				"Orbital grid batch request is incomplete.",
				"Expected calculationDirectory and at least one (spin, band) pair.",
				"Provide a calculation directory (containing WAVECAR) and the bands to load.",
				"python.vasp_orbital_grid.request_incomplete");
		}

		std::vector<std::string> arguments = {calculationDirectory.String(), std::to_string(kpointIndex)};
		for (const auto &[spin, band] : spinBandPairs)
			arguments.push_back(std::to_string(spin) + ":" + std::to_string(band));

		const auto startTime = Time::NowSteady();
		Result<std::string> jsonLine =
			RunOrbitalScript(m_ScriptRunner, "vasp_orbital_grid_batch.py", std::move(arguments));
		if (!jsonLine)
			return jsonLine.Error();

		try
		{
			const nlohmann::json payload = nlohmann::json::parse(*jsonLine);
			std::vector<VaspOrbitalGridBatchItem> items;
			for (const nlohmann::json &entry : payload.at("grids"))
			{
				VaspOrbitalGridBatchItem item;
				item.spinChannel = entry.at("spin").get<int>();
				item.bandIndex = entry.at("band").get<int>();
				Result<VaspOrbitalGridData> data = ParseOrbitalGridItem(entry);
				if (data)
					item.data = std::move(data).Value();
				else
					item.error = data.Error().userMessage;
				items.push_back(std::move(item));
			}
			for (const nlohmann::json &entry : payload.at("errors"))
			{
				VaspOrbitalGridBatchItem item;
				item.spinChannel = entry.at("spin").get<int>();
				item.bandIndex = entry.at("band").get<int>();
				item.error = entry.at("message").get<std::string>();
				items.push_back(std::move(item));
			}
			DS_LOG_DEBUG("VaspOrbitalGridBridge: batch of {} orbital grids in {} ms", items.size(),
				std::chrono::duration_cast<std::chrono::milliseconds>(Time::NowSteady() - startTime).count());
			return items;
		}
		catch (const std::exception &exception)
		{
			return MakeInvalidJsonError(exception, *jsonLine);
		}
	}
} // namespace DefectStudio
