#include "Core/dspch.hpp"

#include "Presentation/Panels/ScriptsPanel.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <format>

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "IO/TextFileIO.hpp"

namespace DefectStudio
{
	namespace
	{
		// File stem from the chain name: ASCII letters/digits, everything else '_'.
		[[nodiscard]] std::string Slug(const std::string &name)
		{
			std::string slug;
			for (const unsigned char c : name)
				slug += std::isalnum(c) && c < 128 ? static_cast<char>(std::tolower(c)) : '_';
			slug.erase(std::unique(slug.begin(), slug.end(), [](char a, char b) { return a == '_' && b == '_'; }), slug.end());
			while (!slug.empty() && slug.front() == '_')
				slug.erase(slug.begin());
			while (!slug.empty() && slug.back() == '_')
				slug.pop_back();
			return "chain_" + (slug.empty() ? std::string("bez_nazwy") : slug);
		}
	} // namespace

	void ScriptsPanel::drawBuilder()
	{
		ImGui::TextWrapped("Łańcuch skryptów z biblioteki. Wynik to zwykły skrypt Pythona (kategoria Łańcuchy) w bibliotece "
						   "użytkownika - otwiera się w edytorze i uruchamia jak każdy inny.");
		ImGui::SetNextItemWidth(300.0f);
		ImGui::InputText("Nazwa", &m_ChainName);

		int removeAt = -1;
		int moveUp = -1;
		for (std::size_t i = 0; i < m_Chain.size(); ++i)
		{
			BuilderStep &step = m_Chain[i];
			const ScriptManifest *script = findScript(step.scriptPath);
			ImGui::PushID(static_cast<int>(i));
			const std::string header = std::format("{}. {}###step", i + 1, script != nullptr ? script->name : step.scriptPath + " (brak)");
			const bool open = ImGui::CollapsingHeader(header.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap);
			ImGui::SameLine(ImGui::GetContentRegionAvail().x - 70.0f);
			ImGui::BeginDisabled(i == 0);
			if (ImGui::SmallButton("^"))
				moveUp = static_cast<int>(i);
			ImGui::EndDisabled();
			ImGui::SameLine();
			if (ImGui::SmallButton("Usuń"))
				removeAt = static_cast<int>(i);
			if (open && script != nullptr)
			{
				if (script->target != "none")
				{
					ImGui::BeginDisabled(i == 0);
					ImGui::Checkbox("Na wyniku poprzedniego kroku", &step.targetFromPrevious);
					ImGui::EndDisabled();
					ImGui::SetItemTooltip(i == 0 ? "Pierwszy krok działa na folderze wybranym przy uruchomieniu."
												 : "--target = folder wyników poprzedniego kroku zamiast folderu łańcucha.");
				}
				if (ImGui::BeginTable("##stepParams", 2, ImGuiTableFlags_SizingStretchProp))
				{
					ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed);
					ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
					for (const ScriptParam &param : script->params)
					{
						auto [it, inserted] = step.values.try_emplace(param.name, param.defaultValue);
						ImGui::TableNextRow();
						ImGui::TableNextColumn();
						ImGui::AlignTextToFramePadding();
						ImGui::TextUnformatted(param.label.c_str());
						ImGui::TableNextColumn();
						drawParam(param, it->second);
					}
					ImGui::EndTable();
				}
			}
			ImGui::PopID();
		}
		if (removeAt >= 0)
			m_Chain.erase(m_Chain.begin() + removeAt);
		if (moveUp > 0)
			std::swap(m_Chain[static_cast<std::size_t>(moveUp)], m_Chain[static_cast<std::size_t>(moveUp - 1)]);

		ImGui::SetNextItemWidth(300.0f);
		if (ImGui::BeginCombo("##addStep", "+ Dodaj krok…"))
		{
			std::string category;
			for (const ScriptManifest &script : m_Scripts)
			{
				if (script.category == "Łańcuchy")
					continue;
				if (script.category != category)
				{
					category = script.category;
					ImGui::SeparatorText(category.c_str());
				}
				if (ImGui::Selectable((script.name + "##" + script.path.String()).c_str()))
					m_Chain.push_back({script.path.String(), {}, !m_Chain.empty()});
				ImGui::SetItemTooltip("%s", script.description.c_str());
			}
			ImGui::EndCombo();
		}

		const bool missing = std::any_of(m_Chain.begin(), m_Chain.end(), [this](const BuilderStep &step) { return findScript(step.scriptPath) == nullptr; });
		const char *blocker = m_Chain.empty() ? "Dodaj co najmniej jeden krok." : missing ? "Któryś skrypt zniknął z biblioteki - usuń krok." :
			m_ChainName.empty() ? "Podaj nazwę." : nullptr;
		ImGui::BeginDisabled(blocker != nullptr);
		if (ImGui::Button("Zapisz i otwórz w edytorze"))
			saveChain();
		ImGui::EndDisabled();
		if (blocker != nullptr)
			ImGui::SetItemTooltip("%s", blocker);
		else
			ImGui::SetItemTooltip("%s", (LibraryDirectories().back() / (Slug(m_ChainName) + ".py")).String().c_str());
		if (!m_Message.empty())
			ImGui::TextWrapped("%s", m_Message.c_str());
	}

	void ScriptsPanel::saveChain()
	{
		std::vector<ScriptChainStep> steps;
		for (const BuilderStep &step : m_Chain)
			if (const ScriptManifest *script = findScript(step.scriptPath))
				steps.push_back({*script, step.values, step.targetFromPrevious});
		const Path directory = LibraryDirectories().back();
		const Path target = directory / (Slug(m_ChainName) + ".py");
		std::error_code ec;
		std::filesystem::create_directories(directory.Native(), ec);
		std::string error;
		if (!TextFileIO::Save(target, GenerateChainScript(m_ChainName, {}, steps), error))
		{
			m_Message = "Zapis nieudany: " + error;
			return;
		}
		m_Message = "Zapisano " + target.String() + " (zapis ponownie nadpisuje ten sam łańcuch).";
		rescan();
		m_SelectedPath = target.String();
		openInEditor(target);
	}
} // namespace DefectStudio
