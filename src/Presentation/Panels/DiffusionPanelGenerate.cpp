#include "Core/dspch.hpp"

#include "Presentation/Panels/DiffusionPanel.hpp"

#include <algorithm>
#include <filesystem>
#include <format>
#include <variant>

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <nlohmann/json.hpp>

#include "Core/Platform/FileDialog.hpp"
#include "Renderer/Path/PathBindingResolver.hpp"
#include "Renderer/Path/PathEvaluator.hpp"
#include "Renderer/Path/PathSystem.hpp"
#include "Renderer/RendererWindowState.hpp"
#include "Renderer/Scene/SceneSystem.hpp"
#include "ScientificRuntime/Python/NebImagesBridge.hpp"

namespace DefectStudio
{
	namespace
	{
		const ImVec4 WarningColor(1.0f, 0.5f, 0.4f, 1.0f);

		[[nodiscard]] std::vector<glm::dvec3> Positions(const RendererWindowState &window)
		{
			std::vector<glm::dvec3> positions;
			for (const RendererAtomData &atom : window.structure.atoms)
				positions.emplace_back(atom.cartesianPosition);
			return positions;
		}

		[[nodiscard]] std::vector<std::string> Species(const RendererWindowState &window)
		{
			std::vector<std::string> species;
			for (const RendererAtomData &atom : window.structure.atoms)
				species.push_back(atom.element);
			return species;
		}

		struct SampledPath
		{
			std::vector<double> nodeFractions;
			ResolvedNodes resolved;
			std::vector<double> cumulative;
		};

		[[nodiscard]] std::optional<SampledPath> Prepare(const ScenePath &path, const RendererWindowState &window)
		{
			SampledPath sampled;
			sampled.resolved = ResolveNodePositions(path, SceneSystem::MakePathBindingContext(window));
			sampled.cumulative = CumulativeLengths(path, sampled.resolved);
			if (sampled.cumulative.size() < 2 || sampled.cumulative.back() <= 0.0)
				return std::nullopt;
			for (const double length : sampled.cumulative)
				sampled.nodeFractions.push_back(length / sampled.cumulative.back());
			return sampled;
		}

		// Points at arc-length fractions; nullopt when any evaluation fails.
		[[nodiscard]] std::optional<std::vector<glm::dvec3>> PointsAt(
			const ScenePath &path, const SampledPath &sampled, const std::vector<double> &fractions)
		{
			std::vector<glm::dvec3> points;
			const std::vector<double> &cumulative = sampled.cumulative;
			for (const double fraction : fractions)
			{
				const double s = fraction * cumulative.back();
				std::size_t segment = 0;
				while (segment + 2 < cumulative.size() && s > cumulative[segment + 1])
					++segment;
				const Result<double> t = SegmentParamAtLength(path, sampled.resolved, segment,
					std::clamp(s - cumulative[segment], 0.0, cumulative[segment + 1] - cumulative[segment]));
				if (!t)
					return std::nullopt;
				const Result<PathSample> sample = EvaluateSegment(path, sampled.resolved, segment, std::clamp(*t, 0.0, 1.0));
				if (!sample)
					return std::nullopt;
				points.push_back(sample->position);
			}
			return points;
		}

		[[nodiscard]] int AutomaticAtom(const ScenePath &path, const SampledPath &sampled, const std::vector<glm::dvec3> &atoms,
			const glm::dmat3 &cell)
		{
			if (path.nodes.empty())
				return -1;
			if (const auto *bound = std::get_if<PathBinding::CopyPosition>(&path.nodes.front().binding.value))
				return static_cast<int>(bound->atomIndex);
			int best = -1;
			double bestDistance = 1e30;
			const glm::dvec3 first(sampled.resolved.positions.front());
			for (std::size_t i = 0; i < atoms.size(); ++i)
			{
				const double distance = glm::length(Diffusion::MinimumImage(atoms[i] - first, cell));
				if (distance < bestDistance)
				{
					bestDistance = distance;
					best = static_cast<int>(i);
				}
			}
			return best;
		}

		const char *SamplingLabels[] = {"Równomiernie", "Zagęszczenie", "W węzłach krzywej", "Ręcznie"};
	} // namespace

