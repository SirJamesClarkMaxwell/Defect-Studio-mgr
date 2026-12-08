#include <gtest/gtest.h>

#include <algorithm>

#include "Domain/Diffusion/Neb.hpp"

namespace DefectStudio::Tests
{
	using namespace DefectStudio::Diffusion;

	namespace
	{
		const glm::dmat3 Cubic10{glm::dvec3(10, 0, 0), glm::dvec3(0, 10, 0), glm::dvec3(0, 0, 10)};

		NebImage Image(int index, std::optional<double> energy, double x)
		{
			NebImage image;
			image.index = index;
			image.energy = energy;
			image.cartesian = {glm::dvec3(x, 0, 0), glm::dvec3(5, 5, 5)};
			image.cell = Cubic10;
			return image;
		}

		void ExpectMonotoneWithEnds(const std::vector<double> &values)
		{
			ASSERT_GE(values.size(), 2u);
			EXPECT_DOUBLE_EQ(values.front(), 0.0);
			EXPECT_DOUBLE_EQ(values.back(), 1.0);
			EXPECT_TRUE(std::is_sorted(values.begin(), values.end()));
		}
	} // namespace

	TEST(DiffusionTests, ProfileCoordinatesBarriersAndGaps)
	{
		// atom 0 hops 0 -> 1 -> 2 Å; image 00 and 02 known, the middle one is the saddle.
		const NebProfile profile = BuildNebProfile({Image(0, -10.0, 0.0), Image(1, -9.6, 1.0), Image(2, std::nullopt, 2.0),
			Image(3, -9.9, 3.0)});
		ASSERT_EQ(profile.points.size(), 4u);
		EXPECT_DOUBLE_EQ(profile.points[1].reactionCoordinate, 1.0);
		EXPECT_DOUBLE_EQ(profile.points[3].reactionCoordinate, 3.0);
		EXPECT_FALSE(profile.points[2].relativeMeV.has_value());
		EXPECT_NEAR(*profile.points[1].relativeMeV, 400.0, 1e-9);
		EXPECT_EQ(profile.highestIndex, 1);
		EXPECT_NEAR(*profile.forwardBarrierEv, 0.4, 1e-12);
		EXPECT_NEAR(*profile.backwardBarrierEv, 0.3, 1e-12);
	}

	TEST(DiffusionTests, ProfileWithoutEndpointEnergyHasNoBarrier)
	{
		const NebProfile profile = BuildNebProfile({Image(0, std::nullopt, 0.0), Image(1, -9.6, 1.0), Image(2, std::nullopt, 2.0)});
		EXPECT_EQ(profile.highestIndex, 1);
		EXPECT_FALSE(profile.forwardBarrierEv.has_value());
		EXPECT_FALSE(profile.points[1].relativeMeV.has_value());
	}

	TEST(DiffusionTests, InterpolationCrossesTheCellBoundaryByMinimumImage)
	{
		const std::vector<double> fractions = {0.0, 0.5, 1.0};
		const auto images = InterpolateImages({glm::dvec3(9.5, 0, 0)}, {glm::dvec3(0.5, 0, 0)}, Cubic10, fractions);
		ASSERT_EQ(images.size(), 3u);
		EXPECT_NEAR(images[1][0].x, 10.0, 1e-12); // unwrapped midpoint across the boundary
		EXPECT_NEAR(images[2][0].x, 10.5, 1e-12);
		EXPECT_NEAR(WrapIntoCell(images[2][0], Cubic10).x, 0.5, 1e-12);
		EXPECT_NEAR(WrapIntoCell(images[1][0], Cubic10).x, 0.0, 1e-12);
	}

	TEST(DiffusionTests, MinimumImageInSkewedCell)
	{
		const glm::dmat3 hexagonal{glm::dvec3(2.5, 0, 0), glm::dvec3(-1.25, 2.165063509, 0), glm::dvec3(0, 0, 20)};
		for (const glm::dvec3 delta : {glm::dvec3(2.4, 2.1, 0.0), glm::dvec3(-3.1, 1.9, 7.0), glm::dvec3(0.9, -2.0, -12.0)})
		{
			double brute = 1e30;
			for (int i = -4; i <= 4; ++i)
				for (int j = -4; j <= 4; ++j)
					for (int k = -2; k <= 2; ++k)
						brute = std::min(brute, glm::length(delta + hexagonal * glm::dvec3(i, j, k)));
			EXPECT_NEAR(glm::length(MinimumImage(delta, hexagonal)), brute, 1e-9);
		}
	}

