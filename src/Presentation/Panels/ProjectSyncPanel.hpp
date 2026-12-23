#pragma once

#include <functional>
#include <string>

#include "Core/JobSystem/JobSystemTypes.hpp"
#include "Core/Utils/Memory.hpp"
#include "Core/Utils/Path.hpp"
#include "IO/ProjectSync.hpp"
#include "Presentation/Panels/IPanel.hpp"

namespace DefectStudio
{
	class JobSystem;
	class ProjectSyncJob;

	// "Synchronizacja" (task 137): the active project on several computers, over a git address, a
	// folder on the PC/server or Syncthing. See IO/ProjectSync.hpp.
	class ProjectSyncPanel final : public IPanel
	{
	public:
		ProjectSyncPanel(WeakRef<JobSystem> jobSystem, std::function<Path()> projectDirectory,
			std::function<void()> reloadProject, std::string title = "Synchronizacja", bool visibleByDefault = false);

		void Render() override;
		[[nodiscard]] PanelCategory GetCategory() const override { return PanelCategory::Project; }
		[[nodiscard]] Ref<IPanel> Clone() const override;

	private:
		enum class Way { Address, Folder, Syncthing };

		void start(ProjectSyncAction action);
		void pollJob();
		void drawSetUp();
		void drawConnected();
		void drawSyncthing();

		WeakRef<JobSystem> m_JobSystem;
		std::function<Path()> m_ProjectDirectory;
		std::function<void()> m_ReloadProject;

		Path m_Project; // the project m_State belongs to
		ProjectSyncState m_State;
		Way m_Way = Way::Address;
		std::string m_Address, m_Folder;
		std::string m_Message;
		ProjectSyncAction m_Action = ProjectSyncAction::Status;
		Ref<ProjectSyncJob> m_Job;
		JobId m_JobId = 0;
	};
} // namespace DefectStudio