	std::string DiffusionPanel::endpointBlocker() const
	{
		const RendererWindowState *start = findWindow(m_StartWindowId);
		const RendererWindowState *end = findWindow(m_EndWindowId);
		if (start == nullptr || end == nullptr)
			return "Otwórz obie struktury końcowe w oknach 3D i wybierz je powyżej.";
		if (start == end)
			return "Początek i koniec to to samo okno.";
		switch (Diffusion::CheckEndpoints(Species(*start), Species(*end), glm::dmat3(start->structure.lattice),
			glm::dmat3(end->structure.lattice)))
		{
		case Diffusion::EndpointCheck::Ok:
			return {};
		case Diffusion::EndpointCheck::AtomCountDiffers:
			return std::format("Różna liczba atomów: {} i {}.", start->structure.atoms.size(), end->structure.atoms.size());
		case Diffusion::EndpointCheck::SpeciesDiffer:
			return "Różne pierwiastki w końcach.";
		case Diffusion::EndpointCheck::SpeciesOrderDiffers:
			return "Te same pierwiastki, inna kolejność atomów - ustaw tę samą kolejność w obu POSCAR.";
		case Diffusion::EndpointCheck::CellDiffers:
			return "Różne komórki (> 1e-3 Å).";
		}
		return {};
	}

	void DiffusionPanel::drawGenerate()
	{
		ImGui::SetNextItemWidth(260.0f);
		windowCombo("Początek (00)", m_StartWindowId);
		ImGui::SetNextItemWidth(260.0f);
		windowCombo("Koniec (NN)", m_EndWindowId);
		const std::string blocker = endpointBlocker();
		if (!blocker.empty())
			ImGui::TextColored(WarningColor, "%s", blocker.c_str());

		int curve = m_CurveMode ? 1 : 0;
		ImGui::RadioButton("Liniowo (MIC)", &curve, 0);
		ImGui::SameLine();
		ImGui::RadioButton("Wzdłuż krzywych", &curve, 1);
		m_CurveMode = curve == 1;

		if (m_CurveMode)
		{
			const RendererWindowState *start = findWindow(m_StartWindowId);
			const std::size_t selected = start != nullptr ? start->selectedScenePaths.size() : 0;
			m_AtomOverrides.resize(selected, -1);
			if (selected == 0)
				ImGui::TextColored(WarningColor, "Zaznacz krzywą (ścieżkę) w oknie początku - jedna krzywa = jeden migrujący atom.");
			for (std::size_t i = 0; i < selected && start->paths != nullptr; ++i)
			{
				const ScenePath *path = start->paths->Store().Find(start->selectedScenePaths[i]);
				if (path == nullptr)
					continue;
				ImGui::PushID(static_cast<int>(i));
				ImGui::BulletText("%s", path->name.c_str());
				ImGui::SameLine();
				ImGui::SetNextItemWidth(110.0f);
				ImGui::DragInt("atom", &m_AtomOverrides[i], 0.2f, -1, static_cast<int>(start->structure.atoms.size()) - 1,
					m_AtomOverrides[i] < 0 ? "auto" : "%d");
				ImGui::SetItemTooltip("-1 = atom związany z pierwszym węzłem krzywej, inaczej najbliższy mu atom.");
				ImGui::PopID();
			}
		}
		drawSampling(m_CurveMode);
		ImGui::Checkbox(m_CurveMode ? "IDPP dla pozostałych atomów" : "IDPP", &m_Idpp);
		ImGui::SetItemTooltip("ASE idpp_interpolate na obrazach startowych; atomy z krzywych zostają na krzywej.");

		ImGui::BeginDisabled(!blocker.empty() || (m_CurveMode && m_AtomOverrides.empty()));
		if (ImGui::Button("Podgląd"))
			buildPreview();
		ImGui::EndDisabled();
		if (!blocker.empty())
			ImGui::SetItemTooltip("%s", blocker.c_str());
		drawPreview();
	}

