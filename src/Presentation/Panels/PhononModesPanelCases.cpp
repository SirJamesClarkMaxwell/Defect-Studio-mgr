#include "Core/dspch.hpp"
#include "Presentation/Panels/PhononPanelSession.hpp"

#include <imgui.h>
#include <algorithm>
#include <format>

namespace DefectStudio
{
	void DrawPhononDefectFolderButton(PhononPanelSession &session);
	void DrawPhononDefectFolderRoots(PhononPanelSession &session);

	namespace
	{
		std::string_view RunStatus(PhononCaseStatus status)
		{
			switch (status)
			{
				case PhononCaseStatus::Queued: return "w kolejce";
				case PhononCaseStatus::Running: return "liczy…";
				case PhononCaseStatus::Done: return "gotowe";
				case PhononCaseStatus::Failed: return "błąd";
				case PhononCaseStatus::Cancelled: return "anulowano";
				case PhononCaseStatus::Idle: break;
			}
			return {};
		}

		// Set-or-not only: an exists() per input per frame would stall on a mounted cluster drive.
		void InputTag(const char *label, const Path &path, const char *tooltip)
		{
			if (path.Empty()) ImGui::TextDisabled("%s", label);
			else ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.45f, 1.0f), "%s", label);
			ImGui::SetItemTooltip("%s: %s", tooltip, path.Empty() ? "nie ustawiono (zakładka Dane)" : path.Utf8().c_str());
		}
	}

	void DrawPhononCaseList(PhononPanelSession &session, const std::vector<PhononCase> &cases)
	{
		std::string activate, duplicate, remove, renameId, rename, hideId, importId;
		bool hide = false;
		const float listHeight = std::max(4.0f * ImGui::GetFrameHeightWithSpacing(),
			ImGui::GetContentRegionAvail().y - 5.0f * ImGui::GetFrameHeightWithSpacing());
		if (ImGui::BeginTable("##cases", 2, ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp, ImVec2(0.0f, listHeight)))
		{
			ImGui::TableSetupColumn("##compute", ImGuiTableColumnFlags_WidthFixed);
			ImGui::TableSetupColumn("##defect");
			const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !ImGui::IsAnyItemActive();
			bool hiddenSeparator = false;
			for (std::size_t index = 0; index < cases.size(); ++index)
			{
				const auto &item = cases[index];
				if (item.hidden && !hiddenSeparator)
				{
					hiddenSeparator = true;
					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(1);
					ImGui::SeparatorText("ukryte");
				}
				ImGui::PushID(item.id.c_str());
				if (item.hidden) ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.45f);
				ImGui::TableNextRow();
				if (!item.hidden && item.id == session.ActiveCaseId())
				{
					const auto accent = ImGui::GetColorU32(ImGuiCol_CheckMark, 0.35f);
					ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, accent);
					ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, accent);
					// Up/Down walks the visible defects while the list has focus.
					if (focused)
					{
						const auto step = ImGui::IsKeyPressed(ImGuiKey_UpArrow) ? -1 : ImGui::IsKeyPressed(ImGuiKey_DownArrow) ? 1 : 0;
						const auto next = static_cast<std::ptrdiff_t>(index) + step;
						if (step != 0 && next >= 0 && next < static_cast<std::ptrdiff_t>(cases.size()) && !cases[next].hidden)
							activate = cases[next].id;
					}
				}
				ImGui::TableSetColumnIndex(0);
				bool checked = session.CaseChecked(item.id);
				ImGui::BeginDisabled(item.hidden);
				if (ImGui::Checkbox("##compute", &checked)) session.SetCaseChecked(item.id, checked);
				ImGui::EndDisabled();
				ImGui::SetItemTooltip("%s", item.hidden ? "Pokaż defekt, aby uwzględnić go w obliczeniach." :
					"Zaznacz do „Policz zaznaczone” (dół listy). Wybór obowiązuje w tej sesji.");
				ImGui::TableSetColumnIndex(1);
				const auto start = ImGui::GetCursorPos();
				if (ImGui::Selectable("##defect", false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap,
					ImVec2(0.0f, 2.0f * ImGui::GetTextLineHeightWithSpacing()))) activate = item.id;
				ImGui::SetItemTooltip("Pokaż ten defekt: dane, widmo, wyniki i eksperyment po prawej. PPM: opcje.");
				if (ImGui::BeginPopupContextItem("##caseActions"))
				{
					ImGui::TextUnformatted("Zmień nazwę");
					std::vector<char> text(item.name.begin(), item.name.end());
					text.resize(text.size() + 1024, '\0');
					if (ImGui::InputText("##name", text.data(), text.size()))
					{
						renameId = item.id;
						rename = text.data();
					}
					ImGui::SetItemTooltip("Nazwa defektu na liście, w legendach i w tytule jego okna.");
					if (ImGui::MenuItem("Duplikuj")) duplicate = item.id;
					ImGui::SetItemTooltip("Kopia ustawień bez przypiętych wyników i nadpisań katalogów wynikowych.");
					if (ImGui::MenuItem(item.hidden ? "Pokaż" : "Ukryj")) { hideId = item.id; hide = !item.hidden; }
					ImGui::SetItemTooltip("Zostaje na liście (przygaszony, na dole), poza wykresami, porównaniem i eksportem.");
					if (ImGui::MenuItem("Usuń z listy")) remove = item.id;
					ImGui::SetItemTooltip("Pliki zostają. Usuwa tylko defekt i przypięcia na tej liście.");
					ImGui::EndPopup();
				}
				ImGui::SetCursorPos(start);
				ImGui::TextUnformatted(item.name.c_str());
				const auto &settings = item.id == session.ActiveCaseId() ? static_cast<const PhononCaseSettings &>(session.Settings()) : item.settings;
				InputTag("GS", settings.groundStateDirectory, "Stan podstawowy");
				ImGui::SameLine(); InputTag("ES", settings.excitedStateDirectory, "Stan wzbudzony");
				ImGui::SameLine(); InputTag("FC", settings.forceConstantDirectory, "Stałe siłowe defektu");
				ImGui::SameLine(); ImGui::TextDisabled("· %zu wyn.", item.datasets.size());
				ImGui::SetItemTooltip("Wyniki przypięte do defektu (zakładka Wyniki).");
				if (const auto result = session.CachedCaseResult(item.id))
				{
					ImGui::SameLine(); ImGui::TextDisabled("· S %.3f", result->get().sTotal);
					ImGui::SetItemTooltip("Huang–Rhys S wczytanego wyniku.");
				}
				const auto &run = session.CaseRun(item.id);
				if (const auto status = RunStatus(run.status); !status.empty())
				{
					ImGui::SameLine(); ImGui::TextDisabled("· %s", status.data());
					if (!run.message.empty()) ImGui::SetItemTooltip("%s", run.message.c_str());
				}
				const auto &newResults = session.NewServerResults(item.id);
				if (!newResults.empty())
				{
					ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "%zu nowych z serwera", newResults.size());
					if (ImGui::BeginItemTooltip())
					{
						for (const auto &entry : newResults)
							ImGui::Text("%dx%dx%d / %s%s\n%s", entry.result.supercell[0], entry.result.supercell[1], entry.result.supercell[2],
								entry.result.variant.c_str(), entry.updated ? " (zaktualizowane na serwerze)" : "", entry.result.hrDirectory.Utf8().c_str());
						ImGui::EndTooltip();
					}
					ImGui::SameLine();
					ImGui::BeginDisabled(session.IsBusy() || session.m_ProjectDirectory.Empty());
					if (ImGui::SmallButton("Wczytaj")) importId = item.id;
					ImGui::EndDisabled();
					ImGui::SetItemTooltip("%s", session.IsBusy() ? "Poczekaj na zakończenie bieżącego zadania." :
						session.m_ProjectDirectory.Empty() ? "Otwórz projekt przed importem." : "Wczytaj nowe i zaktualizowane wyniki do tego defektu.");
				}
				if (item.hidden) ImGui::PopStyleVar();
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
		// Release list references before changing the list or loading another result.
		if (!renameId.empty()) session.RenameCase(renameId, std::move(rename));
		if (!hideId.empty()) session.SetCaseHidden(hideId, hide);
		if (!importId.empty()) session.ImportNewServerResults(importId);
		if (!remove.empty()) session.RemoveCase(remove);
		else if (!duplicate.empty()) (void)session.DuplicateCase(duplicate);
		else if (!activate.empty() && importId.empty() && hideId.empty()) (void)session.ActivateCase(activate);
	}

	void DrawPhononBatch(PhononPanelSession &session)
	{
		std::vector<std::string> checked;
		for (const auto &item : session.Cases())
			if (session.CaseChecked(item.id)) checked.push_back(item.id);
		const std::string reason = session.IsBatchRunning() ? "Kolejka już działa." :
			session.IsBusy() ? "Poczekaj na zakończenie bieżącego zadania." :
			checked.empty() ? "Zaznacz defekty do obliczenia (pole wyboru przy nazwie)." :
			!session.m_BatchPhonons && !session.m_BatchCcdAnalysis ? "Wybierz co najmniej jeden krok (PPM na przycisku)." : "";
		ImGui::BeginDisabled(!reason.empty());
		if (ImGui::Button(std::format("Policz zaznaczone ({})", checked.size()).c_str()))
		{
			std::vector<PhononBatchStep> steps;
			if (session.m_BatchPhonons) steps.push_back(PhononBatchStep::Phonons);
			if (session.m_BatchCcdAnalysis) steps.push_back(PhononBatchStep::CcdAnalysis);
			session.StartBatch(std::move(checked), std::move(steps));
		}
		ImGui::EndDisabled();
		ImGui::SetItemTooltip("%s", !reason.empty() ? reason.c_str() :
			"Policz lokalnie zaznaczone widoczne defekty, każdy ze swoimi ustawieniami. PPM: kroki.");
		if (ImGui::BeginPopupContextItem("##batchSteps"))
		{
			ImGui::BeginDisabled(session.IsBatchRunning());
			ImGui::Checkbox("fonony", &session.m_BatchPhonons);
			ImGui::SetItemTooltip("Policz fonony i widma dla zaznaczonych defektów.");
			ImGui::Checkbox("analiza CCD", &session.m_BatchCcdAnalysis);
			ImGui::SetItemTooltip("Uruchom analizę CCD dla zaznaczonych defektów.");
			ImGui::EndDisabled();
			ImGui::EndPopup();
		}
		if (session.IsBatchRunning())
		{
			const auto [done, total] = session.BatchProgress();
			ImGui::SameLine();
			if (ImGui::SmallButton("Anuluj##batch")) session.CancelBatch();
			ImGui::SetItemTooltip("Zatrzymaj kolejkę; skończone defekty zostają.");
			const auto label = std::format("{} / {}", done, total);
			ImGui::ProgressBar(total ? static_cast<float>(done) / static_cast<float>(total) : 0.0f, ImVec2(-1.0f, 0.0f), label.c_str());
		}
	}

	// Left column of the Phonons window: one entry per defect (= PhononCase), batch run, add buttons.
	// With no defects only the add buttons (the window's empty state).
	void DrawPhononCases(PhononPanelSession &session)
	{
		auto cases = session.Cases();
		std::stable_sort(cases.begin(), cases.end(), [](const auto &a, const auto &b) { return a.hidden < b.hidden; });
		if (!cases.empty())
		{
			DrawPhononCaseList(session, cases);
			DrawPhononBatch(session);
		}
		DrawPhononDefectFolderButton(session);
		ImGui::SameLine();
		if (ImGui::Button("+ Pusty")) (void)session.AddCase({});
		ImGui::SetItemTooltip("Dodaj pusty defekt; katalogi ustawisz w zakładce Dane.");
		if (session.HasUnattachedCaseDatasets())
		{
			ImGui::SameLine();
			if (ImGui::Button("+ Z wyników")) (void)session.CreateCasesFromDatasets();
			ImGui::SetItemTooltip("Utwórz defekty z nieprzypiętych wyników, grupując je według pary GS/ES z pochodzenia danych.");
		}
		DrawPhononDefectFolderRoots(session);
	}
}
