#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace DefectStudio
{
	// One `File "<file>", line <n>` frame of a Python traceback (also the SyntaxError form that
	// compile() raises), with the final exception line as its message.
	struct PythonErrorLine
	{
		std::string file;
		int line = 0; // 1-based, as Python prints it
		std::string message;
	};

	// Every frame in `standardError`, outermost first. Empty when there is no traceback.
	[[nodiscard]] std::vector<PythonErrorLine> ParsePythonTraceback(std::string_view standardError);
} // namespace DefectStudio
