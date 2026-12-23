#include <gtest/gtest.h>

#include <algorithm>
#include <array>

#include "Domain/Defects/DefectEnergetics.hpp"

namespace DefectStudio::Tests
{
	namespace
	{
		// The BSc-thesis GeV run, path A (test-directory/fnv-diamond/analysis/formation/A_sx_thesisC).
		const FormationReference kDiamond{-5400.79969151, 9.3518, 5.347455};
		const SpeciesEnergies kMu{{"C", -10.54843689748047}, {"Ge", -5.36072499375}, {"Si", -6.29289638125},
			{"N", -10.25441569}};

		DefectChargeState GeV(int charge, double energy, double correction)
		{
			return {"GeV", charge, energy, {{"C", -2}, {"Ge", 1}}, correction};
		}
	} // namespace

	TEST(DefectEnergeticsTests, FormationEnergyReproducesTheThesisGeV)
	{
		const auto plus = FormationEnergy(GeV(1, -5387.04375652, 0.202685), kDiamond, kMu, 0.0);
		ASSERT_TRUE(plus.has_value());
		EXPECT_NEAR(*plus, 7.574271, 1e-6); // thesis defects_creation_energy.json: 7.57427
		const auto neutral = FormationEnergy(GeV(0, -5377.00332106, 0.0), kDiamond, kMu, 1.0);
		ASSERT_TRUE(neutral.has_value());
		EXPECT_NEAR(*neutral, 8.060222, 1e-6); // q = 0 does not depend on E_F
		const auto minus = FormationEnergy(GeV(-1, -5365.90561526, 0.250185), kDiamond, kMu, 2.0);
		ASSERT_TRUE(minus.has_value());
		EXPECT_NEAR(*minus, 10.056312 - 2.0, 1e-6);

		SpeciesEnergies noGe = kMu;
		noGe.erase("Ge");
		EXPECT_FALSE(FormationEnergy(GeV(1, -5387.04375652, 0.202685), kDiamond, noGe, 0.0).has_value());
		// A species with n_i = 0 needs no mu.
		DefectChargeState zero = GeV(0, -5377.00332106, 0.0);
		zero.addedAtoms["N"] = 0;
		SpeciesEnergies noN = kMu;
		noN.erase("N");
		EXPECT_TRUE(FormationEnergy(zero, kDiamond, noN, 0.0).has_value());
	}

	TEST(DefectEnergeticsTests, TransitionLevelIsWhereTheLinesCross)
	{
		EXPECT_NEAR(*TransitionLevel(7.574271, 1, 8.060222, 0), 0.485951, 1e-9);
		EXPECT_NEAR(*TransitionLevel(10.056312, -1, 12.897445, -2), 2.841133, 1e-9);
		EXPECT_FALSE(TransitionLevel(1.0, 1, 2.0, 1).has_value());
	}

	TEST(DefectEnergeticsTests, LowerEnvelopeAndLevelsOfTheThesisGeV)
	{
		const std::array<double, 4> intercepts{8.060222, 7.574271, 12.897445, 10.056312}; // any order
		const std::array<int, 4> charges{0, 1, -2, -1};
		const auto envelope = LowerEnvelope(intercepts, charges, kDiamond.gap);
		ASSERT_EQ(envelope.size(), 4u);
		EXPECT_EQ(envelope[0].line, 1u);
		EXPECT_EQ(envelope[1].line, 0u);
		EXPECT_EQ(envelope[2].line, 3u);
		EXPECT_EQ(envelope[3].line, 2u);
		EXPECT_DOUBLE_EQ(envelope[0].from, 0.0);
		EXPECT_NEAR(envelope[0].to, 0.485951, 1e-9);
		EXPECT_NEAR(envelope[1].to, 1.996090, 1e-9);
		EXPECT_NEAR(envelope[2].to, 2.841133, 1e-9);
		EXPECT_DOUBLE_EQ(envelope[3].to, kDiamond.gap);
		for (std::size_t i = 1; i < envelope.size(); ++i)
			EXPECT_DOUBLE_EQ(envelope[i].from, envelope[i - 1].to);

		const auto levels = EnvelopeTransitions(envelope, charges);
		ASSERT_EQ(levels.size(), 3u);
		EXPECT_EQ(levels[0].chargeFrom, 1);
		EXPECT_EQ(levels[0].chargeTo, 0);
		EXPECT_NEAR(levels[0].level, 0.485951, 1e-9);
		EXPECT_EQ(levels[2].chargeFrom, -1);
		EXPECT_EQ(levels[2].chargeTo, -2);
	}

