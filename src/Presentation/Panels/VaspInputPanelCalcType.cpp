#include "Core/dspch.hpp"

#include <algorithm>

#include <imgui.h>

#include "Presentation/Panels/VaspInputPanel.hpp"

namespace DefectStudio
{
	namespace
	{
		[[nodiscard]] std::string TypeTooltip(const Vasp::IncarCalcType &type)
		{
			std::string tip = type.description;
			if (!type.required.empty())
				tip += "\n\nWymagane:";
			for (const Vasp::IncarRequirement &requirement : type.required)
				tip += "\n  " + requirement.tag + (requirement.rule == "*" ? " (dowolna wartość)" : ": " + requirement.rule);
			return tip;
		}
	} // namespace

	const Vasp::IncarCalcType *VaspInputPanel::currentCalcType() const
	{
		const std::optional<std::string> id = m_Incar.GetMarker(Vasp::CalcTypeMarkerKey);
		if (!id)
			return nullptr;
		for (const Vasp::IncarCalcType &type : m_CalcTypes)
			if (!type.addon && type.id == *id)
				return &type;
		return nullptr;
	}

	std::vector<const Vasp::IncarCalcType *> VaspInputPanel::activeCalcTypes() const
	{
		std::vector<const Vasp::IncarCalcType *> active;
		if (const Vasp::IncarCalcType *type = currentCalcType())
			active.push_back(type);
		for (const std::string &id : Vasp::ActiveAddons(m_Incar))
			for (const Vasp::IncarCalcType &addon : m_CalcTypes)
				if (addon.addon && addon.id == id)
					active.push_back(&addon);
		return active;
	}

	void VaspInputPanel::incarEdited()
	{
		m_RawIncar = m_Incar.Serialize();
		revalidate();
	}

	void VaspInputPanel::drawCalcType()
	{
		const std::optional<std::string> marker = m_Incar.GetMarker(Vasp::CalcTypeMarkerKey);
		const Vasp::IncarCalcType *current = currentCalcType();
		const std::string preview = current ? current->name : marker ? *marker + " (nieznany)" : "nieokreślony";

		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted("Typ obliczeń:");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(180.0f);
		if (ImGui::BeginCombo("##calcType", preview.c_str()))
		{
			if (ImGui::Selectable("nieokreślony", !marker.has_value()))
			{
				m_Incar.SetMarker(Vasp::CalcTypeMarkerKey, "");
				incarEdited();
			}
			for (const Vasp::IncarCalcType &type : m_CalcTypes)
			{
				if (type.addon)
					continue;
				if (ImGui::Selectable(type.name.c_str(), current == &type))
				{
					m_Incar.SetMarker(Vasp::CalcTypeMarkerKey, type.id);
					incarEdited();
				}
				ImGui::SetItemTooltip("%s", TypeTooltip(type).c_str());
			}
			ImGui::EndCombo();
		}
		ImGui::SetItemTooltip("Zapisywany w INCAR jako komentarz \"# DefectStudio: typ = …\" (VASP go pomija).\n"
							  "Typ sprawdza wymagane tagi. Typy: install/app/data/vasp/calc_types.yaml.");

		if (!marker)
		{
			if (const Vasp::IncarCalcType *guess = Vasp::GuessCalcType(m_Incar, m_CalcTypes))
			{
				ImGui::SameLine();
				ImGui::TextDisabled("pasuje: %s", guess->name.c_str());
				ImGui::SameLine();
				if (ImGui::SmallButton("Ustaw"))
				{
					m_Incar.SetMarker(Vasp::CalcTypeMarkerKey, guess->id);
					incarEdited();
				}
			}
		}
		drawFillRequired();
		// Addons on their own line: type name + guess + addons overflowed a half-screen panel (GUI check 2026-12-09).
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted("Dodatki:");
		drawAddons();
	}

	void VaspInputPanel::drawFillRequired()
	{
		const std::vector<const Vasp::IncarCalcType *> active = activeCalcTypes();
		if (active.empty())
			return;
		std::string unmet;
		for (const Vasp::IncarCalcType *type : active)
			for (const Vasp::IncarProblem &problem : Vasp::CheckCalcType(m_Incar, *type))
				unmet += "\n  " + problem.tag + ": " + problem.message;
		ImGui::SameLine();
		ImGui::BeginDisabled(unmet.empty());
		if (ImGui::SmallButton("Uzupełnij"))
		{
			for (const Vasp::IncarCalcType *type : active)
				Vasp::FillRequiredFromTemplate(m_Incar, *type);
			incarEdited();
		}
		ImGui::EndDisabled();
		ImGui::SetItemTooltip(unmet.empty() ? "Wszystkie wymagane tagi typu i dodatków są spełnione."
			: ("Wpisz wartości z szablonów. Tagi bez wartości w szablonie (np. FERWE/FERDO) trzeba wpisać ręcznie.\n" + unmet).c_str());
	}

	void VaspInputPanel::drawAddons()
	{
		const std::vector<std::string> ids = Vasp::ActiveAddons(m_Incar);
		for (const Vasp::IncarCalcType &addon : m_CalcTypes)
		{
			if (!addon.addon)
				continue;
			bool on = std::find(ids.begin(), ids.end(), addon.id) != ids.end();
			ImGui::SameLine();
			if (ImGui::Checkbox((addon.name + "##addon").c_str(), &on))
			{
				Vasp::SetAddon(m_Incar, m_CalcTypes, addon.id, on);
				incarEdited();
			}
			ImGui::SetItemTooltip("%s%s", TypeTooltip(addon).c_str(),
				addon.group.empty() ? "" : ("\n\nWyklucza inne z grupy '" + addon.group + "'.").c_str());
		}
	}

	void VaspInputPanel::drawTemplates()
	{
		// A menu, not a row of buttons: the type list grows (calc_types.yaml is meant to be extended).
		ImGui::SameLine();
		if (ImGui::SmallButton("Szablon…"))
			ImGui::OpenPopup("##templates");
		ImGui::SetItemTooltip("Wpisz tagi z szablonu typu lub dodatku (wartości zostają do edycji).");
		if (!ImGui::BeginPopup("##templates"))
			return;
		// Types first, then addons, whatever the order in the YAML files.
		std::vector<const Vasp::IncarCalcType *> entries;
		for (const bool addons : {false, true})
			for (const Vasp::IncarCalcType &type : m_CalcTypes)
				if (type.addon == addons)
					entries.push_back(&type);
		for (std::size_t index = 0; index < entries.size(); ++index)
		{
			const Vasp::IncarCalcType &type = *entries[index];
			if (type.addon && (index == 0 || !entries[index - 1]->addon))
				ImGui::SeparatorText("Dodatki");
			if (ImGui::Selectable((type.name + "##template").c_str()))
			{
				for (const auto &[tag, value] : type.templateTags)
					m_Incar.Set(tag, value);
				if (type.addon)
					Vasp::SetAddon(m_Incar, m_CalcTypes, type.id, true);
				else
					m_Incar.SetMarker(Vasp::CalcTypeMarkerKey, type.id);
				incarEdited();
			}
			if (ImGui::IsItemHovered())
			{
				std::string tip = TypeTooltip(type) + "\n\nWpisuje:";
				for (const auto &[tag, value] : type.templateTags)
					tip += "\n  " + tag + " = " + value;
				tip += type.addon ? "\n\ni włącza dodatek." : "\n\ni ustawia typ obliczeń.";
				ImGui::SetTooltip("%s", tip.c_str());
			}
		}
		ImGui::EndPopup();
	}
} // namespace DefectStudio
