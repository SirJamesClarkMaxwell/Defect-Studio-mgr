#pragma once

#include <string>

#include "Core/Utils/Path.hpp"
#include "Domain/Vasp/IncarValidation.hpp"

namespace DefectStudio::IncarTagsIO
{
	// Reads a tag database ("tags: {ENCUT: {type: float, category: ..., default: ..., unit: ..., description: ...,
	// allowed: [...]}}") into `database`; a tag already there is replaced, so a user file loaded after the shipped one
	// extends and overrides it. Types: string, bool, int, float, int_array, float_array.
	[[nodiscard]] bool Load(const Path &file, Vasp::IncarTagDatabase &database, std::string &error);

	// install/app/data/vasp/incar_tags.yaml, then install/users/default/vasp/incar_tags.yaml if present, both
	// under the working directory. Errors of either file are joined into `error`; what loaded is kept.
	[[nodiscard]] Vasp::IncarTagDatabase LoadDefault(std::string &error);
} // namespace DefectStudio::IncarTagsIO
