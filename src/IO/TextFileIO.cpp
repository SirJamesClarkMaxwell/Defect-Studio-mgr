#include "Core/dspch.hpp"

#include "IO/TextFileIO.hpp"

#include <fstream>
#include <iterator>

namespace DefectStudio
{
	bool TextFileIO::Save(const Path &path, std::string_view text, std::string &error)
	{
		if (path.Empty())
		{
			error = "Target path is empty";
			return false;
		}

		if (!path.parent_path().empty())
		{
			std::error_code directoryError;
			FileSystem::CreateDirectories(path.parent_path().Native(), directoryError);
			if (directoryError)
			{
				error = directoryError.message();
				return false;
			}
		}

		std::ofstream stream(path.Native(), std::ios::binary | std::ios::trunc);
		if (!stream)
		{
			error = "Unable to open file for writing: " + path.String();
			return false;
		}

		stream.write(text.data(), static_cast<std::streamsize>(text.size()));
		if (stream.good())
			return true;

		error = "Unable to write file: " + path.String();
		return false;
	}

	bool TextFileIO::Load(const Path &path, std::string &text, std::string &error)
	{
		if (path.Empty())
		{
			error = "Target path is empty";
			return false;
		}

		std::ifstream stream(path.Native(), std::ios::binary);
		if (!stream)
		{
			error = "Unable to open file for reading: " + path.String();
			return false;
		}

		text.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
		return true;
	}

	TextFormat TextFileIO::DetectFormat(std::string_view text)
	{
		TextFormat format;
		format.utf8Bom = text.starts_with("\xEF\xBB\xBF");
		const std::size_t lineFeed = text.find('\n');
		format.crlf = lineFeed != std::string_view::npos && lineFeed > 0 && text[lineFeed - 1] == '\r';
		return format;
	}

	std::string TextFileIO::ApplyFormat(std::string_view lfText, TextFormat format)
	{
		std::string out;
		out.reserve(lfText.size() + (format.crlf ? lfText.size() / 32 : 0) + 3);
		if (format.utf8Bom)
			out += "\xEF\xBB\xBF";
		for (std::size_t i = 0; i < lfText.size(); ++i)
		{
			if (format.crlf && lfText[i] == '\n' && (i == 0 || lfText[i - 1] != '\r'))
				out += '\r';
			out += lfText[i];
		}
		return out;
	}
} // namespace DefectStudio