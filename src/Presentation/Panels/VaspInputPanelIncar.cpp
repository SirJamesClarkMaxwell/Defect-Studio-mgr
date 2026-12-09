#include "Core/dspch.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <map>
#include <utility>

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "Presentation/Panels/VaspInputPanel.hpp"

namespace DefectStudio
{
	namespace
	{
		struct IncarPreset
		{
			const char *name;
			const char *description;
			std::vector<std::pair<const char *, const char *>> tags;
		};

		// Starting points, not recipes: every value stays editable after applying.
		const std::array<IncarPreset, 7> &Presets()
		{
			static const std::array<IncarPreset, 7> presets{{
				{"Relaksacja", "Pozycje jonów, CG, siły 0.01 eV/Å, Gauss 0.05 eV.",
					{{"IBRION", "2"}, {"NSW", "200"}, {"ISIF", "2"}, {"EDIFF", "1E-6"}, {"EDIFFG", "-0.01"}, {"ISMEAR", "0"},
						{"SIGMA", "0.05"}, {"LWAVE", ".FALSE."}, {"LCHARG", ".FALSE."}}},
				{"SCF", "Jedno obliczenie samouzgodnione, zapis CHGCAR.",
					{{"NSW", "0"}, {"IBRION", "-1"}, {"EDIFF", "1E-6"}, {"ISMEAR", "0"}, {"SIGMA", "0.05"}, {"LCHARG", ".TRUE."}}},
				{"DOS", "Nie-SCF z CHGCAR, tetraedry, rzutowany DOS.",
					{{"ICHARG", "11"}, {"NSW", "0"}, {"IBRION", "-1"}, {"ISMEAR", "-5"}, {"NEDOS", "3000"}, {"LORBIT", "11"},
						{"LCHARG", ".FALSE."}}},
				{"HSE06", "Funkcjonał hybrydowy HSE06 (AEXX do dostrojenia pod przerwę).",
					{{"LHFCALC", ".TRUE."}, {"HFSCREEN", "0.2"}, {"AEXX", "0.25"}, {"ALGO", "All"}, {"PRECFOCK", "Fast"}}},
				{"LOCPOT / FNV", "Potencjał elektrostatyczny do poprawki FNV (LVHAR).",
					{{"LVHAR", ".TRUE."}, {"NSW", "0"}, {"IBRION", "-1"}}},
				{"NEB (VTST)", "Climbing-image NEB z optymalizatorem VTST (obrazy w 01..N).",
					{{"IMAGES", "5"}, {"SPRING", "-5"}, {"LCLIMB", ".TRUE."}, {"IBRION", "3"}, {"POTIM", "0"}, {"IOPT", "1"},
						{"NSW", "200"}, {"EDIFFG", "-0.03"}}},
				{"Fonony FD", "Jedno SCF na wychylenie (phonopy/dephonopy): ciasne EDIFF, dokładne siły.",
					{{"NSW", "0"}, {"IBRION", "-1"}, {"EDIFF", "1E-8"}, {"PREC", "Accurate"}, {"ADDGRID", ".TRUE."}, {"LREAL", ".FALSE."},
						{"ISMEAR", "0"}, {"SIGMA", "0.01"}, {"LWAVE", ".FALSE."}, {"LCHARG", ".FALSE."}}},
			}};
			return presets;
		}

		[[nodiscard]] bool ContainsNoCase(std::string_view text, std::string_view needle)
		{
			return Vasp::ToUpperAscii(text).find(Vasp::ToUpperAscii(needle)) != std::string::npos;
		}

		[[nodiscard]] std::string InitialValue(const Vasp::IncarTagInfo &info)
		{
			if (info.type == Vasp::IncarTagType::Bool)
				return ".TRUE.";
			if (!Vasp::CheckIncarValue(info, info.defaultValue))
				return info.defaultValue;
			return info.allowed.empty() ? std::string{} : info.allowed.front();
		}

		const ImVec4 kChanged(1.0f, 0.85f, 0.35f, 1.0f);
		const ImVec4 kAdded(0.45f, 0.9f, 0.45f, 1.0f);
		const ImVec4 kError(1.0f, 0.4f, 0.4f, 1.0f);
		const ImVec4 kWarning(1.0f, 0.7f, 0.3f, 1.0f);
	} // namespace

