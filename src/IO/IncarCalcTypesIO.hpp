#pragma once

#include <string>
#include <vector>

#include "Core/Utils/Path.hpp"
#include "Domain/Vasp/IncarCalcTypes.hpp"

namespace DefectStudio::IncarCalcTypesIO
{
	// Reads "types: [{id, name, description, addon, group, template: {TAG: value}, require: {TAG: rule | [values]}}]"
	// into `types`; an id already there is replaced in place, so a user file loaded after the shipped one
	// overrides it and adds new ones at the end.
	[[nodiscard]] bool Load(const Path &file, std::vector<Vasp::IncarCalcType> &types, std::string &error);

	// install/app/data/vasp/calc_types.yaml, then install/users/default/vasp/calc_types.yaml if present.
	[[nodiscard]] std::vector<Vasp::IncarCalcType> LoadDefault(std::string &error);
} // namespace DefectStudio::IncarCalcTypesIO
