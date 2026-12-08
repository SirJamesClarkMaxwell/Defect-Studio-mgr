#include "Core/dspch.hpp"
#include "Presentation/Panels/PhononModesPanel.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <imgui.h>

#include "Core/JobSystem/JobSystem.hpp"
#include "Core/Platform/FileDialog.hpp"
#include "Presentation/Panels/PropertyGrid.hpp"

namespace DefectStudio
{
	bool PhononModesPanel::DrawFolder(const char *id, Path &path, std::string &error, bool editable, const Path &hint)
	{
		ImGui::PushID(id);
		auto &[text, editing] = m_FolderEdits[id];
		if (!editing)
		{
			const auto label = PhononPanelSession::DirectoryLabel(path, m_Session->m_ProjectDirectory, m_Session->m_ProjectRoots);
			text.assign(label.begin(), label.end());
			text.resize(label.size() + 1024, '\0');
		}
		ImGui::SetNextItemWidth(std::max(1.0f, ImGui::GetContentRegionAvail().x -
			ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x));
		const auto hintLabel = PhononPanelSession::DirectoryLabel(hint, m_Session->m_ProjectDirectory, m_Session->m_ProjectRoots);
		ImGui::InputTextWithHint("##directory", hintLabel.c_str(), text.data(), text.size(), editable ? 0 : ImGuiInputTextFlags_ReadOnly);
		editing = ImGui::IsItemActive();
		bool changed = editable && ImGui::IsItemDeactivatedAfterEdit();
		if (changed) path = PhononPanelSession::ResolveDirectoryText(text.data(), m_Session->m_ProjectDirectory);
		ImGui::SetItemTooltip("%s", (path.Empty() ? hint : path).Utf8().c_str());
		ImGui::SameLine();
		if (ImGui::Button("..."))
		{
			const auto picked = Platform::PickFolder(path.Empty() ? hint : path);
			if (!picked) error = picked.Error().userMessage;
			else if (picked->has_value()) { path = **picked; changed = true; }
		}
		ImGui::PopID();
		return changed;
	}

	void PhononModesPanel::drawDataTab()
	{
		ZoneScopedN("Panel.PhononModesPanel.drawDataTab");
		auto &settings = m_Session->Settings();
		ImGui::TextDisabled("Katalogi obliczeń VASP tego defektu. Można je też ustawić przez PPM → Fonony w Project Tree.");
		ImGui::BeginDisabled(m_Session->IsBusy() && !m_Session->IsBatchRunning());
		{
			PropertyGrid grid("##phononInputs", PropertyGridLabelWidth({"Stałe siłowe defektu (FC)",
				"Stan podstawowy (GS)", "Stan wzbudzony (ES)", "Tryplet (opcjonalny)", "FC bulku (opcjonalny)",
				"E_es@gs (opcjonalny)", "E_gs@es (opcjonalny)"}));
			if (grid)
			{
				grid.Row("Stałe siłowe defektu (FC)");
				if (DrawFolder("fc", settings.forceConstantDirectory, m_Session->m_Error)) SetDirectory("fc", settings.forceConstantDirectory);
				grid.Row("Stan podstawowy (GS)");
				if (DrawFolder("gs", settings.groundStateDirectory, m_Session->m_Error)) SetDirectory("gs", settings.groundStateDirectory);
				grid.Row("Stan wzbudzony (ES)");
				if (DrawFolder("es", settings.excitedStateDirectory, m_Session->m_Error)) SetDirectory("es", settings.excitedStateDirectory);
				grid.Row("Tryplet (opcjonalny)");
				if (DrawFolder("triplet", settings.tripletDirectory, m_Session->m_Error)) SetDirectory("triplet", settings.tripletDirectory);
				if (!settings.tripletDirectory.Empty())
				{
					grid.Row("");
					if (ImGui::SmallButton("Usuń tryplet")) { settings.tripletDirectory = Path{}; persist(); }
					ImGui::SetItemTooltip("Wyczyść katalog trypletu; pliki zostają.");
				}
				grid.Row("FC bulku (opcjonalny)");
				if (DrawFolder("bulk", settings.bulkForceConstantDirectory, m_Session->m_Error, true)) SetDirectory("bulk", settings.bulkForceConstantDirectory);
				grid.Row("E_es@gs (opcjonalny)");
				if (DrawFolder("esAtGs", settings.excitedAtGroundDirectory, m_Session->m_Error)) persist();
				grid.Row("E_gs@es (opcjonalny)");
				if (DrawFolder("gsAtEs", settings.groundAtExcitedDirectory, m_Session->m_Error)) persist();
			}
		}
		ImGui::EndDisabled();
		ImGui::TextDisabled("FC bulku: embedding i metoda approximate_forces. E_es@gs / E_gs@es: ES w geometrii GS i GS w");
		ImGui::TextDisabled("geometrii ES - energie do wzoru ZPL i krzywizny CCD; E_gs@es jest też wejściem metody forces.");
	}

