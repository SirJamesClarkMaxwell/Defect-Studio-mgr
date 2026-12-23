#include "Core/dspch.hpp"

#include "Presentation/Panels/DefectEnergeticsPlots.hpp"

#include <algorithm>
#include <format>
#include <limits>

namespace DefectStudio
{
	namespace
	{
		double Margin(const double gap) { return std::max(0.25, 0.08 * gap); }

		std::string ChargeText(const int charge) { return charge == 0 ? "0" : std::format("{:+d}", charge); }

		PlotSeriesStyle Style(const EnergeticsPlotOptions &options, const std::size_t index, const float weight, const float alpha = 1.0f)
		{
			PlotSeriesStyle style;
			style.lineWeight = weight;
			if (!options.colours.empty())
			{
				style.color = options.colours[index % options.colours.size()];
				style.lineStyle = static_cast<int>(index / options.colours.size() % 3); // colours used up: dashed, dotted
				style.color->a = alpha;
			}
			return style;
		}

		PlotSeriesData Series(std::string id, std::string label, PlotSeriesStyle style, const bool legend = true)
		{
			PlotSeriesData series;
			series.id = std::move(id);
			series.label = std::move(label);
			series.style = std::move(style);
			series.legend = legend;
			return series;
		}

		// The Fermi level axis with the band edges as thin lines.
		PlotData OverFermiLevel(std::string id, std::string yLabel, const double gap)
		{
			PlotData plot;
			plot.id = std::move(id);
			plot.x = {"E_F", "eV", -Margin(gap), gap + Margin(gap)};
			plot.y = {std::move(yLabel), "eV"};
			PlotSeriesStyle grey;
			grey.color = glm::vec4(0.5f, 0.5f, 0.5f, 1.0f);
			grey.lineWeight = 1.0f;
			for (const auto &[name, position] : {std::pair{"VBM", 0.0}, std::pair{"CBM", gap}})
			{
				auto edge = Series(name, name, grey, false);
				edge.kind = PlotSeriesKind::VerticalLine;
				edge.x = {position};
				plot.series.push_back(std::move(edge));
			}
			return plot;
		}

		void FitY(PlotData &plot)
		{
			double low = std::numeric_limits<double>::max(), high = std::numeric_limits<double>::lowest();
			for (const auto &series : plot.series)
				if (series.kind != PlotSeriesKind::VerticalLine)
					for (const double y : series.y)
						low = std::min(low, y), high = std::max(high, y);
			if (low > high)
				return;
			const double pad = std::max(0.2, 0.08 * (high - low));
			plot.y.minimum = low - pad;
			plot.y.maximum = high + pad;
			for (const auto &series : plot.series) // band edges named above the frame
				if (series.kind == PlotSeriesKind::VerticalLine)
					plot.annotations.push_back({series.x.front(), plot.y.maximum, series.label});
		}
	} // namespace

	PlotData FormationPlotData(const std::map<std::string, EnergeticsDefectLines> &lines, const double gap,
		const EnergeticsPlotOptions &options)
	{
		PlotData plot = OverFermiLevel("E_f", "E_f", gap);
		std::size_t index = 0;
		for (const auto &[defect, defectLines] : lines)
		{
			const std::size_t colour = index++;
			if (options.hidden.contains(defect))
				continue;
			for (std::size_t k = 0; k < defectLines.intercepts.size(); ++k)
			{
				if (!options.continued.contains({defect, defectLines.charges[k]}))
					continue;
				auto line = Series(std::format("{}/{}", defect, defectLines.charges[k]), std::format("{} q={:+d}", defect, defectLines.charges[k]),
					Style(options, colour, 1.0f, 0.35f), false);
				line.x = {0.0, gap};
				line.y = {defectLines.intercepts[k], defectLines.intercepts[k] + defectLines.charges[k] * gap};
				plot.series.push_back(std::move(line));
			}
			auto envelope = Series(defect, defect, Style(options, colour, 1.8f));
			for (const auto &segment : defectLines.envelope)
				for (const double x : {segment.from, segment.to})
				{
					envelope.x.push_back(x);
					envelope.y.push_back(defectLines.intercepts[segment.line] + defectLines.charges[segment.line] * x);
				}
			plot.series.push_back(std::move(envelope));
		}
		FitY(plot);
		return plot;
	}

