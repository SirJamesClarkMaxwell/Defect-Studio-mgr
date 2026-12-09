#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>

#include <glm/glm.hpp>

namespace DefectStudio::Vasp
{
	// A KPOINTS file. Grid modes (Gamma, Monkhorst-Pack) and the fully automatic length mode are editable;
	// explicit lists, line mode and generating-vector grids are kept as raw text and written back unchanged.
	struct KpointsFile
	{
		enum class Mode
		{
			Gamma,
			MonkhorstPack,
			AutoLength, // "Auto" + R_k: VASP picks N_i = max(1, int(R_k |b_i| + 0.5))
			Raw,
		};
		std::string comment = "k-points";
		Mode mode = Mode::Gamma;
		std::array<int, 3> grid{1, 1, 1};
		std::array<double, 3> shift{0.0, 0.0, 0.0};
		double length = 20.0; // R_k in Angstrom for AutoLength
		std::string raw;      // whole text for Raw

		[[nodiscard]] static KpointsFile Parse(std::string_view text);
		[[nodiscard]] std::string Serialize() const;
	};

	// Grid with N_i = max(1, ceil(|b_i| / spacing)), |b_i| including 2 pi: VASP's KSPACING rule (spacing in 1/A).
	// `lattice` rows are the real-space vectors in Angstrom; a singular cell gives {1, 1, 1}.
	[[nodiscard]] std::array<int, 3> KpointGridForSpacing(const std::array<glm::dvec3, 3> &lattice, double spacing);
} // namespace DefectStudio::Vasp