	TEST(DefectEnergeticsTests, NegativeUSkipsTheNeutralStateAndTiesKeepTheFirstLine)
	{
		// +1: E_F, 0: 2, -1: 3 - E_F. They meet at E_F = 1.5 below the neutral line.
		const std::array<double, 3> intercepts{0.0, 2.0, 3.0};
		const std::array<int, 3> charges{1, 0, -1};
		const auto envelope = LowerEnvelope(intercepts, charges, 3.0);
		ASSERT_EQ(envelope.size(), 2u);
		EXPECT_EQ(envelope[0].line, 0u);
		EXPECT_EQ(envelope[1].line, 2u);
		EXPECT_NEAR(envelope[0].to, 1.5, 1e-12);
		const auto levels = EnvelopeTransitions(envelope, charges);
		ASSERT_EQ(levels.size(), 1u);
		EXPECT_EQ(levels[0].chargeFrom, 1);
		EXPECT_EQ(levels[0].chargeTo, -1);
		EXPECT_NEAR(levels[0].level, 1.5, 1e-12);

		// Two identical lines (two configurations of one charge): one segment, the first one.
		const std::array<double, 2> same{1.0, 1.0};
		const std::array<int, 2> sameCharge{0, 0};
		const auto tie = LowerEnvelope(same, sameCharge, 2.0);
		ASSERT_EQ(tie.size(), 1u);
		EXPECT_EQ(tie[0].line, 0u);
		// A line touching the envelope at one point only (at E_F = 1) is not a segment.
		const std::array<double, 3> touch{0.0, 1.0, 2.0};
		const std::array<int, 3> touchCharges{1, 0, -1};
		const auto touched = LowerEnvelope(touch, touchCharges, 2.0);
		ASSERT_EQ(touched.size(), 2u);
		EXPECT_EQ(touched[0].line, 0u);
		EXPECT_EQ(touched[1].line, 2u);

		EXPECT_TRUE(LowerEnvelope(intercepts, charges, 0.0).empty());
	}

	TEST(DefectEnergeticsTests, DiamondWithElementalReferencesOnlyHasOneRichCorner)
	{
		ChemicalPotentialSystem system;
		system.references = kMu;
		system.species = {"C", "Ge", "Si", "N"};
		system.host = {"diamond", {{"C", 1}}, kDiamond.bulkEnergy / 512.0};
		EXPECT_NEAR(*FormationEnthalpy(system.host, system.references), 0.0, 1e-9);

		const ChemicalPotentialLimits limits = ChemicalPotentialVertices(system);
		ASSERT_TRUE(limits.error.empty()) << limits.error;
		ASSERT_EQ(limits.vertices.size(), 1u);
		for (const auto &species : system.species)
			EXPECT_NEAR(limits.vertices[0].deltaMu.at(species), 0.0, 1e-9) << species;
		EXPECT_EQ(limits.vertices[0].limitingPhases, (std::vector<std::string>{"Ge", "Si", "N"}));

		const SpeciesEnergies mu = AbsoluteChemicalPotentials(system, {{"N", -1.0}});
		EXPECT_DOUBLE_EQ(mu.at("N"), kMu.at("N") - 1.0);
		EXPECT_DOUBLE_EQ(mu.at("Ge"), kMu.at("Ge"));

		ChemicalPotentialSystem broken = system;
		broken.references.erase("Ge");
		EXPECT_FALSE(ChemicalPotentialVertices(broken).error.empty());
	}

	TEST(DefectEnergeticsTests, CompetingPhasesCutTheImpurityRichCorners)
	{
		// Delta H_f(SiC) = -0.5 eV, Delta H_f(Si3N4) = -8 eV per formula unit.
		ChemicalPotentialSystem system;
		system.references = {{"C", -10.0}, {"Si", -6.0}, {"N", -9.0}};
		system.species = {"C", "Si", "N"};
		system.host = {"diamond", {{"C", 1}}, -10.0};
		system.competing = {{"SiC", {{"Si", 1}, {"C", 1}}, -16.5}, {"Si3N4", {{"Si", 3}, {"N", 4}}, -18.0 - 36.0 - 8.0}};
		EXPECT_NEAR(*FormationEnthalpy(system.competing[0], system.references), -0.5, 1e-12);
		EXPECT_NEAR(*FormationEnthalpy(system.competing[1], system.references), -8.0, 1e-12);

		const ChemicalPotentialLimits limits = ChemicalPotentialVertices(system);
		ASSERT_TRUE(limits.error.empty()) << limits.error;
		ASSERT_EQ(limits.vertices.size(), 2u);
		// Sorted by limitingPhases: {"N", "Si3N4"} before {"SiC", "Si3N4"}.
		EXPECT_EQ(limits.vertices[0].limitingPhases, (std::vector<std::string>{"N", "Si3N4"}));
		EXPECT_NEAR(limits.vertices[0].deltaMu.at("Si"), -8.0 / 3.0, 1e-9);
		EXPECT_NEAR(limits.vertices[0].deltaMu.at("N"), 0.0, 1e-9);
		EXPECT_EQ(limits.vertices[1].limitingPhases, (std::vector<std::string>{"SiC", "Si3N4"}));
		EXPECT_NEAR(limits.vertices[1].deltaMu.at("Si"), -0.5, 1e-9);
		EXPECT_NEAR(limits.vertices[1].deltaMu.at("N"), -1.625, 1e-9);
		for (const auto &vertex : limits.vertices)
			EXPECT_TRUE(ViolatedChemicalPotentialBounds(system, vertex.deltaMu).empty());

		EXPECT_EQ(ViolatedChemicalPotentialBounds(system, {{"Si", 0.0}, {"N", 0.0}}),
			(std::vector<std::string>{"SiC", "Si3N4"}));
		EXPECT_EQ(ViolatedChemicalPotentialBounds(system, {{"C", 0.1}, {"Si", -3.0}, {"N", 0.2}}),
			(std::vector<std::string>{"diamond", "N"}));
	}

