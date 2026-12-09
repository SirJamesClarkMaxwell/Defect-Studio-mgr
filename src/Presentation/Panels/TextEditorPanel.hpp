#pragma once

#include <string>

#include <TextEditor.h>

#include "Core/Utils/Memory.hpp"
#include "Core/Utils/Path.hpp"
#include "Presentation/Panels/IPanel.hpp"

namespace DefectStudio
{
	// Single dockable text editor for in-project files (INCAR, run_computations scripts, ...) -
	// one panel instance, no tabs: opening a new file replaces the current one. POSCAR/CONTCAR keep
	// their existing structure-viewer path (ProjectTreePanel's RMB "Open Defect"); this is for
	// everything else, opened by double-clicking any leaf in the project tree.
	class EventBus;

	class TextEditorPanel final : public IPanel
	{
	public:
		explicit TextEditorPanel(std::string title = "Text Editor", bool visibleByDefault = false, Ref<EventBus> eventBus = nullptr);
		TextEditorPanel(const TextEditorPanel &other) = default;

		void Render() override;
		[[nodiscard]] PanelCategory GetCategory() const override { return PanelCategory::Project; }
		[[nodiscard]] Ref<IPanel> Clone() const override;

		// Loads path's contents into the editor, replacing whatever was open. With unsaved changes it
		// first asks Zapisz / Odrzuć / Anuluj. .py files get Python highlighting. Makes the panel visible.
		void OpenFile(const Path &path);

	private:
		void load(const Path &path);
		void save();
		void drawUnsavedPopup();
		// Save over a file in a folder with VASP outputs: offered as a new sibling calculation instead.
		void drawProtectedPopup();

		TextEditor m_Editor;
		Ref<EventBus> m_EventBus;
		Path m_FilePath;
		Path m_PendingOpenPath; // waiting for the unsaved-changes answer
		std::string m_DisplayName;
		std::string m_LoadError;
		std::string m_ProtectedError;
		bool m_Dirty = false;
		bool m_OpenUnsavedPopup = false;
		bool m_OpenProtectedPopup = false;
		bool m_ContcarAsPoscar = true;
	};
} // namespace DefectStudio
