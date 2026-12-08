#include "Core/dspch.hpp"

#include "Presentation/Panels/DiffusionPanel.hpp"

#include <imgui.h>

#include "Core/JobSystem/JobSystem.hpp"
#include "Renderer/RendererLayer.hpp"
#include "Renderer/RendererWindowState.hpp"
#include "ScientificRuntime/Python/NebImagesBridge.hpp"

namespace DefectStudio
{
	DiffusionPanel::DiffusionPanel(RendererLayer &rendererLayer, WeakRef<JobSystem> jobSystem,
		ElementPropertiesTable elementProperties, std::function<Path()> projectDirectory, std::string title,
		bool visibleByDefault)
		: IPanel(std::move(title), visibleByDefault), m_RendererLayer(&rendererLayer), m_JobSystem(std::move(jobSystem)),
		  m_ElementProperties(std::move(elementProperties)), m_ProjectDirectory(std::move(projectDirectory))
	{
	}

	Ref<IPanel> DiffusionPanel::Clone() const
	{
		return CreateRef<DiffusionPanel>(*this);
	}

	void DiffusionPanel::Render()
	{
		ZoneScopedN("Panel.DiffusionPanel.Render");
		if (!IsVisible())
		{
			restorePositions();
			return;
		}
		pollJob();

		bool open = true;
		if (!ImGui::Begin(GetTitle().c_str(), &open))
		{
			ImGui::End();
			SetVisible(open);
			return;
		}
		if (ImGui::BeginTabBar("##diffusionTabs"))
		{
			if (ImGui::BeginTabItem("Wyniki"))
			{
				drawResults();
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem("Generuj"))
			{
				drawGenerate();
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}
		if (m_Job != nullptr)
			ImGui::TextDisabled("Python pracuje…");
		if (!m_Error.empty())
			ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", m_Error.c_str());
		if (!m_Message.empty())
			ImGui::TextWrapped("%s", m_Message.c_str());
		ImGui::End();
		SetVisible(open);
	}

	void DiffusionPanel::submit(Ref<NebImagesJob> job)
	{
		Ref<JobSystem> jobSystem = m_JobSystem.lock();
		if (jobSystem == nullptr || m_Job != nullptr)
			return;
		m_Error.clear();
		m_Message.clear();
		m_Job = std::move(job);
		m_JobId = jobSystem->Submit(m_Job, JobPriority::Normal);
	}

	void DiffusionPanel::pollJob()
	{
		if (m_Job == nullptr)
			return;
		Ref<JobSystem> jobSystem = m_JobSystem.lock();
		const std::optional<JobSnapshot> snapshot = jobSystem ? jobSystem->GetJob(m_JobId) : std::nullopt;
		if (snapshot.has_value() && (snapshot->status == JobStatus::Queued || snapshot->status == JobStatus::Running))
			return;

		const Ref<NebImagesJob> job = std::move(m_Job);
		m_Job.reset();
		m_JobId = 0;
		if (job->IsRead() && job->GetImages().has_value())
		{
			restorePositions();
			m_Images = *job->GetImages();
			m_Profile = Diffusion::BuildNebProfile(m_Images);
			m_ImageIndex = 0;
			m_Playing = false;
			m_PlayerDirty = true;
			m_Message = std::format("Wczytano {} obrazów z {}", m_Images.size(), job->GetFolder().String());
		}
		else if (!job->IsRead() && job->GetBuilt().has_value())
		{
			if (job->GetRequest()->idpp)
				m_Preview = *job->GetBuilt();
			m_Message = std::format("Zapisano {} obrazów (00..{:02d}) do {}", job->GetBuilt()->size(),
				job->GetBuilt()->size() - 1, job->GetFolder().String());
			m_ResultsFolder = job->GetFolder().Utf8();
		}
		else
			m_Error = snapshot.has_value() && !snapshot->errorMessage.empty() ? snapshot->errorMessage : "Zadanie NEB nie powiodło się.";
	}

	RendererWindowState *DiffusionPanel::findWindow(const std::string &windowId) const
	{
		for (RendererWindowState &window : m_RendererLayer->GetWindows())
			if (window.windowId == windowId)
				return &window;
		return nullptr;
	}

	bool DiffusionPanel::windowCombo(const char *label, std::string &windowId) const
	{
		if (windowId.empty() || findWindow(windowId) == nullptr)
			windowId = m_RendererLayer->GetLastFocusedViewportWindowId();
		const RendererWindowState *current = findWindow(windowId);
		bool changed = false;
		if (ImGui::BeginCombo(label, current != nullptr ? current->title.c_str() : "(brak okna)"))
		{
			for (const RendererWindowState &window : m_RendererLayer->GetWindows())
				if (ImGui::Selectable((window.title + "##" + window.windowId).c_str(), window.windowId == windowId))
				{
					windowId = window.windowId;
					changed = true;
				}
			ImGui::EndCombo();
		}
		return changed;
	}

	void DiffusionPanel::showPositions(const std::string &windowId, const std::vector<glm::dvec3> &positions)
	{
		if (m_RestPositions.has_value() && m_RestWindowId != windowId)
			restorePositions();
		RendererWindowState *window = findWindow(windowId);
		if (window == nullptr || window->structure.atoms.size() != positions.size())
			return;
		if (!m_RestPositions.has_value())
		{
			m_RestPositions.emplace();
			for (const auto &atom : window->structure.atoms)
				m_RestPositions->push_back(atom.cartesianPosition);
			m_RestWindowId = windowId;
		}
		for (std::size_t i = 0; i < positions.size(); ++i)
			window->structure.atoms[i].cartesianPosition = glm::vec3(positions[i]);
	}

	void DiffusionPanel::restorePositions()
	{
		if (!m_RestPositions.has_value())
			return;
		if (RendererWindowState *window = findWindow(m_RestWindowId);
			window != nullptr && window->structure.atoms.size() == m_RestPositions->size())
			for (std::size_t i = 0; i < m_RestPositions->size(); ++i)
				window->structure.atoms[i].cartesianPosition = (*m_RestPositions)[i];
		m_RestPositions.reset();
		m_RestWindowId.clear();
	}

	Path DiffusionPanel::projectRelativeDefault(const std::string &leaf) const
	{
		const Path project = m_ProjectDirectory ? m_ProjectDirectory() : Path{};
		return project.Empty() ? Path{} : project / "neb" / leaf;
	}
} // namespace DefectStudio
