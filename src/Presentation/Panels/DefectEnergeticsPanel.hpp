#pragma once

#include <array>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <imgui.h>

#include "Presentation/Panels/DefectEnergeticsSession.hpp"
#include "Presentation/Panels/IPanel.hpp"
#include "Presentation/Panels/PlotWidgets.hpp"

namespace DefectStudio
{
	class DefectEnergeticsPanel final : public IPanel
	{
	public:
		enum class View { Conditions, Calculations, Formation, Transitions, Concentrations, Binding, StabilityMap };
		DefectEnergeticsPanel(Ref<DefectEnergeticsSession> session, View view, std::string title, bool visibleByDefault = false);
		void Render() override;
		[[nodiscard]] PanelCategory GetCategory() const override { return PanelCategory::Analysis; }
		[[nodiscard]] const char *GetSubcategory() const override { return "Energetyka defektów"; }
		[[nodiscard]] Ref<IPanel> Clone() const override;
		[[nodiscard]] const Ref<DefectEnergeticsSession> &Session() const { return m_Session; }
		// A window for one mu set, listed in EnergeticsFile::linkedPlots (EditorLayer keeps the two in step).
		[[nodiscard]] static DefectEnergeticsPanel CreateLinked(Ref<DefectEnergeticsSession> session, const EnergeticsLinkedPlot &link);
		[[nodiscard]] const std::optional<EnergeticsLinkedPlot> &Link() const { return m_Link; }

	private:
		void drawSource();
		void drawDefectSet();
		// `targets`: the clicked defect, or every selected one when it is part of the selection.
		void drawDefectContextMenu(const std::vector<std::string> &targets);
		void pickReference(const std::string &species);
		void drawRows();
		void drawCalculations(); // export, scan message, rows table and FNV queue
		void drawStateRow(std::size_t row, const SpeciesEnergies &mu);
		void drawChemicalPotentials();
		void drawMuReferences();
		void drawMuPhases();
		void drawMuSets();
		void drawMuCombo();
		void drawDefectFilter(); // which defects this view plots (per window)
		void drawBinding();
		void drawStabilityMap();
		void drawMapPlot(const std::string &x, const std::string &y);
		void drawMapMarkers(const std::string &x, const std::string &y);
		void drawMapPoints(const std::string &x, const std::string &y);
		void drawNewPointPopup();
		void chooseMuSet(int index); // this window's own set, or the session's
		// The mu set this window shows: its own (after "własny μ" or in a copy) or the session's.
		[[nodiscard]] int muSetIndex() const;
		void drawContinuations();
		void drawFormation();
		void drawFermiPlot(PlotData plot); // export buttons and a plot over E_F, fills the window
		void drawPlotExports(PlotData &plot);
		[[nodiscard]] static std::vector<glm::vec4> plotColours();
		void drawExport();
		void drawConcentrations();
		void drawConcentrationInputs();
		void drawConcentrationResults(int mode);
		void renderWindow();

		Ref<DefectEnergeticsSession> m_Session;
		View m_View;
		int m_ConcentrationLambda = 0, m_ConcentrationTemperature = 0, m_ConcentrationMap = 0;
		float m_ConcentrationHeight = 300.0f;
		std::array<char, 64> m_NewPhaseFormula{}, m_NewSetName{};
		// A copy (Clone) starts with its own mu set so two windows can show two conditions side by
		// side; empty = follow the session's active set.
		std::string m_OwnMuSet;
		std::set<std::string> m_HiddenInView, m_HiddenBindings;
		std::array<double, 2> m_PlotRange{}; // the axis follows the data only when it changes, so it can be zoomed
		std::set<std::string> m_LegendHidden;
		PlotExportState m_PlotExport;
		std::array<char, 64> m_NewBindingName{};
		std::vector<std::string> m_NewReactants, m_NewProducts;
		bool m_MapHeld = false, m_OpenNewPoint = false;
		std::array<std::string, 2> m_MapAxes;
		SpeciesEnergies m_NewPoint;
		std::array<char, 64> m_NewPointName{};
		std::optional<EnergeticsLinkedPlot> m_Link; // set: this window shows only that mu set
		ImGuiSelectionBasicStorage m_DefectSelection; // Ctrl/Shift+click in the rows table, by defect name hash
	};
} // namespace DefectStudio
