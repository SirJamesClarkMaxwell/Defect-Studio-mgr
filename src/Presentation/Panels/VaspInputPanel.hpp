#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Core/Utils/Memory.hpp"
#include "Core/Utils/Path.hpp"
#include "Domain/Vasp/IncarCalcTypes.hpp"
#include "Domain/Vasp/IncarDocument.hpp"
#include "Domain/Vasp/IncarValidation.hpp"
#include "Domain/Vasp/KpointsFile.hpp"
#include "IO/PoscarReader.hpp"
#include "Presentation/Panels/IPanel.hpp"

namespace DefectStudio
{
	// "Wejście VASP": form editor for the INCAR and KPOINTS of one folder. Typed widgets from the tag database,
	// presets, problems against the POSCAR next to them, changes against disk, raw text. A folder holding VASP
	// outputs is never written to (PRIME RULE): there only "Zapisz jako nowe obliczenie" is offered.
	class VaspInputPanel final : public IPanel
	{
	public:
		using OpenTextFile = std::function<void(const Path &)>;
		explicit VaspInputPanel(OpenTextFile openTextFile = {}, std::string title = "Wejście VASP", bool visibleByDefault = false);
		VaspInputPanel(const VaspInputPanel &other) = default;

		void Render() override;
		[[nodiscard]] PanelCategory GetCategory() const override { return PanelCategory::Project; }
		[[nodiscard]] Ref<IPanel> Clone() const override;

		// `path` is a folder or a file in it; KPOINTS selects the KPOINTS tab. Makes the panel visible.
		void Open(const Path &path);

	private:
		void load(const Path &folder);
		void revalidate();
		void saveInPlace();
		void saveAsNewCalculation();
		void drawHeader();
		void drawIncarTab();
		// Calculation type (task 126): type combo, guess, "Uzupełnij", template buttons.
		void drawCalcType();
		void drawTemplates();
		void incarEdited();
		[[nodiscard]] const Vasp::IncarCalcType *currentCalcType() const;
		// The type and its active addons: what the INCAR is checked against.
		[[nodiscard]] std::vector<const Vasp::IncarCalcType *> activeCalcTypes() const;
		void drawAddons();
		void drawFillRequired();
		void drawIncarTags();
		void drawAddTag();
		void drawKpointsTab();
		[[nodiscard]] bool incarChanged() const { return m_Incar.Serialize() != m_DiskIncar; }
		[[nodiscard]] bool kpointsChanged() const { return m_Kpoints.Serialize() != m_DiskKpoints; }

		OpenTextFile m_OpenTextFile;
		Path m_Folder;
		Vasp::IncarDocument m_Incar;
		Vasp::IncarDocument m_DiskIncarDocument;
		std::string m_DiskIncar;
		Vasp::KpointsFile m_Kpoints;
		std::string m_DiskKpoints;
		std::optional<VaspStructureHeader> m_Structure;
		Vasp::IncarContext m_Context;
		Vasp::IncarTagDatabase m_Tags;
		std::string m_TagsError;
		bool m_TagsLoaded = false;
		std::vector<Vasp::IncarCalcType> m_CalcTypes;
		std::string m_CalcTypesError;
		std::vector<Vasp::IncarProblem> m_Problems;
		std::string m_RawIncar;
		std::string m_AddTagFilter;
		std::string m_Status;
		bool m_Protected = false;
		bool m_ContcarAsPoscar = true;
		bool m_ShowRawIncar = false;
		bool m_SelectKpointsTab = false;
		float m_Spacing = 0.25f;
	};
} // namespace DefectStudio
