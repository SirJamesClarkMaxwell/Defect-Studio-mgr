#pragma once

#include <functional>
#include <vector>

#include "Core/Utils/Path.hpp"
#include "Domain/Defects/ShakeNBreakResults.hpp"

namespace DefectStudio::ShakeNBreakScan
{
	// `root` is either one charge-state folder (contains Unperturbed / Bond_Distortion_*% ...) or a folder of
	// them (<defect>_<q>/). Every run's OUTCAR head and tail through VaspRunRecordIO. Read only; network
	// mounts are slow, so call it from a job.
	[[nodiscard]] std::vector<ShakeNBreak::ChargeState> Scan(
		const Path &root, const std::function<bool()> &cancelled = {});
} // namespace DefectStudio::ShakeNBreakScan
