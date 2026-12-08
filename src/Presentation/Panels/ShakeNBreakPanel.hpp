#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Core/JobSystem/JobSystemTypes.hpp"
#include "Core/Utils/Memory.hpp"
#include "Core/Utils/Path.hpp"
#include "Domain/Defects/ShakeNBreakResults.hpp"
#include "Presentation/Panels/IPanel.hpp"

namespace DefectStudio
{
	class EventBus;
	class JobSystem;
	class ShakeNBreakScanJob;

	// "ShakeNBreak" (task 119): read-only view of a ShakeNBreak folder tree - ΔE vs bond distortion per
	// defect and charge, lowest distortion flagged when it beats Unperturbed by more than a threshold, TSV,
	// open Unperturbed + lowest in 3D, copy the lowest CONTCAR into a NEW project folder for job_relax.py.
	class ShakeNBreakPanel final : public IPanel
	{
	public:
		ShakeNBreakPanel(WeakRef<JobSystem> jobSystem, Ref<EventBus> eventBus, std::function<Path()> projectDirectory,
			std::string title = "ShakeNBreak", bool visibleByDefault = false);
		ShakeNBreakPanel(const ShakeNBreakPanel &other) = default;

		void Render() override;
		[[nodiscard]] PanelCategory GetCategory() const override { return PanelCategory::Structure; }
		[[nodiscard]] Ref<IPanel> Clone() const override;

	private:
		void pollJob();
		void drawDefectPlot(const std::string &defect);
		void drawChargeState(std::size_t index);
		void exportTsv();
		void showIn3d(const ShakeNBreak::ChargeState &state, const ShakeNBreak::Analysis &analysis);
		void copyLowest(const ShakeNBreak::ChargeState &state, const ShakeNBreak::Analysis &analysis);

		WeakRef<JobSystem> m_JobSystem;
		Ref<EventBus> m_EventBus;
		std::function<Path()> m_ProjectDirectory;

		std::string m_Folder;
		float m_ThresholdMeV = 1.0f;
		Ref<ShakeNBreakScanJob> m_Job;
		JobId m_JobId = 0;
		std::vector<ShakeNBreak::ChargeState> m_States;
		std::string m_Error;
		std::string m_Message;
	};
} // namespace DefectStudio
