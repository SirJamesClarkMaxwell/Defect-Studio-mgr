#include "Core/dspch.hpp"

#include "Presentation/Panels/TextEditorPanel.hpp"

#include <imgui.h>

#include "IO/VaspFolder.hpp"

namespace DefectStudio
{
	void TextEditorPanel::drawClosePopup()
	{
		if (m_OpenClosePopup)
		{
			ImGui::OpenPopup("Niezapisane zmiany###TextEditorUnsaved");
			m_OpenClosePopup = false;
		}
		if (!ImGui::BeginPopupModal("Niezapisane zmiany###TextEditorUnsaved", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
			return;
		Document *document = find(m_ClosePath);
		if (document == nullptr)
		{
			ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
			return;
		}
		ImGui::Text("%s ma niezapisane zmiany.", document->name.c_str());
		const auto close = [this]() {
			const Path path = m_ClosePath;
			m_Documents.remove_if([&path](const Document &entry) { return entry.path == path; });
			ImGui::CloseCurrentPopup();
		};
		if (ImGui::Button("Zapisz"))
		{
			save(*document);
			if (document->dirty)
				ImGui::CloseCurrentPopup(); // refused (PRIME popup or error): keep the tab
			else
				close();
		}
		ImGui::SameLine();
		if (ImGui::Button("Odrzuć"))
			close();
		ImGui::SameLine();
		if (ImGui::Button("Anuluj"))
			ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}

	void TextEditorPanel::drawProtectedPopup()
	{
		if (m_OpenProtectedPopup)
		{
			ImGui::OpenPopup("Chronione obliczenie###TextEditorProtected");
			m_OpenProtectedPopup = false;
		}
		if (!ImGui::BeginPopupModal("Chronione obliczenie###TextEditorProtected", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
			return;
		Document *document = find(m_ProtectedPath);
		if (document == nullptr)
		{
			ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
			return;
		}
		const Path folder = document->path.parent_path();
		const Path target = VaspFolder::NextFreeSibling(folder);
		ImGui::Text("%s zawiera wyniki VASP - pliki w nim nie są nadpisywane.", folder.filename().Utf8().c_str());
		ImGui::Text("Nowe obliczenie: %s (INCAR, KPOINTS, POSCAR, POTCAR + edytowany %s)", target.filename().Utf8().c_str(),
			document->name.c_str());
		ImGui::Checkbox("CONTCAR jako POSCAR", &m_ContcarAsPoscar);
		if (!m_ProtectedError.empty())
			ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", m_ProtectedError.c_str());
		if (ImGui::Button("Zapisz jako nowe obliczenie"))
		{
			const std::string name = document->name;
			const std::map<std::string, std::string> overrides{
				{name, TextFileIO::ApplyFormat(document->editor.GetText(), document->format)}};
			if (VaspFolder::CreateInputCopy(folder, target, m_ContcarAsPoscar, overrides, m_ProtectedError))
			{
				m_ProtectedError.clear();
				// The tab now edits the copy; the calculation's file stays as it was.
				load(*document, target / Path::FromUtf8(name));
				m_SelectTab = document->path;
				ImGui::CloseCurrentPopup();
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("Anuluj"))
		{
			m_ProtectedError.clear();
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
} // namespace DefectStudio
