#include "Core/dspch.hpp"

#include "IO/ShakeNBreakScan.hpp"

#include <algorithm>
#include <filesystem>

#include "IO/VaspRunRecordIO.hpp"

namespace DefectStudio::ShakeNBreakScan
{
	namespace
	{
		[[nodiscard]] std::vector<std::filesystem::path> Subdirectories(const std::filesystem::path &directory)
		{
			std::vector<std::filesystem::path> result;
			std::error_code ec;
			for (const auto &entry : std::filesystem::directory_iterator(directory, ec))
				if (entry.is_directory(ec))
					result.push_back(entry.path());
			std::sort(result.begin(), result.end());
			return result;
		}

		[[nodiscard]] ShakeNBreak::Run ReadRun(const std::filesystem::path &directory, ShakeNBreak::RunName name)
		{
			ShakeNBreak::Run run;
			run.name = std::move(name);
			run.folder = Path::FromResolved(directory).Utf8();
			const VaspRunRecord record = VaspRunRecordIO::Read(Path::FromResolved(directory));
			run.energy = record.totalEnergy;
			if (!record.error.empty())
				run.status = record.error;
			else if (!record.totalEnergy)
				run.status = "brak energii w OUTCAR";
			else if (record.relaxation && !record.ionicConverged)
				run.status = record.finished ? "relaksacja niezbieżna" : "nie zakończone";
			else if (!record.relaxation && !record.finished)
				run.status = "nie zakończone";
			run.converged = run.status.empty();
			run.ispin = record.method.ispin;
			return run;
		}

		// Runs of one charge-state folder; empty when it has none.
		[[nodiscard]] std::vector<ShakeNBreak::Run> ReadRuns(const std::filesystem::path &folder, const std::function<bool()> &cancelled)
		{
			std::vector<ShakeNBreak::Run> runs;
			for (const std::filesystem::path &directory : Subdirectories(folder))
			{
				if (cancelled && cancelled())
					break;
				if (std::optional<ShakeNBreak::RunName> name = ShakeNBreak::ParseRunName(directory.filename().string()))
					runs.push_back(ReadRun(directory, std::move(*name)));
			}
			ShakeNBreak::SortRuns(runs);
			return runs;
		}
	} // namespace

	std::vector<ShakeNBreak::ChargeState> Scan(const Path &root, const std::function<bool()> &cancelled)
	{
		std::vector<ShakeNBreak::ChargeState> states;
		auto add = [&](const std::filesystem::path &folder) {
			std::vector<ShakeNBreak::Run> runs = ReadRuns(folder, cancelled);
			if (runs.empty())
				return;
			ShakeNBreak::ChargeState &state = states.emplace_back();
			const std::string name = folder.filename().string();
			if (const auto parsed = ShakeNBreak::ParseChargeStateFolder(name))
			{
				state.defect = parsed->first;
				state.charge = parsed->second;
			}
			else
				state.defect = name;
			state.folder = Path::FromResolved(folder).Utf8();
			state.runs = std::move(runs);
		};
		add(root.Native());
		if (states.empty())
			for (const std::filesystem::path &folder : Subdirectories(root.Native()))
			{
				if (cancelled && cancelled())
					break;
				add(folder);
			}
		return states;
	}
} // namespace DefectStudio::ShakeNBreakScan
