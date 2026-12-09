#include "Core/dspch.hpp"

#include "Domain/Vasp/IncarDocument.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <set>

namespace DefectStudio::Vasp
{
	namespace
	{
		[[nodiscard]] std::string_view Trim(std::string_view text)
		{
			const std::size_t first = text.find_first_not_of(" \t\r\n");
			if (first == std::string_view::npos)
				return {};
			const std::size_t last = text.find_last_not_of(" \t\r\n");
			return text.substr(first, last - first + 1);
		}

		// Index of the first character outside double quotes that is in `stops`, or npos.
		[[nodiscard]] std::size_t FindUnquoted(std::string_view text, std::string_view stops, std::size_t from = 0)
		{
			bool quoted = false;
			for (std::size_t i = from; i < text.size(); ++i)
			{
				if (text[i] == '"')
					quoted = !quoted;
				else if (!quoted && stops.find(text[i]) != std::string_view::npos)
					return i;
			}
			return std::string_view::npos;
		}
	} // namespace

	std::string ToUpperAscii(std::string_view text)
	{
		std::string upper(text);
		for (char &c : upper)
			c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
		return upper;
	}

	IncarDocument IncarDocument::Parse(std::string_view text)
	{
		IncarDocument document;
		std::size_t position = 0;
		while (position < text.size())
		{
			Line line;
			std::string content;
			// One logical line: physical lines joined while the content ends with a backslash.
			while (position < text.size())
			{
				const std::size_t newline = text.find('\n', position);
				const std::size_t end = newline == std::string_view::npos ? text.size() : newline + 1;
				const std::string_view physical = text.substr(position, end - position);
				line.raw += physical;
				position = end;
				std::string_view body = physical;
				while (!body.empty() && (body.back() == '\n' || body.back() == '\r'))
					body.remove_suffix(1);
				const std::size_t comment = FindUnquoted(body, "#!");
				const std::string_view code = Trim(body.substr(0, comment));
				if (comment == std::string_view::npos && !code.empty() && code.back() == '\\')
				{
					content += code.substr(0, code.size() - 1);
					content += ' ';
					continue;
				}
				content += body;
				break;
			}

			const std::size_t comment = FindUnquoted(content, "#!");
			if (comment != std::string::npos)
				line.comment = std::string(Trim(std::string_view(content).substr(comment)));
			const std::string_view code = std::string_view(content).substr(0, comment);
			for (std::size_t start = 0; start <= code.size();)
			{
				const std::size_t stop = FindUnquoted(code, ";", start);
				const std::string_view segment = code.substr(start, stop == std::string_view::npos ? std::string_view::npos : stop - start);
				const std::size_t equals = segment.find('=');
				if (equals != std::string_view::npos && !Trim(segment.substr(0, equals)).empty())
					line.assignments.push_back({ToUpperAscii(Trim(segment.substr(0, equals))), std::string(Trim(segment.substr(equals + 1)))});
				if (stop == std::string_view::npos)
					break;
				start = stop + 1;
			}
			document.m_Lines.push_back(std::move(line));
		}
		return document;
	}

	std::string IncarDocument::Serialize() const
	{
		std::string text;
		for (const Line &line : m_Lines)
		{
			if (!line.dirty)
			{
				text += line.raw;
				continue;
			}
			if (!text.empty() && text.back() != '\n')
				text += '\n';
			std::string rebuilt;
			for (const Assignment &assignment : line.assignments)
				rebuilt += (rebuilt.empty() ? "" : "; ") + assignment.tag + " = " + assignment.value;
			if (!line.comment.empty())
				rebuilt += (rebuilt.empty() ? "" : "  ") + line.comment;
			text += rebuilt + (line.raw.ends_with("\r\n") ? "\r\n" : "\n");
		}
		return text;
	}

	std::optional<std::string> IncarDocument::Get(std::string_view tag) const
	{
		const std::string upper = ToUpperAscii(tag);
		for (const Line &line : m_Lines)
			for (const Assignment &assignment : line.assignments)
				if (assignment.tag == upper)
					return assignment.value;
		return std::nullopt;
	}

	std::vector<IncarDocument::Assignment> IncarDocument::Assignments() const
	{
		std::vector<Assignment> all;
		for (const Line &line : m_Lines)
			all.insert(all.end(), line.assignments.begin(), line.assignments.end());
		return all;
	}

	std::vector<std::string> IncarDocument::DuplicateTags() const
	{
		std::set<std::string> seen;
		std::vector<std::string> duplicates;
		for (const Assignment &assignment : Assignments())
			if (!seen.insert(assignment.tag).second &&
				std::find(duplicates.begin(), duplicates.end(), assignment.tag) == duplicates.end())
				duplicates.push_back(assignment.tag);
		return duplicates;
	}

