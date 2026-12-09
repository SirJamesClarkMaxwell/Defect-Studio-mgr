#pragma once

#include <string>
#include <string_view>

#include "Core/Utils/Path.hpp"

namespace DefectStudio
{
	// What an editor that normalises text to LF without BOM (ImGuiColorTextEdit) must put back on save.
	struct TextFormat
	{
		bool utf8Bom = false;
		bool crlf = false; // the first line break was CRLF
	};

	class TextFileIO final
	{
	public:
		TextFileIO() = delete;

		[[nodiscard]] static bool Save(const Path &path, std::string_view text, std::string &error);
		[[nodiscard]] static bool Load(const Path &path, std::string &text, std::string &error);

		[[nodiscard]] static TextFormat DetectFormat(std::string_view text);
		// LF text without BOM -> text in `format` (CR already in the text is kept as is).
		[[nodiscard]] static std::string ApplyFormat(std::string_view lfText, TextFormat format);
	};
} // namespace DefectStudio
