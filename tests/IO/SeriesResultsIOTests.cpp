#include <gtest/gtest.h>

#include "Domain/Series/SeriesAnalysis.hpp"
#include "IO/SeriesResultsIO.hpp"

using namespace DefectStudio;

namespace
{
	// Shape of series_collect.py's series_results.json (task 128).
	constexpr const char *KpointsJson = R"({
		"series": "S", "kind": "kpoints", "parameter": "k-points", "x_label": "k", "y_label": "dE", "categorical": false,
		"points": [
			{"name": "k_3", "status": "ok", "value": 27, "x": 27, "y": 3.0, "energy_eV": -35.8, "natoms": 8, "converged": true},
			{"name": "k_5", "status": "ok", "value": 125, "x": 125, "y": 0.5, "energy_eV": -36.0, "natoms": 8},
			{"name": "k_4", "status": "ok", "value": 64, "x": 64, "y": 1.5},
			{"name": "k_7", "status": "ok", "value": 343, "x": 343, "y": 0.0, "gap_eV": null},
			{"name": "k_9", "status": "brak", "value": 729},
			{"name": "bad", "status": "błąd", "value": "x", "error": "OSError: boom"}
		],
		"curves": [{"name": "BM", "x": [1, 2], "y": [3, 4]}],
		"fits": [{"curve": "BM", "V0_A3": 101.0, "B0_GPa": 80.0}],
		"notes": ["uwaga"]
	})";
} // namespace

TEST(SeriesResultsIOTests, ParsesPointsCurvesFitsAndMissingValues)
{
	SeriesResults results;
	std::string error;
	ASSERT_TRUE(SeriesResultsIO::Parse(KpointsJson, results, error)) << error;
	EXPECT_EQ(results.kind, "kpoints");
	ASSERT_EQ(results.points.size(), 6u);
	EXPECT_EQ(results.points[0].value, "27");
	EXPECT_EQ(results.points[0].converged, true);
	EXPECT_FALSE(results.points[1].converged.has_value());
	EXPECT_FALSE(results.points[3].gap.has_value());
	EXPECT_FALSE(results.points[4].y.has_value());
	EXPECT_EQ(results.points[5].value, "x");
	EXPECT_EQ(results.points[5].error, "OSError: boom");
	ASSERT_EQ(results.curves.size(), 1u);
	EXPECT_EQ(results.curves[0].y[1], 4.0);
	ASSERT_EQ(results.fits.size(), 1u);
	ASSERT_EQ(results.fits[0].values.size(), 2u);
	EXPECT_EQ(results.fits[0].values[0].first, "V0_A3");
	EXPECT_EQ(results.notes, std::vector<std::string>{"uwaga"});
}

TEST(SeriesResultsIOTests, BadJsonFailsAndKeepsOutput)
{
	SeriesResults results;
	results.kind = "keep";
	std::string error;
	EXPECT_FALSE(SeriesResultsIO::Parse("{not json", results, error));
	EXPECT_EQ(results.kind, "keep");
	EXPECT_FALSE(error.empty());
}

TEST(SeriesAnalysisTests, ConvergedFromAndTargetInterpolation)
{
	SeriesResults results;
	std::string error;
	ASSERT_TRUE(SeriesResultsIO::Parse(KpointsJson, results, error)) << error;
	ASSERT_EQ(SeriesAnalysis::Plotted(results).size(), 4u); // sorted by x: 27, 64, 125, 343
	EXPECT_EQ(*SeriesAnalysis::Plotted(results)[1]->x, 64.0);
	EXPECT_EQ(SeriesAnalysis::ConvergedFrom(results, 1.0), 125.0);
	EXPECT_EQ(SeriesAnalysis::ConvergedFrom(results, 2.0), 64.0);
	EXPECT_FALSE(SeriesAnalysis::ConvergedFrom(results, -1.0).has_value());
	EXPECT_DOUBLE_EQ(*SeriesAnalysis::XForTarget(results, 2.25), 45.5); // between (27, 3) and (64, 1.5)
	EXPECT_FALSE(SeriesAnalysis::XForTarget(results, 10.0).has_value());
}