	TEST(DiffusionTests, SamplingModes)
	{
		SamplingSettings uniform;
		uniform.intermediateCount = 3;
		const auto u = SampleCurveParameters(uniform);
		ASSERT_EQ(u.size(), 5u);
		for (int k = 0; k < 5; ++k)
			EXPECT_NEAR(u[static_cast<std::size_t>(k)], k * 0.25, 1e-9);

		SamplingSettings zeroStrength = uniform;
		zeroStrength.mode = SamplingMode::Clustered;
		const auto z = SampleCurveParameters(zeroStrength);
		for (std::size_t k = 0; k < u.size(); ++k)
			EXPECT_NEAR(z[k], u[k], 1e-9);

		SamplingSettings clustered = zeroStrength;
		clustered.intermediateCount = 7;
		clustered.strength = 8.0;
		clustered.center = 0.5;
		const auto c = SampleCurveParameters(clustered);
		ExpectMonotoneWithEnds(c);
		ASSERT_EQ(c.size(), 9u);
		const double middleGap = c[5] - c[4];
		const double edgeGap = c[1] - c[0];
		EXPECT_LT(middleGap, 0.5 * edgeGap); // denser near the center

		const std::vector<double> nodes = {0.0, 0.3, 0.7, 1.0};
		SamplingSettings atNodes;
		atNodes.mode = SamplingMode::AtNodes;
		EXPECT_EQ(SampleCurveParameters(atNodes, nodes), nodes);

		SamplingSettings manual;
		manual.mode = SamplingMode::Manual;
		manual.manual = {0.8, 1.4, 0.2};
		EXPECT_EQ(SampleCurveParameters(manual), (std::vector<double>{0.0, 0.2, 0.8, 1.0}));
	}

	TEST(DiffusionTests, PlaceMigratingAtomOnCurvePoints)
	{
		const std::vector<double> fractions = {0.0, 0.5, 1.0};
		auto images = InterpolateImages({glm::dvec3(1, 1, 1), glm::dvec3(2, 2, 2)}, {glm::dvec3(3, 1, 1), glm::dvec3(2, 2, 2)},
			Cubic10, fractions);
		const std::vector<glm::dvec3> curve = {glm::dvec3(1, 1, 1), glm::dvec3(2, 1.8, 1), glm::dvec3(3, 1, 1)};
		ASSERT_TRUE(PlaceMigratingAtom(images, 0, curve));
		EXPECT_DOUBLE_EQ(images[1][0].y, 1.8);
		EXPECT_DOUBLE_EQ(images[1][1].x, 2.0);
		EXPECT_FALSE(PlaceMigratingAtom(images, 0, std::vector<glm::dvec3>(2)));
		EXPECT_FALSE(PlaceMigratingAtom(images, 5, curve));
	}

	TEST(DiffusionTests, NearestContactUsesMinimumImageAndRadii)
	{
		const std::vector<glm::dvec3> image = {glm::dvec3(0.2, 0, 0), glm::dvec3(9.6, 0, 0), glm::dvec3(5, 5, 5)};
		const std::vector<double> radii = {0.5, 0.5, 0.5};
		const Contact contact = NearestContact(image, 0, Cubic10, radii);
		EXPECT_EQ(contact.otherIndex, 1);
		EXPECT_NEAR(contact.distance, 0.6, 1e-12);
		EXPECT_NEAR(contact.ratio, 0.6, 1e-12);
		EXPECT_LT(contact.ratio, ContactWarningRatio);
	}

	TEST(DiffusionTests, EndpointValidation)
	{
		const std::vector<std::string> a = {"B", "N", "C"};
		const std::vector<std::string> reordered = {"C", "B", "N"};
		const std::vector<std::string> other = {"B", "N", "N"};
		const std::vector<std::string> shorter = {"B", "N"};
		glm::dmat3 strained = Cubic10;
		strained[0].x += 0.01;
		EXPECT_EQ(CheckEndpoints(a, a, Cubic10, Cubic10), EndpointCheck::Ok);
		EXPECT_EQ(CheckEndpoints(a, reordered, Cubic10, Cubic10), EndpointCheck::SpeciesOrderDiffers);
		EXPECT_EQ(CheckEndpoints(a, other, Cubic10, Cubic10), EndpointCheck::SpeciesDiffer);
		EXPECT_EQ(CheckEndpoints(a, shorter, Cubic10, Cubic10), EndpointCheck::AtomCountDiffers);
		EXPECT_EQ(CheckEndpoints(a, a, Cubic10, strained), EndpointCheck::CellDiffers);
	}
} // namespace DefectStudio::Tests
