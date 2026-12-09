#include "Core/dspch.hpp"

#include "Presentation/Panels/TextEditorPanel.hpp"

#include <format>
#include <map>

#include <imgui.h>

#include "Core/EventSystem/BusEventSystem/EventBus.hpp"
#include "Core/JobSystem/JobSystem.hpp"
#include "Core/Platform/FileDialog.hpp"
#include "Domain/Scripts/PythonTraceback.hpp"
#include "Events/ProjectEvents.hpp"
#include "IO/VaspFolder.hpp"
#include "Presentation/EditorFonts.hpp"
#include "ScientificRuntime/Python/LibraryScriptJob.hpp"
#include "ScientificRuntime/Python/ScriptBridgeUtils.hpp"

namespace DefectStudio
{
	namespace
	{
		constexpr ImVec4 ErrorColor(1.0f, 0.4f, 0.4f, 1.0f);

		[[nodiscard]] bool IsPython(const Path &path)
		{
			return path.extension().string() == ".py";
		}

		// Python prints the path the way it got it ('/' or '\', any case): compare the files, not the text.
		[[nodiscard]] bool SameFile(const std::string &file, const Path &path)
		{
			std::error_code ec;
			return std::filesystem::equivalent(Path::FromUtf8(file).Native(), path.Native(), ec);
		}
	} // namespace

	TextEditorPanel::TextEditorPanel(std::string title, bool visibleByDefault, Ref<EventBus> eventBus, WeakRef<JobSystem> jobSystem)
		: IPanel(std::move(title), visibleByDefault), m_EventBus(std::move(eventBus)), m_JobSystem(std::move(jobSystem))
	{
	}

	Ref<IPanel> TextEditorPanel::Clone() const
	{
		return CreateRef<TextEditorPanel>(*this);
	}

	TextEditorPanel::Document *TextEditorPanel::find(const Path &path)
	{
		for (Document &document : m_Documents)
			if (document.path == path)
				return &document;
		return nullptr;
	}

	void TextEditorPanel::OpenFile(const Path &path)
	{
		SetVisible(true);
		m_SelectTab = path;
		if (find(path) != nullptr)
			return;
		Document &document = m_Documents.emplace_back();
		if (!load(document, path))
			m_Documents.pop_back();
	}

	bool TextEditorPanel::load(Document &document, const Path &path)
	{
		std::string text;
		std::string error;
		if (!TextFileIO::Load(path, text, error))
		{
			m_Message = "Nie można wczytać " + path.String() + ": " + error;
			return false;
		}
		m_Message.clear();
		document.path = path;
		document.name = path.filename().Utf8();
		document.format = TextFileIO::DetectFormat(text);
		document.editor.SetLanguage(IsPython(path) ? TextEditor::Language::Python() : nullptr);
		document.editor.SetText(text); // drops BOM and CR; save puts them back from `format`
		document.dirty = false;
		document.status.clear();
		return true;
	}

	void TextEditorPanel::save(Document &document)
	{
		// PRIME RULE: a calculation folder is never written to; offer a new folder with the edited copy.
		if (VaspFolder::IsProtectedFile(document.path))
		{
			m_ProtectedPath = document.path;
			m_OpenProtectedPopup = true;
			return;
		}
		std::string error;
		if (!TextFileIO::Save(document.path, TextFileIO::ApplyFormat(document.editor.GetText(), document.format), error))
		{
			m_Message = "Zapis nieudany: " + error;
			return;
		}
		m_Message.clear();
		document.dirty = false;
		if (IsPython(document.path))
			startSyntaxCheck(document);
	}

	void TextEditorPanel::saveAs(Document &document)
	{
		const auto picked = Platform::PickSaveFile(document.path.parent_path(), document.name, "Plik", "");
		if (!picked || !picked->has_value())
			return;
		const Path target = **picked;
		// PRIME RULE also for new files: nothing is added to a folder that holds VASP outputs.
		if (VaspFolder::HoldsOutputs(target.parent_path()))
		{
			m_Message = target.parent_path().filename().Utf8() + " zawiera wyniki VASP - zapisz w innym folderze.";
			return;
		}
		if (target != document.path && find(target) != nullptr)
		{
			m_Message = target.filename().Utf8() + " jest już otwarty w innej zakładce.";
			return;
		}
		std::string error;
		if (!TextFileIO::Save(target, TextFileIO::ApplyFormat(document.editor.GetText(), document.format), error))
		{
			m_Message = "Zapis nieudany: " + error;
			return;
		}
		m_Message.clear();
		document.path = target;
		document.name = target.filename().Utf8();
		document.editor.SetLanguage(IsPython(target) ? TextEditor::Language::Python() : nullptr);
		document.dirty = false;
		m_SelectTab = target;
		if (IsPython(target))
			startSyntaxCheck(document);
	}

