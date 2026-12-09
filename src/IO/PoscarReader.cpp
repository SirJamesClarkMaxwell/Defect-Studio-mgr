#include "Core/dspch.hpp"

#include "IO/PoscarReader.hpp"

#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>

namespace DefectStudio
{
	std::optional<VaspStructureHeader> ReadPoscarStructure(const Path &file)
	{
		std::ifstream input(file.Native());
		std::string line;
		const auto next = [&]() { return static_cast<bool>(std::getline(input, line)); };
		double scale = 0.0;
		if (!next() || !next() || !(std::istringstream(line) >> scale) || !(scale > 0.0))
			return std::nullopt;
		VaspStructureHeader header;
		for (auto &vector : header.lattice)
			if (!next() || !(std::istringstream(line) >> vector.x >> vector.y >> vector.z))
				return std::nullopt;
		for (auto &vector : header.lattice)
			vector *= scale;

		if (!next())
			return std::nullopt;
		std::istringstream symbolWords(line);
		for (std::string symbol; symbolWords >> symbol;)
			header.symbols.push_back(symbol.substr(0, symbol.find_first_of("_/"))); // POTCAR names: "Ge_d"
		if (!next())
			return std::nullopt;
		std::istringstream countWords(line);
		for (int count = 0; countWords >> count;)
			header.counts.push_back(count);
		// VASP 4 has no symbols line: its counts parse as "symbols" and the mode line as no counts.
		if (header.symbols.empty() || header.symbols.size() != header.counts.size() ||
			!std::isalpha(static_cast<unsigned char>(header.symbols.front().front())))
			return std::nullopt;
		const auto firstLetter = [&]() {
			const std::size_t at = line.find_first_not_of(" \t");
			return at == std::string::npos ? '\0' : static_cast<char>(std::tolower(static_cast<unsigned char>(line[at])));
		};
		if (!next() || (firstLetter() == 's' && !next())) // [Selective dynamics]
			return std::nullopt;
		const char mode = firstLetter();
		const bool cartesian = mode == 'c' || mode == 'k';
		if (!cartesian && mode != 'd')
			return std::nullopt;
		const glm::dmat3 cell(header.lattice[0], header.lattice[1], header.lattice[2]);
		if (cartesian && std::abs(glm::determinant(cell)) <= 1e-9)
			return std::nullopt;
		const glm::dmat3 toFractional = cartesian ? glm::inverse(cell) : glm::dmat3(1.0);
		for (std::size_t s = 0; s < header.symbols.size(); ++s)
			for (int i = 0; i < header.counts[s]; ++i)
			{
				glm::dvec3 position;
				if (!next() || !(std::istringstream(line) >> position.x >> position.y >> position.z))
					return std::nullopt;
				header.species.push_back(header.symbols[s]);
				header.fractional.push_back(cartesian ? toFractional * (position * scale) : position);
			}
		return header;
	}
} // namespace DefectStudio
