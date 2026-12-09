#pragma once

#include <string>

#include "Core/Utils/Path.hpp"
#include "Domain/Series/SeriesResults.hpp"

namespace DefectStudio::SeriesResultsIO
{
	// series_results.json written by scripts/library/series_collect.py. Unknown keys are ignored; a missing or
	// null number stays empty. On failure `error` names the file and `out` is left unchanged.
	[[nodiscard]] bool Load(const Path &file, SeriesResults &out, std::string &error);
	[[nodiscard]] bool Parse(const std::string &text, SeriesResults &out, std::string &error);
} // namespace DefectStudio::SeriesResultsIO
