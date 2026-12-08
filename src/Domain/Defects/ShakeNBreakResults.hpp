#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace DefectStudio::ShakeNBreak
{
	enum class RunKind
	{
		Unperturbed,
		Rattled,
		Dimer, // SnB's vacancy dimer distortion, folder "Dimer"
		Distortion,
	};

	struct RunName
	{
		RunKind kind = RunKind::Distortion;
		double distortionPercent = 0.0; // Bond_Distortion_-30.0% -> -30.0; 0 for Unperturbed / Rattled
		std::string suffix;             // e.g. "_from_-1" or "_Dimer"; empty for the plain names
	};

	// "Unperturbed", "Rattled", "Dimer", "Bond_Distortion_-30.0%[suffix]"; anything else -> nullopt.
	[[nodiscard]] std::optional<RunName> ParseRunName(std::string_view folderName);
	// "<defect>_<charge>" with charge like 0, +1, -2 -> {defect, charge}.
	[[nodiscard]] std::optional<std::pair<std::string, int>> ParseChargeStateFolder(std::string_view folderName);
	[[nodiscard]] std::string RunLabel(const RunName &name);

	struct Run
	{
		RunName name;
		std::string folder;            // full path, UTF-8
		std::optional<double> energy;  // eV, final TOTEN
		bool converged = false;
		std::string status;            // why not usable (empty = fine)
		std::optional<int> ispin;
	};

	struct ChargeState
	{
		std::string defect;
		int charge = 0;
		std::string folder;
		std::vector<Run> runs; // sorted by SortRuns
	};

	// Unperturbed, Rattled, then distortions ascending.
	void SortRuns(std::vector<Run> &runs);

	struct Analysis
	{
		std::vector<std::optional<double>> deltaMeV; // per run vs Unperturbed; nullopt without energy
		int lowest = -1;                              // run index of the lowest converged energy
		bool lowersEnergy = false;                    // lowest is more than threshold below Unperturbed
		bool mixedIspin = false;
	};

	// Only converged runs with an energy take part; energies are compared within this charge state only.
	[[nodiscard]] Analysis Analyze(const ChargeState &state, double thresholdMeV);
} // namespace DefectStudio::ShakeNBreak
