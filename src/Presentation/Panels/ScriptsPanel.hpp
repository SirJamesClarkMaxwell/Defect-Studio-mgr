#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "Core/JobSystem/JobSystemTypes.hpp"
#include "Core/Utils/Memory.hpp"
#include "Core/Utils/Path.hpp"
#include "Domain/Scripts/ScriptManifest.hpp"
#include "Presentation/Panels/IPanel.hpp"
#include "ScientificRuntime/Python/ScriptRunner.hpp"

namespace DefectStudio
{
	class EventBus;
	class JobSystem;
	class LibraryScriptJob;

	// "Skrypty" (task 117): library scripts with a YAML manifest, a form generated from it, run on a
	// chosen folder/file through the JobSystem. Output goes to <project>/scripts_output/<script>/<time>/,
	// never into the target.
	class ScriptsPanel final : public IPanel
	{
	public:
		ScriptsPanel(
			WeakRef<JobSystem> jobSystem,
			Ref<EventBus> eventBus,
			std::function<Path()> projectDirectory,
			std::string title = "Skrypty",
			bool visibleByDefault = false);
		ScriptsPanel(const ScriptsPanel &other) = default;

		void Render() override;
		[[nodiscard]] PanelCategory GetCategory() const override { return PanelCategory::Project; }
		[[nodiscard]] Ref<IPanel> Clone() const override;

		// From the Project Tree's "Uruchom skrypt…" and the text editor's F5.
		void SetTarget(const Path &target);
		void SelectScript(const Path &scriptPath);

		// Repo examples first, then the user's library (overrides by file stem).
		[[nodiscard]] static std::vector<Path> LibraryDirectories();

	private:
		void rescan();
		void drawList();
		void drawDetails(const ScriptManifest &script);
		void drawParam(const ScriptParam &param, std::string &value);
		void drawRun(const ScriptManifest &script);
		void drawLastRun();
		void pollJob();
		void startRun(const ScriptManifest &script);
		void createScript();
		void customizeScript(const ScriptManifest &script);
		[[nodiscard]] std::string runBlocker(const ScriptManifest &script) const;
		[[nodiscard]] Path outputRoot() const;
		[[nodiscard]] const ScriptManifest *findScript(const std::string &path) const;
		void openInEditor(const Path &path);

		// ScriptsPanelBuilder.cpp (S3): a linear chain of library scripts -> a generated Python script.
		void drawBuilder();
		void saveChain();

		struct BuilderStep
		{
			std::string scriptPath;
			std::map<std::string, std::string> values;
			bool targetFromPrevious = false;
		};
		std::string m_ChainName = "Mój łańcuch";
		std::vector<BuilderStep> m_Chain;

		WeakRef<JobSystem> m_JobSystem;
		Ref<EventBus> m_EventBus;
		std::function<Path()> m_ProjectDirectory;

		std::vector<ScriptManifest> m_Scripts;
		std::vector<std::string> m_ScanErrors;
		std::vector<Path> m_ServerProfiles; // *.yaml for `server` params (task 118)
		bool m_ServerProfilesAreExamples = false;
		bool m_Scanned = false;
		std::string m_SelectedPath;
		std::string m_Filter;
		std::map<std::string, std::map<std::string, std::string>> m_Values; // script path -> param -> value
		Path m_Target;
		std::string m_NewScriptName;
		std::string m_Message;

		Ref<LibraryScriptJob> m_Job;
		JobId m_JobId = 0;
		std::string m_RunningScript;
		Path m_RunningScriptPath;
		Path m_RunOutDir;
		std::optional<ScriptRunResult> m_LastResult;
		std::string m_LastScript;
		std::string m_LastError;
		double m_LastDuration = 0.0;
		Path m_LastOutDir;
	};
} // namespace DefectStudio
