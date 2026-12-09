#include "Core/dspch.hpp"

#include "Domain/Scripts/PythonTraceback.hpp"

#include <regex>

namespace DefectStudio
{
	std::vector<PythonErrorLine> ParsePythonTraceback(std::string_view standardError)
	{
		static const std::regex frame(R"re(^\s*File "(.+)", line (\d+))re");
		std::vector<PythonErrorLine> frames;
		std::string message; // last unindented line: "NameError: ...", "SyntaxError: ..."
		std::size_t start = 0;
		while (start < standardError.size())
		{
			std::size_t end = standardError.find('\n', start);
			if (end == std::string_view::npos)
				end = standardError.size();
			std::string line(standardError.substr(start, end - start));
			if (!line.empty() && line.back() == '\r')
				line.pop_back();
			std::smatch match;
			if (std::regex_search(line, match, frame))
				frames.push_back({match[1].str(), std::stoi(match[2].str()), {}});
			else if (!line.empty() && line.front() != ' ' && line.front() != '\t' && !line.starts_with("Traceback"))
				message = line;
			start = end + 1;
		}
		for (PythonErrorLine &entry : frames)
			entry.message = message;
		return frames;
	}
} // namespace DefectStudio
