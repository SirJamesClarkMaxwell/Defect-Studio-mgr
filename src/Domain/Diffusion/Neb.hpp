#pragma once

#include <optional>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace DefectStudio::Diffusion
{
	// Cell convention: cell[i] (glm column i) is lattice vector i, so cartesian = cell * fractional.

	// The periodic image of `delta` with the smallest length (checks the 27 neighbours, so skewed cells are exact).
	[[nodiscard]] glm::dvec3 MinimumImage(const glm::dvec3 &delta, const glm::dmat3 &cell);
	// Into [0,1) fractional, back to cartesian (POSCAR writing).
	[[nodiscard]] glm::dvec3 WrapIntoCell(const glm::dvec3 &cartesian, const glm::dmat3 &cell);

	// ---- reading results (D0) ----
	struct NebImage
	{
		int index = 0;
		std::optional<double> energy; // eV, TOTEN
		std::vector<glm::dvec3> cartesian;
		std::vector<std::string> species; // per atom, same order as cartesian
		glm::dmat3 cell{1.0};
	};

	struct NebProfilePoint
	{
		int index = 0;
		double reactionCoordinate = 0.0; // Å, cumulative MIC distance of all atoms
		std::optional<double> energy;     // eV
		std::optional<double> relativeMeV; // vs image 00
	};

	struct NebProfile
	{
		std::vector<NebProfilePoint> points;
		std::optional<double> forwardBarrierEv;  // max - E(00)
		std::optional<double> backwardBarrierEv; // max - E(NN)
		int highestIndex = -1;                   // index into points, -1 when no energy
	};

	[[nodiscard]] NebProfile BuildNebProfile(const std::vector<NebImage> &images);

	// ---- building images (D1/D1b) ----
	enum class SamplingMode
	{
		Uniform,
		Clustered, // density 1 + strength * gaussian(center, width)
		AtNodes,   // the curve's node arc-length fractions
		Manual,
	};

	struct SamplingSettings
	{
		SamplingMode mode = SamplingMode::Uniform;
		int intermediateCount = 5; // VASP IMAGES; ignored by AtNodes / Manual
		double center = 0.5;
		double strength = 0.0;
		double width = 0.15;
		std::vector<double> manual; // intermediate positions in (0,1)
	};

	// Normalized arc-length positions in [0,1], sorted, both ends included.
	[[nodiscard]] std::vector<double> SampleCurveParameters(
		const SamplingSettings &settings, std::span<const double> nodeFractions = {});

	// Image k = start + f_k * MIC(end - start), unwrapped (wrap only when writing).
	[[nodiscard]] std::vector<std::vector<glm::dvec3>> InterpolateImages(
		const std::vector<glm::dvec3> &start, const std::vector<glm::dvec3> &end, const glm::dmat3 &cell,
		std::span<const double> fractions);

	// images[k][atomIndex] = curvePoints[k]; false when the sizes do not match.
	bool PlaceMigratingAtom(
		std::vector<std::vector<glm::dvec3>> &images, int atomIndex, std::span<const glm::dvec3> curvePoints);

	struct Contact
	{
		int otherIndex = -1;
		double distance = 0.0; // Å, MIC
		double ratio = 0.0;    // distance / (r_i + r_j)
	};

	inline constexpr double ContactWarningRatio = 0.7;

	[[nodiscard]] Contact NearestContact(
		const std::vector<glm::dvec3> &image, int atomIndex, const glm::dmat3 &cell, std::span<const double> radii);

	enum class EndpointCheck
	{
		Ok,
		AtomCountDiffers,
		SpeciesDiffer,     // different multiset
		SpeciesOrderDiffers, // same multiset, other order: offer reordering
		CellDiffers,
	};

	[[nodiscard]] EndpointCheck CheckEndpoints(
		std::span<const std::string> startSpecies, std::span<const std::string> endSpecies,
		const glm::dmat3 &startCell, const glm::dmat3 &endCell, double cellTolerance = 1e-3);
} // namespace DefectStudio::Diffusion
