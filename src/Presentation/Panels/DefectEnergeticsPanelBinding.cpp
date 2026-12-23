#include "Core/dspch.hpp"

#include "Presentation/Panels/DefectEnergeticsPanel.hpp"
#include "Presentation/Panels/PlotWidgets.hpp"

#include <algorithm>
#include <format>
#include <limits>

#include <imgui.h>
#include <implot.h>

namespace DefectStudio
{
	namespace
	{
		// E_b at `fermi` on the exact corners of BindingCurve.
		double CurveAt(const std::vector<std::array<double, 2>> &curve, const double fermi)
		{
			const auto next = std::lower_bound(curve.begin(), curve.end(), fermi,
				[](const std::array<double, 2> &point, const double x) { return point[0] < x; });
			if (next == curve.begin())
				return curve.front()[1];
			if (next == curve.end())
				return curve.back()[1];
			const auto &a = *(next - 1), &b = *next;
			return a[1] + (b[1] - a[1]) * (fermi - a[0]) / (b[0] - a[0]);
		}

		std::string SideText(const std::vector<std::string> &defects)
		{
			std::string text;
			for (const auto &defect : defects)
				text += (text.empty() ? "" : " + ") + defect;
			return text;
		}
	} // namespace

	// task/133: binding energies E_b(E_F) = sum E_f(reactants) - sum E_f(products) of the reactions
	// in energetics.yaml, each defect at its lowest charge state, under this window's mu set.
	void DefectEnergeticsPanel::drawBinding()
	{
		ZoneScopedN("Panel.DefectEnergeticsPanel.drawBinding");
		auto &model = m_Session->m_Model;
		auto &bindings = m_Session->m_File->bindings;
		if (model.muSets.empty() || model.reference.gap <= 0.0)
		{
			ImGui::TextDisabled("Potrzebne: bulk z przerwą i potencjały chemiczne.");
			return;
		}
		drawMuCombo();
		const double gap = model.reference.gap;
		const auto lines = FormationLines(model, *m_Session->m_File, model.muSets[static_cast<std::size_t>(muSetIndex())].deltaMu);

		std::vector<std::string> defects;
		for (const auto &[defect, defectLines] : lines)
			defects.push_back(defect);
		const auto pick = [&](const char *id, const char *label, std::vector<std::string> &side) {
			ImGui::SetNextItemWidth(160.0f);
			if (ImGui::BeginCombo(id, label))
			{
				for (const auto &defect : defects)
					if (ImGui::Selectable(defect.c_str()))
						side.push_back(defect);
				ImGui::EndCombo();
			}
		};

		// The reactions: one row each, and a row to add a new one.
		int remove = -1;
		const float tableHeight = ImGui::GetFrameHeightWithSpacing() * static_cast<float>(std::min<std::size_t>(bindings.size() + 3, 8));
		if (ImGui::BeginTable("##Bindings", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY,
			ImVec2(0.0f, tableHeight)))
		{
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
			ImGui::TableSetupColumn("Reakcja", ImGuiTableColumnFlags_WidthStretch, 3.0f);
			ImGui::TableSetupColumn("E_b(0) [eV]", ImGuiTableColumnFlags_WidthStretch, 1.0f);
			ImGui::TableSetupColumn("E_b(E_g/2) [eV]", ImGuiTableColumnFlags_WidthStretch, 1.0f);
			ImGui::TableSetupColumn("E_b(E_g) [eV]", ImGuiTableColumnFlags_WidthStretch, 1.0f);
			ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
			ImGui::TableHeadersRow();
			for (std::size_t b = 0; b < bindings.size(); ++b)
			{
				const auto &binding = bindings[b];
				ImGui::PushID(static_cast<int>(b));
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				bool shown = !m_HiddenBindings.contains(binding.name);
				ImGui::PushStyleColor(ImGuiCol_CheckMark, ImPlot::GetColormapColor(static_cast<int>(b)));
				if (ImGui::Checkbox("##shown", &shown))
				{
					if (shown)
						m_HiddenBindings.erase(binding.name);
					else
						m_HiddenBindings.insert(binding.name);
				}
				ImGui::PopStyleColor();
				ImGui::TableNextColumn();
				ImGui::Text("%s:  %s  ->  %s", binding.name.c_str(), SideText(binding.reactants).c_str(), SideText(binding.products).c_str());
				const auto curve = BindingCurve(lines, binding, gap);
				for (const double fermi : {0.0, 0.5 * gap, gap})
				{
					ImGui::TableNextColumn();
					if (curve.empty())
						ImGui::TextDisabled("-");
					else
						ImGui::Text("%.3f", CurveAt(curve, fermi));
				}
				if (curve.empty())
					ImGui::SetItemTooltip("Któryś defekt reakcji nie ma policzalnej energii tworzenia.");
				ImGui::TableNextColumn();
				if (ImGui::SmallButton("x"))
					remove = static_cast<int>(b);
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
		if (remove >= 0)
		{
			bindings.erase(bindings.begin() + remove);
			m_Session->Changed();
		}

		ImGui::SetNextItemWidth(120.0f);
		ImGui::InputTextWithHint("##bindingName", "nazwa", m_NewBindingName.data(), m_NewBindingName.size());
		ImGui::SameLine();
		const std::string reactants = m_NewReactants.empty() ? "substraty" : SideText(m_NewReactants);
		pick("##reactants", reactants.c_str(), m_NewReactants);
		ImGui::SetItemTooltip("Wybierz defekt, aby go dopisać; ten sam dwa razy liczy się dwa razy.\n"
			"Atomy bez pary (np. C z rezerwuaru μ_C) bierze lub oddaje rezerwuar.");
		ImGui::SameLine();
		ImGui::TextUnformatted("->");
		ImGui::SameLine();
		const std::string products = m_NewProducts.empty() ? "produkty" : SideText(m_NewProducts);
		pick("##products", products.c_str(), m_NewProducts);
		ImGui::SameLine();
		ImGui::BeginDisabled(m_NewReactants.empty() && m_NewProducts.empty());
		if (ImGui::SmallButton("wyczyść"))
		{
			m_NewReactants.clear();
			m_NewProducts.clear();
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		const bool nameTaken = std::any_of(bindings.begin(), bindings.end(),
			[&](const auto &binding) { return binding.name == m_NewBindingName.data(); });
		ImGui::BeginDisabled(m_NewBindingName[0] == '\0' || nameTaken || m_NewReactants.empty() || m_NewProducts.empty());
		if (ImGui::Button("Dodaj reakcję"))
		{
			bindings.push_back({m_NewBindingName.data(), m_NewReactants, m_NewProducts});
			m_NewBindingName.fill('\0');
			m_NewReactants.clear();
			m_NewProducts.clear();
			m_Session->Changed();
		}
		ImGui::EndDisabled();
		ImGui::SetItemTooltip("E_b = Σ E_f(substraty) − Σ E_f(produkty), każdy defekt w najniższym stanie ładunkowym przy E_F.\n"
			"E_b > 0: produkt jest stabilniejszy niż osobne defekty.");
		ImGui::SameLine();
		if (ImGui::SmallButton("Kopiuj TSV"))
		{
			// E_F every 0.01 eV up to and including the gap, one column per shown reaction.
			std::string tsv = "E_F (eV)";
			std::vector<std::vector<std::array<double, 2>>> curves;
			for (const auto &binding : bindings)
				if (!m_HiddenBindings.contains(binding.name))
					if (auto curve = BindingCurve(lines, binding, gap); !curve.empty())
					{
						tsv += "\t" + binding.name + " (eV)";
						curves.push_back(std::move(curve));
					}
			tsv += "\n";
			const int steps = static_cast<int>(gap / 0.01);
			for (int i = 0; i <= steps + 1; ++i)
			{
				const double fermi = std::min(gap, 0.01 * i);
				tsv += std::format("{:.10g}", fermi);
				for (const auto &curve : curves)
					tsv += std::format("\t{:.10g}", CurveAt(curve, fermi));
				tsv += "\n";
				if (fermi >= gap)
					break;
			}
			ImGui::SetClipboardText(tsv.c_str());
		}
		ImGui::SetItemTooltip("Pokazane reakcje co 0.01 eV do schowka (do Origin).");

		// E_b(E_F); the axis follows the data only when it changes, so it can be zoomed.
		std::array<double, 2> range{std::numeric_limits<double>::max(), std::numeric_limits<double>::lowest()};
		std::vector<std::pair<std::size_t, std::vector<std::array<double, 2>>>> shown;
		for (std::size_t b = 0; b < bindings.size(); ++b)
			if (!m_HiddenBindings.contains(bindings[b].name))
				if (auto curve = BindingCurve(lines, bindings[b], gap); !curve.empty())
				{
					for (const auto &point : curve)
						range = {std::min(range[0], point[1]), std::max(range[1], point[1])};
					shown.emplace_back(b, std::move(curve));
				}
		const bool refit = range[0] <= range[1] && range != m_BindingRange;
		if (refit)
			m_BindingRange = range;
		const double pad = std::max(0.2, 0.08 * (range[1] - range[0]));
		const double margin = std::max(0.25, 0.08 * gap);
		if (ImPlot::BeginPlot("##Binding", ImVec2(-1.0f, std::max(1.0f, ImGui::GetContentRegionAvail().y))))
		{
			ImPlot::SetupAxes(" ", " ");
			ImPlot::SetupAxisLimits(ImAxis_X1, -margin, gap + margin, ImPlotCond_Always);
			if (refit)
				ImPlot::SetupAxisLimits(ImAxis_Y1, std::min(range[0] - pad, -pad), range[1] + pad, ImPlotCond_Always);
			ImPlot::SetupLegend(ImPlotLocation_NorthEast, ImPlotLegendFlags_Outside);
			DrawBandEdges(0.0, gap, true);
			ImPlotSpec zero;
			zero.LineColor = ImVec4(0.6f, 0.6f, 0.6f, 0.6f);
			zero.Flags = ImPlotItemFlags_NoLegend | ImPlotItemFlags_NoFit;
			const double zx[2]{-margin, gap + margin}, zy[2]{0.0, 0.0};
			ImPlot::PlotLine("##zero", zx, zy, 2, zero);
			for (const auto &[b, curve] : shown)
			{
				std::vector<double> xs, ys;
				for (const auto &point : curve)
				{
					xs.push_back(point[0]);
					ys.push_back(point[1]);
				}
				ImPlotSpec spec;
				spec.LineColor = ImPlot::GetColormapColor(static_cast<int>(b)); // follows the reaction, not its rank
				spec.LineWeight = 2.5f;
				ImPlot::PlotLine(bindings[b].name.c_str(), xs.data(), ys.data(), static_cast<int>(xs.size()), spec);
			}
			ImRect plotRect;
			const ImRect frame = CurrentPlotFrame(&plotRect);
			ImPlot::EndPlot();
			DrawTexAxisLabels(frame, plotRect, "E_F [eV]", "E_b [eV]");
		}
	}
} // namespace DefectStudio
