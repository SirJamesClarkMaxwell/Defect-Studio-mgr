#include "Core/dspch.hpp"

#include "Presentation/Panels/ProjectSyncPanel.hpp"

#include <format>
#include <utility>

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "Core/JobSystem/JobContext.hpp"
#include "Core/JobSystem/JobSystem.hpp"
#include "Core/Platform/FileDialog.hpp"

namespace DefectStudio
{
	class ProjectSyncJob final : public IJob
	{
	public:
		ProjectSyncJob(Path project, ProjectSyncAction action, std::string remote)
			: m_Project(std::move(project)), m_Action(action), m_Remote(std::move(remote)) {}

		[[nodiscard]] std::string GetName() const override { return "Synchronizacja projektu"; }
		[[nodiscard]] std::string GetType() const override { return "project.sync"; }
		void Execute(JobContext &context) override
		{
			context.SetStage("git");
			m_Result = RunProjectSync(m_Project, m_Action, m_Remote, [&] { return context.IsCancellationRequested(); });
		}
		[[nodiscard]] const Path &Project() const { return m_Project; }
		[[nodiscard]] std::optional<ProjectSyncState> &Result() { return m_Result; }

	private:
		Path m_Project;
		ProjectSyncAction m_Action;
		std::string m_Remote;
		std::optional<ProjectSyncState> m_Result;
	};

	namespace
	{
		const ImVec4 kWarningColor(0.95f, 0.75f, 0.30f, 1.0f);

		void FileList(const char *id, const std::vector<std::string> &files)
		{
			if (!ImGui::TreeNode(id, "%s (%d)", id, static_cast<int>(files.size())))
				return;
			for (const auto &file : files)
				ImGui::BulletText("%s", file.c_str());
			ImGui::TreePop();
		}
	} // namespace

	ProjectSyncPanel::ProjectSyncPanel(WeakRef<JobSystem> jobSystem, std::function<Path()> projectDirectory,
		std::function<void()> reloadProject, std::string title, const bool visibleByDefault)
		: IPanel(std::move(title), visibleByDefault), m_JobSystem(std::move(jobSystem)),
		  m_ProjectDirectory(std::move(projectDirectory)), m_ReloadProject(std::move(reloadProject)) {}

	Ref<IPanel> ProjectSyncPanel::Clone() const
	{
		return CreateRef<ProjectSyncPanel>(m_JobSystem, m_ProjectDirectory, m_ReloadProject, GetTitle(), IsVisible());
	}

	void ProjectSyncPanel::start(const ProjectSyncAction action)
	{
		const auto jobs = m_JobSystem.lock();
		if (!jobs || m_Job)
			return;
		m_Action = action;
		m_Message.clear();
		m_Job = CreateRef<ProjectSyncJob>(m_Project, action, m_Way == Way::Folder ? m_Folder : m_Address);
		m_JobId = jobs->Submit(m_Job);
	}

	void ProjectSyncPanel::pollJob()
	{
		if (!m_Job)
			return;
		const auto jobs = m_JobSystem.lock();
		const auto snapshot = jobs ? jobs->GetJob(m_JobId) : std::nullopt;
		if (snapshot && (snapshot->status == JobStatus::Queued || snapshot->status == JobStatus::Running))
			return;
		const auto job = std::exchange(m_Job, nullptr);
		if (!job->Result() || job->Project() != m_Project)
			return;
		m_State = std::move(*job->Result());
		if (m_State.filesChanged)
			m_ReloadProject();
		if (!m_State.error.empty() || !m_State.conflicts.empty())
			return;
		switch (m_Action)
		{
		case ProjectSyncAction::SetUp: m_Message = "Synchronizacja włączona."; break;
		case ProjectSyncAction::Send: m_Message = "Wysłano."; break;
		case ProjectSyncAction::Receive:
		case ProjectSyncAction::KeepMine:
		case ProjectSyncAction::TakeRemote: m_Message = m_State.filesChanged ? "Pobrano, projekt wczytany ponownie." : "Nie było nic nowego."; break;
		default: break;
		}
	}

	void ProjectSyncPanel::Render()
	{
		ZoneScopedN("Panel.ProjectSyncPanel.Render");
		pollJob(); // also when hidden: a finished receive must reload the project
		if (!IsVisible())
			return;
		bool open = true;
		ImGui::SetNextWindowSize(ImVec2(620.0f, 380.0f), ImGuiCond_FirstUseEver);
		if (ImGui::Begin(GetTitle().c_str(), &open))
		{
			const Path project = m_ProjectDirectory();
			if (project == m_Project && !m_Project.Empty() && ImGui::IsWindowAppearing())
				start(ProjectSyncAction::Status); // local changes since the window was last shown
			if (project != m_Project)
			{
				m_Project = project;
				m_State = {};
				if (!m_Project.Empty())
					start(ProjectSyncAction::Status);
			}
			if (m_Project.Empty())
				ImGui::TextDisabled("Otwórz projekt, aby go synchronizować.");
			else
			{
				ImGui::BeginDisabled(m_Job != nullptr);
				if (m_State.repository && !m_State.remote.empty())
					drawConnected();
				else
					drawSetUp();
				ImGui::EndDisabled();
				if (m_Job)
				{
					ImGui::ProgressBar(-1.0f * static_cast<float>(ImGui::GetTime()), ImVec2(12.0f * ImGui::GetFontSize(), 0.0f), "git...");
					ImGui::SameLine();
					if (const auto jobs = m_JobSystem.lock(); ImGui::Button("Anuluj") && jobs)
						(void)jobs->RequestCancel(m_JobId);
				}
				if (!m_State.error.empty())
				{
					ImGui::PushStyleColor(ImGuiCol_Text, kWarningColor);
					ImGui::TextWrapped("%s", m_State.error.c_str());
					ImGui::PopStyleColor();
				}
				else if (!m_Message.empty())
					ImGui::TextUnformatted(m_Message.c_str());
				if (m_State.syncthing || !m_State.syncthingCopies.empty())
					drawSyncthing();
			}
		}
		ImGui::End();
		if (!open)
			SetVisible(false);
	}

