#include "Core/dspch.hpp"

#include "Presentation/Panels/DefectEnergeticsPanel.hpp"
#include "Presentation/Panels/PlotWidgets.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <imgui.h>
#include <implot.h>

namespace DefectStudio
{
	namespace
	{
		constexpr double kFar = 100.0; // eV; "no bound" for the allowed region

		double Value(const SpeciesEnergies &values, const std::string &species)
		{
			const auto found = values.find(species);
			return found == values.end() ? 0.0 : found->second;
		}

		// The computed corners come first in the model's list, then the user's sets in file order.
		std::size_t VertexCount(const EnergeticsModel &model)
		{
			return static_cast<std::size_t>(std::count_if(model.muSets.begin(), model.muSets.end(), [](const auto &set) { return set.vertex; }));
		}

		// What happens where `phase` wins, in ParseTexLite's TeX: a gas forms, anything else precipitates.
		std::string RegionText(const std::string &phase, const bool element)
		{
			static constexpr std::array<std::string_view, 5> kGases{"N", "O", "H", "F", "Cl"};
			if (!element)
				return "wytrąca się " + phase;
			const bool gas = std::find(kGases.begin(), kGases.end(), phase) != kGases.end();
			return (gas ? "powstaje " + phase + "_2" : "wytrąca się " + phase) + "  (\\Delta\\mu_{" + phase + "} > 0)";
		}

		// The filled region and its label, horizontal or vertical, whichever fits; no label when neither does.
		void DrawRegion(const std::vector<std::array<double, 2>> &polygon, const ImVec4 &colour, const std::string &label)
		{
			std::vector<ImVec2> points;
			ImVec2 low(FLT_MAX, FLT_MAX), high(-FLT_MAX, -FLT_MAX), centre(0.0f, 0.0f);
			for (const auto &point : polygon)
			{
				points.push_back(ImPlot::PlotToPixels(point[0], point[1]));
				low = ImVec2(std::min(low.x, points.back().x), std::min(low.y, points.back().y));
				high = ImVec2(std::max(high.x, points.back().x), std::max(high.y, points.back().y));
				centre.x += points.back().x / static_cast<float>(polygon.size());
				centre.y += points.back().y / static_cast<float>(polygon.size());
			}
			ImDrawList *draw = ImPlot::GetPlotDrawList();
			ImPlot::PushPlotClipRect();
			draw->AddConvexPolyFilled(points.data(), static_cast<int>(points.size()),
				ImGui::GetColorU32(ImVec4(colour.x, colour.y, colour.z, 0.30f)));
			const ImVec2 text = TexTextSize(ParseTexLite(label), ImGui::GetFontSize());
			const ImU32 ink = ImGui::GetColorU32(ImGuiCol_Text);
			if (text.x < high.x - low.x && text.y < high.y - low.y)
				DrawTexText(draw, ImVec2(centre.x - 0.5f * text.x, centre.y - 0.5f * text.y), ink, label, false);
			else if (text.x < high.y - low.y && text.y < high.x - low.x)
				DrawTexText(draw, ImVec2(centre.x - 0.5f * text.y, centre.y + 0.5f * text.x), ink, label, true);
			ImPlot::PopPlotClipRect();
		}
	} // namespace

