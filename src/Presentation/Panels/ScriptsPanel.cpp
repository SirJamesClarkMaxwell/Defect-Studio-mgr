#include "Core/dspch.hpp"

#include "Presentation/Panels/ScriptsPanel.hpp"

#include <algorithm>
#include <chrono>
#include <format>

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "Core/EventSystem/BusEventSystem/EventBus.hpp"
#include "Core/JobSystem/JobSystem.hpp"
#include "Core/Platform/FileDialog.hpp"
#include "Events/ProjectEvents.hpp"
#include "IO/ScriptManifestIO.hpp"
#include "IO/TextFileIO.hpp"
#include "ScientificRuntime/Python/LibraryScriptJob.hpp"

#if defined(DS_PLATFORM_WINDOWS)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <shellapi.h>
#endif

namespace DefectStudio
{
	namespace
	{
		[[nodiscard]] Path UserLibraryDirectory()
		{
			return Path::FromResolved(
				FileSystem::CurrentPath() / "install" / "users" / "default" / "scripts" / "library");
		}

		[[nodiscard]] Path RepoLibraryDirectory()
		{
			std::filesystem::path directory = FileSystem::CurrentPath();
			for (int depth = 0; depth < 6 && !directory.empty(); ++depth)
			{
				std::error_code ec;
				if (std::filesystem::is_directory(directory / "scripts" / "library", ec))
					return Path::FromResolved(directory / "scripts" / "library");
				if (directory == directory.parent_path())
					break;
				directory = directory.parent_path();
			}
			return Path::FromResolved(FileSystem::CurrentPath() / "scripts" / "library");
		}

		[[nodiscard]] std::vector<Path> YamlFilesIn(const Path &directory)
		{
			std::vector<Path> files;
			std::error_code ec;
			for (const auto &entry : std::filesystem::directory_iterator(directory.Native(), ec))
				if (entry.is_regular_file(ec) && entry.path().extension() == ".yaml")
					files.push_back(Path::FromResolved(entry.path()));
			std::sort(files.begin(), files.end(), [](const Path &a, const Path &b) { return a.String() < b.String(); });
			return files;
		}

		[[nodiscard]] std::string Timestamp()
		{
			const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
			return std::format("{:%Y%m%d-%H%M%S}", std::chrono::current_zone()->to_local(now));
		}

		void OpenInShell(const Path &path)
		{
#if defined(DS_PLATFORM_WINDOWS)
			ShellExecuteW(nullptr, L"open", path.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
			(void)path;
#endif
		}
	} // namespace

	ScriptsPanel::ScriptsPanel(
		WeakRef<JobSystem> jobSystem, Ref<EventBus> eventBus, std::function<Path()> projectDirectory,
		std::string title, bool visibleByDefault)
		: IPanel(std::move(title), visibleByDefault), m_JobSystem(std::move(jobSystem)),
		  m_EventBus(std::move(eventBus)), m_ProjectDirectory(std::move(projectDirectory))
	{
	}

	Ref<IPanel> ScriptsPanel::Clone() const
	{
		return CreateRef<ScriptsPanel>(*this);
	}

	std::vector<Path> ScriptsPanel::LibraryDirectories()
	{
		return {RepoLibraryDirectory(), UserLibraryDirectory()};
	}

	void ScriptsPanel::SetTarget(const Path &target)
	{
		m_Target = target;
		SetVisible(true);
	}

	void ScriptsPanel::SelectScript(const Path &scriptPath)
	{
		rescan();
		m_SelectedPath = scriptPath.String();
		SetVisible(true);
	}

	void ScriptsPanel::rescan()
	{
		m_ScanErrors.clear();
		m_Scripts = ScriptManifestIO::ScanLibrary(LibraryDirectories(), &m_ScanErrors);
		m_ServerProfiles = YamlFilesIn(UserLibraryDirectory().parent_path() / "servers");
		m_ServerProfilesAreExamples = m_ServerProfiles.empty();
		if (m_ServerProfilesAreExamples)
			m_ServerProfiles = YamlFilesIn(RepoLibraryDirectory() / "servers_example");
		m_Scanned = true;
	}

