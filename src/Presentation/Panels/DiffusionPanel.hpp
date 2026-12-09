#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "Core/JobSystem/JobSystemTypes.hpp"
#include "Core/Utils/Memory.hpp"
#include "Core/Utils/Path.hpp"
#include "Domain/Crystal/ElementProperties.hpp"
#include "Domain/Diffusion/Neb.hpp"
#include "Presentation/Panels/IPanel.hpp"

namespace DefectStudio
{
	class JobSystem;
	class NebImagesJob;
	class RendererLayer;
	struct RendererWindowState;

	// "Dyfuzja (NEB)" (task 120). Wyniki: a NEB folder 00..NN -> energy profile, barriers, TSV, image k shown
	// in a renderer window. Generuj: two endpoint windows -> images by linear MIC interpolation or along
	// selected scene paths (one migrating atom per path), optional IDPP for the rest, written as 00..NN/POSCAR
	// into a new folder. INCAR / run_computations come from the job library (job_neb.py), not from here.
	class DiffusionPanel final : public IPanel
	{
	public:
		DiffusionPanel(RendererLayer &rendererLayer, WeakRef<JobSystem> jobSystem,
			ElementPropertiesTable elementProperties, std::function<Path()> projectDirectory,
			std::string title = "Dyfuzja (NEB)", bool visibleByDefault = false);
		DiffusionPanel(const DiffusionPanel &other) = default;

		void Render() override;
		[[nodiscard]] PanelCategory GetCategory() const override { return PanelCategory::Structure; }
		[[nodiscard]] Ref<IPanel> Clone() const override;

	private:
		// DiffusionPanel.cpp
		void pollJob();
		void submit(Ref<NebImagesJob> job);
		[[nodiscard]] RendererWindowState *findWindow(const std::string &windowId) const;
		bool windowCombo(const char *label, std::string &windowId) const;
		void restorePositions();
		void showPositions(const std::string &windowId, const std::vector<glm::dvec3> &positions);
		[[nodiscard]] Path projectRelativeDefault(const std::string &leaf) const;

		// DiffusionPanelResults.cpp
		void drawResults();
		void drawProfilePlot();
		void drawImagePlayer();
		void exportTsv();

		// DiffusionPanelGenerate.cpp
		void drawGenerate();
		void drawSampling(bool curveMode);
		void buildPreview();
		void drawPreview();
		void saveImages();
		[[nodiscard]] std::string endpointBlocker() const;

		RendererLayer *m_RendererLayer = nullptr;
		WeakRef<JobSystem> m_JobSystem;
		ElementPropertiesTable m_ElementProperties;
		std::function<Path()> m_ProjectDirectory;

		Ref<NebImagesJob> m_Job;
		JobId m_JobId = 0;
		std::string m_Error;
		std::string m_Message;

		// Wyniki
		std::string m_ResultsFolder;
		std::vector<Diffusion::NebImage> m_Images;
		Diffusion::NebProfile m_Profile;
		int m_ImageIndex = 0;
		bool m_Playing = false;
		double m_PlayClock = 0.0;
		float m_FramesPerSecond = 2.0f;
		std::string m_PlayerWindowId;
		bool m_PlayerDirty = false; // show the current image once (after loading / a table click)

		// Positions overwritten in a renderer window (player or preview), restored on demand.
		std::optional<std::vector<glm::vec3>> m_RestPositions;
		std::string m_RestWindowId;

		// Generuj
		std::string m_StartWindowId;
		std::string m_EndWindowId;
		bool m_CurveMode = false;
		bool m_Idpp = false;
		Diffusion::SamplingSettings m_Sampling;
		float m_SamplingCenter = 0.5f;   // DragFloat mirrors of m_Sampling
		float m_SamplingStrength = 4.0f;
		std::vector<float> m_ManualPositions{0.25f, 0.5f, 0.75f};
		std::vector<int> m_AtomOverrides; // per selected path, -1 = automatic
		std::vector<std::vector<glm::dvec3>> m_Preview;
		std::vector<std::string> m_PreviewSpecies;
		glm::dmat3 m_PreviewCell{1.0};
		std::vector<int> m_MigratingAtoms;
		std::vector<double> m_PreviewFractions;
		std::vector<std::string> m_PreviewWarnings;
		int m_PreviewImage = 0;
		std::string m_OutputFolder;
	};
} // namespace DefectStudio