	void PhononModesPanel::drawSpectrumTab()
	{
		ZoneScopedN("Panel.PhononModesPanel.drawSpectrumTab");
		auto &settings = m_Session->Settings();
		ImGui::TextDisabled("Ustawienia widma dla wyników lokalnych i z serwera tego defektu.");
		ImGui::BeginDisabled(m_Session->IsBusy() && !m_Session->IsBatchRunning());
		{
			PropertyGrid grid("##phononSpectrum", PropertyGridLabelWidth({"Metoda HR", "HR cutoff [Å]",
				"sigma [meV]", "sigma_max [meV]", "gamma [meV]", "Katalog wyników"}));
			if (grid)
			{
				grid.Row("Metoda HR");
				if (ImGui::BeginCombo("##hrMethod", settings.hrMethod.c_str()))
				{
					for (const std::string method : {"displacements", "approximate_forces", "forces"})
					{
						const bool missing = (method == "forces" && settings.groundAtExcitedDirectory.Empty()) ||
							(method == "approximate_forces" && settings.bulkForceConstantDirectory.Empty());
						ImGui::BeginDisabled(missing);
						if (ImGui::Selectable(method.c_str(), settings.hrMethod == method)) { settings.hrMethod = method; persist(); }
						ImGui::EndDisabled();
						if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
							ImGui::SetTooltip("%s", method == "displacements" ? "Z różnicy geometrii GS/ES; wymaga FC, GS i ES." :
								method == "approximate_forces" ? "Siły harmoniczne z różnicy GS/ES; wymaga FC bulku (zakładka Dane), także bez embeddingu." :
								"Różnica sił ES - GS@ES; ustaw E_gs@es w zakładce Dane.");
					}
					ImGui::EndCombo();
				}
				grid.Row("HR cutoff [Å]");
				bool autoCutoff = !settings.hrCutoffAngstrom;
				if (ImGui::Checkbox("auto##hrCutoff", &autoCutoff))
				{
					settings.hrCutoffAngstrom = autoCutoff ? std::nullopt : std::optional<double>(6.0);
					persist();
				}
				ImGui::SetItemTooltip("Auto: bez odcięcia bez embeddingu; promień dephonopy przy embeddingu.");
				if (settings.hrCutoffAngstrom)
				{
					ImGui::SameLine();
					float cutoff = static_cast<float>(*settings.hrCutoffAngstrom);
					if (ImGui::DragFloat("##hrCutoff", &cutoff, 0.05f, 0.001f, 1000.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp))
					{
						settings.hrCutoffAngstrom = std::isfinite(cutoff) ? std::max(0.001f, cutoff) : 6.0f;
						persist();
					}
				}
				grid.Row("sigma [meV]");
				ImGui::InputDouble("##sigma", &settings.sigmaMeV, 0.0, 0.0, "%.3f");
				if (ImGui::IsItemDeactivatedAfterEdit())
				{
					if (!std::isfinite(settings.sigmaMeV) || settings.sigmaMeV <= 0.0) settings.sigmaMeV = 6.0;
					if (settings.sigmaMaxMeV) settings.sigmaMaxMeV = std::max(settings.sigmaMeV, *settings.sigmaMaxMeV);
					persist();
				}
				grid.Row("sigma_max [meV]");
				bool variableSigma = settings.sigmaMaxMeV.has_value();
				if (ImGui::Checkbox("włącz##sigmaMax", &variableSigma))
				{
					settings.sigmaMaxMeV = variableSigma ? std::optional<double>(settings.sigmaMeV) : std::nullopt;
					persist();
				}
				ImGui::SetItemTooltip("Szerokość Gaussa rośnie liniowo od sigma dla najniższego do sigma_max dla najwyższego modu.");
				if (settings.sigmaMaxMeV)
				{
					ImGui::SameLine();
					float sigmaMax = static_cast<float>(*settings.sigmaMaxMeV);
					if (ImGui::DragFloat("##sigmaMax", &sigmaMax, 0.1f, static_cast<float>(settings.sigmaMeV),
						static_cast<float>(std::max(1000.0, settings.sigmaMeV)), "%.3f", ImGuiSliderFlags_AlwaysClamp))
					{
						settings.sigmaMaxMeV = std::isfinite(sigmaMax) ? std::max(settings.sigmaMeV, static_cast<double>(sigmaMax)) : settings.sigmaMeV;
						persist();
					}
				}
				grid.Row("gamma [meV]");
				ImGui::InputDouble("##gamma", &settings.gammaMeV, 0.0, 0.0, "%.3f");
				if (ImGui::IsItemDeactivatedAfterEdit())
				{
					if (!std::isfinite(settings.gammaMeV) || settings.gammaMeV <= 0.0) settings.gammaMeV = 2.0;
					persist();
				}
				grid.Row("Katalog wyników");
				if (DrawFolder("output", settings.outputDirectory, m_Session->m_Error, true, m_Session->computationOutputPath())) persist();
			}
		}
		drawZplInputs();
		ImGui::SeparatorText("Embedding (opcjonalnie)");
		drawEmbedding();
		ImGui::EndDisabled();
		const std::string blocker = m_Session->ComputationBlocker();
		ImGui::Separator();
		ImGui::BeginDisabled(m_Session->IsBusy() || !blocker.empty());
		if (ImGui::Button("Policz lokalnie")) m_Session->SubmitComputation();
		ImGui::EndDisabled();
		ImGui::SetItemTooltip("%s", !blocker.empty() ? blocker.c_str() : m_Session->IsBusy() ? "Poczekaj na zakończenie bieżącego zadania." :
			"Policz fonony i widmo na tym komputerze; wynik trafia do zakładki Wyniki.");
		if (!blocker.empty() && !m_Session->m_PendingJob)
		{
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "%s", blocker.c_str());
		}
		ImGui::Spacing();
		drawServerJob();
		drawCcd();
		drawDispersion();
	}

	// Above the tabs, always visible: the running job and the last error.
	void PhononModesPanel::drawStatusFooter()
	{
		ZoneScopedN("Panel.PhononModesPanel.drawStatusFooter");
		if (m_Session->m_PendingJob)
		{
			const auto jobs = m_Session->m_JobSystem.lock();
			const auto snapshot = jobs ? jobs->GetJob(m_Session->m_PendingJobId) : std::nullopt;
			if (snapshot)
			{
				ImGui::ProgressBar(snapshot->totalWork > 0.0f ? snapshot->completedWork / snapshot->totalWork : 0.0f,
					ImVec2(std::max(1.0f, ImGui::GetContentRegionAvail().x - 100.0f), 0.0f), snapshot->currentMessage.c_str());
				ImGui::SameLine();
			}
			if (ImGui::Button("Anuluj"))
			{
				if (m_Session->IsBatchRunning()) m_Session->CancelBatch();
				else m_Session->cancelJob(m_Session->m_PendingJobId);
			}
			ImGui::SetItemTooltip("Przerwij bieżące obliczenie.");
		}
		if (!m_Session->m_Error.empty())
			ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", m_Session->m_Error.c_str());
		if (!m_Session->m_CcdAnalysisError.empty())
			ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", m_Session->m_CcdAnalysisError.c_str());
	}

	void PhononModesPanel::drawEmbedding()
	{
		ZoneScopedN("Panel.PhononModesPanel.drawEmbedding");
		auto &settings = m_Session->Settings();
		const auto storeMult = [&] {
			for (auto &value : m_Session->m_EmbeddingMult) value = std::max(1, value);
			settings.embeddingMult = std::format("{}x{}x{}", m_Session->m_EmbeddingMult[0], m_Session->m_EmbeddingMult[1], m_Session->m_EmbeddingMult[2]);
		};
		bool enabled = !settings.embeddingMult.empty();
		if (ImGui::Checkbox("Embedding", &enabled))
		{
			if (enabled) storeMult();
			else settings.embeddingMult.clear();
			persist();
		}
		ImGui::BeginDisabled(!enabled);
		{
			PropertyGrid grid("##phononEmbedding", PropertyGridLabelWidth({"Katalog FC bulku", "mult (N x M x K)", "dcutoff [Å]", "bcutoff [Å]"}));
			if (grid)
			{
				grid.Row("mult (N x M x K)");
				ImGui::InputInt3("##mult", m_Session->m_EmbeddingMult.data());
				if (ImGui::IsItemDeactivatedAfterEdit())
				{
					storeMult();
					persist();
				}
				for (const auto &[label, cutoff] : {std::pair{"dcutoff [Å]", std::ref(settings.dcutoffAngstrom)},
					std::pair{"bcutoff [Å]", std::ref(settings.bcutoffAngstrom)}})
				{
					grid.Row(label);
					ImGui::PushID(label);
					auto &value = cutoff.get();
					bool useDefault = !value.has_value();
					if (ImGui::Checkbox("domyślny", &useDefault))
					{
						value = useDefault ? std::nullopt : std::optional<double>(6.0);
						persist();
					}
					if (value)
					{
						ImGui::SameLine();
						ImGui::InputDouble("##cutoff", &*value, 0.0, 0.0, "%.3f");
						if (ImGui::IsItemDeactivatedAfterEdit())
						{
							if (!std::isfinite(*value) || *value <= 0.0) value = 6.0;
							persist();
						}
					}
					ImGui::PopID();
				}
			}
		}
		ImGui::EndDisabled();
		ImGui::TextDisabled("FC bulku: RMB → Fonony → Ustaw jako katalog FC bulku (embedding).");
		ImGui::TextDisabled("Czas rośnie ~N^3: 24x24x1 ~5 s, 36x36x1 ~20 s, 48x48x1 ~2 min na tym PC");
	}

}
