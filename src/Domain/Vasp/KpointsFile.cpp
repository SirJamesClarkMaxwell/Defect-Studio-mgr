#include "Core/dspch.hpp"

#include "Domain/Vasp/KpointsFile.hpp"

#include <cctype>
#include <cmath>
#include <format>
#include <numbers>
#include <sstream>
#include <vector>

namespace DefectStudio::Vasp
{
	KpointsFile KpointsFile::Parse(std::string_view text)
	{
		KpointsFile file;
		file.mode = Mode::Raw;
		file.raw = std::string(text);
		std::vector<std::string> lines;
		std::istringstream stream(file.raw);
		for (std::string line; std::getline(stream, line);)
		{
			if (!line.empty() && line.back() == '\r')
				line.pop_back();
			lines.push_back(line);
		}
		int count = -1;
		if (lines.size() < 4 || !(std::istringstream(lines[1]) >> count) || count != 0)
			return file;
		const std::size_t first = lines[2].find_first_not_of(" \t");
		const char letter = first == std::string::npos ? '\0' : static_cast<char>(std::tolower(static_cast<unsigned char>(lines[2][first])));
		KpointsFile parsed;
		parsed.comment = lines[0];
		if (letter == 'a')
		{
			if (!(std::istringstream(lines[3]) >> parsed.length) || !(parsed.length > 0.0))
				return file;
			parsed.mode = Mode::AutoLength;
			return parsed;
		}
		if (letter != 'g' && letter != 'm')
			return file;
		parsed.mode = letter == 'g' ? Mode::Gamma : Mode::MonkhorstPack;
		std::istringstream gridWords(lines[3]);
		for (int &n : parsed.grid)
			if (!(gridWords >> n) || n < 1)
				return file;
		if (lines.size() > 4 && lines[4].find_first_not_of(" \t") != std::string::npos)
		{
			std::istringstream shiftWords(lines[4]);
			for (double &s : parsed.shift)
				if (!(shiftWords >> s))
					return file;
		}
		return parsed;
	}

	std::string KpointsFile::Serialize() const
	{
		switch (mode)
		{
		case Mode::Raw:
			return raw;
		case Mode::AutoLength:
			return std::format("{}\n0\nAuto\n  {}\n", comment, length);
		case Mode::Gamma:
		case Mode::MonkhorstPack:
			return std::format("{}\n0\n{}\n  {} {} {}\n  {} {} {}\n", comment, mode == Mode::Gamma ? "Gamma" : "Monkhorst-Pack",
				grid[0], grid[1], grid[2], shift[0], shift[1], shift[2]);
		}
		return raw;
	}

	std::array<int, 3> KpointGridForSpacing(const std::array<glm::dvec3, 3> &lattice, double spacing)
	{
		const double volume = glm::dot(lattice[0], glm::cross(lattice[1], lattice[2]));
		std::array<int, 3> grid{1, 1, 1};
		if (!(std::abs(volume) > 1e-9) || !(spacing > 0.0))
			return grid;
		for (int i = 0; i < 3; ++i)
		{
			const double reciprocal =
				2.0 * std::numbers::pi * glm::length(glm::cross(lattice[(i + 1) % 3], lattice[(i + 2) % 3])) / std::abs(volume);
			grid[i] = std::max(1, static_cast<int>(std::ceil(reciprocal / spacing - 1e-9)));
		}
		return grid;
	}
} // namespace DefectStudio::Vasp
