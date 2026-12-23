#include "Core/dspch.hpp"

#include "Presentation/EditorLayer.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "Presentation/Panels/DefectEnergeticsSession.hpp"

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

		// E_b at `fermi` on the corners of BindingCurve.
		double CurveAt(const std::vector<std::array<double, 2>> &curve, const double fermi)
		{
			for (std::size_t i = 1; i < curve.size(); ++i)
				if (fermi <= curve[i][0])
					return curve[i - 1][1] + (curve[i][1] - curve[i - 1][1]) * (fermi - curve[i - 1][0]) / (curve[i][0] - curve[i - 1][0]);
			return curve.empty() ? 0.0 : curve.back()[1];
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
		return commands;
	}
} // namespace DefectStudio