	Path ScriptsPanel::outputRoot() const
	{
		const Path project = m_ProjectDirectory ? m_ProjectDirectory() : Path{};
		if (!project.Empty())
			return project / "scripts_output";
		const char *local = std::getenv("LOCALAPPDATA");
		return Path::FromResolved(local != nullptr ? std::filesystem::path(local) / "DefectStudio" / "scripts_output"
			: FileSystem::TempDirectoryPath() / "DefectStudio" / "scripts_output");
	}

	void ScriptsPanel::Render()
	{
		ZoneScopedN("Panel.ScriptsPanel.Render");
		if (!IsVisible())
			return;
		if (!m_Scanned)
			rescan();
		pollJob();

		bool open = true;
		if (!ImGui::Begin(GetTitle().c_str(), &open))
		{
			ImGui::End();
			SetVisible(open);
			return;
		}

		if (ImGui::BeginTabBar("##scriptsTabs"))
		{
			if (ImGui::BeginTabItem("Biblioteka"))
			{
				if (ImGui::BeginChild("##scriptList", ImVec2(240.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX))
					drawList();
				ImGui::EndChild();
				ImGui::SameLine();
				if (ImGui::BeginChild("##scriptDetails"))
				{
					if (const ScriptManifest *script = findScript(m_SelectedPath))
						drawDetails(*script);
					else
						ImGui::TextWrapped("Wybierz skrypt z listy. Skrypt biblioteki to plik .py z blokiem YAML (---) na początku docstringu.");
					drawLastRun();
				}
				ImGui::EndChild();
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem("Builder"))
			{
				drawBuilder();
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}

		ImGui::End();
		SetVisible(open);
	}

	void ScriptsPanel::drawList()
	{
		ImGui::SetNextItemWidth(-FLT_MIN);
		ImGui::InputTextWithHint("##filter", "Filtr", &m_Filter);
		if (ImGui::Button("Odśwież"))
			rescan();
		ImGui::SetItemTooltip("Wczytaj ponownie skrypty z bibliotek:\n%s\n%s",
			RepoLibraryDirectory().String().c_str(), UserLibraryDirectory().String().c_str());
		ImGui::SameLine();
		if (ImGui::Button("Nowy skrypt…"))
		{
			m_NewScriptName.clear();
			ImGui::OpenPopup("##newScript");
		}
		if (ImGui::BeginPopup("##newScript"))
		{
			ImGui::TextUnformatted("Nazwa pliku (bez .py), w bibliotece użytkownika:");
			ImGui::InputText("##newName", &m_NewScriptName);
			ImGui::BeginDisabled(m_NewScriptName.empty());
			if (ImGui::Button("Utwórz i otwórz"))
			{
				createScript();
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndDisabled();
			ImGui::EndPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Folder biblioteki"))
		{
			std::error_code ec;
			std::filesystem::create_directories(UserLibraryDirectory().Native(), ec);
			OpenInShell(UserLibraryDirectory());
		}
		ImGui::SetItemTooltip("Otwórz bibliotekę użytkownika w Eksploratorze:\n%s", UserLibraryDirectory().String().c_str());
		ImGui::Separator();

		std::string lowerFilter = m_Filter;
		std::transform(lowerFilter.begin(), lowerFilter.end(), lowerFilter.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		std::string category;
		for (const ScriptManifest &script : m_Scripts)
		{
			std::string haystack = script.name + " " + script.description;
			std::transform(haystack.begin(), haystack.end(), haystack.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (!lowerFilter.empty() && haystack.find(lowerFilter) == std::string::npos)
				continue;
			if (script.category != category)
			{
				category = script.category;
				ImGui::SeparatorText(category.c_str());
			}
			const std::string path = script.path.String();
			if (ImGui::Selectable((script.name + "##" + path).c_str(), m_SelectedPath == path))
				m_SelectedPath = path;
			ImGui::SetItemTooltip("%s", path.c_str());
		}
		if (m_Scripts.empty())
			ImGui::TextDisabled("Brak skryptów w bibliotekach.");
		for (const std::string &error : m_ScanErrors)
			ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", error.c_str());
	}

	void ScriptsPanel::drawDetails(const ScriptManifest &script)
	{
		ImGui::TextUnformatted(script.name.c_str());
		ImGui::SameLine();
		if (ImGui::SmallButton("Edytuj"))
			openInEditor(script.path);
		ImGui::SetItemTooltip("Otwórz skrypt w edytorze (F5 w edytorze wraca tutaj).");
		if (script.path.parent_path() == RepoLibraryDirectory())
		{
			ImGui::SameLine();
			if (ImGui::SmallButton("Dostosuj"))
				customizeScript(script);
			ImGui::SetItemTooltip("Skopiuj skrypt do biblioteki użytkownika i otwórz kopię.\n"
								  "Kopia o tej samej nazwie zastępuje skrypt dostarczony z aplikacją.");
		}
		if (!script.description.empty())
			ImGui::TextWrapped("%s", script.description.c_str());
		ImGui::Separator();

		if (script.target != "none")
		{
			std::string target = m_Target.String();
			ImGui::SetNextItemWidth(-90.0f);
			if (ImGui::InputText(script.target == "folder" ? "##targetFolder" : "##targetFile", &target))
				m_Target = Path::FromUtf8(target);
			ImGui::SameLine();
			if (ImGui::Button("Wybierz…"))
			{
				const auto picked = script.target == "folder" ? Platform::PickFolder(m_Target)
															  : Platform::PickOpenFile(m_Target.parent_path(), "Plik", "");
				if (picked && picked->has_value())
					m_Target = **picked;
			}
			ImGui::SameLine();
			ImGui::TextUnformatted(script.target == "folder" ? "Folder" : "Plik");
		}

		auto &values = m_Values[script.path.String()];
		if (ImGui::BeginTable("##params", 2, ImGuiTableFlags_SizingStretchProp))
		{
			ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed);
			ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
			for (const ScriptParam &param : script.params)
			{
				auto [it, inserted] = values.try_emplace(param.name, param.defaultValue);
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::AlignTextToFramePadding();
				ImGui::TextUnformatted(param.label.c_str());
				ImGui::TableNextColumn();
				drawParam(param, it->second);
			}
			ImGui::EndTable();
		}
		drawRun(script);
	}

	void ScriptsPanel::drawParam(const ScriptParam &param, std::string &value)
	{
		ImGui::PushID(param.name.c_str());
		ImGui::SetNextItemWidth(-FLT_MIN);
		if (param.type == "int")
		{
			int number = value.empty() ? 0 : std::atoi(value.c_str());
			const int lo = param.min ? static_cast<int>(*param.min) : 0;
			const int hi = param.max ? static_cast<int>(*param.max) : 0;
			if (ImGui::DragInt("##v", &number, 0.2f, lo, hi))
				value = std::to_string(number);
		}
		else if (param.type == "float")
		{
			double number = value.empty() ? 0.0 : std::atof(value.c_str());
			const double lo = param.min.value_or(0.0);
			const double hi = param.max.value_or(0.0);
			if (ImGui::DragScalar("##v", ImGuiDataType_Double, &number, 0.01f, param.min ? &lo : nullptr, param.max ? &hi : nullptr, "%.4g"))
				value = std::format("{}", number);
		}
		else if (param.type == "bool")
		{
			bool checked = value == "true";
			if (ImGui::Checkbox("##v", &checked))
				value = checked ? "true" : "false";
		}
		else if (param.type == "choice")
		{
			if (ImGui::BeginCombo("##v", value.c_str()))
			{
				for (const std::string &choice : param.choices)
					if (ImGui::Selectable(choice.c_str(), choice == value))
						value = choice;
				ImGui::EndCombo();
			}
		}
		else if (param.type == "server")
		{
			if (value.empty() && !m_ServerProfiles.empty())
				value = m_ServerProfiles.front().Utf8();
			const std::string shown = value.empty() ? std::string{} : Path::FromUtf8(value).Native().stem().string();
			if (ImGui::BeginCombo("##v", shown.c_str()))
			{
				for (const Path &profile : m_ServerProfiles)
					if (ImGui::Selectable(profile.Native().stem().string().c_str(), profile.Utf8() == value))
						value = profile.Utf8();
				ImGui::EndCombo();
			}
			if (m_ServerProfilesAreExamples)
				ImGui::SetItemTooltip("Brak własnych profili w %s - pokazuję przykłady z repo.\nSkopiuj <serwer>.yaml + <serwer>.job.tmpl i dostosuj.",
					(UserLibraryDirectory().parent_path() / "servers").String().c_str());
			else
				ImGui::SetItemTooltip("%s", value.c_str());
		}
		else
		{
			const bool picker = param.type == "folder" || param.type == "file";
			if (picker)
				ImGui::SetNextItemWidth(-90.0f);
			ImGui::InputText("##v", &value);
			if (picker)
			{
				ImGui::SameLine();
				if (ImGui::Button("Wybierz…"))
				{
					const Path current = Path::FromUtf8(value);
					const auto picked = param.type == "folder" ? Platform::PickFolder(current)
															   : Platform::PickOpenFile(current.parent_path(), "Plik", "");
					if (picked && picked->has_value())
						value = (*picked)->Utf8();
				}
			}
		}
		ImGui::PopID();
	}

	std::string ScriptsPanel::runBlocker(const ScriptManifest &script) const
	{
		if (m_Job != nullptr)
			return "Skrypt " + m_RunningScript + " jeszcze działa.";
		if (script.target != "none" && m_Target.Empty())
			return script.target == "folder" ? "Wybierz folder, na którym uruchomić skrypt." : "Wybierz plik.";
		if (m_JobSystem.expired())
			return "JobSystem niedostępny.";
		const bool needsServer = std::any_of(script.params.begin(), script.params.end(),
			[](const ScriptParam &param) { return param.type == "server"; });
		if (needsServer && m_ServerProfiles.empty())
			return "Brak profilu serwera (install/users/default/scripts/servers/*.yaml).";
		return {};
	}

	void ScriptsPanel::drawRun(const ScriptManifest &script)
	{
		ImGui::Spacing();
		const std::string blocker = runBlocker(script);
		ImGui::BeginDisabled(!blocker.empty());
		if (ImGui::Button("Uruchom"))
			startRun(script);
		ImGui::EndDisabled();
		if (!blocker.empty())
			ImGui::SetItemTooltip("%s", blocker.c_str());
		else
			ImGui::SetItemTooltip("Wynik trafi do %s", (outputRoot() / script.path.Native().stem()).String().c_str());
		if (m_Job != nullptr)
		{
			ImGui::SameLine();
			if (ImGui::Button("Anuluj"))
				if (Ref<JobSystem> jobSystem = m_JobSystem.lock())
					(void)jobSystem->RequestCancel(m_JobId);
			ImGui::SameLine();
			ImGui::TextDisabled("działa…");
		}
		if (!m_Message.empty())
			ImGui::TextWrapped("%s", m_Message.c_str());
	}

	void ScriptsPanel::startRun(const ScriptManifest &script)
	{
		Ref<JobSystem> jobSystem = m_JobSystem.lock();
		if (jobSystem == nullptr)
			return;
		const Path outDir = outputRoot() / script.path.Native().stem() / Timestamp();
		std::error_code ec;
		std::filesystem::create_directories(outDir.Native(), ec);
		if (ec)
		{
			m_Message = "Nie można utworzyć folderu wyników " + outDir.String() + ": " + ec.message();
			return;
		}
		m_Message.clear();
		std::vector<std::string> arguments = BuildScriptArguments(script, m_Values[script.path.String()], m_Target, outDir);
		m_Job = CreateRef<LibraryScriptJob>(script.name, script.path, std::move(arguments), script.path.parent_path());
		m_JobId = jobSystem->Submit(m_Job, JobPriority::Normal);
		m_RunningScript = script.name;
		m_RunningScriptPath = script.path;
		m_RunOutDir = outDir;
	}

	void ScriptsPanel::pollJob()
	{
		if (m_Job == nullptr)
			return;
		Ref<JobSystem> jobSystem = m_JobSystem.lock();
		const std::optional<JobSnapshot> snapshot = jobSystem ? jobSystem->GetJob(m_JobId) : std::nullopt;
		if (snapshot.has_value() && (snapshot->status == JobStatus::Queued || snapshot->status == JobStatus::Running))
			return;

		m_LastResult = m_Job->GetResult();
		m_LastDuration = m_Job->GetDurationSeconds();
		m_LastScript = m_RunningScript;
		m_LastOutDir = m_RunOutDir;
		m_LastError.clear();
		if (!m_LastResult.has_value())
			m_LastError = snapshot.has_value() && !snapshot->errorMessage.empty() ? snapshot->errorMessage : "Skrypt nie został uruchomiony.";
		else if (m_EventBus != nullptr)
		{
			// The editor marks traceback lines in the script's tab (and clears old ones on success).
			ProjectEvents::ScriptRunFinished finished;
			finished.script = m_RunningScriptPath;
			finished.standardError = m_LastResult->standardError;
			finished.exitCode = m_LastResult->exitCode;
			m_EventBus->Queue(finished);
		}
		m_Job.reset();
		m_JobId = 0;
	}

	void ScriptsPanel::drawLastRun()
	{
		if (m_LastScript.empty())
			return;
		ImGui::SeparatorText("Ostatnie uruchomienie");
		if (m_LastResult.has_value())
		{
			const bool ok = m_LastResult->exitCode == 0;
			ImGui::TextColored(ok ? ImVec4(0.5f, 0.9f, 0.5f, 1.0f) : ImVec4(1.0f, 0.5f, 0.4f, 1.0f),
				"%s: kod wyjścia %d, %.1f s", m_LastScript.c_str(), m_LastResult->exitCode, m_LastDuration);
		}
		else
			ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s: %s", m_LastScript.c_str(), m_LastError.c_str());
		if (ImGui::Button("Otwórz folder wyników"))
			OpenInShell(m_LastOutDir);
		ImGui::SetItemTooltip("%s", m_LastOutDir.String().c_str());
		if (m_LastResult.has_value())
		{
			const std::string log = m_LastResult->standardOutput +
				(m_LastResult->standardError.empty() ? "" : "\n--- stderr ---\n" + m_LastResult->standardError);
			if (ImGui::BeginChild("##log", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar))
				ImGui::TextUnformatted(log.c_str());
			ImGui::EndChild();
		}
	}

	void ScriptsPanel::createScript()
	{
		const Path templatePath = RepoLibraryDirectory() / "_template.py";
		const Path target = UserLibraryDirectory() / (m_NewScriptName + ".py");
		std::string text;
		std::string error;
		std::error_code ec;
		if (std::filesystem::exists(target.Native(), ec))
		{
			m_Message = "Plik już istnieje: " + target.String();
			return;
		}
		if (!TextFileIO::Load(templatePath, text, error))
		{
			m_Message = "Brak szablonu " + templatePath.String() + ": " + error;
			return;
		}
		if (const std::size_t at = text.find("name: Nowy skrypt"); at != std::string::npos)
			text.replace(at, 17, "name: " + m_NewScriptName);
		std::filesystem::create_directories(UserLibraryDirectory().Native(), ec);
		if (!TextFileIO::Save(target, text, error))
		{
			m_Message = "Zapis nieudany: " + error;
			return;
		}
		rescan();
		m_SelectedPath = target.String();
		openInEditor(target);
	}

	void ScriptsPanel::customizeScript(const ScriptManifest &script)
	{
		const Path target = UserLibraryDirectory() / script.path.filename();
		std::error_code ec;
		if (!std::filesystem::exists(target.Native(), ec))
		{
			std::filesystem::create_directories(UserLibraryDirectory().Native(), ec);
			std::filesystem::copy_file(script.path.Native(), target.Native(), ec);
			if (ec)
			{
				m_Message = "Kopia nieudana: " + ec.message();
				return;
			}
		}
		m_Message.clear();
		rescan();
		m_SelectedPath = target.String();
		openInEditor(target);
	}

	const ScriptManifest *ScriptsPanel::findScript(const std::string &path) const
	{
		const auto it = std::find_if(m_Scripts.begin(), m_Scripts.end(),
			[&path](const ScriptManifest &script) { return script.path.String() == path; });
		return it != m_Scripts.end() ? &*it : nullptr;
	}

	void ScriptsPanel::openInEditor(const Path &path)
	{
		if (m_EventBus == nullptr)
			return;
		ProjectEvents::TextFileOpenRequested request;
		request.path = path;
		m_EventBus->Queue(request);
	}
} // namespace DefectStudio
