#include <gtest/gtest.h>

#include <filesystem>

#include "IO/ShakeNBreakScan.hpp"

namespace DefectStudio::Tests
{
	TEST(ShakeNBreakScanTests, GroupsChargeStatesAndSkipsUnknownFolders)
	{
		const std::filesystem::path root = std::filesystem::temp_directory_path() / "ds_snb_scan_test";
		std::filesystem::remove_all(root);
		for (const char *folder : {"V_N_-1/Unperturbed", "V_N_-1/Bond_Distortion_-30.0%", "V_N_-1/vasp_gam", "V_N_+1/Rattled", "notes"})
			std::filesystem::create_directories(root / folder);

		const auto states = ShakeNBreakScan::Scan(Path::FromResolved(root));
		ASSERT_EQ(states.size(), 2u);
		const auto &minus = states[0].charge == -1 ? states[0] : states[1];
		const auto &plus = states[0].charge == -1 ? states[1] : states[0];
		EXPECT_EQ(minus.defect, "V_N");
		ASSERT_EQ(minus.runs.size(), 2u);
		EXPECT_EQ(minus.runs[0].name.kind, ShakeNBreak::RunKind::Unperturbed);
		EXPECT_FALSE(minus.runs[0].converged); // no OUTCAR
		EXPECT_FALSE(minus.runs[0].status.empty());
		EXPECT_EQ(plus.charge, 1);
		ASSERT_EQ(plus.runs.size(), 1u);

		const auto single = ShakeNBreakScan::Scan(Path::FromResolved(root / "V_N_-1"));
		ASSERT_EQ(single.size(), 1u);
		EXPECT_EQ(single[0].charge, -1);
		std::filesystem::remove_all(root);
	}
} // namespace DefectStudio::Tests
