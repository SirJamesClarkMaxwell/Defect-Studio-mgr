#include "Core/dspch.hpp"
#include "IO/SeriesResultsIO.hpp"

#include <nlohmann/json.hpp>

#include "IO/TextFileIO.hpp"

namespace DefectStudio::SeriesResultsIO
{
	namespace
	{
		using json = nlohmann::ordered_json; // fit values keep the file order

		std::optional<double> Number(const json &object, const char *key)
		{
			const auto found = object.find(key);
			if (found == object.end() || !found->is_number())
				return std::nullopt;
			return found->get<double>();
		}

		std::string Text(const json &object, const char *key)
		{
			const auto found = object.find(key);
			if (found == object.end() || found->is_null())
				return {};
			return found->is_string() ? found->get<std::string>() : found->dump();
		}

		std::vector<double> Numbers(const json &array)
		{
			std::vector<double> values;
			for (const json &value : array)
				values.push_back(value.is_number() ? value.get<double>() : std::numeric_limits<double>::quiet_NaN());
			return values;
		}

		SeriesPoint ParsePoint(const json &item)
		{
			SeriesPoint point;
			point.name = Text(item, "name");
			point.status = Text(item, "status");
			point.value = Text(item, "value");
			point.x = Number(item, "x");
			point.y = Number(item, "y");
			point.energy = Number(item, "energy_eV");
			point.natoms = Number(item, "natoms");
			point.volume = Number(item, "volume_A3");
			point.pressure = Number(item, "pressure_GPa");
			point.gap = Number(item, "gap_eV");
			point.maxForce = Number(item, "max_force_eV_A");
			if (const auto converged = item.find("converged"); converged != item.end() && converged->is_boolean())
				point.converged = converged->get<bool>();
			point.lowest = item.value("lowest", false);
			point.error = Text(item, "error");
			return point;
		}

		SeriesFit ParseFit(const json &item)
		{
			SeriesFit fit{Text(item, "curve"), {}};
			for (const auto &[key, value] : item.items())
				if (value.is_number())
					fit.values.emplace_back(key, value.get<double>());
			return fit;
		}
	} // namespace

	bool Parse(const std::string &text, SeriesResults &out, std::string &error)
	{
		try
		{
			const json root = json::parse(text);
			SeriesResults results;
			results.series = Text(root, "series");
			results.kind = Text(root, "kind");
			results.parameter = Text(root, "parameter");
			results.xLabel = Text(root, "x_label");
			results.yLabel = Text(root, "y_label");
			results.categorical = root.value("categorical", false);
			for (const json &item : root.value("points", json::array()))
				results.points.push_back(ParsePoint(item));
			for (const json &item : root.value("curves", json::array()))
				results.curves.push_back({Text(item, "name"), Numbers(item.at("x")), Numbers(item.at("y"))});
			for (const json &item : root.value("fits", json::array()))
				results.fits.push_back(ParseFit(item));
			for (const json &note : root.value("notes", json::array()))
				if (note.is_string())
					results.notes.push_back(note.get<std::string>());
			out = std::move(results);
			return true;
		}
		catch (const std::exception &exception)
		{
			error = exception.what();
			return false;
		}
	}

	bool Load(const Path &file, SeriesResults &out, std::string &error)
	{
		std::string text;
		if (!TextFileIO::Load(file, text, error) || !Parse(text, out, error))
		{
			error = file.Utf8() + ": " + error;
			return false;
		}
		return true;
	}
} // namespace DefectStudio::SeriesResultsIO