	TEST(DefectEnergeticsTests, BinaryHostHasARichCornerForEachElement)
	{
		// hBN: Delta H_f = -17.6 - (-6.7 - 8.3) = -2.6 eV per formula unit.
		ChemicalPotentialSystem system;
		system.references = {{"B", -6.7}, {"N", -8.3}};
		system.species = {"B", "N"};
		system.host = {"hBN", {{"B", 1}, {"N", 1}}, -17.6};
		const ChemicalPotentialLimits limits = ChemicalPotentialVertices(system);
		ASSERT_TRUE(limits.error.empty()) << limits.error;
		ASSERT_EQ(limits.vertices.size(), 2u);
		EXPECT_EQ(limits.vertices[0].limitingPhases, (std::vector<std::string>{"B"})); // B-rich
		EXPECT_NEAR(limits.vertices[0].deltaMu.at("N"), -2.6, 1e-9);
		EXPECT_EQ(limits.vertices[1].limitingPhases, (std::vector<std::string>{"N"})); // N-rich
		EXPECT_NEAR(limits.vertices[1].deltaMu.at("B"), -2.6, 1e-9);

		// A host that is less stable than its elements has no allowed region.
		ChemicalPotentialSystem unstable = system;
		unstable.host.energyPerFormulaUnit = -14.0;
		EXPECT_FALSE(ChemicalPotentialVertices(unstable).error.empty());
	}

	namespace
	{
		const std::vector<std::array<double, 2>> *Region(const StabilityMap &map, const std::string &phase)
		{
			for (const auto &region : map.regions)
				if (region.phase == phase)
					return &region.polygon;
			return nullptr;
		}
	} // namespace

