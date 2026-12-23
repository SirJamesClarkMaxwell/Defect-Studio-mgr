#include "Core/dspch.hpp"
#include "Presentation/Panels/DefectEnergeticsPanel.hpp"

#include <algorithm>
#include <format>
#include <imgui.h>
#include <imgui_internal.h>

namespace DefectStudio
{
	void DefectEnergeticsPanel::drawMuCombo()
	{
		ZoneScopedN("Panel.DefectEnergeticsPanel.drawMuCombo");
		const auto &sets = m_Session->m_Model.muSets;
		if (sets.empty())
			return;
		const int active = muSetIndex();
		if (m_Link)
		{
			std::string text = "μ: " + m_Link->muSet;
			for (const auto &[species, value] : sets[static_cast<std::size_t>(active)].deltaMu)
				text += std::format("   Δμ_{} = {:.3f} eV", species, value);
			ImGui::TextWrapped("%s", text.c_str());
			return;
		}
		if (m_View == View::Formation || m_View == View::Binding || m_View == View::StabilityMap)
		{
			bool own = !m_OwnMuSet.empty();
			if (ImGui::Checkbox("własny μ", &own))
				m_OwnMuSet = own ? sets[static_cast<std::size_t>(active)].name : std::string();
			ImGui::SetItemTooltip("Włączone: to okno ma własny zestaw μ (np. kopia obok z innymi warunkami).\n"
				"Wyłączone: okno pokazuje wspólny zestaw, ten sam co tabela i mapa stabilności.");
			ImGui::SameLine();
		}
		// One plot, several places: step through the user's sets (all sets when there are none).
		const auto step = [&](const int direction) {
			const int count = static_cast<int>(sets.size());
			const bool anyUser = std::any_of(sets.begin(), sets.end(), [](const auto &set) { return !set.vertex; });
			for (int k = 1; k <= count; ++k)
			{
				const int index = ((active + direction * k) % count + count) % count;
				if (!anyUser || !sets[static_cast<std::size_t>(index)].vertex)
					return chooseMuSet(index);
			}
		};
		if (ImGui::ArrowButton("##previousMu", ImGuiDir_Left))
			step(-1);
		ImGui::SetItemTooltip("Poprzedni punkt z listy");
		ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
		if (ImGui::ArrowButton("##nextMu", ImGuiDir_Right))
			step(1);
		ImGui::SetItemTooltip("Następny punkt z listy");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(-1.0f);
		if (ImGui::BeginCombo("##ActiveMu", sets[static_cast<std::size_t>(active)].name.c_str()))
		{
			for (std::size_t i = 0; i < sets.size(); ++i)
				if (ImGui::Selectable(sets[i].name.c_str(), active == static_cast<int>(i)))
					chooseMuSet(static_cast<int>(i));
			ImGui::EndCombo();
		}
		ImGui::SetItemTooltip("Zestaw μ tego okna; wspólny zestaw działa też w tabeli energii i koncentracjach bez linii μ.");
	}

	void DefectEnergeticsPanel::drawDefectFilter()
	{
		if (ImGui::Button("Defekty"))
			ImGui::OpenPopup("##DefectFilter");
		ImGui::SetItemTooltip("Które defekty rysuje to okno (każde okno osobno).");
		if (!ImGui::BeginPopup("##DefectFilter"))
			return;
		std::string previous;
		for (const auto &row : m_Session->m_Model.rows)
		{
			if (!row.included || row.defect == previous)
				continue;
			previous = row.defect;
			bool shown = !m_HiddenInView.contains(row.defect);
			if (ImGui::Checkbox(row.defect.c_str(), &shown))
			{
				if (shown)
					m_HiddenInView.erase(row.defect);
				else
					m_HiddenInView.insert(row.defect);
			}
		}
		ImGui::EndPopup();
	}

	void DefectEnergeticsPanel::drawContinuations()
	{
		ZoneScopedN("Panel.DefectEnergeticsPanel.drawContinuations");
		if (ImGui::Button("Kontynuacje"))
			ImGui::OpenPopup("##Continuations");
		if (!ImGui::BeginPopup("##Continuations"))
			return;
		const auto &model = m_Session->m_Model;
		const auto &file = *m_Session->m_File;
		auto &selected = m_Session->m_Continuations;
		const auto &set = model.muSets[static_cast<std::size_t>(muSetIndex())];
		const auto mu = AbsoluteChemicalPotentials(model.chemicalPotentials, set.deltaMu);
		const auto eligible = [&](const EnergeticsRow &row) {
			const auto state = EnergeticsRowState(file, row);
			return row.included && state && FormationEnergy(*state, model.reference, mu, 0.0).has_value();
		};
		for (std::size_t first = 0; first < model.rows.size();)
		{
			const auto &defect = model.rows[first].defect;
			std::size_t last = first, count = 0, on = 0;
			while (last < model.rows.size() && model.rows[last].defect == defect)
			{
				if (eligible(model.rows[last]))
				{
					++count;
					on += selected.contains({defect, model.rows[last].charge}) ? 1 : 0;
				}
				++last;
			}
			ImGui::PushID(defect.c_str());
			bool all = count > 0 && on == count;
			ImGui::BeginDisabled(count == 0);
			ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, on > 0 && on < count);
			if (ImGui::Checkbox("##all", &all))
				for (std::size_t i = first; i < last; ++i)
					if (eligible(model.rows[i]))
					{
						const auto key = std::pair{defect, model.rows[i].charge};
						if (on == count)
							selected.erase(key);
						else
							selected.insert(key);
					}
			ImGui::PopItemFlag();
			ImGui::EndDisabled();
			if (count == 0)
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
					ImGui::SetTooltip("Brak uwzględnionych, policzalnych stanów.");
			ImGui::SameLine();
			if (ImGui::TreeNode(defect.c_str()))
			{
				for (std::size_t i = first; i < last; ++i)
				{
					const auto &row = model.rows[i];
					const bool usable = eligible(row);
					bool onState = selected.contains({defect, row.charge});
					ImGui::BeginDisabled(!usable);
					if (ImGui::Checkbox(std::format("q = {:+d}", row.charge).c_str(), &onState))
					{
						const auto key = std::pair{defect, row.charge};
						if (onState)
							selected.insert(key);
						else
							selected.erase(key);
					}
					ImGui::EndDisabled();
					if (!usable)
						if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
							ImGui::SetTooltip("%s", !row.included ? "Stan wykluczony z obliczeń."
								: !row.problems.empty() ? row.problems.front().c_str() : "Brak energii lub referencji μ.");
				}
				ImGui::TreePop();
			}
			ImGui::PopID();
			first = last;
		}
		ImGui::EndPopup();
	}
} // namespace DefectStudio