	void ProjectSyncPanel::drawSetUp()
	{
		ImGui::TextWrapped("Ten projekt nie jest jeszcze synchronizowany. Wybierz sposób, taki sam na każdym komputerze:");
		if (ImGui::RadioButton("Repozytorium git (adres)", m_Way == Way::Address))
			m_Way = Way::Address;
		ImGui::SetItemTooltip("Np. prywatne repozytorium na GitHubie. Pliki projektu trafiają na ten serwer.\nLogowanie jak w zwykłym gicie.");
		if (ImGui::RadioButton("Folder na PC lub serwerze", m_Way == Way::Folder))
			m_Way = Way::Folder;
		ImGui::SetItemTooltip("Folder widoczny z obu komputerów, np. udostępniony na PC i otwarty przez Tailscale.\n"
			"Program sam założy w nim repozytorium. Nic nie wychodzi poza Twoje komputery.");
		if (ImGui::RadioButton("Syncthing", m_Way == Way::Syncthing))
			m_Way = Way::Syncthing;
		ImGui::Spacing();
		if (m_Way == Way::Syncthing)
		{
			ImGui::TextWrapped("%s", m_State.syncthing ? "Projekt leży w folderze Syncthing: pliki przenosi Syncthing, tutaj zobaczysz kopie konfliktowe."
				: "Dodaj folder projektu w programie Syncthing na obu komputerach. Program wykryje to sam i pokaże tu kopie konfliktowe. "
				  "Nie otwieraj projektu na dwóch komputerach naraz: Syncthing nie łączy zmian.");
			if (ImGui::Button("Sprawdź ponownie"))
				start(ProjectSyncAction::Status);
			return;
		}
		std::string &target = m_Way == Way::Folder ? m_Folder : m_Address;
		const float button = m_Way == Way::Folder ? ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x : 0.0f;
		ImGui::SetNextItemWidth(std::max(1.0f, ImGui::GetContentRegionAvail().x - button));
		ImGui::InputTextWithHint("##syncTarget", m_Way == Way::Folder ? "np. //desktop-urd7d0v/ds-sync/hBN.git" : "https://github.com/konto/projekt.git albo git@github.com:konto/projekt.git", &target);
		if (m_Way == Way::Folder)
		{
			ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
			if (ImGui::Button("...##syncFolder", ImVec2(ImGui::GetFrameHeight(), 0.0f)))
				if (const auto picked = Platform::PickFolder(); picked && picked->has_value())
					target = (*picked)->Utf8();
		}
		ImGui::BeginDisabled(target.empty());
		if (ImGui::Button("Włącz synchronizację"))
			start(ProjectSyncAction::SetUp);
		ImGui::EndDisabled();
	}

	void ProjectSyncPanel::drawConnected()
	{
		ImGui::TextWrapped("Miejsce: %s", m_State.remote.c_str());
		if (!m_State.conflicts.empty())
		{
			ImGui::TextWrapped("Te pliki zmieniono na obu komputerach. Którą wersję zostawić? Druga zostanie w historii.");
			for (const auto &file : m_State.conflicts)
				ImGui::BulletText("%s", file.c_str());
			if (ImGui::Button("Moja wersja"))
				start(ProjectSyncAction::KeepMine);
			ImGui::SameLine();
			if (ImGui::Button("Wersja z drugiego komputera"))
				start(ProjectSyncAction::TakeRemote);
			return;
		}
		const bool toSend = !m_State.changed.empty() || m_State.ahead > 0;
		if (m_State.behind > 0)
			ImGui::Text("Do pobrania: %d", m_State.behind);
		if (!m_State.changed.empty())
			FileList("Zmienione pliki do wysłania", m_State.changed);
		else if (toSend)
			ImGui::Text("Do wysłania: %d", m_State.ahead);
		if (!toSend && m_State.behind == 0)
			ImGui::TextUnformatted("Bez różnic przy ostatnim sprawdzeniu.");
		if (ImGui::Button("Sprawdź"))
			start(ProjectSyncAction::Check);
		ImGui::SameLine();
		if (ImGui::Button("Pobierz"))
			start(ProjectSyncAction::Receive);
		ImGui::SetItemTooltip("Pobiera zmiany z drugiego komputera i wczytuje projekt ponownie.");
		ImGui::SameLine();
		if (ImGui::Button("Wyślij"))
			start(ProjectSyncAction::Send);
		ImGui::SetItemTooltip("Wysyła zmiany z tego komputera.");
	}

	void ProjectSyncPanel::drawSyncthing()
	{
		ImGui::SeparatorText("Syncthing");
		if (m_State.syncthingCopies.empty())
			ImGui::TextUnformatted("Brak kopii konfliktowych.");
		else
		{
			ImGui::TextWrapped("Pliki zmieniono na obu komputerach naraz. Porównaj kopie i usuń niepotrzebne:");
			FileList("Kopie konfliktowe", m_State.syncthingCopies);
		}
	}
} // namespace DefectStudio