	void VaspInputPanel::drawIncarTab()
	{
		ImGui::TextUnformatted("Preset:");
		for (const IncarPreset &preset : Presets())
		{
			ImGui::SameLine();
			if (ImGui::SmallButton(preset.name))
			{
				for (const auto &[tag, value] : preset.tags)
					m_Incar.Set(tag, value);
				m_RawIncar = m_Incar.Serialize();
				revalidate();
			}
			if (ImGui::IsItemHovered())
			{
				std::string tip = std::string(preset.description) + "\n";
				for (const auto &[tag, value] : preset.tags)
					tip += std::string("\n") + tag + " = " + value;
				ImGui::SetTooltip("%s", tip.c_str());
			}
		}

		if (!m_TagsError.empty())
			ImGui::TextColored(kError, "Baza tagów: %s", m_TagsError.c_str());
		if (!m_Problems.empty() && ImGui::TreeNodeEx("##Problems", ImGuiTreeNodeFlags_DefaultOpen, "Problemy (%zu)", m_Problems.size()))
		{
			for (const Vasp::IncarProblem &problem : m_Problems)
				ImGui::TextColored(problem.severity == Vasp::IncarProblem::Severity::Error ? kError : kWarning, "%s%s%s",
					problem.tag.c_str(), problem.tag.empty() ? "" : ": ", problem.message.c_str());
			ImGui::TreePop();
		}

		if (ImGui::Checkbox("Tekst", &m_ShowRawIncar) && m_ShowRawIncar)
			m_RawIncar = m_Incar.Serialize();
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("Surowy INCAR. Zmiany tu i w formularzu to ten sam dokument.");
		if (m_ShowRawIncar)
		{
			if (ImGui::InputTextMultiline("##IncarRaw", &m_RawIncar, ImVec2(-1.0f, -1.0f)))
			{
				m_Incar = Vasp::IncarDocument::Parse(m_RawIncar);
				revalidate();
			}
			return;
		}
		drawAddTag();
		drawIncarTags();
	}

