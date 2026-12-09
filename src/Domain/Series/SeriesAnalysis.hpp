#pragma once

#include <optional>
#include <vector>

#include "Domain/Series/SeriesResults.hpp"

namespace DefectStudio::SeriesAnalysis
{
	// Points that have both x and y, sorted by x.
	[[nodiscard]] std::vector<const SeriesPoint *> Plotted(const SeriesResults &results);

	// KPOINTS: the smallest x from which every following point stays within |y| <= tolerance (converged grid).
	[[nodiscard]] std::optional<double> ConvergedFrom(const SeriesResults &results, double tolerance);

	// AEXX: x where the linear interpolation of y(x) first crosses `target`, nullopt when no segment brackets it.
	[[nodiscard]] std::optional<double> XForTarget(const SeriesResults &results, double target);
} // namespace DefectStudio::SeriesAnalysis