	void TextEditorPanel::saveAndRun(Document &document)
	{
		save(document);
		if (document.dirty)
			return;
		ProjectEvents::ScriptRunRequested request;
		request.script = document.path;
		m_EventBus->Queue(request);
	}

	void TextEditorPanel::startSyntaxCheck(const Document &document)
	{
		Ref<JobSystem> jobSystem = m_JobSystem.lock();
		if (jobSystem == nullptr)
			return;
		if (m_CheckJob != nullptr)
		{
			m_CheckQueued = document.path;
			return;
		}
		const PythonExampleScript check = ResolvePythonExampleScript("python_syntax_check.py");
		m_CheckJob = CreateRef<LibraryScriptJob>(
			"Sprawdzenie składni " + document.name, check.scriptPath, std::vector<std::string>{document.path.String()},
			check.workingDirectory);
		m_CheckJobId = jobSystem->Submit(m_CheckJob, JobPriority::High);
		m_CheckPath = document.path;
	}

	void TextEditorPanel::pollSyntaxCheck()
	{
		if (m_CheckJob == nullptr)
			return;
		Ref<JobSystem> jobSystem = m_JobSystem.lock();
		const std::optional<JobSnapshot> snapshot = jobSystem ? jobSystem->GetJob(m_CheckJobId) : std::nullopt;
		if (snapshot.has_value() && (snapshot->status == JobStatus::Queued || snapshot->status == JobStatus::Running))
			return;

		if (Document *document = find(m_CheckPath))
		{
			if (const auto &result = m_CheckJob->GetResult(); result.has_value())
				markErrors(*document, result->exitCode == 0 ? std::string{} : result->standardError, "Składnia");
			else
				document->status = "Sprawdzenie składni nie ruszyło: " +
					(snapshot.has_value() ? snapshot->errorMessage : std::string("brak zadania"));
		}
		m_CheckJob.reset();
		m_CheckJobId = 0;
		if (Document *queued = m_CheckQueued.Empty() ? nullptr : find(m_CheckQueued))
			startSyntaxCheck(*queued);
		m_CheckQueued = {};
	}

	void TextEditorPanel::ShowRunErrors(const Path &script, const std::string &standardError)
	{
		for (Document &document : m_Documents)
			if (SameFile(script.String(), document.path))
				markErrors(document, standardError, "Uruchomienie");
	}

	void TextEditorPanel::markErrors(Document &document, const std::string &standardError, const char *source)
	{
		document.editor.ClearMarkers();
		// The editor shows one marker per line: several frames on one line share it.
		std::map<int, std::string> lines;
		std::string message;
		for (const PythonErrorLine &frame : ParsePythonTraceback(standardError))
		{
			message = frame.message;
			if (SameFile(frame.file, document.path) && frame.line > 0)
				lines[frame.line] = frame.message;
		}
		for (const auto &[line, text] : lines)
			document.editor.AddMarker(static_cast<std::size_t>(line - 1), IM_COL32(200, 60, 60, 255),
				IM_COL32(200, 60, 60, 70), text, text);

		if (standardError.empty())
			document.status = std::string(source) + ": OK";
		else if (lines.empty())
			document.status = std::string(source) + ": " + (message.empty() ? "błąd (szczegóły w panelu Skrypty)" : message);
		else
			document.status = std::format("{}: {} (linia {})", source, message, lines.rbegin()->first);
	}

