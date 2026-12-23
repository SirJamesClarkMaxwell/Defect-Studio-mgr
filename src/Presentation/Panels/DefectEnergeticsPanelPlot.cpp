#include "Core/dspch.hpp"

#include "Presentation/Panels/DefectEnergeticsPanel.hpp"
#include "Presentation/Panels/DefectEnergeticsPlots.hpp"
#include "Presentation/Panels/PlotWidgets.hpp"

#include <algorithm>
#include <format>
#include <limits>
#include <map>

#include <imgui.h>
#include <implot.h>

namespace DefectStudio
{
	namespace
	{
		std::vector<glm::vec4> PlotColours()
		{
			std::vector<glm::vec4> colours;
			for (int i = 0; i < ImPlot::GetColormapSize(); ++i)
			{
				const ImVec4 colour = ImPlot::GetColormapColor(i);
				colours.emplace_back(colour.x, colour.y, colour.z, colour.w);
			}
			return colours;
		}
	} // namespace

	std::vector<glm::vec4> DefectEnergeticsPanel::plotColours() { return PlotColours(); }

	void DefectEnergeticsPanel::drawPlotExports(PlotData &plot)
	{
		HidePlotSeries(plot, m_LegendHidden);
		const std::string &set = m_Session->m_Model.muSets[static_cast<std::size_t>(muSetIndex())].name;
		const std::string label = plot.id == "CTL" ? "poziomy" : set; // the levels do not depend on mu
		PlotExportPopup(plot, m_Session->m_ProjectDirectory, label, m_PlotExport);
		m_Session->m_Figures.Draw(plot, label, m_Session->m_ProjectDirectory);
	}

	void DefectEnergeticsPanel::drawFermiPlot(PlotData plot)
	{
		drawPlotExports(plot);
		const double gap = m_Session->m_Model.reference.gap, margin = plot.x.maximum - gap;
		const std::array<double, 2> range{plot.y.minimum, plot.y.maximum};
		const bool refit = range[0] < range[1] && range != m_PlotRange;
		if (refit)
			m_PlotRange = range;
		if (!ImPlot::BeginPlot(("##" + plot.id).c_str(), ImVec2(-1.0f, std::max(1.0f, ImGui::GetContentRegionAvail().y))))
			return;
		ImPlot::SetupAxes(" ", " ");
		ImPlot::SetupAxisLimits(ImAxis_X1, plot.x.minimum, plot.x.maximum, ImPlotCond_Always);
		if (refit)
			ImPlot::SetupAxisLimits(ImAxis_Y1, range[0], range[1], ImPlotCond_Always);
		ImPlot::SetupLegend(ImPlotLocation_NorthEast, ImPlotLegendFlags_Outside);
		DrawBandEdges(0.0, gap, true);
		ImPlotSpec textSpec;
		textSpec.Flags = ImPlotItemFlags_NoFit;
		ImPlot::PlotText("VBM", -0.5 * margin, ImPlot::GetPlotLimits().Y.Max, ImVec2(0.0f, 10.0f), textSpec);
		ImPlot::PlotText("CBM", gap + 0.5 * margin, ImPlot::GetPlotLimits().Y.Max, ImVec2(0.0f, 10.0f), textSpec);
		DrawPlotData(plot, m_LegendHidden);
		ImRect plotRect;
		const ImRect frame = CurrentPlotFrame(&plotRect);
		ImPlot::EndPlot();
		DrawTexAxisLabels(frame, plotRect, (plot.x.labelTex + " [" + plot.x.unit + "]").c_str(), (plot.y.labelTex + " [" + plot.y.unit + "]").c_str());
	}

