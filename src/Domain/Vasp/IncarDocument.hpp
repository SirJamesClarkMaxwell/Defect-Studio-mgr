#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace DefectStudio::Vasp
{
	// An INCAR as text the user wrote: comments, blank lines, order and "A = 1; B = 2" lines are kept. Lines the
	// editor did not touch serialize byte for byte; an edited line is rewritten as "TAG = value[; ...]  # comment".
	// Tags are upper-cased; values are kept as written (trimmed). Backslash continuation joins lines.
	class IncarDocument
	{
	public:
		struct Assignment
		{
			std::string tag;   // upper case
			std::string value; // trimmed text after '='
		};

		[[nodiscard]] static IncarDocument Parse(std::string_view text);
		[[nodiscard]] std::string Serialize() const;

		// First occurrence (VASP reads the first one).
		[[nodiscard]] std::optional<std::string> Get(std::string_view tag) const;
		[[nodiscard]] bool Has(std::string_view tag) const { return Get(tag).has_value(); }
		// Every assignment in file order, duplicates included.
		[[nodiscard]] std::vector<Assignment> Assignments() const;
		// Tags that appear more than once.
		[[nodiscard]] std::vector<std::string> DuplicateTags() const;

		// Replaces the first occurrence in place; a new tag goes on its own line at the end.
		void Set(std::string_view tag, std::string_view value);
		// Removes every occurrence; a line left with neither assignments nor comment disappears.
		void Remove(std::string_view tag);

		// App metadata VASP ignores: comment lines "# DefectStudio: <key> = <value>" (task 126: calculation type).
		[[nodiscard]] std::optional<std::string> GetMarker(std::string_view key) const;
		// Replaces the marker line, or adds one after the markers leading the file (all markers stay at the top,
		// ahead of every tag); an empty value removes it.
		void SetMarker(std::string_view key, std::string_view value);

	private:
		struct Line
		{
			std::string raw; // original text, newline(s) included, used while !dirty
			std::vector<Assignment> assignments;
			std::string comment; // "# ..." or "! ..." incl. the marker, empty if none
			bool dirty = false;
		};
		std::vector<Line> m_Lines;
	};

	[[nodiscard]] std::string ToUpperAscii(std::string_view text);

	// Value parsing in VASP's own forms. Bools: .TRUE./T/TRUE/.T. (any case) and the false forms.
	// Numbers accept Fortran D exponents. Arrays expand "N*value" repeats.
	[[nodiscard]] std::optional<bool> ParseIncarBool(std::string_view value);
	[[nodiscard]] std::optional<long long> ParseIncarInt(std::string_view value);
	[[nodiscard]] std::optional<double> ParseIncarFloat(std::string_view value);
	// Whitespace-separated words with N*x expanded; nullopt on a malformed repeat.
	[[nodiscard]] std::optional<std::vector<std::string>> ExpandIncarArray(std::string_view value);
} // namespace DefectStudio::Vasp