	void TextEditorPanel::drawToolbar(Document &document)
	{
		ImGui::BeginDisabled(!document.dirty);
		if (ImGui::Button("Zapisz"))
			save(document);
		ImGui::EndDisabled();
		ImGui::SetItemTooltip(document.dirty ? "Ctrl+S" : "Brak zmian do zapisania.");
		ImGui::SameLine();
		if (ImGui::Button("Zapisz jako…"))
			saveAs(document);
		ImGui::SameLine();
		if (ImGui::Button("Znajdź / zamień"))
			document.editor.OpenFindReplaceWindow();
		ImGui::SetItemTooltip("Ctrl+F");
		ImGui::SameLine();
		ImGui::BeginDisabled(!document.editor.HasLanguage());
		if (ImGui::Button("Komentarz"))
			document.editor.ToggleComments();
		ImGui::EndDisabled();
		ImGui::SetItemTooltip(document.editor.HasLanguage() ? "Zakomentuj / odkomentuj zaznaczone linie."
															 : "Plik bez języka - nie wiadomo, jak wygląda komentarz.");
		ImGui::SameLine();
		ImGui::Checkbox("Białe znaki", &m_ShowWhitespace);
		ImGui::SameLine();
		ImGui::Checkbox("Minimapa", &m_ShowMiniMap);
		if (IsPython(document.path) && m_EventBus != nullptr)
		{
			ImGui::SameLine();
			if (ImGui::Button("Uruchom"))
				saveAndRun(document);
			ImGui::SetItemTooltip("F5: zapisz i otwórz w panelu Skrypty (formularz parametrów i uruchomienie).");
		}
		if (!document.status.empty())
		{
			const bool ok = document.status.ends_with(": OK");
			ImGui::TextColored(ok ? ImVec4(0.5f, 0.9f, 0.5f, 1.0f) : ErrorColor, "%s", document.status.c_str());
		}
	}

	void TextEditorPanel::drawDocument(Document &document)
	{
		const ImGuiIO &io = ImGui::GetIO();
		const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
		if (focused && io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false))
			save(document);
		// F5: save and run the open script through the Scripts panel (its manifest form).
		if (focused && ImGui::IsKeyPressed(ImGuiKey_F5, false) && m_EventBus != nullptr && IsPython(document.path))
			saveAndRun(document);

		drawToolbar(document);
		document.editor.SetShowWhitespacesEnabled(m_ShowWhitespace);
		document.editor.SetShowMiniMapEnabled(m_ShowMiniMap);
		// ImGuiColorTextEdit assumes a fixed-width font for its cursor/column grid.
		ImFont *monospaceFont = GetEditorMonospaceFont();
		if (monospaceFont != nullptr)
			ImGui::PushFont(monospaceFont);
		if (document.editor.Render(("##text" + document.path.String()).c_str()))
			document.dirty = true;
		if (monospaceFont != nullptr)
			ImGui::PopFont();
	}

	void TextEditorPanel::Render()
	{
		ZoneScopedN("Panel.TextEditorPanel.Render");
		pollSyntaxCheck();
		if (!IsVisible())
			return;

		// "###TextEditorPanel" pins ImGui's window identity (docking, size/position) for any title.
		bool windowOpen = true;
		if (!ImGui::Begin((GetTitle() + "###TextEditorPanel").c_str(), &windowOpen))
		{
			ImGui::End();
			SetVisible(windowOpen);
			return;
		}

		if (!m_Message.empty())
			ImGui::TextColored(ErrorColor, "%s", m_Message.c_str());
		if (m_Documents.empty())
			ImGui::TextDisabled("Brak otwartych plików - dwuklik pliku w drzewie projektu.");

		Path closeRequest;
		if (!m_Documents.empty() &&
			ImGui::BeginTabBar("##documents", ImGuiTabBarFlags_Reorderable | ImGuiTabBarFlags_FittingPolicyScroll))
		{
			for (Document &document : m_Documents)
			{
				bool open = true;
				ImGuiTabItemFlags flags = document.dirty ? ImGuiTabItemFlags_UnsavedDocument : 0;
				if (document.path == m_SelectTab)
					flags |= ImGuiTabItemFlags_SetSelected;
				const bool selected = ImGui::BeginTabItem((document.name + "###" + document.path.String()).c_str(), &open, flags);
				ImGui::SetItemTooltip("%s", document.path.String().c_str());
				if (selected)
				{
					drawDocument(document);
					ImGui::EndTabItem();
				}
				if (!open)
					closeRequest = document.path;
			}
			ImGui::EndTabBar();
		}
		m_SelectTab = {};

		if (!closeRequest.Empty())
		{
			if (find(closeRequest)->dirty)
			{
				m_ClosePath = closeRequest;
				m_OpenClosePopup = true;
			}
			else
				m_Documents.remove_if([&closeRequest](const Document &document) { return document.path == closeRequest; });
		}
		drawClosePopup();
		drawProtectedPopup();

		ImGui::End();
		SetVisible(windowOpen);
	}
} // namespace DefectStudio
