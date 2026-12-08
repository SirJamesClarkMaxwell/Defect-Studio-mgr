#include "Core/dspch.hpp"

#include "Presentation/Panels/DiffusionPanel.hpp"

#include <algorithm>
#include <format>

#include <imgui.h>
#include <implot.h>
#include <misc/cpp/imgui_stdlib.h>

#include "Core/Platform/FileDialog.hpp"
#include "IO/TextFileIO.hpp"
#include "Renderer/RendererWindowState.hpp"
#include "ScientificRuntime/Python/NebImagesBridge.hpp"

namespace DefectStudio
{
	void DiffusionPanel::drawResults()
	{
		ImGui::SetNextItemWidth(-200.0f);
		ImGui::InputTextWithHint("##nebFolder", "Folder NEB (podfoldery 00..NN)", &m_ResultsFolder);
		ImGui::SameLine();
		if (ImGui::Button("Wybierz…##nebFolder"))
			if (const auto picked = Platform::PickFolder(Path::FromUtf8(m_ResultsFolder)); picked && picked->has_value())
				m_ResultsFolder = (*picked)->Utf8();
		ImGui::SameLine();
		const char *blocker = m_Job != nullptr ? "Poprzednie zadanie jeszcze działa." :
			m_ResultsFolder.empty() ? "Wybierz folder NEB." : nullptr;
		ImGui::BeginDisabled(blocker != nullptr);
		if (ImGui::Button(m_Images.empty() ? "Wczytaj" : "Skanuj ponownie"))
			submit(CreateRef<NebImagesJob>(Path::FromUtf8(m_ResultsFolder)));
		ImGui::EndDisabled();
		if (blocker != nullptr)
			ImGui::SetItemTooltip("%s", blocker);
		else
			ImGui::SetItemTooltip("Struktury z CONTCAR (albo POSCAR), energie z OUTCAR każdego obrazu.\nKońce bez OUTCAR: skopiuj OUTCAR obliczenia końca do 00/ i NN/.");

		if (m_Profile.points.empty())
			return;

		ImGui::Separator();
		if (m_Profile.forwardBarrierEv)
			ImGui::Text("Bariera w przód: %.3f eV", *m_Profile.forwardBarrierEv);
		else
			ImGui::TextDisabled("Bariera w przód: brak energii obrazu 00");
		ImGui::SameLine(0.0f, 30.0f);
		if (m_Profile.backwardBarrierEv)
			ImGui::Text("Bariera wstecz: %.3f eV", *m_Profile.backwardBarrierEv);
		else
			ImGui::TextDisabled("Bariera wstecz: brak energii ostatniego obrazu");
		if (m_Profile.highestIndex >= 0)
		{
			ImGui::SameLine(0.0f, 30.0f);
			ImGui::Text("Najwyżej: obraz %02d", m_Profile.points[static_cast<std::size_t>(m_Profile.highestIndex)].index);
		}

		drawProfilePlot();

		if (ImGui::BeginTable("##nebTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
				ImVec2(0.0f, std::min(220.0f, 26.0f * static_cast<float>(m_Profile.points.size() + 1)))))
		{
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn("Obraz");
			ImGui::TableSetupColumn("Współrzędna [Å]");
			ImGui::TableSetupColumn("E [eV]");
			ImGui::TableSetupColumn("ΔE [meV]");
			ImGui::TableHeadersRow();
			for (std::size_t k = 0; k < m_Profile.points.size(); ++k)
			{
				const Diffusion::NebProfilePoint &point = m_Profile.points[k];
				ImGui::TableNextRow();
				if (static_cast<int>(k) == m_ImageIndex)
					ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(ImGuiCol_Header));
				ImGui::TableNextColumn();
				if (ImGui::Selectable(std::format("{:02d}", point.index).c_str(), static_cast<int>(k) == m_ImageIndex,
						ImGuiSelectableFlags_SpanAllColumns))
				{
					m_ImageIndex = static_cast<int>(k);
					m_PlayerDirty = true;
				}
				ImGui::TableNextColumn();
				ImGui::Text("%.4f", point.reactionCoordinate);
				ImGui::TableNextColumn();
				point.energy ? ImGui::Text("%.6f", *point.energy) : ImGui::TextDisabled("—");
				ImGui::TableNextColumn();
				point.relativeMeV ? ImGui::Text("%.1f", *point.relativeMeV) : ImGui::TextDisabled("—");
			}
			ImGui::EndTable();
		}
		if (ImGui::Button("Eksport TSV…"))
			exportTsv();
		ImGui::SetItemTooltip("image, reaction_coordinate_A, energy_eV, dE_meV - do Origina.");