	// task/135: the stability map in the plane of two chosen elements - which phase precipitates
	// where, where the host is stable (a line for two host elements, a polygon otherwise) and every
	// mu set as a point. A click shows a point in the windows that follow the session; movable points
	// can be dragged and always stay where the host is stable.
	void DefectEnergeticsPanel::drawStabilityMap()
	{
		ZoneScopedN("Panel.DefectEnergeticsPanel.drawStabilityMap");
		const auto &model = m_Session->m_Model;
		const ChemicalPotentialSystem &system = model.chemicalPotentials;
		if (model.muSets.empty() || system.species.size() < 2)
		{
			ImGui::TextDisabled("Potrzebne: referencje μ dla co najmniej dwóch pierwiastków i faza gospodarza.");
			return;
		}
		drawMuCombo();

		// The axes: the first two host elements unless chosen otherwise.
		const auto known = [&](const std::string &species) {
			return std::find(system.species.begin(), system.species.end(), species) != system.species.end();
		};
		if (!known(m_MapAxes[0]) || !known(m_MapAxes[1]) || m_MapAxes[0] == m_MapAxes[1])
		{
			std::vector<std::string> order;
			for (const auto &[species, count] : system.host.formula)
				order.push_back(species);
			for (const auto &species : system.species)
				if (std::find(order.begin(), order.end(), species) == order.end())
					order.push_back(species);
			m_MapAxes = {order[0], order[1]};
		}
		if (system.species.size() > 2)
		{
			for (std::size_t axis = 0; axis < 2; ++axis)
			{
				if (axis > 0)
					ImGui::SameLine();
				ImGui::AlignTextToFramePadding();
				ImGui::TextUnformatted(axis == 0 ? "Osie:  x" : "y");
				ImGui::SameLine();
				ImGui::SetNextItemWidth(4.0f * ImGui::GetFontSize());
				if (ImGui::BeginCombo(axis == 0 ? "##mapX" : "##mapY", m_MapAxes[axis].c_str()))
				{
					for (const auto &species : system.species)
						if (ImGui::Selectable(species.c_str(), species == m_MapAxes[axis]) && species != m_MapAxes[axis])
						{
							if (species == m_MapAxes[1 - axis])
								std::swap(m_MapAxes[0], m_MapAxes[1]);
							else
								m_MapAxes[axis] = species;
						}
					ImGui::EndCombo();
				}
			}
			ImGui::SameLine();
		}
		const std::string x = m_MapAxes[0], y = m_MapAxes[1];
		const auto &shownSet = model.muSets[static_cast<std::size_t>(muSetIndex())];
		if (ImGui::Button("Dodaj punkt"))
		{
			m_NewPoint = shownSet.deltaMu;
			m_OpenNewPoint = true;
		}
		ImGui::SetItemTooltip("Nowy punkt w miejscu pokazanego zestawu. Prawy przycisk na mapie: punkt w tym miejscu.");
		// The list above the map, or left of it when the window is wide.
		const ImVec2 room = ImGui::GetContentRegionAvail();
		const bool wide = room.x > 1.4f * room.y && room.x > 38.0f * ImGui::GetFontSize();
		ImGui::BeginChild("##points", ImVec2(wide ? 0.46f * room.x : 0.0f, wide ? 0.0f : ImGui::GetFrameHeightWithSpacing()
			* static_cast<float>(std::min<std::size_t>(model.muSets.size() + 1, 6)) + 4.0f));
		drawMapPoints(x, y);
		ImGui::EndChild();
		if (wide)
			ImGui::SameLine();
		ImGui::BeginChild("##map");
		drawMapPlot(x, y);
		ImGui::EndChild();
		drawNewPointPopup();
	}

