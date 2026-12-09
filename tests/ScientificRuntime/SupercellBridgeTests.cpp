#include <gtest/gtest.h>

#include "Domain/Crystal/BravaisLattice.hpp"
#include "ScientificRuntime/Python/SupercellBridge.hpp"

namespace DefectStudio::Tests
{
	TEST(SupercellBridgeTests, SuggestsIntegerMatrixForSimpleCubicSurface)
	{
		CrystalStructure unitCell;
		unitCell.cell = BuildLatticeCell(CrystalSystem::Cubic, LatticeParameters{.a = 3.0f});
		unitCell.atoms = { AtomSite{"Cu", glm::vec3(0, 0, 0), glm::vec3(0, 0, 0), 0} };

		SupercellBridge bridge;
		const Result<SupercellMatrix> result =
			bridge.SuggestSurfaceOrientedMatrix(unitCell, MillerIndices{0, 0, 1}, 2);

		if (!result)
		{
			GTEST_SKIP() << "ASE unavailable in current environment: " << result.Error().technicalDetails;
		}

		EXPECT_GT(result->Determinant(), 0);
	}

	TEST(SupercellBridgeTests, ReportsSpacegroup225ForSimpleCubicCopper)
	{
		CrystalStructure structure;
		structure.cell = BuildLatticeCell(CrystalSystem::Cubic, LatticeParameters{.a = 3.615f});
		// Cu is FCC (Fm-3m, #225) - use the FaceCentered preset basis from Task 1 directly.
		for (const glm::vec3 &fractional : GetCenteringTranslations(BravaisCenteringPreset::FaceCentered))
			structure.atoms.push_back(AtomSite{"Cu", structure.FractionalToCartesian(fractional), fractional, 0});

		SupercellBridge bridge;
		const Result<SymmetryInfo> result = bridge.GetSymmetryInfo(structure, 0.01f);
		if (!result)
			GTEST_SKIP() << "spglib unavailable in current environment: " << result.Error().technicalDetails;

		EXPECT_EQ(result->spacegroupNumber, 225);
		EXPECT_EQ(result->wyckoffLetters.size(), structure.atoms.size());
	}

	TEST(SupercellBridgeTests, StandardizesFccCopperBothWays)
	{
		CrystalStructure structure;
		structure.name = "Cu";
		structure.cell = BuildLatticeCell(CrystalSystem::Cubic, LatticeParameters{.a = 3.615f});
		for (const glm::vec3 &fractional : GetCenteringTranslations(BravaisCenteringPreset::FaceCentered))
			structure.atoms.push_back(AtomSite{"Cu", structure.FractionalToCartesian(fractional), fractional, 0});

		SupercellBridge bridge;
		const Result<StandardizedCell> primitive = bridge.StandardizeCell(structure, CellStandardization::Primitive, 1e-3f);
		if (!primitive)
			GTEST_SKIP() << "puntukas/spglib unavailable in current environment: " << primitive.Error().technicalDetails;
		ASSERT_EQ(primitive->structure.atoms.size(), 1u);
		EXPECT_NE(primitive->spacegroup.find("225"), std::string::npos);
		EXPECT_NEAR(glm::determinant(primitive->structure.cell.ToMatrix()), 3.615f * 3.615f * 3.615f / 4.0f, 1e-2f);
		EXPECT_EQ(primitive->structure.name, "Cu");
		EXPECT_EQ(structure.atoms.size(), 4u); // the input is never touched

		const Result<StandardizedCell> conventional =
			bridge.StandardizeCell(primitive->structure, CellStandardization::Conventional, 1e-3f);
		ASSERT_TRUE(conventional) << conventional.Error().technicalDetails;
		EXPECT_EQ(conventional->structure.atoms.size(), 4u);
	}
} // namespace DefectStudio::Tests
