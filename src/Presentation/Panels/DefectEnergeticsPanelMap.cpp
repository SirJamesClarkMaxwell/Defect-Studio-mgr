#include "Core/dspch.hpp"

#include "Presentation/Panels/DefectEnergeticsPanel.hpp"
#include "Presentation/Panels/PlotWidgets.hpp"

#include <algorithm>
#include <cmath>
#include <array>
#include <format>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>
#include <implot.h>

namespace DefectStudio
{
	namespace
	{
		// The user's set the draggable point writes; created from the shown set on the first drag.
		constexpr const char *kMapSetName = "punkt z mapy";

		double Value(const SpeciesEnergies &values, const std::string &species)
		{
			const auto found = values.find(species);
			return found == values.end() ? 0.0 : found->second;
		}
	} // namespace

	// task/133: the stability map of a two-element host in the (Delta mu_x, Delta mu_y) plane - the
	// host line, its allowed part, the competing phases' bounds and every mu set as a point. Dragging
	// the point moves it along the allowed part and writes the "punkt z mapy" set, which becomes the
	// session's set, so every window that follows it (formation, binding, table) updates while dragging.
	// ponytail: two-element hosts only; a ternary host needs a 2-D region and a slice choice.
	void DefectEnergeticsPanel::drawStabilityMap()
	{
		ZoneScopedN("Panel.DefectEnergeticsPanel.drawStabilityMap");
		const auto &model = m_Session->m_Model;
		const ChemicalPotentialSystem &system = model.chemicalPotentials;
		if (model.muSets.empty() || system.host.formula.size() != 2)
		{
			ImGui::TextDisabled(model.muSets.empty() ? "Potrzebne: referencje μ i faza gospodarza."
				: "Mapa jest na razie tylko dla gospodarza z dwóch pierwiastków.");
			return;
		}
		drawMuCombo();
		const std::string x = system.host.formula.begin()->first, y = std::next(system.host.formula.begin())->first;
		const auto &shownSet = model.muSets[static_cast<std::size_t>(muSetIndex())];
		const auto segment = AllowedHostSegment(system, shownSet.deltaMu, x, y);
		if (!segment)
		{
			ImGui::TextDisabled("Brak dozwolonego odcinka dla tych faz konkurencyjnych (albo brak referencji).");
			return;
		}
		const double fromX = Value(segment->from, x), fromY = Value(segment->from, y);
		const double toX = Value(segment->to, x), toY = Value(segment->to, y);
		const auto hostEnthalpy = FormationEnthalpy(system.host, system.references);
		ImGui::Text("ΔH_f(%s) = %.3f eV/f.u.   dozwolone: Δμ_%s od %.3f do %.3f eV", system.host.name.c_str(),
			hostEnthalpy.value_or(0.0), x.c_str(), fromX, toX);

		// Square view from the most negative Delta mu on the host line to a little above zero.
		const int cx = system.host.formula.begin()->second, cy = std::next(system.host.formula.begin())->second;
		const double low = std::min({fromX, fromY, toX, toY, hostEnthalpy.value_or(-1.0) / std::max(cx, cy)});
		const double pad = 0.12 * std::abs(low) + 0.05;
		const double lo = low - pad, hi = pad;
		if (!ImPlot::BeginPlot("##StabilityMap", ImVec2(-1.0f, std::max(1.0f, ImGui::GetContentRegionAvail().y)), ImPlotFlags_Equal))
			return;
		ImPlot::SetupAxes(" ", " ");
		ImPlot::SetupAxesLimits(lo, hi, lo, hi, ImPlotCond_Once);
		ImPlot::SetupLegend(ImPlotLocation_NorthEast, ImPlotLegendFlags_Outside);

		const auto line = [](const char *name, const double x0, const double y0, const double x1, const double y1,
			const ImVec4 &colour, const float weight, const bool legend) {
			ImPlotSpec spec;
			spec.LineColor = colour;
			spec.LineWeight = weight;
			spec.Flags = ImPlotItemFlags_NoFit | (legend ? 0 : ImPlotItemFlags_NoLegend);
			const double xs[2]{x0, x1}, ys[2]{y0, y1};
			ImPlot::PlotLine(name, xs, ys, 2, spec);
		};
		const ImVec4 grey(0.6f, 0.6f, 0.6f, 0.7f);
		line("##x0", 0.0, lo, 0.0, hi, grey, 1.0f, false);
		line("##y0", lo, 0.0, hi, 0.0, grey, 1.0f, false);
		// The whole host line, then its allowed part.
		const double rest = cx * fromX + cy * fromY;
		line("##hostLine", lo, (rest - cx * lo) / cy, hi, (rest - cx * hi) / cy, grey, 1.0f, false);
		line(system.host.name.c_str(), fromX, fromY, toX, toY, ImVec4(0.25f, 0.55f, 0.95f, 1.0f), 4.0f, true);
		// Competing phases: their bound in this plane, the other species at the shown set's values.
		for (std::size_t p = 0; p < system.competing.size(); ++p)
		{
			const ChemicalPhase &phase = system.competing[p];
			const auto enthalpy = FormationEnthalpy(phase, system.references);
			const auto coefficient = [&](const std::string &species) {
				const auto found = phase.formula.find(species);
				return found == phase.formula.end() ? 0.0 : static_cast<double>(found->second);
			};
			const double ax = coefficient(x), ay = coefficient(y);
			if (!enthalpy || (ax == 0.0 && ay == 0.0) || phase.formula == system.host.formula)
				continue; // the host itself is the host line
			double bound = *enthalpy;
			for (const auto &[species, count] : phase.formula)
				if (species != x && species != y)
					bound -= count * Value(shownSet.deltaMu, species);
			const ImVec4 colour = ImPlot::GetColormapColor(static_cast<int>(p) + 1);
			if (ay != 0.0)
				line(phase.name.c_str(), lo, (bound - ax * lo) / ay, hi, (bound - ax * hi) / ay, colour, 1.5f, true);
			else
				line(phase.name.c_str(), bound / ax, lo, bound / ax, hi, colour, 1.5f, true);
		}
		// Every mu set as a point; sets at the same place share one label ("N-poor = B, C, hBN").
		ImPlotSpec textSpec;
		textSpec.Flags = ImPlotItemFlags_NoFit;
		std::vector<std::pair<std::array<double, 2>, std::string>> labels;
		for (const auto &set : model.muSets)
		{
			const double px = Value(set.deltaMu, x), py = Value(set.deltaMu, y);
			ImPlotSpec marker;
			marker.Marker = ImPlotMarker_Circle;
			marker.MarkerSize = 5.0f;
			marker.MarkerFillColor = set.violated.empty() ? ImVec4(0.9f, 0.9f, 0.9f, 1.0f) : ImVec4(0.95f, 0.45f, 0.3f, 1.0f);
			marker.Flags = ImPlotItemFlags_NoLegend | ImPlotItemFlags_NoFit;
			ImPlot::PlotScatter(("##set" + set.name).c_str(), &px, &py, 1, marker);
			const auto same = std::find_if(labels.begin(), labels.end(), [&](const auto &label) {
				return std::abs(label.first[0] - px) < 1e-6 && std::abs(label.first[1] - py) < 1e-6;
			});
			const std::string name = set.vertex ? "bogate: " + set.name : set.name;
			if (same == labels.end())
				labels.push_back({{px, py}, name});
			else
				same->second += " = " + name;
		}
		for (const auto &[point, name] : labels)
			ImPlot::PlotText(name.c_str(), point[0], point[1], ImVec2(0.0f, -12.0f), textSpec);

		// The draggable point: starts at the shown set, always lands on the allowed part.
		double px = Value(shownSet.deltaMu, x), py = Value(shownSet.deltaMu, y);
		bool held = false;
		const bool moved = ImPlot::DragPoint(0, &px, &py, ImVec4(1.0f, 0.85f, 0.2f, 1.0f), 7.0f, ImPlotDragToolFlags_None, nullptr, nullptr, &held);
		ImRect plotRect;
		const ImRect frame = CurrentPlotFrame(&plotRect);
		ImPlot::EndPlot();
		DrawTexAxisLabels(frame, plotRect, ("\\Delta\\mu_{" + x + "} [eV]").c_str(), ("\\Delta\\mu_{" + y + "} [eV]").c_str());

		if (moved)
		{
			const double dx = toX - fromX, dy = toY - fromY, length = dx * dx + dy * dy;
			const double t = length > 0.0 ? std::clamp(((px - fromX) * dx + (py - fromY) * dy) / length, 0.0, 1.0) : 0.0;
			SpeciesEnergies deltaMu = shownSet.deltaMu;
			for (const auto &species : system.species)
				deltaMu[species] = Value(segment->from, species) + t * (Value(segment->to, species) - Value(segment->from, species));
			auto &sets = m_Session->m_File->muSets;
			auto target = std::find_if(sets.begin(), sets.end(), [](const auto &set) { return set.name == kMapSetName; });
			if (target == sets.end())
			{
				sets.push_back({kMapSetName, {}});
				target = sets.end() - 1;
			}
			target->deltaMu = std::move(deltaMu);
			m_Session->m_File->activeMuSet = kMapSetName;
			if (!m_OwnMuSet.empty())
				m_OwnMuSet = kMapSetName;
			m_Session->InvalidateInputs(); // rebuilt this frame, saved when the point is let go
		}
		if (m_MapHeld && !held)
			m_Session->Changed();
		m_MapHeld = held;
	}
} // namespace DefectStudio
