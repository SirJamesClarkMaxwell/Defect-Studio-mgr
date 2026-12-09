#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Domain/Vasp/IncarDocument.hpp"
#include "Domain/Vasp/IncarValidation.hpp"

namespace DefectStudio::Vasp
{
	// One required tag of a calculation type. Rule, as written in calc_types.yaml:
	//   "*"            present with any value
	//   "a|b|c"        one of the values (a YAML list is stored this way)
	//   ">0" "<=1E-7"  numeric comparison (>, >=, <, <=)
	//   anything else  equal; bools compare as bools (.TRUE. = T), numbers as numbers, text case-insensitively
	struct IncarRequirement
	{
		std::string tag; // upper case
		std::string rule;
	};

	// A calculation type (relaxation, SCF, ...) from install/app/data/vasp/calc_types.yaml (task 126).
	struct IncarCalcType
	{
		std::string id; // stored in the INCAR marker "# DefectStudio: typ = <id>"
		std::string name;
		std::string description;
		bool addon = false; // combines with the type (HSE06, spin state); listed in the "dodatki" marker
		std::string group;  // addons: at most one active per group (e.g. "spin")
		std::vector<std::pair<std::string, std::string>> templateTags; // file order
		std::vector<IncarRequirement> required;
	};

	inline constexpr const char *CalcTypeMarkerKey = "typ";
	inline constexpr const char *AddonsMarkerKey = "dodatki"; // "# DefectStudio: dodatki = hse06, triplet"

	[[nodiscard]] std::vector<std::string> ActiveAddons(const IncarDocument &document);
	// Turning an addon on turns off the other addons of its group.
	void SetAddon(IncarDocument &document, const std::vector<IncarCalcType> &types, std::string_view id, bool on);

	// Empty when `value` (nullopt = tag absent) satisfies the rule, else what is wrong.
	[[nodiscard]] std::optional<std::string> CheckRequirement(const IncarRequirement &requirement, const std::optional<std::string> &value);

	// One Error per unmet requirement of `type`.
	[[nodiscard]] std::vector<IncarProblem> CheckCalcType(const IncarDocument &document, const IncarCalcType &type);

	// Sets the template value of every unmet requirement that has one; returns how many tags were set.
	// Requirements without a template value (FERWE, FERDO, ...) stay for the user to write.
	int FillRequiredFromTemplate(IncarDocument &document, const IncarCalcType &type);

	// The non-addon type whose requirements all hold, the one with most requirements first; nullptr if none.
	[[nodiscard]] const IncarCalcType *GuessCalcType(const IncarDocument &document, const std::vector<IncarCalcType> &types);
} // namespace DefectStudio::Vasp
