#pragma once

#include <functional>
#include <string>

#include "Core/JobSystem/JobSystemTypes.hpp"
#include "Core/Utils/Memory.hpp"
#include "Core/Utils/Path.hpp"
#include "Domain/Series/SeriesResults.hpp"
#include "Presentation/Panels/IPanel.hpp"

namespace DefectStudio
{
	class JobSystem;
	class LibraryScriptJob;

	// "Serie" (task 128): a series folder written by the series_* library scripts (series.json) -> "Zbierz" runs
	// series_collect.py, which writes series_results.json + .tsv into the project's analysis/series/<name>/ (never
	// into the series folder), then the panel shows point states, the kind's plot (KPOINTS ΔE/atom with a
	// tolerance band, EOS E(V) with fits, AEXX gap with a target line, relative energies, supercell E_def - E_bulk)
	// and the fit parameters.
	class SeriesPanel final : public IPanel
	{
	public:
		SeriesPanel(WeakRef<JobSystem> jobSystem, std::function<Path()> projectDirectory, std::string title = "Serie",
			bool visibleByDefault = false);
		SeriesPanel(const SeriesPanel &other) = default;

		void Render() override;
		[[nodiscard]] PanelCategory GetCategory() const override { return PanelCategory::Analysis; }
		[[nodiscard]] Ref<IPanel> Clone() const override;

	private:
		void drawFolder();
		void drawSummary();
		void drawKpointsControls();
		void drawAexxControls();
		void drawPlot();
		void drawFits();
		void drawTable();
		void collect();
		void pollJob();
		void loadResults();
		[[nodiscard]] Path resultsDirectory() const;

		WeakRef<JobSystem> m_JobSystem;
		std::function<Path()> m_ProjectDirectory;

		std::string m_SeriesFolder;
		Ref<LibraryScriptJob> m_Job;
		JobId m_JobId = 0;
		SeriesResults m_Results;
		bool m_Loaded = false;
		std::string m_Error;
		std::string m_Message;

		float m_ToleranceMeV = 1.0f; // KPOINTS: |ΔE/atom| band
		float m_TargetGap = 6.0f;    // AEXX: target gap line
		bool m_ShowTarget = false;
		bool m_LogY = true;          // KPOINTS: log |ΔE/atom| so the converged tail is readable
		float m_PlotHeight = 300.0f;
	};
} // namespace DefectStudio