	TEST(DefectEnergeticsTests, StabilityMapOfABinaryHostIsALineCutByTheOtherPhases)
	{
		ChemicalPotentialSystem system;
		system.references = {{"B", 0.0}, {"N", 0.0}, {"C", 0.0}};
		system.species = {"B", "N", "C"};
		system.host = {"BN", {{"B", 1}, {"N", 1}}, -2.0};
		const SpeciesEnergies base{{"C", -1.0}};
		const StabilityRectangle view{-3.0, 1.0, -3.0, 1.0};
		auto map = BuildStabilityMap(system, base, "B", "N", view);
		EXPECT_TRUE(map.error.empty());
		EXPECT_TRUE(map.dependent.empty());
		ASSERT_EQ(map.allowed.size(), 2u);
		EXPECT_NEAR(map.allowed[0][0], -2.0, 1e-8);
		EXPECT_NEAR(map.allowed[0][1], 0.0, 1e-8);
		EXPECT_NEAR(map.allowed[1][0], 0.0, 1e-8);
		EXPECT_NEAR(map.allowed[1][1], -2.0, 1e-8);
		// B precipitates right of dmu_B = 0, N2 forms above dmu_N = 0; C (at -1) nowhere.
		ASSERT_NE(Region(map, "B"), nullptr);
		ASSERT_NE(Region(map, "N"), nullptr);
		EXPECT_EQ(Region(map, "C"), nullptr);
		for (const auto &point : *Region(map, "B"))
			EXPECT_GE(point[0], -1e-8);
		// C exactly at its limit is still not broken: no region, the same allowed line.
		const auto rich = BuildStabilityMap(system, {{"C", 0.0}}, "B", "N", view);
		EXPECT_EQ(Region(rich, "C"), nullptr);
		EXPECT_EQ(rich.allowed, map.allowed);
		for (const auto &point : *Region(map, "N"))
			EXPECT_GE(point[1], -1e-8);

		// BN2: dmu_B + 2 dmu_N <= -3.5 leaves dmu_B from -0.5 to 0 and gets its own region.
		system.competing = {{"hBN", {{"B", 1}, {"N", 1}}, -2.0}, {"BN2", {{"B", 1}, {"N", 2}}, -3.5}};
		map = BuildStabilityMap(system, base, "B", "N", view);
		ASSERT_EQ(map.allowed.size(), 2u);
		EXPECT_NEAR(map.allowed[0][0], -0.5, 1e-8);
		EXPECT_NEAR(map.allowed[0][1], -1.5, 1e-8);
		EXPECT_NE(Region(map, "BN2"), nullptr);
		EXPECT_EQ(Region(map, "hBN"), nullptr); // the host is not its own competitor

		// A dragged point lands on the line and satisfies every bound.
		const auto landed = NearestAllowedPoint(map.allowed, {-0.2, 0.7});
		EXPECT_NEAR(landed[0] + landed[1], -2.0, 1e-8);
		const auto deltaMu = StabilityMapPoint(system, base, "B", "N", landed);
		EXPECT_TRUE(ViolatedChemicalPotentialBounds(system, deltaMu, 1e-6).empty());
		EXPECT_NEAR(deltaMu.at("C"), -1.0, 1e-12); // other species keep the base value

		// With an impurity on an axis the host equality fixes the other element: a 2-D region.
		system.competing.clear();
		map = BuildStabilityMap(system, base, "B", "C", view);
		EXPECT_EQ(map.dependent, "N");
		EXPECT_GE(map.allowed.size(), 4u);

		system.competing = {{"BN2", {{"B", 1}, {"N", 2}}, -10.0}};
		EXPECT_TRUE(BuildStabilityMap(system, base, "B", "N", view).allowed.empty()); // nothing allowed
		EXPECT_FALSE(BuildStabilityMap(system, base, "B", "B", view).error.empty());
	}

	TEST(DefectEnergeticsTests, StabilityMapOfATernaryHostIsThePolygonOfItsVertices)
	{
		ChemicalPotentialSystem system;
		system.references = {{"Ba", 0.0}, {"Ti", 0.0}, {"O", 0.0}};
		system.species = {"Ba", "O", "Ti"};
		system.host = {"BaTiO3", {{"Ba", 1}, {"Ti", 1}, {"O", 3}}, -16.0};
		system.competing = {{"BaO", {{"Ba", 1}, {"O", 1}}, -5.0}, {"TiO2", {{"Ti", 1}, {"O", 2}}, -9.0}};
		const auto map = BuildStabilityMap(system, {}, "Ba", "Ti", {-30.0, 1.0, -30.0, 1.0});
		EXPECT_EQ(map.dependent, "O");
		const auto limits = ChemicalPotentialVertices(system);
		ASSERT_TRUE(limits.error.empty());
		ASSERT_EQ(map.allowed.size(), limits.vertices.size());
		for (const auto &vertex : limits.vertices)
			EXPECT_TRUE(std::any_of(map.allowed.begin(), map.allowed.end(), [&](const auto &point) {
				return std::abs(point[0] - vertex.deltaMu.at("Ba")) < 1e-6 && std::abs(point[1] - vertex.deltaMu.at("Ti")) < 1e-6;
			}));

		// Every point of a grid is either stable or in exactly the region of its most broken bound.
		const auto inside = [](const std::vector<std::array<double, 2>> &polygon, const std::array<double, 2> &point) {
			return NearestAllowedPoint(polygon, point) == point;
		};
		for (double ba = -20.05; ba < 1.0; ba += 1.37)
			for (double ti = -20.31; ti < 1.0; ti += 1.37) // offset: no point exactly between two regions
			{
				const auto deltaMu = StabilityMapPoint(system, {}, "Ba", "Ti", {ba, ti});
				EXPECT_NEAR(deltaMu.at("Ba") + deltaMu.at("Ti") + 3.0 * deltaMu.at("O"), -16.0, 1e-9);
				const bool stable = ViolatedChemicalPotentialBounds(system, deltaMu).empty();
				EXPECT_EQ(inside(map.allowed, {ba, ti}), stable) << ba << " " << ti;
				const auto regions = std::count_if(map.regions.begin(), map.regions.end(),
					[&](const auto &region) { return inside(region.polygon, {ba, ti}); });
				EXPECT_EQ(regions, stable ? 0 : 1) << ba << " " << ti;
			}
	}
} // namespace DefectStudio::Tests