		drawImagePlayer();
	}

	void DiffusionPanel::drawProfilePlot()
	{
		std::vector<double> xs;
		std::vector<double> ys;
		for (const Diffusion::NebProfilePoint &point : m_Profile.points)
			if (point.relativeMeV)
			{
				xs.push_back(point.reactionCoordinate);
				ys.push_back(*point.relativeMeV);
			}
		if (!ImPlot::BeginPlot("##nebProfile", ImVec2(-1.0f, 260.0f)))
			return;
		ImPlot::SetupAxes("Współrzędna reakcji [Å]", "ΔE [meV]", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
		ImPlotSpec line;
		line.Marker = ImPlotMarker_Circle;
		if (!xs.empty())
			ImPlot::PlotLine("ΔE", xs.data(), ys.data(), static_cast<int>(xs.size()), line);
		if (m_Profile.highestIndex >= 0)
		{
			const auto &top = m_Profile.points[static_cast<std::size_t>(m_Profile.highestIndex)];
			if (top.relativeMeV)
			{
				ImPlotSpec highlight;
				highlight.Marker = ImPlotMarker_Diamond;
				highlight.MarkerSize = 7.0f;
				highlight.MarkerFillColor = ImVec4(1.0f, 0.35f, 0.3f, 1.0f);
				highlight.Flags = ImPlotItemFlags_NoLegend;
				const double x = top.reactionCoordinate;
				const double y = *top.relativeMeV;
				ImPlot::PlotScatter("##top", &x, &y, 1, highlight);
			}
		}
		if (m_ImageIndex >= 0 && static_cast<std::size_t>(m_ImageIndex) < m_Profile.points.size())
		{
			ImPlotSpec current;
			current.LineColor = ImVec4(0.6f, 0.6f, 0.6f, 0.6f);
			current.Flags = ImPlotItemFlags_NoLegend;
			const double x = m_Profile.points[static_cast<std::size_t>(m_ImageIndex)].reactionCoordinate;
			ImPlot::PlotInfLines("##current", &x, 1, current);
		}
		ImPlot::EndPlot();
	}

	void DiffusionPanel::drawImagePlayer()
	{
		ImGui::SeparatorText("Obraz w oknie 3D");
		ImGui::SetNextItemWidth(220.0f);
		if (windowCombo("Okno##player", m_PlayerWindowId))
			restorePositions();
		const RendererWindowState *window = findWindow(m_PlayerWindowId);
		const std::size_t atomCount = m_Images.empty() ? 0 : m_Images.front().cartesian.size();
		std::string blocker;
		if (window == nullptr)
			blocker = "Otwórz strukturę (obraz lub koniec) w oknie 3D.";
		else if (window->structure.atoms.size() != atomCount)
			blocker = std::format("Okno ma {} atomów, obrazy {} - otwórz jeden z obrazów albo koniec.",
				window->structure.atoms.size(), atomCount);

		const int last = static_cast<int>(m_Images.size()) - 1;
		ImGui::BeginDisabled(!blocker.empty());
		ImGui::SetNextItemWidth(-160.0f);
		bool moved = ImGui::SliderInt("##image", &m_ImageIndex, 0, std::max(last, 0), "obraz %02d");
		ImGui::SameLine();
		if (ImGui::Button(m_Playing ? "Pauza" : "Odtwórz"))
			m_Playing = !m_Playing;
		ImGui::SameLine();
		ImGui::SetNextItemWidth(70.0f);
		ImGui::DragFloat("##fps", &m_FramesPerSecond, 0.1f, 0.2f, 20.0f, "%.1f kl/s");
		ImGui::EndDisabled();
		if (!blocker.empty())
		{
			ImGui::TextDisabled("%s", blocker.c_str());
			m_Playing = false;
			return;
		}
		ImGui::SameLine();
		ImGui::BeginDisabled(!m_RestPositions.has_value());
		if (ImGui::Button("Przywróć"))
			restorePositions();
		ImGui::EndDisabled();
		ImGui::SetItemTooltip("Przywróć pozycje atomów z pliku otwartego w oknie.");

		if (m_Playing && last > 0)
		{
			m_PlayClock += ImGui::GetIO().DeltaTime * m_FramesPerSecond;
			if (m_PlayClock >= 1.0)
			{
				m_PlayClock = 0.0;
				m_ImageIndex = (m_ImageIndex + 1) % (last + 1);
				moved = true;
			}
		}
		if ((moved || m_PlayerDirty) && m_ImageIndex >= 0 && m_ImageIndex <= last)
			showPositions(m_PlayerWindowId, m_Images[static_cast<std::size_t>(m_ImageIndex)].cartesian);
		m_PlayerDirty = false;
	}

	void DiffusionPanel::exportTsv()
	{
		const Path folder = Path::FromUtf8(m_ResultsFolder);
		const auto picked = Platform::PickSaveFile(folder, "neb_profile.tsv", "TSV", "tsv");
		if (!picked || !picked->has_value())
			return;
		std::string text = "image\treaction_coordinate_A\tenergy_eV\tdE_meV\n";
		for (const Diffusion::NebProfilePoint &point : m_Profile.points)
			text += std::format("{:02d}\t{:.6f}\t{}\t{}\n", point.index, point.reactionCoordinate,
				point.energy ? std::format("{:.6f}", *point.energy) : std::string{},
				point.relativeMeV ? std::format("{:.3f}", *point.relativeMeV) : std::string{});
		std::string error;
		m_Message = TextFileIO::Save(**picked, text, error) ? "Zapisano " + (*picked)->String() : "Zapis nieudany: " + error;
	}
} // namespace DefectStudio