	void DiffusionPanel::drawSampling(bool curveMode)
	{
		int mode = static_cast<int>(m_Sampling.mode);
		if (!curveMode && m_Sampling.mode == Diffusion::SamplingMode::AtNodes)
			mode = 0;
		ImGui::SetNextItemWidth(200.0f);
		if (ImGui::BeginCombo("Próbkowanie", SamplingLabels[mode]))
		{
			for (int i = 0; i < 4; ++i)
			{
				const bool disabled = i == 2 && !curveMode;
				ImGui::BeginDisabled(disabled);
				if (ImGui::Selectable(SamplingLabels[i], mode == i))
					mode = i;
				ImGui::EndDisabled();
				if (disabled)
					ImGui::SetItemTooltip("Tylko w trybie krzywych.");
			}
			ImGui::EndCombo();
		}
		m_Sampling.mode = static_cast<Diffusion::SamplingMode>(mode);
		switch (m_Sampling.mode)
		{
		case Diffusion::SamplingMode::Clustered:
			ImGui::SetNextItemWidth(120.0f);
			ImGui::DragFloat("##center", &m_SamplingCenter, 0.005f, 0.0f, 1.0f, "środek %.2f");
			ImGui::SameLine();
			ImGui::SetNextItemWidth(120.0f);
			ImGui::DragFloat("##strength", &m_SamplingStrength, 0.05f, 0.0f, 50.0f, "siła %.2f");
			m_Sampling.center = m_SamplingCenter;
			m_Sampling.strength = m_SamplingStrength;
			[[fallthrough]];
		case Diffusion::SamplingMode::Uniform:
			ImGui::SetNextItemWidth(120.0f);
			ImGui::DragInt("Obrazy pośrednie (IMAGES)", &m_Sampling.intermediateCount, 0.1f, 1, 32);
			break;
		case Diffusion::SamplingMode::AtNodes:
			ImGui::TextDisabled("Jeden obraz na każdy węzeł pierwszej krzywej.");
			break;
		case Diffusion::SamplingMode::Manual:
			for (std::size_t i = 0; i < m_ManualPositions.size(); ++i)
			{
				ImGui::PushID(static_cast<int>(i));
				ImGui::SetNextItemWidth(120.0f);
				ImGui::DragFloat("##pos", &m_ManualPositions[i], 0.002f, 0.0f, 1.0f, "%.3f");
				ImGui::SameLine();
				if (ImGui::SmallButton("-"))
				{
					m_ManualPositions.erase(m_ManualPositions.begin() + static_cast<std::ptrdiff_t>(i));
					ImGui::PopID();
					break;
				}
				ImGui::PopID();
			}
			if (ImGui::SmallButton("+"))
				m_ManualPositions.push_back(m_ManualPositions.empty() ? 0.5f : std::min(1.0f, m_ManualPositions.back() + 0.1f));
			m_Sampling.manual.assign(m_ManualPositions.begin(), m_ManualPositions.end());
			break;
		}
		if (m_Sampling.mode != Diffusion::SamplingMode::Uniform)
			ImGui::TextDisabled("NEB ze stałą sprężyną wyrównuje odstępy - rozkład startowy zmieni się w trakcie obliczeń.");
	}