	void DefectEnergeticsPanel::drawMapPlot(const std::string &x, const std::string &y)
	{
		const auto &model = m_Session->m_Model;
		const ChemicalPotentialSystem &system = model.chemicalPotentials;
		const auto &shownSet = model.muSets[static_cast<std::size_t>(muSetIndex())];
		const auto known = [&](const std::string &species) {
			return std::find(system.species.begin(), system.species.end(), species) != system.species.end();
		};
		const StabilityMap whole = BuildStabilityMap(system, shownSet.deltaMu, x, y, {-kFar, kFar, -kFar, kFar});
		if (!whole.error.empty())
		{
			ImGui::TextDisabled("%s", whole.error.c_str());
			return;
		}
		std::string hostName = system.host.name;
		for (const auto &phase : system.competing)
			if (phase.formula == system.host.formula)
				hostName = phase.name; // "hBN", the user's name, instead of "BN"
		std::string caption = std::format("ΔH_f({}) = {:.3f} eV", hostName, FormationEnthalpy(system.host, system.references).value_or(0.0));
		if (!whole.dependent.empty())
			caption += std::format("   Δμ_{} z warunku stabilności", whole.dependent);
		for (const auto &species : system.species)
			if (species != x && species != y && species != whole.dependent)
				caption += std::format("   przekrój Δμ_{} = {:.3f} eV", species, Value(shownSet.deltaMu, species));
		if (whole.allowed.empty())
			caption += "   (nigdzie stabilny)";
		ImGui::TextWrapped("%s", caption.c_str());

		// Shown at first: the whole allowed part and some room for the regions above zero.
		double low = -1.0;
		for (const auto &point : whole.allowed)
			for (const double value : point)
				if (value > -0.99 * kFar)
					low = std::min(low, value);
		const double lo = 1.25 * low, hi = 0.2 * -low;
		ImGui::PushID((x + y).c_str());
		const ImVec2 available = ImGui::GetContentRegionAvail();
		const float height = std::max(180.0f, available.y);
		const bool open = ImPlot::BeginPlot("##StabilityMap", ImVec2(std::max(1.0f, std::min(available.x, 1.4f * height)), height),
			ImPlotFlags_NoMenus | ImPlotFlags_NoLegend);
		ImGui::PopID();
		if (open)
		{
			ImPlot::SetupAxes(" ", " ");
			ImPlot::SetupAxesLimits(lo, hi, lo, hi, ImPlotCond_Once);
			const ImPlotRect limits = ImPlot::GetPlotLimits();
			const StabilityMap shown = BuildStabilityMap(system, shownSet.deltaMu, x, y,
				{limits.X.Min, limits.X.Max, limits.Y.Min, limits.Y.Max});

			// Colour follows the phase (elements, then competing phases), not what is in view.
			const auto phaseIndex = [&](const std::string &phase) {
				const auto element = std::find(system.species.begin(), system.species.end(), phase);
				if (element != system.species.end())
					return static_cast<int>(element - system.species.begin());
				const auto competing = std::find_if(system.competing.begin(), system.competing.end(),
					[&](const auto &candidate) { return candidate.name == phase; });
				return static_cast<int>(system.species.size() + static_cast<std::size_t>(competing - system.competing.begin()));
			};
			for (const auto &region : shown.regions)
				DrawRegion(region.polygon, ImPlot::GetColormapColor(phaseIndex(region.phase)), RegionText(region.phase, known(region.phase)));

			const auto line = [](const char *name, const std::vector<std::array<double, 2>> &points, const bool closed,
				const ImVec4 &colour, const float weight) {
				std::vector<double> xs, ys;
				for (const auto &point : points)
				{
					xs.push_back(point[0]);
					ys.push_back(point[1]);
				}
				if (closed)
				{
					xs.push_back(points.front()[0]);
					ys.push_back(points.front()[1]);
				}
				ImPlotSpec spec;
				spec.LineColor = colour;
				spec.LineWeight = weight;
				spec.Flags = ImPlotItemFlags_NoFit;
				ImPlot::PlotLine(name, xs.data(), ys.data(), static_cast<int>(xs.size()), spec);
			};
			const ImVec4 ink = ImGui::GetStyleColorVec4(ImGuiCol_Text);
			const ImVec4 grey(ink.x, ink.y, ink.z, 0.35f);
			line("##x0", {{0.0, limits.Y.Min}, {0.0, limits.Y.Max}}, false, grey, 1.0f);
			line("##y0", {{limits.X.Min, 0.0}, {limits.X.Max, 0.0}}, false, grey, 1.0f);
			if (shown.allowed.size() > 2)
				DrawRegion(shown.allowed, ImVec4(ink.x, ink.y, ink.z, 1.0f), hostName + " stabilny");
			if (shown.allowed.size() > 1)
				line("##stable", shown.allowed, shown.allowed.size() > 2, ink, shown.allowed.size() == 2 ? 4.0f : 2.0f);

			drawMapMarkers(x, y);

			const ImPlotPoint mouse = ImPlot::GetPlotMousePos();
			if (ImPlot::IsPlotHovered())
			{
				const auto hovered = std::find_if(shown.regions.begin(), shown.regions.end(), [&](const auto &region) {
					const std::array<double, 2> point{mouse.x, mouse.y};
					return NearestAllowedPoint(region.polygon, point) == point; // inside the polygon
				});
				if (hovered != shown.regions.end() && !ImGui::IsAnyMouseDown())
					ImGui::SetTooltip("%s", hovered->phase.c_str());
				if (ImGui::IsMouseReleased(ImGuiMouseButton_Right) && !ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Right))
				{
					m_NewPoint = StabilityMapPoint(system, shownSet.deltaMu, x, y, NearestAllowedPoint(whole.allowed, {mouse.x, mouse.y}));
					m_OpenNewPoint = true;
				}
			}
			ImRect plotRect;
			const ImRect frame = CurrentPlotFrame(&plotRect);
			ImPlot::EndPlot();
			DrawTexAxisLabels(frame, plotRect, ("\\Delta\\mu_{" + x + "} [eV]").c_str(), ("\\Delta\\mu_{" + y + "} [eV]").c_str());
		}
	}

	// Inside the plot: the mu sets as points. Left click = show it, drag = move a movable one.
	void DefectEnergeticsPanel::drawMapMarkers(const std::string &x, const std::string &y)
	{
		const auto &model = m_Session->m_Model;
		const ChemicalPotentialSystem &system = model.chemicalPotentials;
		auto &userSets = m_Session->m_File->muSets;
		const std::size_t vertices = VertexCount(model);
		const int active = muSetIndex();
		const ImVec4 ink = ImGui::GetStyleColorVec4(ImGuiCol_Text);

		std::vector<std::array<double, 2>> labelled;
		bool held = false;
		int clicked = -1;
		double nearest = 10.0; // px
		// User sets first: a corner at the same place ("B, C, hBN" under "N-poor") adds no second label.
		for (std::size_t k = 0; k < model.muSets.size(); ++k)
		{
			const std::size_t index = (k + vertices) % model.muSets.size();
			const auto &set = model.muSets[index];
			double px = Value(set.deltaMu, x), py = Value(set.deltaMu, y);
			const bool isActive = static_cast<int>(index) == active;
			const bool movable = !set.vertex && userSets[index - vertices].movable;
			const bool covered = std::any_of(labelled.begin(), labelled.end(), [&](const auto &point) {
				return std::abs(point[0] - px) < 1e-6 && std::abs(point[1] - py) < 1e-6;
			});
			if (covered && !isActive)
				continue;
			const ImVec4 fill = !set.violated.empty() ? ImVec4(0.95f, 0.45f, 0.3f, 1.0f)
				: isActive ? ImVec4(1.0f, 0.85f, 0.2f, 1.0f) : ink;
			if (movable)
			{
				bool pointHeld = false;
				if (ImPlot::DragPoint(static_cast<int>(index), &px, &py, fill, isActive ? 7.0f : 6.0f,
					ImPlotDragToolFlags_NoFit, nullptr, nullptr, &pointHeld))
				{
					// Its own values for the other elements: the point stays in its own cross-section.
					const StabilityMap own = BuildStabilityMap(system, set.deltaMu, x, y, {-kFar, kFar, -kFar, kFar});
					userSets[index - vertices].deltaMu = StabilityMapPoint(system, set.deltaMu, x, y, NearestAllowedPoint(own.allowed, {px, py}));
					m_Session->InvalidateInputs(); // rebuilt this frame, saved when the point is let go
				}
				if (pointHeld && !isActive)
					chooseMuSet(static_cast<int>(index));
				held = held || pointHeld;
			}
			else
			{
				ImPlotSpec marker;
				marker.Marker = set.vertex ? ImPlotMarker_Diamond : ImPlotMarker_Circle;
				marker.MarkerSize = isActive ? 7.0f : 5.0f;
				marker.MarkerFillColor = fill;
				marker.MarkerLineColor = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
				marker.Flags = ImPlotItemFlags_NoFit;
				ImPlot::PlotScatter(("##set" + set.name).c_str(), &px, &py, 1, marker);
			}
			// Below and to the left: the side a descending stability line leaves free.
			if (!covered)
				ImPlot::Annotation(px, py, ImGui::GetStyleColorVec4(ImGuiCol_PopupBg), ImVec2(-14.0f, 16.0f), true, "%s", set.name.c_str());
			labelled.push_back({px, py});

			const ImVec2 pixel = ImPlot::PlotToPixels(px, py), mouse = ImGui::GetIO().MousePos;
			const double distance = std::hypot(pixel.x - mouse.x, pixel.y - mouse.y);
			if (distance < nearest)
			{
				nearest = distance;
				clicked = static_cast<int>(index);
			}
		}
		if (clicked >= 0 && ImPlot::IsPlotHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && clicked != active)
			chooseMuSet(clicked);
		if (m_MapHeld && !held)
			m_Session->Changed();
		m_MapHeld = held;
	}

	// The list of places (eV, as on the axes): click = show in every window that follows the session, "E_f"/"E_b" = a
	// window of its own for that point.
	void DefectEnergeticsPanel::drawMapPoints(const std::string &x, const std::string &y)
	{
		const auto &model = m_Session->m_Model;
		auto &userSets = m_Session->m_File->muSets;
		const std::size_t vertices = VertexCount(model);
		int remove = -1;
		if (!ImGui::BeginTable("##MapPoints", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY))
			return;
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Punkt", ImGuiTableColumnFlags_WidthStretch, 2.0f);
		ImGui::TableSetupColumn(("Δμ_" + x).c_str(), ImGuiTableColumnFlags_WidthFixed);
		ImGui::TableSetupColumn(("Δμ_" + y).c_str(), ImGuiTableColumnFlags_WidthFixed);
		ImGui::TableSetupColumn("Ruchomy", ImGuiTableColumnFlags_WidthFixed);
		ImGui::TableSetupColumn("Własne okno", ImGuiTableColumnFlags_WidthFixed);
		ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
		ImGui::TableHeadersRow();
		for (std::size_t s = 0; s < model.muSets.size(); ++s)
		{
			const auto &set = model.muSets[s];
			ImGui::PushID(static_cast<int>(s));
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::AlignTextToFramePadding();
			if (ImGui::Selectable(set.name.c_str(), muSetIndex() == static_cast<int>(s)))
				chooseMuSet(static_cast<int>(s));
			ImGui::SetItemTooltip(set.vertex ? "Wierzchołek obszaru stabilności (liczony).\nKliknij, aby pokazać na wspólnych wykresach."
				: "Kliknij, aby pokazać na wspólnych wykresach.");
			ImGui::TableNextColumn();
			ImGui::Text("%.3f", Value(set.deltaMu, x));
			ImGui::TableNextColumn();
			ImGui::Text("%.3f", Value(set.deltaMu, y));
			ImGui::TableNextColumn();
			if (!set.vertex && ImGui::Checkbox("##movable", &userSets[s - vertices].movable))
				m_Session->Changed();
			if (!set.vertex)
				ImGui::SetItemTooltip("Włączone: punkt można przeciągać na mapie. Wyłączone: jego μ się nie zmieni.");
			ImGui::TableNextColumn();
			for (const auto &[label, view, tooltip] : {std::tuple{"E_f", "formation", "Okno energii tworzenia dla tego punktu"},
					 std::tuple{"E_b", "binding", "Okno energii wiązania dla tego punktu"}})
			{
				const bool linked = m_Session->HasLinkedPlot({view, set.name});
				if (linked)
					ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
				if (ImGui::SmallButton(label))
					m_Session->OpenLinkedPlot({view, set.name});
				if (linked)
					ImGui::PopStyleColor();
				ImGui::SetItemTooltip("%s%s.", tooltip, linked ? " (otwarte: kliknij, aby je pokazać)" : "");
				ImGui::SameLine();
			}
			ImGui::NewLine();
			ImGui::TableNextColumn();
			if (!set.vertex && ImGui::SmallButton("x"))
				remove = static_cast<int>(s - vertices);
			if (!set.vertex)
				ImGui::SetItemTooltip("Usuń punkt i jego okna.");
			ImGui::PopID();
		}
		ImGui::EndTable();
		if (remove >= 0)
			m_Session->RemoveUserMuSet(static_cast<std::size_t>(remove));
	}

	void DefectEnergeticsPanel::drawNewPointPopup()
	{
		if (std::exchange(m_OpenNewPoint, false))
		{
			m_NewPointName.fill('\0');
			ImGui::OpenPopup("##NewPoint");
		}
		if (!ImGui::BeginPopup("##NewPoint"))
			return;
		const auto &sets = m_Session->m_Model.muSets;
		for (const auto &[species, value] : m_NewPoint)
			ImGui::Text("Δμ_%s = %.3f eV", species.c_str(), value);
		if (ImGui::IsWindowAppearing())
			ImGui::SetKeyboardFocusHere();
		ImGui::SetNextItemWidth(14.0f * ImGui::GetFontSize());
		const bool entered = ImGui::InputTextWithHint("##pointName", "nazwa, np. 900 °C, NH3", m_NewPointName.data(),
			m_NewPointName.size(), ImGuiInputTextFlags_EnterReturnsTrue);
		const std::string name = m_NewPointName.data();
		const bool taken = std::any_of(sets.begin(), sets.end(), [&](const auto &set) { return set.name == name; });
		if (taken)
			ImGui::TextDisabled("Ta nazwa jest już zajęta.");
		ImGui::BeginDisabled(name.empty() || taken);
		if (ImGui::Button("Dodaj") || (entered && !name.empty() && !taken))
		{
			m_Session->m_File->muSets.push_back({name, m_NewPoint, true});
			m_Session->m_File->activeMuSet = name;
			if (!m_OwnMuSet.empty())
				m_OwnMuSet = name;
			m_Session->Changed();
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndDisabled();
		ImGui::EndPopup();
	}
} // namespace DefectStudio
