#pragma once

#include <map>
#include <string>

#include "Core/Utils/Path.hpp"

namespace DefectStudio::VaspFolder
{
	// PRIME RULE: a folder that already holds VASP outputs is a calculation, and the app never overwrites a file
	// in it. True when OUTCAR, OSZICAR or vasprun.xml exists, or CONTCAR exists and is non-empty.
	[[nodiscard]] bool HoldsOutputs(const Path &directory);

	// True when saving over `file` would break the PRIME RULE: it exists and its folder holds outputs.
	[[nodiscard]] bool IsProtectedFile(const Path &file);

	// "<dir>-2", "<dir>-3", ... next to `directory`: the first name that does not exist yet.
	[[nodiscard]] Path NextFreeSibling(const Path &directory);

	// Creates `target` (must not exist) with the inputs of `source`: INCAR, KPOINTS, POSCAR, POTCAR (each
	// only if present). With `contcarAsPoscar` a non-empty CONTCAR becomes the POSCAR. `overrides` (file name
	// -> text) are written last, e.g. the edited INCAR. Nothing in `source` is touched.
	// ponytail: the four inputs only; job scripts and extra files are copied by hand.
	[[nodiscard]] bool CreateInputCopy(const Path &source, const Path &target, bool contcarAsPoscar,
		const std::map<std::string, std::string> &overrides, std::string &error);
} // namespace DefectStudio::VaspFolder
