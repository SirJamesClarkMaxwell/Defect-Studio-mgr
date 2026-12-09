#pragma once

#include <list>
#include <string>

#include <TextEditor.h>

#include "Core/JobSystem/JobSystemTypes.hpp"
#include "Core/Utils/Memory.hpp"
#include "Core/Utils/Path.hpp"
#include "IO/TextFileIO.hpp"
#include "Presentation/Panels/IPanel.hpp"

namespace DefectStudio
{
	class EventBus;
	class JobSystem;
	class LibraryScriptJob;

	// Dockable text editor for in-project files (INCAR, run_computations scripts, library scripts, ...),
	// one tab per file (task 125). POSCAR/CONTCAR keep their structure-viewer path (ProjectTreePanel's
	// RMB "Open Defect"); this is for everything else, opened by double-clicking a leaf in the project tree.
	// Python tabs: a syntax check after every save and the lines of the last run's traceback are marked.
	class TextEditorPanel final : public IPanel
	{
	public:
		explicit TextEditorPanel(std::string title = "Text Editor", bool visibleByDefault = false,
			Ref<EventBus> eventBus = nullptr, WeakRef<JobSystem> jobSystem = {});
		TextEditorPanel(const TextEditorPanel &other) = default;

		void Render() override;
		[[nodiscard]] PanelCategory GetCategory() const override { return PanelCategory::Project; }
		[[nodiscard]] Ref<IPanel> Clone() const override;

		// Opens path in a new tab, or selects its tab when it is already open. Makes the panel visible.
		void OpenFile(const Path &path);
		// Marks the traceback lines of a finished run in the script's tab (no-op when it is not open).
		void ShowRunErrors(const Path &script, const std::string &standardError);

	private:
		struct Document
		{
			Path path;
			std::string name;
			TextEditor editor;
			TextFormat format; // BOM/CRLF the file had; the editor itself keeps LF only
			bool dirty = false;
			std::string status; // last syntax check / run result
		};

		[[nodiscard]] Document *find(const Path &path);
		bool load(Document &document, const Path &path);
		void save(Document &document);
		void saveAs(Document &document);
		void saveAndRun(Document &document);
		void startSyntaxCheck(const Document &document);
		void pollSyntaxCheck();
		void markErrors(Document &document, const std::string &standardError, const char *source);

		void drawToolbar(Document &document);
		void drawDocument(Document &document);
		// TextEditorPanelPopups.cpp
		void drawClosePopup();
		// Save over a file in a folder with VASP outputs: offered as a new sibling calculation instead.
		void drawProtectedPopup();

		Ref<EventBus> m_EventBus;
		WeakRef<JobSystem> m_JobSystem;
		std::list<Document> m_Documents; // list: TextEditor addresses stay put while tabs open/close
		Path m_SelectTab;                // tab to bring to front next frame
		Path m_ClosePath;                // dirty tab waiting for Zapisz / Odrzuć / Anuluj
		Path m_ProtectedPath;            // tab whose save was refused by the PRIME guard
		std::string m_Message;
		std::string m_ProtectedError;
		bool m_OpenClosePopup = false;
		bool m_OpenProtectedPopup = false;
		bool m_ContcarAsPoscar = true;
		bool m_ShowWhitespace = false;
		bool m_ShowMiniMap = false;

		Ref<LibraryScriptJob> m_CheckJob;
		JobId m_CheckJobId = 0;
		Path m_CheckPath;
		Path m_CheckQueued; // saved again while a check was running
	};
} // namespace DefectStudio
