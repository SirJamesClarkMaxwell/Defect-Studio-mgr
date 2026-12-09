#include "Core/dspch.hpp"

#include "Domain/Vasp/IncarCalcTypes.hpp"

#include <format>

namespace DefectStudio::Vasp
{
	namespace
	{
		[[nodiscard]] bool SameValue(std::string_view expected, std::string_view actual)
		{
			if (const auto a = ParseIncarBool(expected), b = ParseIncarBool(actual); a && b)
				return *a == *b;
			if (const auto a = ParseIncarFloat(expected), b = ParseIncarFloat(actual); a && b)
				return *a == *b;
			return ToUpperAscii(expected) == ToUpperAscii(actual);
		}

		// ">0", ">=1", "<1E-7", "<=1E-7": nullopt when `rule` is not a comparison.
		[[nodiscard]] std::optional<bool> Compare(std::string_view rule, std::string_view actual)
		{
			if (rule.empty() || (rule.front() != '<' && rule.front() != '>'))
				return std::nullopt;
			const bool orEqual = rule.size() > 1 && rule[1] == '=';
			const std::optional<double> limit = ParseIncarFloat(rule.substr(orEqual ? 2 : 1));
			const std::optional<double> value = ParseIncarFloat(actual);
			if (!limit || !value)
				return false;
			if (rule.front() == '<')
				return orEqual ? *value <= *limit : *value < *limit;
			return orEqual ? *value >= *limit : *value > *limit;
		}
	} // namespace

	std::optional<std::string> CheckRequirement(const IncarRequirement &requirement, const std::optional<std::string> &value)
	{
		const std::string &rule = requirement.rule;
		if (!value)
			return rule == "*" ? std::string("brak") : "brak (ma być " + rule + ")";
		if (rule == "*")
			return std::nullopt;
		if (const std::optional<bool> compared = Compare(rule, *value))
			return *compared ? std::nullopt : std::optional<std::string>(std::format("ma być {} (jest {})", rule, *value));
		for (std::size_t start = 0; start <= rule.size();)
		{
			const std::size_t bar = rule.find('|', start);
			if (SameValue(std::string_view(rule).substr(start, bar - start), *value))
				return std::nullopt;
			if (bar == std::string::npos)
				break;
			start = bar + 1;
		}
		return std::format("ma być {} (jest {})", rule, *value);
	}

	std::vector<std::string> ActiveAddons(const IncarDocument &document)
	{
		std::vector<std::string> ids;
		const std::string list = document.GetMarker(AddonsMarkerKey).value_or("");
		for (std::size_t start = 0; start < list.size();)
		{
			std::size_t comma = list.find(',', start);
			if (comma == std::string::npos)
				comma = list.size();
			std::string id(list.substr(start, comma - start));
			std::erase(id, ' ');
			if (!id.empty())
				ids.push_back(std::move(id));
			start = comma + 1;
		}
		return ids;
	}

	void SetAddon(IncarDocument &document, const std::vector<IncarCalcType> &types, std::string_view id, bool on)
	{
		const auto groupOf = [&types](std::string_view addon) {
			for (const IncarCalcType &type : types)
				if (type.id == addon)
					return type.group;
			return std::string{};
		};
		const std::string group = groupOf(id);
		std::vector<std::string> ids = ActiveAddons(document);
		std::erase_if(ids, [&](const std::string &other) { return other == id || (on && !group.empty() && groupOf(other) == group); });
		if (on)
			ids.emplace_back(id);
		std::string list;
		for (const std::string &other : ids)
			list += (list.empty() ? "" : ", ") + other;
		document.SetMarker(AddonsMarkerKey, list);
	}

	std::vector<IncarProblem> CheckCalcType(const IncarDocument &document, const IncarCalcType &type)
	{
		std::vector<IncarProblem> problems;
		for (const IncarRequirement &requirement : type.required)
			if (const auto wrong = CheckRequirement(requirement, document.Get(requirement.tag)))
				problems.push_back({IncarProblem::Severity::Error, requirement.tag, type.name + ": " + *wrong});
		return problems;
	}

	int FillRequiredFromTemplate(IncarDocument &document, const IncarCalcType &type)
	{
		int filled = 0;
		for (const IncarRequirement &requirement : type.required)
		{
			if (!CheckRequirement(requirement, document.Get(requirement.tag)))
				continue;
			for (const auto &[tag, value] : type.templateTags)
				if (tag == requirement.tag)
				{
					document.Set(tag, value);
					++filled;
					break;
				}
		}
		return filled;
	}

	const IncarCalcType *GuessCalcType(const IncarDocument &document, const std::vector<IncarCalcType> &types)
	{
		const IncarCalcType *best = nullptr;
		for (const IncarCalcType &type : types)
			if (!type.addon && !type.required.empty() && CheckCalcType(document, type).empty() &&
				(best == nullptr || type.required.size() > best->required.size()))
				best = &type;
		return best;
	}
} // namespace DefectStudio::Vasp
