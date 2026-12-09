// "Komórka z bulku" section of the Komórka panel (task 129): primitive / conventional cell of the focused
// structure through puntukas Symmetry (spglib), opened as a NEW window - the source structure is never edited.
#include "Core/dspch.hpp"

#include "Presentation/Panels/CellPanel.hpp"

#include <format>

#include <imgui.h>

#include "Core/JobSystem/JobSystem.hpp"
#include "Domain/DomainLayer.hpp"
#include "Renderer/OpenCrystalStructureAsWindow.hpp"
#include "Renderer/RendererLayer.hpp"
#include "ScientificRuntime/Python/StandardizeCellJob.hpp"

namespace DefectStudio
{
	void CellPanel::drawStandardize(const CrystalStructure &structure)
	{
		ImGui::SeparatorText("Komórka z bulku");
		const bool busy = m_StandardizeJob != nullptr;
		const bool canSubmit = !busy && !m_JobSystem.expired() && !structure.atoms.empty();
		ImGui::BeginDisabled(!canSubmit);
		const bool primitive = ImGui::Button("Prymitywna");
		ImGui::SetItemTooltip("%s", canSubmit ? "Najmniejsza komórka (spglib find_primitive) - do fononów i embeddingu.\n"
												"Otwiera się w nowym oknie; ta struktura zostaje bez zmian."
			: busy ? "Poprzednie wyznaczanie komórki jeszcze trwa." : "Struktura bez atomów albo brak systemu zadań.");
		ImGui::SameLine();
		const bool conventional = ImGui::Button("Konwencjonalna");
		ImGui::SetItemTooltip("%s", canSubmit ? "Komórka standardowa (spglib standardize_cell), np. sześcienna dla diamentu.\n"
												"Otwiera się w nowym oknie; ta struktura zostaje bez zmian."
			: busy ? "Poprzednie wyznaczanie komórki jeszcze trwa." : "Struktura bez atomów albo brak systemu zadań.");
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::SetNextItemWidth(90.0f);
		ImGui::DragFloat("symprec [Å]", &m_Symprec, 0.0005f, 1e-5f, 0.5f, "%.4f", ImGuiSliderFlags_Logarithmic);
		ImGui::SetItemTooltip("Tolerancja spglib: większa dla struktur po relaksacji (szum pozycji).");
		if (busy)
			ImGui::TextDisabled("spglib pracuje…");
		if (!primitive && !conventional)
			return;
		const auto jobSystem = m_JobSystem.lock();
		m_StandardizeJob = CreateRef<StandardizeCellJob>(structure,
			primitive ? CellStandardization::Primitive : CellStandardization::Conventional, m_Symprec);
		m_StandardizeJobId = jobSystem->Submit(m_StandardizeJob, JobPriority::High);
		m_Status.clear();
	}

	void CellPanel::pollStandardize()
	{
		if (m_StandardizeJob == nullptr)
			return;
		const auto jobSystem = m_JobSystem.lock();
		const std::optional<JobSnapshot> snapshot = jobSystem ? jobSystem->GetJob(m_StandardizeJobId) : std::nullopt;
		if (snapshot.has_value() && (snapshot->status == JobStatus::Queued || snapshot->status == JobStatus::Running))
			return;
		const Ref<StandardizeCellJob> job = std::move(m_StandardizeJob);
		m_StandardizeJob.reset();
		m_StandardizeJobId = 0;
		const auto domain = m_Domain.lock();
		if (!job->GetResult().has_value() || !domain)
		{
			m_Status = snapshot.has_value() && !snapshot->errorMessage.empty() ? snapshot->errorMessage
																			   : "Wyznaczenie komórki nie powiodło się.";
			return;
		}
		const StandardizedCell &cell = *job->GetResult();
		const char *kind = job->GetKind() == CellStandardization::Primitive ? "prymitywna" : "konwencjonalna";
		const std::string name = std::format("{} ({}, {})", cell.structure.name.empty() ? "Komórka" : cell.structure.name,
			kind, cell.spacegroup);
		OpenCrystalStructureAsWindow(cell.structure, name, *domain, m_Layer, m_Elements, m_Styles);
		m_Status = std::format("Komórka {}: {} atomów, {} - otwarta w nowym oknie.", kind, cell.structure.atoms.size(),
			cell.spacegroup);
	}
} // namespace DefectStudio
