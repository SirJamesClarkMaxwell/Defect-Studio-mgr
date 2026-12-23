#pragma once

#include <array>
#include <string>
#include <unordered_map>

#include "Core/JobSystem/JobSystemTypes.hpp"
#include "Core/Utils/Memory.hpp"
#include "Core/Utils/Path.hpp"
#include "Presentation/Figures/PlotData.hpp"

namespace DefectStudio
{
	class JobSystem;

	// "Rycina…" next to a plot: saves its PlotData as <project>/figures/<name>.figure.json and renders
	// it with matplotlib (render_figure.py) in a job. One per session, shared by its plots.
	class FigureExporter
	{
	public:
		explicit FigureExporter(WeakRef<JobSystem> jobs) : m_JobSystem(std::move(jobs)) {}
		~FigureExporter() { Cancel(); }
		FigureExporter(const FigureExporter &) = delete;
		FigureExporter &operator=(const FigureExporter &) = delete;

		void Draw(const PlotData &plot, const std::string &label, const Path &project); // on the current line
		void Poll();
		void Cancel();

	private:
		struct State
		{
			std::array<char, 512> name{};
			float widthCm = 8.5f, heightCm = 6.5f;
			bool pdf = true, svg = false, png = false;
		};
		void submit(const Path &specPath, bool all);

		WeakRef<JobSystem> m_JobSystem;
		std::unordered_map<std::string, State> m_States;
		Path m_Project;
		JobId m_JobId = 0;
		std::string m_Message, m_MessageOwner; // the plot that asked
	};
} // namespace DefectStudio