	void DiffusionPanel::buildPreview()
	{
		m_Preview.clear();
		m_PreviewWarnings.clear();
		m_MigratingAtoms.clear();
		const RendererWindowState *start = findWindow(m_StartWindowId);
		const RendererWindowState *end = findWindow(m_EndWindowId);
		if (start == nullptr || end == nullptr || !endpointBlocker().empty())
			return;
		m_PreviewCell = glm::dmat3(start->structure.lattice);
		m_PreviewSpecies = Species(*start);
		const std::vector<glm::dvec3> startPositions = Positions(*start);
		const std::vector<glm::dvec3> endPositions = Positions(*end);

		std::vector<std::pair<const ScenePath *, SampledPath>> paths;
		if (m_CurveMode && start->paths != nullptr)
			for (const SceneObjectId id : start->selectedScenePaths)
				if (const ScenePath *path = start->paths->Store().Find(id))
				{
					if (std::optional<SampledPath> sampled = Prepare(*path, *start))
						paths.emplace_back(path, std::move(*sampled));
					else
						m_PreviewWarnings.push_back("Krzywa " + path->name + " ma zerową długość - pominięta.");
				}
		const std::vector<double> nodeFractions = paths.empty() ? std::vector<double>{} : paths.front().second.nodeFractions;
		m_PreviewFractions = Diffusion::SampleCurveParameters(m_Sampling, nodeFractions);
		m_Preview = Diffusion::InterpolateImages(startPositions, endPositions, m_PreviewCell, m_PreviewFractions);

		for (std::size_t i = 0; i < paths.size(); ++i)
		{
			const auto &[path, sampled] = paths[i];
			const int overrideAtom = i < m_AtomOverrides.size() ? m_AtomOverrides[i] : -1;
			const int atom = overrideAtom >= 0 ? overrideAtom : AutomaticAtom(*path, sampled, startPositions, m_PreviewCell);
			std::optional<std::vector<glm::dvec3>> points = PointsAt(*path, sampled, m_PreviewFractions);
			if (atom < 0 || static_cast<std::size_t>(atom) >= startPositions.size() || !points)
			{
				m_PreviewWarnings.push_back("Krzywa " + path->name + ": nie można wyznaczyć punktów albo atomu.");
				continue;
			}
			// Ends stay exactly the endpoint structures; the curve drives the interior images only.
			points->front() = m_Preview.front()[static_cast<std::size_t>(atom)];
			const glm::dvec3 curveEnd = points->back();
			points->back() = m_Preview.back()[static_cast<std::size_t>(atom)];
			const double endGap = glm::length(Diffusion::MinimumImage(curveEnd - points->back(), m_PreviewCell));
			if (endGap > 0.1)
				m_PreviewWarnings.push_back(std::format("Krzywa {} kończy się {:.2f} Å od atomu {} w strukturze końcowej.",
					path->name, endGap, atom));
			(void)Diffusion::PlaceMigratingAtom(m_Preview, atom, *points);
			m_MigratingAtoms.push_back(atom);
		}
		m_PreviewImage = 0;
		const std::string leaf = std::format("{}-{}-{}img", start->title, end->title, m_Preview.size() >= 2 ? m_Preview.size() - 2 : 0);
		if (m_OutputFolder.empty())
			m_OutputFolder = projectRelativeDefault(leaf).Utf8();
	}

