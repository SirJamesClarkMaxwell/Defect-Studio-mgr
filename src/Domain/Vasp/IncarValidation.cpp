#include "Core/dspch.hpp"

#include "Domain/Vasp/IncarValidation.hpp"

#include <algorithm>
#include <format>

namespace DefectStudio::Vasp
{
	namespace
	{
		[[nodiscard]] std::string Normalized(std::string_view value)
		{
			std::string word = ToUpperAscii(value);
			std::erase(word, '"');
			const std::size_t first = word.find_first_not_of(" \t");
			const std::size_t last = word.find_last_not_of(" \t");
			return first == std::string::npos ? std::string{} : word.substr(first, last - first + 1);
		}

		[[nodiscard]] std::optional<std::string> CheckScalar(IncarTagType type, std::string_view word)
		{
			switch (type)
			{
			case IncarTagType::Bool:
				return ParseIncarBool(word) ? std::nullopt : std::optional<std::string>("oczekiwano .TRUE. lub .FALSE.");
			case IncarTagType::Int:
			case IncarTagType::IntArray:
				return ParseIncarInt(word) ? std::nullopt : std::optional<std::string>("oczekiwano liczby całkowitej");
			case IncarTagType::Float:
			case IncarTagType::FloatArray:
				return ParseIncarFloat(word) ? std::nullopt : std::optional<std::string>("oczekiwano liczby");
			case IncarTagType::String:
				return std::nullopt;
			}
			return std::nullopt;
		}

		[[nodiscard]] std::optional<long long> IntTag(const IncarDocument &document, std::string_view tag)
		{
			const std::optional<std::string> value = document.Get(tag);
			return value ? ParseIncarInt(*value) : std::nullopt;
		}

		[[nodiscard]] bool BoolTag(const IncarDocument &document, std::string_view tag)
		{
			const std::optional<std::string> value = document.Get(tag);
			return value && ParseIncarBool(*value).value_or(false);
		}
	} // namespace

	std::optional<std::string> CheckIncarValue(const IncarTagInfo &info, std::string_view value)
	{
		if (Normalized(value).empty())
			return "brak wartości";
		if (info.type == IncarTagType::IntArray || info.type == IncarTagType::FloatArray)
		{
			const std::optional<std::vector<std::string>> words = ExpandIncarArray(value);
			if (!words)
				return "błędne powtórzenie N*x";
			for (const std::string &word : *words)
				if (std::optional<std::string> problem = CheckScalar(info.type, word))
					return std::format("{} ({})", *problem, word);
			return std::nullopt;
		}
		if (std::optional<std::string> problem = CheckScalar(info.type, value))
			return problem;
		if (info.allowed.empty())
			return std::nullopt;
		const std::string word = info.type == IncarTagType::Int ? std::to_string(*ParseIncarInt(value)) : Normalized(value);
		if (std::find(info.allowed.begin(), info.allowed.end(), word) != info.allowed.end())
			return std::nullopt;
		std::string list;
		for (const std::string &allowed : info.allowed)
			list += (list.empty() ? "" : ", ") + allowed;
		return "dozwolone: " + list;
	}

