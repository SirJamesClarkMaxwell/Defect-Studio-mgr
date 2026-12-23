#include "Core/dspch.hpp"

#include "Presentation/EditorLayer.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "Core/EventSystem/BusEventSystem/EventBus.hpp"
#include "Events/RendererEvents.hpp"
#include "Presentation/Panels/DefectEnergeticsSession.hpp"
#include "Presentation/Panels/ViewportPicking.hpp"
#include "Renderer/RendererLayer.hpp"
#include "Renderer/Scene/SelectionHitTest.hpp"

namespace DefectStudio
{
	namespace
	{
		using json = nlohmann::json;

		double LowestAt(const EnergeticsDefectLines &lines, const double fermi)
		{
			double value = std::numeric_limits<double>::max();
			for (std::size_t k = 0; k < lines.intercepts.size(); ++k)
				value = std::min(value, lines.intercepts[k] + lines.charges[k] * fermi);
			return value;
		}
	} // namespace

	std::vector<RemoteControl::Command> EditorLayer::RemoteCommands()
	{
		std::vector<RemoteControl::Command> commands;
		const WeakRef<DefectEnergeticsSession> weak = m_DefectEnergeticsSession;
		const auto session = [weak] {
			auto locked = weak.lock();
			if (!locked)
				throw std::runtime_error("energetics session is not available");
			return locked;
		};

		commands.push_back({"energetics.state",
			"Energetics as numbers for one mu set (default: the session's): mu sets, gap, per defect the lowest "
			"E_f and its charge at E_F = 0, E_g/2, E_g, transition levels, binding energies at the same points.",
			R"({"type":"object","properties":{"mu_set":{"type":"string"}}})",
			[session](const std::string &arguments) {
				const auto energetics = session();
				const EnergeticsModel &model = energetics->Model();
				const json input = json::parse(arguments.empty() ? "{}" : arguments);
				int index = energetics->ActiveMuSet();
				if (const auto name = input.value("mu_set", std::string()); !name.empty())
				{
					const auto found = std::find_if(model.muSets.begin(), model.muSets.end(), [&](const auto &set) { return set.name == name; });
					if (found == model.muSets.end())
						throw std::invalid_argument("no mu set named " + name);
					index = static_cast<int>(found - model.muSets.begin());
				}
				json result;
				result["gap_eV"] = model.reference.gap;
				result["mu_sets"] = json::array();
				for (const auto &set : model.muSets)
					result["mu_sets"].push_back({{"name", set.name}, {"vertex", set.vertex}, {"delta_mu_eV", set.deltaMu}, {"violated", set.violated}});
				if (model.muSets.empty() || model.reference.gap <= 0.0)
					return result.dump();
				const auto &set = model.muSets[static_cast<std::size_t>(index)];
				result["mu_set"] = set.name;
				const double gap = model.reference.gap;
				const auto lines = FormationLines(model, energetics->File(), set.deltaMu);
				for (const auto &[defect, defectLines] : lines)
				{
					json entry;
					for (const auto &[label, fermi] : {std::pair{"E_F=0", 0.0}, {"E_F=gap/2", 0.5 * gap}, {"E_F=gap", gap}})
						entry["E_f_eV"][label] = LowestAt(defectLines, fermi);
					entry["levels_eV"] = json::array();
					for (const auto &level : defectLines.transitions)
						entry["levels_eV"].push_back({{"from", level.chargeFrom}, {"to", level.chargeTo}, {"level", level.level}});
					result["defects"][defect] = std::move(entry);
				}
				result["bindings"] = json::array();
				for (const auto &binding : energetics->File().bindings)
				{
					const auto curve = BindingCurve(lines, binding, gap);
					json entry{{"name", binding.name}, {"reactants", binding.reactants}, {"products", binding.products}};
					if (!curve.empty())
						for (const auto &[label, fermi] : {std::pair{"E_F=0", 0.0}, {"E_F=gap/2", 0.5 * gap}, {"E_F=gap", gap}})
							entry["E_b_eV"][label] = CurveAt(curve, fermi);
					result["bindings"].push_back(std::move(entry));
				}
				return result.dump();
			}});

		commands.push_back({"energetics.select_mu_set", "Show the mu set `name` in every window that follows the session.",
			R"({"type":"object","properties":{"name":{"type":"string"}},"required":["name"]})",
			[session](const std::string &arguments) {
				const auto energetics = session();
				const std::string name = json::parse(arguments).at("name").get<std::string>();
				const auto &sets = energetics->Model().muSets;
				const auto found = std::find_if(sets.begin(), sets.end(), [&](const auto &set) { return set.name == name; });
				if (found == sets.end())
					throw std::invalid_argument("no mu set named " + name);
				energetics->SelectMuSet(static_cast<int>(found - sets.begin()));
				return json{{"mu_set", name}}.dump();
			}});

		// A structure window by its title or id; without one, the last used.
		const auto structureWindow = [weakLayer = m_RendererLayer](const json &input) -> RendererWindowState & {
			const auto layer = weakLayer.lock();
			if (!layer)
				throw std::runtime_error("the renderer is not available");
			const std::string wanted = input.value("window", layer->GetLastFocusedViewportWindowId());
			for (RendererWindowState &window : layer->GetWindows())
				if (window.windowId == wanted || window.title == wanted)
					return window;
			std::string names;
			for (const RendererWindowState &window : layer->GetWindows())
				names += (names.empty() ? "" : ", ") + window.title;
			throw std::invalid_argument("no structure window '" + wanted + "'; open: " + names);
		};
		commands.push_back({"structure.atoms_in_view",
			"Atoms of a structure window inside the shown picture: index, element, position in Angstrom, pixel of the "
			"frame (a click there picks the atom when `front` is true), selected. `element` filters; `hidden_too` adds "
			"atoms behind others. Toolbars over the picture are not taken into account.",
			R"({"type":"object","properties":{"window":{"type":"string"},"element":{"type":"string"},"hidden_too":{"type":"boolean"}}})",
			[structureWindow](const std::string &arguments) {
				const json input = json::parse(arguments.empty() ? "{}" : arguments);
				const RendererWindowState &window = structureWindow(input);
				const std::string element = input.value("element", std::string());
				const bool hiddenToo = input.value("hidden_too", false);
				json result{{"window", window.title}, {"atoms", json::array()}};
				if (!window.camera)
					return result.dump();
				const glm::mat4 viewProjection = window.camera->ProjectionMatrix() * window.camera->ViewMatrix();
				for (std::size_t i = 0; i < window.structure.atoms.size(); ++i)
				{
					const RendererAtomData &atom = window.structure.atoms[i];
					if (!atom.visible || (!element.empty() && atom.element != element))
						continue;
					const auto pixel = SelectionHitTest::ProjectToScreen(viewProjection, window.viewportSize, atom.cartesianPosition + window.viewOffset);
					if (!pixel || pixel->x < 0.0f || pixel->y < 0.0f || pixel->x >= window.viewportSize.x || pixel->y >= window.viewportSize.y)
						continue;
					// The whole pixel a client can click, not the exact centre: in a column of atoms they differ.
					const glm::vec2 click = glm::round(window.viewportOrigin + *pixel);
					const auto ray = ComputeViewportPickRay(window, click - window.viewportOrigin, window.viewportSize);
					const bool front = ray && PickNearest(window, *ray).atom == i;
					if (!front && !hiddenToo)
						continue;
					const auto &selected = window.selectedAtomIndices;
					result["atoms"].push_back({{"index", i}, {"element", atom.element}, {"front", front},
						{"position", {atom.cartesianPosition.x, atom.cartesianPosition.y, atom.cartesianPosition.z}},
						{"x", static_cast<int>(click.x)}, {"y", static_cast<int>(click.y)},
						{"selected", std::find(selected.begin(), selected.end(), i) != selected.end()}});
				}
				return result.dump();
			}});
		commands.push_back({"structure.select_atoms", "Select the atoms with these indices (0-based, as in structure.atoms_in_view); an empty list clears the selection.",
			R"({"type":"object","properties":{"window":{"type":"string"},"indices":{"type":"array","items":{"type":"integer","minimum":0}}},"required":["indices"]})",
			[structureWindow, eventBus = m_EventBus](const std::string &arguments) {
				const json input = json::parse(arguments);
				const RendererWindowState &window = structureWindow(input);
				const auto indices = input.at("indices").get<std::set<std::size_t>>();
				if (!eventBus)
					throw std::runtime_error("the event bus is not available");
				if (!indices.empty() && *indices.rbegin() >= window.structure.atoms.size())
					throw std::invalid_argument("atom index " + std::to_string(*indices.rbegin()) + ": the structure has " + std::to_string(window.structure.atoms.size()) + " atoms");
				// The same events as clicks: the first replaces the selection, the others add to it.
				RendererEvents::Viewport::AtomSelectionRequested event;
				event.windowId = window.windowId;
				eventBus->Publish(event);
				event.additive = true;
				for (const std::size_t index : indices)
				{
					event.atomIndex = index;
					eventBus->Publish(event);
				}
				return json{{"window", window.title}, {"selected", window.selectedAtomIndices.size()}}.dump();
			}});
		return commands;
	}
} // namespace DefectStudio