	void DiffusionPanel::drawPreview()
	{
		for (const std::string &warning : m_PreviewWarnings)
			ImGui::TextColored(WarningColor, "%s", warning.c_str());
		if (m_Preview.empty())
			return;

		ImGui::SeparatorText(std::format("Podgląd: {} obrazów", m_Preview.size()).c_str());
		std::vector<double> radii;
		for (const std::string &species : m_PreviewSpecies)
			radii.push_back(m_ElementProperties.CovalentRadius(species));
		const std::vector<int> watched = m_MigratingAtoms.empty() ? std::vector<int>{} : m_MigratingAtoms;
		if (ImGui::BeginTable("##nebPreview", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
				ImVec2(0.0f, std::min(240.0f, 26.0f * static_cast<float>(m_Preview.size() + 1)))))
		{
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn("Obraz");
			ImGui::TableSetupColumn("s");
			ImGui::TableSetupColumn("Atom migrujący [Å]");
			ImGui::TableSetupColumn("Najbliższy kontakt");
			ImGui::TableHeadersRow();
			for (std::size_t k = 0; k < m_Preview.size(); ++k)
			{
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				if (ImGui::Selectable(std::format("{:02d}", k).c_str(), static_cast<int>(k) == m_PreviewImage,
						ImGuiSelectableFlags_SpanAllColumns))
				{
					m_PreviewImage = static_cast<int>(k);
					showPositions(m_StartWindowId, m_Preview[k]);
				}
				ImGui::TableNextColumn();
				ImGui::Text("%.3f", k < m_PreviewFractions.size() ? m_PreviewFractions[k] : 0.0);
				ImGui::TableNextColumn();
				for (const int atom : watched)
				{
					const glm::dvec3 &p = m_Preview[k][static_cast<std::size_t>(atom)];
					ImGui::Text("%d: %.3f %.3f %.3f", atom, p.x, p.y, p.z);
				}
				if (watched.empty())
					ImGui::TextDisabled("—");
				ImGui::TableNextColumn();
				std::vector<int> atoms = watched;
				if (atoms.empty())
				{
					// Linear mode: the worst contact over all atoms of this image.
					for (int i = 0; i < static_cast<int>(m_Preview[k].size()); ++i)
						atoms.push_back(i);
				}
				Diffusion::Contact worst;
				int worstAtom = -1;
				worst.ratio = 1e30;
				for (const int atom : atoms)
					if (const Diffusion::Contact contact = Diffusion::NearestContact(m_Preview[k], atom, m_PreviewCell, radii);
						contact.otherIndex >= 0 && contact.ratio < worst.ratio)
					{
						worst = contact;
						worstAtom = atom;
					}
				if (worstAtom >= 0)
				{
					const std::string text = std::format("{}–{}: {:.2f} Å ({:.2f})", worstAtom, worst.otherIndex, worst.distance, worst.ratio);
					if (worst.ratio < Diffusion::ContactWarningRatio)
						ImGui::TextColored(WarningColor, "%s", text.c_str());
					else
						ImGui::TextUnformatted(text.c_str());
				}
			}
			ImGui::EndTable();
		}
		ImGui::TextDisabled("Klik w wiersz pokazuje obraz w oknie początku. Stosunek = odległość / suma promieni kowalencyjnych.");
		ImGui::BeginDisabled(!m_RestPositions.has_value());
		if (ImGui::Button("Przywróć okno"))
			restorePositions();
		ImGui::EndDisabled();

		ImGui::SeparatorText("Zapis");
		ImGui::SetNextItemWidth(-90.0f);
		ImGui::InputText("##nebOut", &m_OutputFolder);
		ImGui::SameLine();
		if (ImGui::Button("Wybierz…##nebOut"))
			if (const auto picked = Platform::PickFolder(Path::FromUtf8(m_OutputFolder)); picked && picked->has_value())
				m_OutputFolder = (*picked)->Utf8();
		std::string blocker;
		std::error_code ec;
		if (m_Job != nullptr)
			blocker = "Poprzednie zadanie jeszcze działa.";
		else if (m_OutputFolder.empty())
			blocker = "Wybierz folder wyjściowy (nowy, w projekcie).";
		else if (std::filesystem::exists(Path::FromUtf8(m_OutputFolder).Native(), ec) &&
			!std::filesystem::is_empty(Path::FromUtf8(m_OutputFolder).Native(), ec))
			blocker = "Folder istnieje i nie jest pusty - wybierz nowy.";
		ImGui::BeginDisabled(!blocker.empty());
		if (ImGui::Button(m_Idpp ? "IDPP i zapisz obrazy" : "Zapisz obrazy"))
			saveImages();
		ImGui::EndDisabled();
		if (!blocker.empty())
			ImGui::SetItemTooltip("%s", blocker.c_str());
		else
			ImGui::SetItemTooltip("00..NN/POSCAR w kolejności atomów początku + neb_images.json. INCAR/run_computations: skrypt 'Zadanie - NEB'.");
	}

	void DiffusionPanel::saveImages()
	{
		NebBuildRequest request;
		request.cell = m_PreviewCell;
		request.species = m_PreviewSpecies;
		request.images = m_Preview;
		request.idpp = m_Idpp;
		request.fixedAtoms = m_MigratingAtoms;
		request.outputDirectory = Path::FromUtf8(m_OutputFolder);
		const RendererWindowState *start = findWindow(m_StartWindowId);
		const RendererWindowState *end = findWindow(m_EndWindowId);
		nlohmann::json provenance = {
			{"start", start != nullptr ? start->structure.sourcePath.Utf8() : std::string{}},
			{"end", end != nullptr ? end->structure.sourcePath.Utf8() : std::string{}},
			{"mode", m_CurveMode ? "curve" : "linear"},
			{"sampling", SamplingLabels[static_cast<int>(m_Sampling.mode)]},
			{"fractions", m_PreviewFractions},
			{"center", m_Sampling.center},
			{"strength", m_Sampling.strength},
			{"migrating_atoms", m_MigratingAtoms},
			{"idpp", m_Idpp}};
		request.provenanceJson = provenance.dump();
		submit(CreateRef<NebImagesJob>(std::move(request)));
	}
} // namespace DefectStudio