	// E_f(E_F) of every included state under the chosen mu set (each defect's envelope thick, the
	// other charge lines optional), the bands outside the gap, and the transition levels as their
	// own plot and table (they do not depend on mu).
	void DefectEnergeticsPanel::drawFormation()
	{
		ZoneScopedN("Panel.DefectEnergeticsPanel.drawFormation");
		if (m_Session->m_Model.muSets.empty() || m_Session->m_Model.reference.gap <= 0.0)
		{
			ImGui::TextDisabled("Potrzebne: bulk z przerwą i potencjały chemiczne.");
			return;
		}
		if (m_View == View::Formation)
		{
			drawMuCombo();
			drawContinuations();
			ImGui::SameLine();
			drawDefectFilter();
		}
		const auto &set = m_Session->m_Model.muSets[static_cast<std::size_t>(muSetIndex())];
		const double gap = m_Session->m_Model.reference.gap;
		const auto lines = FormationLines(m_Session->m_Model, *m_Session->m_File, set.deltaMu);
		const auto colours = plotColours();
		const EnergeticsPlotOptions options{m_HiddenInView, m_Session->m_Continuations, colours};
		if (m_View == View::Formation)
		{
			ImGui::SameLine();
			drawFermiPlot(FormationPlotData(lines, gap, options));
			return;
		}
		drawDefectFilter();
		// Charge transition levels in the gap, one column per defect.
		PlotData plot = TransitionsPlotData(lines, gap, options);
		if (!ImGui::BeginTabBar("##TransitionsTabs"))
			return;
		if (ImGui::BeginTabItem("Wykres CTL"))
		{
			if (plot.series.empty())
				ImGui::TextDisabled("Brak przejść w przerwie.");
			else
			{
				drawPlotExports(plot);
				if (ImPlot::BeginPlot("##Transitions", ImVec2(-1.0f, std::max(1.0f, ImGui::GetContentRegionAvail().y)), ImPlotFlags_NoLegend))
				{
					std::vector<double> ticks;
					std::vector<const char *> labels;
					for (const auto &[position, label] : plot.x.ticks)
					{
						ticks.push_back(position);
						labels.push_back(label.c_str());
					}
					ImPlot::SetupAxes(nullptr, " ");
					ImPlot::SetupAxisLimits(ImAxis_X1, plot.x.minimum, plot.x.maximum, ImPlotCond_Always);
					ImPlot::SetupAxisLimits(ImAxis_Y1, plot.y.minimum, plot.y.maximum, ImPlotCond_Always);
					ImPlot::SetupAxisTicks(ImAxis_X1, ticks.data(), static_cast<int>(ticks.size()), labels.data());
					DrawBandEdges(0.0, gap, false);
					DrawPlotData(plot, m_LegendHidden);
					ImRect plotRect;
					const ImRect frame = CurrentPlotFrame(&plotRect);
					ImPlot::EndPlot();
					DrawTexAxisLabels(frame, plotRect, nullptr, (plot.y.labelTex + " [" + plot.y.unit + "]").c_str());
				}
			}

			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Tabela przejść"))
		{
			if (ImGui::BeginTable("##TransitionTable", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
			{
				ImGui::TableSetupColumn("Defekt");
				ImGui::TableSetupColumn("Przejście");
				ImGui::TableSetupColumn("ε od VBM [eV]");
				ImGui::TableSetupColumn("E_g − ε [eV]");
				ImGui::TableHeadersRow();
				for (const auto &[defect, defectLines] : lines)
					for (const auto &level : defectLines.transitions)
					{
						if (m_HiddenInView.contains(defect))
							continue;
						ImGui::TableNextRow();
						ImGui::TableNextColumn();
						ImGui::TextUnformatted(defect.c_str());
						ImGui::TableNextColumn();
						ImGui::Text("(%+d/%+d)", level.chargeFrom, level.chargeTo);
						ImGui::TableNextColumn();
						ImGui::Text("%.4f", level.level);
						ImGui::TableNextColumn();
						ImGui::Text("%.4f", gap - level.level);
					}
				ImGui::EndTable();
			}
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
} // namespace DefectStudio
