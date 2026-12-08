#include "Core/dspch.hpp"

#include "Domain/Defects/ShakeNBreakResults.hpp"

#include <algorithm>
#include <charconv>
#include <format>

namespace DefectStudio::ShakeNBreak
{
	namespace
	{
		[[nodiscard]] std::optional<double> ParseDouble(std::string_view text)
		{
			double value = 0.0;
			const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
			if (error != std::errc{} || end != text.data() + text.size())
				return std::nullopt;
			return value;
		}
	} // namespace

	std::optional<RunName> ParseRunName(std::string_view folderName)
	{
		if (folderName == "Unperturbed")
			return RunName{RunKind::Unperturbed, 0.0, {}};
		if (folderName == "Rattled")
			return RunName{RunKind::Rattled, 0.0, {}};
		if (folderName == "Dimer")
			return RunName{RunKind::Dimer, 0.0, {}};
		constexpr std::string_view prefix = "Bond_Distortion_";
		if (!folderName.starts_with(prefix))
			return std::nullopt;
		folderName.remove_prefix(prefix.size());
		const std::size_t percent = folderName.find('%');
		if (percent == std::string_view::npos)
			return std::nullopt;
		const std::optional<double> value = ParseDouble(folderName.substr(0, percent));
		if (!value)
			return std::nullopt;
		return RunName{RunKind::Distortion, *value, std::string(folderName.substr(percent + 1))};
	}

	std::optional<std::pair<std::string, int>> ParseChargeStateFolder(std::string_view folderName)
	{
		const std::size_t underscore = folderName.rfind('_');
		if (underscore == std::string_view::npos || underscore == 0 || underscore + 1 >= folderName.size())
			return std::nullopt;
		std::string_view chargeText = folderName.substr(underscore + 1);
		if (chargeText.front() == '+')
			chargeText.remove_prefix(1);
		int charge = 0;
		const auto [end, error] = std::from_chars(chargeText.data(), chargeText.data() + chargeText.size(), charge);
		if (error != std::errc{} || end != chargeText.data() + chargeText.size() || chargeText.empty())
			return std::nullopt;
		return std::pair{std::string(folderName.substr(0, underscore)), charge};
	}

	std::string RunLabel(const RunName &name)
	{
		switch (name.kind)
		{
		case RunKind::Unperturbed:
			return "Unperturbed";
		case RunKind::Rattled:
			return "Rattled";
		case RunKind::Dimer:
			return "Dimer";
		case RunKind::Distortion:
			break;
		}
		return std::format("{:+.1f}%{}", name.distortionPercent, name.suffix);
	}

	void SortRuns(std::vector<Run> &runs)
	{
		std::stable_sort(runs.begin(), runs.end(), [](const Run &a, const Run &b) {
			if (a.name.kind != b.name.kind)
				return static_cast<int>(a.name.kind) < static_cast<int>(b.name.kind);
			if (a.name.distortionPercent != b.name.distortionPercent)
				return a.name.distortionPercent < b.name.distortionPercent;
			return a.name.suffix < b.name.suffix;
		});
	}

	Analysis Analyze(const ChargeState &state, double thresholdMeV)
	{
		Analysis analysis;
		analysis.deltaMeV.resize(state.runs.size());
		std::optional<double> reference;
		for (const Run &run : state.runs)
			if (run.name.kind == RunKind::Unperturbed && run.converged && run.energy)
				reference = run.energy;

		std::optional<int> firstIspin;
		std::optional<double> lowestEnergy;
		for (std::size_t i = 0; i < state.runs.size(); ++i)
		{
			const Run &run = state.runs[i];
			if (run.ispin)
			{
				if (firstIspin && *firstIspin != *run.ispin)
					analysis.mixedIspin = true;
				firstIspin = firstIspin.value_or(*run.ispin);
			}
			if (!run.converged || !run.energy)
				continue;
			if (reference)
				analysis.deltaMeV[i] = (*run.energy - *reference) * 1000.0;
			if (!lowestEnergy || *run.energy < *lowestEnergy)
			{
				lowestEnergy = run.energy;
				analysis.lowest = static_cast<int>(i);
			}
		}
		analysis.lowersEnergy = reference && lowestEnergy && (*lowestEnergy - *reference) * 1000.0 < -thresholdMeV;
		return analysis;
	}
} // namespace DefectStudio::ShakeNBreak