	PlotData TransitionsPlotData(const std::map<std::string, EnergeticsDefectLines> &lines, const double gap,
		const EnergeticsPlotOptions &options)
	{
		PlotData plot;
		plot.id = "CTL";
		plot.y = {"\\varepsilon", "eV", -Margin(gap), gap + Margin(gap)};
		std::size_t index = 0;
		for (const auto &[defect, defectLines] : lines)
		{
			const std::size_t colour = index++;
			if (options.hidden.contains(defect) || defectLines.transitions.empty())
				continue;
			const double column = static_cast<double>(plot.x.ticks.size());
			plot.x.ticks.emplace_back(column, defect);
			auto levels = Series(defect, defect, Style(options, colour, 2.2f), false);
			levels.style.lineStyle = 0; // the column names it
			levels.kind = PlotSeriesKind::Segments;
			for (std::size_t i = 0; i < defectLines.transitions.size(); ++i)
			{
				const auto &level = defectLines.transitions[i];
				const bool crowded = i + 1 < defectLines.transitions.size() && defectLines.transitions[i + 1].level - level.level < 0.07 * (gap + 2.0 * Margin(gap));
				if (!levels.x.empty()) // a gap between two levels
					levels.x.push_back(std::numeric_limits<double>::quiet_NaN()), levels.y.push_back(std::numeric_limits<double>::quiet_NaN());
				levels.x.insert(levels.x.end(), {column - 0.3, column + 0.3});
				levels.y.insert(levels.y.end(), {level.level, level.level});
				plot.annotations.push_back({column, level.level, std::format("({}/{}) {:.2f}", ChargeText(level.chargeFrom), ChargeText(level.chargeTo), level.level), crowded});
			}
			plot.series.push_back(std::move(levels));
		}
		plot.x.minimum = -0.6;
		plot.x.maximum = static_cast<double>(plot.x.ticks.size()) - 0.4;
		if (plot.series.empty())
			return plot;
		PlotSeriesStyle grey;
		grey.color = glm::vec4(0.5f, 0.5f, 0.5f, 1.0f);
		grey.lineWeight = 1.0f;
		for (const auto &[name, position] : {std::pair{"VBM", 0.0}, std::pair{"CBM", gap}})
		{
			auto edge = Series(name, name, grey, false);
			edge.x = {plot.x.minimum, plot.x.maximum};
			edge.y = {position, position};
			plot.series.push_back(std::move(edge));
			plot.annotations.push_back({plot.x.minimum + 0.25, position, name, position == 0.0});
		}
		return plot;
	}

	PlotData BindingPlotData(const std::map<std::string, EnergeticsDefectLines> &lines,
		const std::vector<EnergeticsBinding> &bindings, const double gap, const EnergeticsPlotOptions &options)
	{
		PlotData plot = OverFermiLevel("E_b", "E_b", gap);
		PlotSeriesStyle grey;
		grey.color = glm::vec4(0.6f, 0.6f, 0.6f, 1.0f);
		grey.lineWeight = 1.0f;
		auto zero = Series("zero", "E_b = 0", grey, false); // above it the product is bound
		zero.x = {plot.x.minimum, plot.x.maximum};
		zero.y = {0.0, 0.0};
		plot.series.push_back(std::move(zero));
		for (std::size_t b = 0; b < bindings.size(); ++b)
		{
			if (options.hidden.contains(bindings[b].name))
				continue;
			auto series = Series(bindings[b].name, bindings[b].name, Style(options, b, 1.8f));
			for (const auto &point : BindingCurve(lines, bindings[b], gap))
			{
				series.x.push_back(point[0]);
				series.y.push_back(point[1]);
			}
			if (!series.x.empty())
				plot.series.push_back(std::move(series));
		}
		FitY(plot);
		return plot;
	}
} // namespace DefectStudio