	void IncarDocument::Set(std::string_view tag, std::string_view value)
	{
		const std::string upper = ToUpperAscii(tag);
		for (Line &line : m_Lines)
			for (Assignment &assignment : line.assignments)
				if (assignment.tag == upper)
				{
					if (assignment.value != value)
					{
						assignment.value = std::string(value);
						line.dirty = true;
					}
					return;
				}
		Line line;
		line.assignments.push_back({upper, std::string(value)});
		line.dirty = true;
		m_Lines.push_back(std::move(line));
	}

	namespace
	{
		constexpr std::string_view MarkerPrefix = "# DefectStudio:";

		// "<key> = <value>" of a marker line, or nullopt for any other line.
		[[nodiscard]] std::optional<std::pair<std::string, std::string>> MarkerOf(
			const std::vector<IncarDocument::Assignment> &assignments, std::string_view comment)
		{
			if (!assignments.empty() || !comment.starts_with(MarkerPrefix))
				return std::nullopt;
			const std::string_view body = comment.substr(MarkerPrefix.size());
			const std::size_t equals = body.find('=');
			if (equals == std::string_view::npos)
				return std::nullopt;
			return std::pair{std::string(Trim(body.substr(0, equals))), std::string(Trim(body.substr(equals + 1)))};
		}
	} // namespace

	std::optional<std::string> IncarDocument::GetMarker(std::string_view key) const
	{
		for (const Line &line : m_Lines)
			if (const auto marker = MarkerOf(line.assignments, line.comment); marker && marker->first == key)
				return marker->second;
		return std::nullopt;
	}

	void IncarDocument::SetMarker(std::string_view key, std::string_view value)
	{
		const std::string comment = std::string(MarkerPrefix) + " " + std::string(key) + " = " + std::string(value);
		for (auto it = m_Lines.begin(); it != m_Lines.end(); ++it)
		{
			const auto marker = MarkerOf(it->assignments, it->comment);
			if (!marker || marker->first != key)
				continue;
			if (value.empty())
				m_Lines.erase(it);
			else if (it->comment != comment)
			{
				it->comment = comment;
				it->dirty = true;
			}
			return;
		}
		if (value.empty())
			return;
		// Markers stay together at the very top, ahead of every tag (tools that rewrite the INCAR, puntukas
		// among them, keep or restore them there): a new one goes after the markers already leading the file.
		auto position = m_Lines.begin();
		while (position != m_Lines.end() && MarkerOf(position->assignments, position->comment))
			++position;
		Line line;
		line.comment = comment;
		line.dirty = true;
		m_Lines.insert(position, std::move(line));
	}

	void IncarDocument::Remove(std::string_view tag)
	{
		const std::string upper = ToUpperAscii(tag);
		for (Line &line : m_Lines)
		{
			const std::size_t before = line.assignments.size();
			std::erase_if(line.assignments, [&](const Assignment &assignment) { return assignment.tag == upper; });
			line.dirty = line.dirty || line.assignments.size() != before;
		}
		std::erase_if(m_Lines, [](const Line &line) { return line.dirty && line.assignments.empty() && line.comment.empty(); });
	}

	std::optional<bool> ParseIncarBool(std::string_view value)
	{
		std::string word = ToUpperAscii(Trim(value));
		std::erase(word, '.');
		if (word == "T" || word == "TRUE")
			return true;
		if (word == "F" || word == "FALSE")
			return false;
		return std::nullopt;
	}

	std::optional<long long> ParseIncarInt(std::string_view value)
	{
		std::string_view word = Trim(value);
		if (!word.empty() && word.front() == '+')
			word.remove_prefix(1);
		long long number = 0;
		const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), number);
		if (word.empty() || error != std::errc{} || end != word.data() + word.size())
			return std::nullopt;
		return number;
	}

	std::optional<double> ParseIncarFloat(std::string_view value)
	{
		std::string word(Trim(value));
		if (!word.empty() && word.front() == '+')
			word.erase(word.begin());
		for (char &c : word)
			if (c == 'd' || c == 'D')
				c = 'E';
		double number = 0.0;
		const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), number);
		if (word.empty() || error != std::errc{} || end != word.data() + word.size())
			return std::nullopt;
		return number;
	}

	std::optional<std::vector<std::string>> ExpandIncarArray(std::string_view value)
	{
		std::vector<std::string> words;
		const std::string_view text = Trim(value);
		for (std::size_t start = 0; start < text.size();)
		{
			const std::size_t first = text.find_first_not_of(" \t", start);
			if (first == std::string_view::npos)
				break;
			const std::size_t last = std::min(text.find_first_of(" \t", first), text.size());
			const std::string_view word = text.substr(first, last - first);
			start = last;
			const std::size_t star = word.find('*');
			if (star == std::string_view::npos)
			{
				words.emplace_back(word);
				continue;
			}
			const std::optional<long long> repeat = ParseIncarInt(word.substr(0, star));
			if (!repeat || *repeat <= 0 || *repeat > 1000000 || star + 1 >= word.size())
				return std::nullopt;
			words.insert(words.end(), static_cast<std::size_t>(*repeat), std::string(word.substr(star + 1)));
		}
		return words;
	}
} // namespace DefectStudio::Vasp
