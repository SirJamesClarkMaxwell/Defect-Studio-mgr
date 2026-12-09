#include "Core/dspch.hpp"
#include "Domain/Series/SeriesAnalysis.hpp"

#include <algorithm>
#include <cmath>

namespace DefectStudio::SeriesAnalysis
{
	std::vector<const SeriesPoint *> Plotted(const SeriesResults &results)
	{
		std::vector<const SeriesPoint *> points;
		for (const SeriesPoint &point : results.points)
			if (point.x && point.y && std::isfinite(*point.x) && std::isfinite(*point.y))
				points.push_back(&point);
		std::ranges::stable_sort(points, {}, [](const SeriesPoint *point) { return *point->x; });
		return points;
	}

	std::optional<double> ConvergedFrom(const SeriesResults &results, const double tolerance)
	{
		const std::vector<const SeriesPoint *> points = Plotted(results);
		std::optional<double> from;
		for (const SeriesPoint *point : points)
		{
			if (std::abs(*point->y) > tolerance)
				from.reset();
			else if (!from)
				from = *point->x;
		}
		return from;
	}

	std::optional<double> XForTarget(const SeriesResults &results, const double target)
	{
		const std::vector<const SeriesPoint *> points = Plotted(results);
		for (std::size_t i = 1; i < points.size(); ++i)
		{
			const double x0 = *points[i - 1]->x, y0 = *points[i - 1]->y;
			const double x1 = *points[i]->x, y1 = *points[i]->y;
			if ((y0 - target) * (y1 - target) > 0.0 || y0 == y1)
				continue;
			return x0 + (target - y0) * (x1 - x0) / (y1 - y0);
		}
		return std::nullopt;
	}
} // namespace DefectStudio::SeriesAnalysis
