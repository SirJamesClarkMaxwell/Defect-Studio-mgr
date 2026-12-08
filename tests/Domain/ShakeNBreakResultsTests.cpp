#include <gtest/gtest.h>

#include "Domain/Defects/ShakeNBreakResults.hpp"

namespace DefectStudio::Tests
{
	using namespace DefectStudio::ShakeNBreak;

	namespace
	{
		Run MakeRun(std::string_view folder, std::optional<double> energy, bool converged = true, std::optional<int> ispin = 2)
		{
			Run run;
			run.name = *ParseRunName(folder);
			run.folder = std::string(folder);
			run.energy = energy;
			run.converged = converged;
			run.ispin = ispin;
			return run;
		}
	} // namespace

	TEST(ShakeNBreakResultsTests, ParsesRunNames)
	{
		EXPECT_EQ(ParseRunName("Unperturbed")->kind, RunKind::Unperturbed);
		EXPECT_EQ(ParseRunName("Rattled")->kind, RunKind::Rattled);
		EXPECT_EQ(ParseRunName("Dimer")->kind, RunKind::Dimer);
		const auto negative = ParseRunName("Bond_Distortion_-30.0%");
		ASSERT_TRUE(negative);
		EXPECT_DOUBLE_EQ(negative->distortionPercent, -30.0);
		EXPECT_TRUE(negative->suffix.empty());
		EXPECT_DOUBLE_EQ(ParseRunName("Bond_Distortion_10.0%")->distortionPercent, 10.0);
		EXPECT_DOUBLE_EQ(ParseRunName("Bond_Distortion_-2.5%")->distortionPercent, -2.5);
		const auto imported = ParseRunName("Bond_Distortion_-40.0%_from_-1");
		ASSERT_TRUE(imported);
		EXPECT_EQ(imported->suffix, "_from_-1");
		EXPECT_EQ(RunLabel(*imported), "-40.0%_from_-1");
		EXPECT_FALSE(ParseRunName("vasp_gam"));
		EXPECT_FALSE(ParseRunName("Bond_Distortion_abc%"));
		EXPECT_FALSE(ParseRunName("Bond_Distortion_-30.0"));
	}

	TEST(ShakeNBreakResultsTests, ParsesChargeStateFolders)
	{
		EXPECT_EQ(ParseChargeStateFolder("v_Cd_s0_-2"), (std::pair<std::string, int>{"v_Cd_s0", -2}));
		EXPECT_EQ(ParseChargeStateFolder("Te_i_C3v_+1"), (std::pair<std::string, int>{"Te_i_C3v", 1}));
		EXPECT_EQ(ParseChargeStateFolder("V_N_0"), (std::pair<std::string, int>{"V_N", 0}));
		EXPECT_FALSE(ParseChargeStateFolder("Unperturbed"));
		EXPECT_FALSE(ParseChargeStateFolder("defect_x"));
	}

	TEST(ShakeNBreakResultsTests, DeltaLowestAndThreshold)
	{
		ChargeState state;
		state.runs = {MakeRun("Bond_Distortion_10.0%", -100.0005), MakeRun("Unperturbed", -100.0),
			MakeRun("Bond_Distortion_-30.0%", -100.25), MakeRun("Rattled", std::nullopt, false),
			MakeRun("Bond_Distortion_-40.0%", -100.9, false)};
		SortRuns(state.runs);
		ASSERT_EQ(state.runs[0].name.kind, RunKind::Unperturbed);
		ASSERT_EQ(state.runs[1].name.kind, RunKind::Rattled);
		EXPECT_DOUBLE_EQ(state.runs[2].name.distortionPercent, -40.0);

		const Analysis analysis = Analyze(state, 1.0);
		EXPECT_NEAR(*analysis.deltaMeV[3], -250.0, 1e-6); // -30 %
		EXPECT_FALSE(analysis.deltaMeV[2].has_value());    // not converged -40 % is ignored
		EXPECT_FALSE(analysis.deltaMeV[1].has_value());
		EXPECT_EQ(analysis.lowest, 3);
		EXPECT_TRUE(analysis.lowersEnergy);
		EXPECT_FALSE(analysis.mixedIspin);

		EXPECT_FALSE(Analyze(state, 300.0).lowersEnergy);
	}

	TEST(ShakeNBreakResultsTests, SmallGainBelowThresholdAndMixedIspin)
	{
		ChargeState state;
		state.runs = {MakeRun("Unperturbed", -50.0, true, 2), MakeRun("Bond_Distortion_20.0%", -50.0005, true, 1)};
		const Analysis analysis = Analyze(state, 1.0);
		EXPECT_EQ(analysis.lowest, 1);
		EXPECT_FALSE(analysis.lowersEnergy); // 0.5 meV < 1 meV
		EXPECT_TRUE(analysis.mixedIspin);
	}

	TEST(ShakeNBreakResultsTests, NoUnperturbedMeansNoDelta)
	{
		ChargeState state;
		state.runs = {MakeRun("Bond_Distortion_20.0%", -50.0)};
		const Analysis analysis = Analyze(state, 1.0);
		EXPECT_FALSE(analysis.deltaMeV[0].has_value());
		EXPECT_EQ(analysis.lowest, 0);
		EXPECT_FALSE(analysis.lowersEnergy);
	}
} // namespace DefectStudio::Tests
