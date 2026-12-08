#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "Core/Utils/Path.hpp"
#include "ScientificRuntime/Python/ScriptRunner.hpp"

namespace DefectStudio
{
	struct VaspOrbitalGridData
	{
		glm::ivec3 dimensions = glm::ivec3(0);
		glm::mat3 cell = glm::mat3(1.0f); // direct real-space cell (Angstrom), cell[i] = lattice vector i
		// Real part of the real-space Kohn-Sham wavefunction, C-order (x slowest, z fastest).
		// Signed, not a probability density - keeps +/- lobe sign for isosurface coloring.
		std::vector<float> values;
		float energy = 0.0f; // eV
		float occupation = 0.0f;
	};

	struct VaspOrbitalGridBatchItem
	{
		int spinChannel = 0;
		int bandIndex = 0;
		std::optional<VaspOrbitalGridData> data;
		std::string error;
	};

	// Extracts one orbital's real-space wavefunction grid from WAVECAR via puntukas
	// (Wavecar.wavefunction -> PlaneWaveField.to_real_space). The grid is too large for the usual
	// JSON-line contract - the Python script writes it to a raw float32 file and reports its
	// path/shape in the JSON line; this bridge reads that file. Grids served from the on-disk
	// volumetric cache ("keepGrid": true) stay; one-off temp files are deleted after reading.
	class VaspOrbitalGridBridge final
	{
	public:
		[[nodiscard]] Result<VaspOrbitalGridData> LoadOrbitalGrid(
			const Path &calculationDirectory,
			int spinChannel,
			int kpointIndex,
			int bandIndex) const;

		// Many (spin, band) grids in one Python process (WAVECAR opened once). A whole-run failure is
		// an error Result; a failing pair is an item with `error` set and no `data`.
		[[nodiscard]] Result<std::vector<VaspOrbitalGridBatchItem>> LoadOrbitalGrids(
			const Path &calculationDirectory, int kpointIndex,
			const std::vector<std::pair<int, int>> &spinBandPairs) const;

	private:
		ScriptRunner m_ScriptRunner;
	};
} // namespace DefectStudio
