#pragma once

#include <map>
#include <set>
#include <span>
#include <string>
#include <utility>

#include <glm/glm.hpp>

#include "Presentation/Figures/PlotData.hpp"
#include "Presentation/Panels/DefectEnergeticsModel.hpp"

namespace DefectStudio
{
	// Task 138: the energetics plots as PlotData, the one description used by the window, the data
	// export and the matplotlib figure. Pure. A colour belongs to a defect's (reaction's) place among
	// all of them, so hiding one never recolours the others. y limits hold everything drawn.
	struct EnergeticsPlotOptions
	{
		std::set<std::string> hidden;                    // defects or reactions left out
		std::set<std::pair<std::string, int>> continued; // charge lines shown over the whole gap
		std::span<const glm::vec4> colours;
	};
	[[nodiscard]] PlotData FormationPlotData(const std::map<std::string, EnergeticsDefectLines> &lines,
		double gap, const EnergeticsPlotOptions &options);
	// One column per defect that has a level in the gap.
	[[nodiscard]] PlotData TransitionsPlotData(const std::map<std::string, EnergeticsDefectLines> &lines,
		double gap, const EnergeticsPlotOptions &options);
	[[nodiscard]] PlotData BindingPlotData(const std::map<std::string, EnergeticsDefectLines> &lines,
		const std::vector<EnergeticsBinding> &bindings, double gap, const EnergeticsPlotOptions &options);
} // namespace DefectStudio
