#include "Core/dspch.hpp"
#include "Presentation/Panels/PhononModesPanel.hpp"

#include <cfloat>
#include <format>
#include <imgui.h>

namespace DefectStudio
{
	void DrawPhononCases(PhononPanelSession &session);
	void DrawPhononExperimental(PhononPanelSession &session,
		std::unordered_map<std::string, std::pair<std::vector<char>, bool>> &edits);

	// Main view: defect list left, the active defect's steps right (Dane / Widmo / Wyniki / Eksperyment).
	void PhononModesPanel::drawMain()
	{
		ZoneScopedN("Panel.PhononModesPanel.drawMain");
		auto &session = *m_Session;
		if (session.Cases().empty())
		{
			ImGui::Spacing();
			ImGui::TextWrapped("Dodaj defekt: wskaż folder z obliczeniami (lokalny albo z serwera, np. P:/PL-spectra). "
				"Aplikacja znajdzie GS, ES, FC i gotowe wyniki.");
			ImGui::Spacing();
			DrawPhononCases(session);
			drawStatusFooter();
			drawServerImportPopup();
			return;
		}
		ImGui::SetNextWindowSizeConstraints(ImVec2(180.0f, 0.0f), ImVec2(FLT_MAX, FLT_MAX));
		if (ImGui::BeginChild("##defects", ImVec2(260.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX))
		{
			ImGui::TextUnformatted("Defekty");
			DrawPhononCases(session);
		}
		ImGui::EndChild();
		ImGui::SameLine();
		if (ImGui::BeginChild("##step"))
		{
			// Copies: the tabs may change the case list (attach, import) while they draw.
			std::string id, name;
			std::size_t results = 0, experimental = 0;
			for (const auto &item : session.Cases())
				if (item.id == session.ActiveCaseId())
				{
					id = item.id;
					name = item.name;
					results = item.datasets.size();
					experimental = item.experimentalSpectra.size();
				}
			if (id.empty()) ImGui::TextDisabled("Wybierz defekt z listy po lewej.");
			else
			{
				ImGui::AlignTextToFramePadding();
				ImGui::TextUnformatted(name.c_str());
				ImGui::SameLine();
				if (ImGui::Button("Wykresy i mody")) session.ShowViews(true);
				ImGui::SetItemTooltip("Pokaż okna „Fonony: wykresy” (S(ω), PL, porównanie, zbieżność) i „Fonony: mody” (tabela modów, animacja).");
				drawStatusFooter();
				if (m_LastMainCase != id)
				{
					m_LastMainCase = id;
					m_MainTabRequest = results > 0 ? 2 : 0;
				}
				const int request = std::exchange(m_MainTabRequest, -1);
				const auto flags = [&](int tab) { return request == tab ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None; };
				if (ImGui::BeginTabBar("##steps"))
				{
					const bool data = ImGui::BeginTabItem("1 Dane###data", nullptr, flags(0));
					ImGui::SetItemTooltip("Katalogi GS, ES, FC i opcjonalne obliczenia tego defektu.");
					if (data) { drawDataTab(); ImGui::EndTabItem(); }
					const bool spectrum = ImGui::BeginTabItem("2 Widmo###spectrum", nullptr, flags(1));
					ImGui::SetItemTooltip("Metoda HR, poszerzenie, ZPL, embedding; liczenie lokalne, zadanie na serwer, CCD, dyspersja.");
					if (spectrum) { drawSpectrumTab(); ImGui::EndTabItem(); }
					const bool shown = ImGui::BeginTabItem(std::format("3 Wyniki ({})###results", results).c_str(), nullptr, flags(2));
					ImGui::SetItemTooltip("Wyniki tego defektu: z serwera i lokalne; zaznacz do porównania, kliknij, aby wczytać.");
					if (shown) { drawResultsTab(); ImGui::EndTabItem(); }
					const bool measured = ImGui::BeginTabItem(std::format("4 Eksperyment ({})###experimental", experimental).c_str(), nullptr, flags(3));
					ImGui::SetItemTooltip("Zmierzone widma PL tego defektu do nałożenia na wykresy.");
					if (measured) { DrawPhononExperimental(session, m_FolderEdits); ImGui::EndTabItem(); }
					ImGui::EndTabBar();
				}
			}
		}
		ImGui::EndChild();
		drawServerImportPopup();
	}
}