	void VaspInputPanel::drawIncarTags()
	{
		// First occurrence of each tag, grouped by database category; VASP ignores later duplicates.
		std::map<std::string, std::vector<Vasp::IncarDocument::Assignment>> byCategory;
		std::vector<std::string> seen;
		for (const auto &assignment : m_Incar.Assignments())
		{
			if (std::find(seen.begin(), seen.end(), assignment.tag) != seen.end())
				continue;
			seen.push_back(assignment.tag);
			const auto info = m_Tags.find(assignment.tag);
			byCategory[info == m_Tags.end() ? std::string("Nieznane") : info->second.category].push_back(assignment);
		}

		std::string removeTag;
		bool edited = false;
		for (const auto &[category, assignments] : byCategory)
		{
			if (!ImGui::CollapsingHeader(category.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
				continue;
			if (!ImGui::BeginTable(category.c_str(), 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit))
				continue;
			ImGui::TableSetupColumn("Tag", ImGuiTableColumnFlags_WidthFixed, 130.0f);
			ImGui::TableSetupColumn("Wartość", ImGuiTableColumnFlags_WidthStretch);
			ImGui::TableSetupColumn("Domyślnie", ImGuiTableColumnFlags_WidthFixed, 150.0f);
			ImGui::TableSetupColumn("##Remove", ImGuiTableColumnFlags_WidthFixed, 20.0f);
			for (const auto &assignment : assignments)
			{
				const auto infoIt = m_Tags.find(assignment.tag);
				const Vasp::IncarTagInfo *info = infoIt == m_Tags.end() ? nullptr : &infoIt->second;
				const std::optional<std::string> onDisk = m_DiskIncarDocument.Get(assignment.tag);
				const auto problem = std::find_if(m_Problems.begin(), m_Problems.end(),
					[&](const Vasp::IncarProblem &p) { return p.tag == assignment.tag; });
				ImGui::PushID(assignment.tag.c_str());
				ImGui::TableNextRow();

				ImGui::TableNextColumn();
				const ImVec4 colour = !onDisk ? kAdded : *onDisk != assignment.value ? kChanged : ImGui::GetStyleColorVec4(ImGuiCol_Text);
				ImGui::TextColored(colour, "%s", assignment.tag.c_str());
				if (ImGui::IsItemHovered())
				{
					std::string tip = info != nullptr ? info->description : std::string("Brak w bazie tagów.");
					if (onDisk && *onDisk != assignment.value)
						tip += "\nNa dysku: " + *onDisk;
					else if (!onDisk)
						tip += "\nNowy tag (nie ma go na dysku).";
					ImGui::SetTooltip("%s", tip.c_str());
				}
				if (problem != m_Problems.end())
				{
					ImGui::SameLine();
					ImGui::TextColored(problem->severity == Vasp::IncarProblem::Severity::Error ? kError : kWarning, "(!)");
					if (ImGui::IsItemHovered())
						ImGui::SetTooltip("%s", problem->message.c_str());
				}

				ImGui::TableNextColumn();
				ImGui::SetNextItemWidth(-1.0f);
				std::string value = assignment.value;
				bool changed = false;
				if (info != nullptr && info->type == Vasp::IncarTagType::Bool && Vasp::ParseIncarBool(value))
				{
					bool on = *Vasp::ParseIncarBool(value);
					if (ImGui::Checkbox("##Value", &on))
					{
						value = on ? ".TRUE." : ".FALSE.";
						changed = true;
					}
				}
				else if (info != nullptr && !info->allowed.empty())
				{
					if (ImGui::BeginCombo("##Value", value.c_str()))
					{
						for (const std::string &allowed : info->allowed)
							if (ImGui::Selectable(allowed.c_str(), Vasp::ToUpperAscii(value) == allowed))
							{
								value = allowed;
								changed = true;
							}
						ImGui::EndCombo();
					}
				}
				else
					changed = ImGui::InputText("##Value", &value);
				if (info != nullptr && !info->unit.empty() && ImGui::IsItemHovered())
					ImGui::SetTooltip("%s", info->unit.c_str());
				if (changed)
				{
					m_Incar.Set(assignment.tag, value);
					edited = true;
				}

				ImGui::TableNextColumn();
				if (info != nullptr)
				{
					ImGui::TextDisabled("%s", info->defaultValue.c_str());
					if (ImGui::IsItemHovered())
						ImGui::SetTooltip("Domyślnie: %s%s%s", info->defaultValue.c_str(), info->unit.empty() ? "" : " ",
							info->unit.c_str());
				}
				ImGui::TableNextColumn();
				if (ImGui::SmallButton("x"))
					removeTag = assignment.tag;
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("Usuń %s (wszystkie wystąpienia).", assignment.tag.c_str());
				ImGui::PopID();
			}
			ImGui::EndTable();
		}

		std::string removed;
		for (const auto &assignment : m_DiskIncarDocument.Assignments())
			if (!m_Incar.Has(assignment.tag) && removed.find(assignment.tag) == std::string::npos)
				removed += (removed.empty() ? "" : ", ") + assignment.tag;
		if (!removed.empty())
			ImGui::TextDisabled("Usunięte względem dysku: %s", removed.c_str());

		if (!removeTag.empty())
		{
			m_Incar.Remove(removeTag);
			edited = true;
		}
		if (edited)
		{
			m_RawIncar = m_Incar.Serialize();
			revalidate();
		}
	}

	void VaspInputPanel::drawAddTag()
	{
		ImGui::SetNextItemWidth(260.0f);
		ImGui::InputTextWithHint("##AddTag", "Dodaj tag (nazwa lub opis)...", &m_AddTagFilter);
		if (m_AddTagFilter.empty())
			return;
		const std::string wanted = Vasp::ToUpperAscii(m_AddTagFilter);
		std::string add;
		std::string value;
		int shown = 0;
		for (const auto &[tag, info] : m_Tags)
		{
			if (shown >= 12 || m_Incar.Has(tag) || !(ContainsNoCase(tag, wanted) || ContainsNoCase(info.description, m_AddTagFilter)))
				continue;
			++shown;
			if (ImGui::Selectable(std::format("{}  - {}", tag, info.description).c_str()))
			{
				add = tag;
				value = InitialValue(info);
			}
		}
		const bool plainWord = wanted.find_first_of(" \t=") == std::string::npos;
		if (plainWord && !m_Tags.contains(wanted) && !m_Incar.Has(wanted) && ImGui::SmallButton(std::format("Dodaj {} (spoza bazy)", wanted).c_str()))
			add = wanted;
		if (add.empty())
			return;
		m_Incar.Set(add, value);
		m_AddTagFilter.clear();
		m_RawIncar = m_Incar.Serialize();
		revalidate();
	}
} // namespace DefectStudio