	std::vector<IncarProblem> ValidateIncar(
		const IncarDocument &document, const IncarTagDatabase &database, const IncarContext &context)
	{
		using Severity = IncarProblem::Severity;
		std::vector<IncarProblem> problems;
		const auto add = [&](Severity severity, std::string tag, std::string message) {
			problems.push_back({severity, std::move(tag), std::move(message)});
		};

		for (const std::string &tag : document.DuplicateTags())
			add(Severity::Warning, tag, "występuje kilka razy - VASP czyta pierwsze wystąpienie");
		std::vector<std::string> checked;
		for (const IncarDocument::Assignment &assignment : document.Assignments())
		{
			if (std::find(checked.begin(), checked.end(), assignment.tag) != checked.end())
				continue; // VASP ignores later duplicates, so do the checks
			checked.push_back(assignment.tag);
			const auto info = database.find(assignment.tag);
			if (info == database.end())
				add(Severity::Warning, assignment.tag, "nieznany tag (brak w bazie tagów)");
			else if (std::optional<std::string> problem = CheckIncarValue(info->second, assignment.value))
				add(Severity::Error, assignment.tag, *problem);
		}

		const auto arrayLength = [&](std::string_view tag) -> std::optional<std::size_t> {
			const std::optional<std::string> value = document.Get(tag);
			if (!value)
				return std::nullopt;
			const auto words = ExpandIncarArray(*value);
			return words ? std::optional<std::size_t>(words->size()) : std::nullopt;
		};

		const std::optional<long long> ispin = IntTag(document, "ISPIN");
		const bool noncollinear = BoolTag(document, "LNONCOLLINEAR") || BoolTag(document, "LSORBIT");
		if (const std::optional<std::size_t> magmom = arrayLength("MAGMOM"))
		{
			if (!noncollinear && ispin.value_or(1) != 2)
				add(Severity::Warning, "MAGMOM", "MAGMOM bez ISPIN = 2 nie ma wpływu");
			if (context.atomCount)
			{
				const std::size_t expected = static_cast<std::size_t>(*context.atomCount) * (noncollinear ? 3 : 1);
				if (*magmom != expected)
					add(Severity::Error, "MAGMOM", std::format("{} wartości, POSCAR wymaga {}", *magmom, expected));
			}
		}

		if (BoolTag(document, "LDAU") && context.speciesCount)
			for (const char *tag : {"LDAUL", "LDAUU", "LDAUJ"})
				if (const std::optional<std::size_t> length = arrayLength(tag);
					length && *length != static_cast<std::size_t>(*context.speciesCount))
					add(Severity::Error, tag, std::format("{} wartości, POSCAR ma {} gatunków", *length, *context.speciesCount));

		const long long nsw = IntTag(document, "NSW").value_or(0);
		const std::optional<long long> ibrion = IntTag(document, "IBRION");
		if (ibrion && (*ibrion == 1 || *ibrion == 2 || *ibrion == 3) && nsw <= 0)
			add(Severity::Warning, "NSW", "IBRION relaksuje, ale NSW = 0: brak kroków jonowych");
		if (!ibrion && nsw > 1)
			add(Severity::Warning, "IBRION", "NSW > 1 bez IBRION: domyślnie IBRION = 0, czyli dynamika molekularna");

		const long long icharg = IntTag(document, "ICHARG").value_or(2);
		if ((icharg == 1 || icharg == 11) && !context.hasChgcar)
			add(Severity::Warning, "ICHARG", std::format("ICHARG = {} czyta CHGCAR, którego nie ma w folderze", icharg));
		const long long istart = IntTag(document, "ISTART").value_or(context.hasWavecar ? 1 : 0);
		if ((istart == 1 || istart == 2) && !context.hasWavecar)
			add(Severity::Warning, "ISTART", std::format("ISTART = {} czyta WAVECAR, którego nie ma w folderze", istart));

		if (BoolTag(document, "LHFCALC"))
		{
			const std::string algo = Normalized(document.Get("ALGO").value_or("NORMAL"));
			if (algo != "ALL" && algo != "DAMPED" && algo != "NORMAL" && algo != "CONJUGATE" && algo != "A" && algo != "D" &&
				algo != "N" && algo != "C")
				add(Severity::Warning, "ALGO", "dla funkcjonałów hybrydowych użyj ALGO = All, Damped lub Normal");
		}

		if (IntTag(document, "ISMEAR").value_or(1) == -5 && nsw > 0 && ibrion.value_or(0) >= 0)
			add(Severity::Warning, "ISMEAR", "ISMEAR = -5 (tetraedry) nie nadaje się do relaksacji - siły są błędne");
		return problems;
	}
} // namespace DefectStudio::Vasp
