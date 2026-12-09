#include <gtest/gtest.h>

#include "Domain/Vasp/KpointsFile.hpp"

namespace DefectStudio::Tests
{
	using Vasp::KpointsFile;

	TEST(KpointsFileTests, ParsesGridModesAndWritesThemBack)
	{
		const KpointsFile gamma = KpointsFile::Parse("Automatic mesh\r\n0\r\nGamma\r\n  3 3 1\r\n  0 0 0\r\n");
		EXPECT_EQ(gamma.mode, KpointsFile::Mode::Gamma);
		EXPECT_EQ(gamma.grid, (std::array<int, 3>{3, 3, 1}));
		EXPECT_EQ(gamma.comment, "Automatic mesh");
		EXPECT_EQ(gamma.Serialize(), "Automatic mesh\n0\nGamma\n  3 3 1\n  0 0 0\n");

		const KpointsFile mp = KpointsFile::Parse("k\n0\nmonkhorst\n4 4 4\n0.5 0.5 0.5\n");
		EXPECT_EQ(mp.mode, KpointsFile::Mode::MonkhorstPack);
		EXPECT_DOUBLE_EQ(mp.shift[2], 0.5);

		const KpointsFile noShift = KpointsFile::Parse("k\n0\nG\n2 2 2\n");
		EXPECT_EQ(noShift.mode, KpointsFile::Mode::Gamma);

		const KpointsFile automatic = KpointsFile::Parse("k\n0\nAuto\n 25\n");
		EXPECT_EQ(automatic.mode, KpointsFile::Mode::AutoLength);
		EXPECT_DOUBLE_EQ(automatic.length, 25.0);
	}

	TEST(KpointsFileTests, ExplicitAndLineModeStayRaw)
	{
		const std::string explicitList = "Gamma only\n1\nReciprocal\n0 0 0 1\n";
		EXPECT_EQ(KpointsFile::Parse(explicitList).mode, KpointsFile::Mode::Raw);
		EXPECT_EQ(KpointsFile::Parse(explicitList).Serialize(), explicitList);
		const std::string lineMode = "path\n40\nLine-mode\nreciprocal\n0 0 0 G\n0.5 0 0 M\n";
		EXPECT_EQ(KpointsFile::Parse(lineMode).Serialize(), lineMode);
		EXPECT_EQ(KpointsFile::Parse("k\n0\nGamma\n0 3 3\n").mode, KpointsFile::Mode::Raw);
	}

	TEST(KpointsFileTests, GridFromSpacingFollowsKspacing)
	{
		const std::array<glm::dvec3, 3> cube{glm::dvec3(4, 0, 0), glm::dvec3(0, 4, 0), glm::dvec3(0, 0, 20)};
		EXPECT_EQ(Vasp::KpointGridForSpacing(cube, 0.5), (std::array<int, 3>{4, 4, 1})); // 2pi/4 = 1.571
		EXPECT_EQ(Vasp::KpointGridForSpacing(cube, 0.3), (std::array<int, 3>{6, 6, 2}));
		EXPECT_EQ(Vasp::KpointGridForSpacing({}, 0.3), (std::array<int, 3>{1, 1, 1}));
	}
} // namespace DefectStudio::Tests
