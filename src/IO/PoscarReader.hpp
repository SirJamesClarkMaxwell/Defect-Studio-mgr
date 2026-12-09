#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "Core/Utils/Path.hpp"

namespace DefectStudio
{
	// A VASP 5 POSCAR / CONTCAR / volumetric-file header: lattice, species and positions. VASP 4 files (no symbols
	// line) are rejected. Direct and Cartesian coordinates; positions are returned fractional.
	struct VaspStructureHeader
	{
		std::array<glm::dvec3, 3> lattice{}; // lattice vectors, A (scale applied)
		std::vector<std::string> symbols;    // per species, file order ("Ge_d" -> "Ge")
		std::vector<int> counts;             // per species
		std::vector<std::string> species;    // one per atom
		std::vector<glm::dvec3> fractional;  // one per atom
	};

	[[nodiscard]] std::optional<VaspStructureHeader> ReadPoscarStructure(const Path &file);
} // namespace DefectStudio
