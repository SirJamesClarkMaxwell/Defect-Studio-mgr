#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace DefectStudio
{
	// One point of a calculation series (task 128), as series_collect.py reads it. Optional fields are missing
	// for points that have not run / failed; x, y is the plotted pair chosen by the series kind.
	struct SeriesPoint
	{
		std::string name;
		std::string status; // brak, w toku, ok, niezbieżny, błąd
		std::string value;  // scanned value as text (number, element, ...)
		std::optional<double> x;
		std::optional<double> y;
		std::optional<double> energy;
		std::optional<double> natoms;
		std::optional<double> volume;
		std::optional<double> pressure;
		std::optional<double> gap;
		std::optional<double> maxForce;
		std::optional<bool> converged;
		bool lowest = false;
		std::string error;
	};

	struct SeriesCurve
	{
		std::string name;
		std::vector<double> x;
		std::vector<double> y;
	};

	struct SeriesFit
	{
		std::string curve;
		std::vector<std::pair<std::string, double>> values; // file order
	};

	struct SeriesResults
	{
		std::string series; // series folder
		std::string kind;   // kpoints, eos, aexx, substitution, snb, supercell
		std::string parameter;
		std::string xLabel;
		std::string yLabel;
		bool categorical = false;
		std::vector<SeriesPoint> points;
		std::vector<SeriesCurve> curves;
		std::vector<SeriesFit> fits;
		std::vector<std::string> notes;
	};
} // namespace DefectStudio
