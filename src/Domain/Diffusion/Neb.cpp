#include "Core/dspch.hpp"

#include "Domain/Diffusion/Neb.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace DefectStudio::Diffusion
{
	glm::dvec3 MinimumImage(const glm::dvec3 &delta, const glm::dmat3 &cell)
	{
		const glm::dvec3 fractional = glm::inverse(cell) * delta;
		const glm::dvec3 rounded = fractional - glm::round(fractional);
		glm::dvec3 best = cell * rounded;
		double bestLength = glm::dot(best, best);
		for (int i = -1; i <= 1; ++i)
			for (int j = -1; j <= 1; ++j)
				for (int k = -1; k <= 1; ++k)
				{
					const glm::dvec3 candidate = cell * (rounded + glm::dvec3(i, j, k));
					const double length = glm::dot(candidate, candidate);
					if (length < bestLength - 1e-12)
					{
						best = candidate;
						bestLength = length;
					}
				}
		return best;
	}

	glm::dvec3 WrapIntoCell(const glm::dvec3 &cartesian, const glm::dmat3 &cell)
	{
		glm::dvec3 fractional = glm::inverse(cell) * cartesian;
		fractional -= glm::floor(fractional);
		for (int axis = 0; axis < 3; ++axis)
			if (fractional[axis] >= 1.0 - 1e-12)
				fractional[axis] = 0.0;
		return cell * fractional;
	}

	NebProfile BuildNebProfile(const std::vector<NebImage> &images)
	{
		NebProfile profile;
		double coordinate = 0.0;
		for (std::size_t k = 0; k < images.size(); ++k)
		{
			if (k > 0 && images[k].cartesian.size() == images[k - 1].cartesian.size())
			{
				double sum = 0.0;
				for (std::size_t atom = 0; atom < images[k].cartesian.size(); ++atom)
				{
					const glm::dvec3 d = MinimumImage(images[k].cartesian[atom] - images[k - 1].cartesian[atom], images[k].cell);
					sum += glm::dot(d, d);
				}
				coordinate += std::sqrt(sum);
			}
			profile.points.push_back({images[k].index, coordinate, images[k].energy, std::nullopt});
		}
		if (profile.points.empty())
			return profile;

		const std::optional<double> first = profile.points.front().energy;
		const std::optional<double> last = profile.points.back().energy;
		double highest = -std::numeric_limits<double>::infinity();
		for (std::size_t k = 0; k < profile.points.size(); ++k)
		{
			NebProfilePoint &point = profile.points[k];
			if (!point.energy)
				continue;
			if (first)
				point.relativeMeV = (*point.energy - *first) * 1000.0;
			if (*point.energy > highest)
			{
				highest = *point.energy;
				profile.highestIndex = static_cast<int>(k);
			}
		}
		if (profile.highestIndex >= 0)
		{
			if (first)
				profile.forwardBarrierEv = highest - *first;
			if (last)
				profile.backwardBarrierEv = highest - *last;
		}
		return profile;
	}

	namespace
	{
		// Unnormalized CDF of 1 + strength * exp(-(s-c)^2 / 2w^2) on [0, s].
		double ClusteredCdf(double s, double center, double strength, double width)
		{
			const double scale = width * std::sqrt(2.0);
			const double gaussian = width * std::sqrt(std::numbers::pi / 2.0) *
				(std::erf((s - center) / scale) - std::erf(-center / scale));
			return s + strength * gaussian;
		}
	} // namespace

	std::vector<double> SampleCurveParameters(const SamplingSettings &settings, std::span<const double> nodeFractions)
	{
		std::vector<double> values;
		switch (settings.mode)
		{
		case SamplingMode::Uniform:
		case SamplingMode::Clustered:
		{
			const int total = std::max(settings.intermediateCount, 0) + 2;
			const double strength = settings.mode == SamplingMode::Clustered ? std::max(settings.strength, 0.0) : 0.0;
			const double width = std::max(settings.width, 1e-3);
			const double center = std::clamp(settings.center, 0.0, 1.0);
			const double norm = ClusteredCdf(1.0, center, strength, width);
			for (int k = 0; k < total; ++k)
			{
				const double target = norm * k / (total - 1);
				double lo = 0.0;
				double hi = 1.0;
				for (int iteration = 0; iteration < 60; ++iteration)
				{
					const double mid = 0.5 * (lo + hi);
					(ClusteredCdf(mid, center, strength, width) < target ? lo : hi) = mid;
				}
				values.push_back(0.5 * (lo + hi));
			}
			values.front() = 0.0;
			values.back() = 1.0;
			return values;
		}
		case SamplingMode::AtNodes:
			values.assign(nodeFractions.begin(), nodeFractions.end());
			break;
		case SamplingMode::Manual:
			values = settings.manual;
			break;
		}
		for (double &value : values)
			value = std::clamp(value, 0.0, 1.0);
		values.push_back(0.0);
		values.push_back(1.0);
		std::sort(values.begin(), values.end());
		values.erase(std::unique(values.begin(), values.end(), [](double a, double b) { return std::abs(a - b) < 1e-9; }),
			values.end());
		return values;
	}

	std::vector<std::vector<glm::dvec3>> InterpolateImages(
		const std::vector<glm::dvec3> &start, const std::vector<glm::dvec3> &end, const glm::dmat3 &cell,
		std::span<const double> fractions)
	{
		std::vector<std::vector<glm::dvec3>> images;
		if (start.size() != end.size())
			return images;
		std::vector<glm::dvec3> displacement(start.size());
		for (std::size_t atom = 0; atom < start.size(); ++atom)
			displacement[atom] = MinimumImage(end[atom] - start[atom], cell);
		for (const double f : fractions)
		{
			std::vector<glm::dvec3> &image = images.emplace_back(start.size());
			for (std::size_t atom = 0; atom < start.size(); ++atom)
				image[atom] = start[atom] + f * displacement[atom];
		}
		return images;
	}

	bool PlaceMigratingAtom(
		std::vector<std::vector<glm::dvec3>> &images, int atomIndex, std::span<const glm::dvec3> curvePoints)
	{
		if (curvePoints.size() != images.size() || atomIndex < 0)
			return false;
		for (const auto &image : images)
			if (static_cast<std::size_t>(atomIndex) >= image.size())
				return false;
		for (std::size_t k = 0; k < images.size(); ++k)
			images[k][static_cast<std::size_t>(atomIndex)] = curvePoints[k];
		return true;
	}

	Contact NearestContact(
		const std::vector<glm::dvec3> &image, int atomIndex, const glm::dmat3 &cell, std::span<const double> radii)
	{
		Contact contact;
		if (atomIndex < 0 || static_cast<std::size_t>(atomIndex) >= image.size())
			return contact;
		contact.distance = std::numeric_limits<double>::infinity();
		const auto self = static_cast<std::size_t>(atomIndex);
		for (std::size_t other = 0; other < image.size(); ++other)
		{
			if (other == self)
				continue;
			const double distance = glm::length(MinimumImage(image[other] - image[self], cell));
			if (distance < contact.distance)
			{
				contact.otherIndex = static_cast<int>(other);
				contact.distance = distance;
			}
		}
		if (contact.otherIndex >= 0 && radii.size() == image.size())
		{
			const double sum = radii[self] + radii[static_cast<std::size_t>(contact.otherIndex)];
			contact.ratio = sum > 0.0 ? contact.distance / sum : 0.0;
		}
		return contact;
	}

	EndpointCheck CheckEndpoints(
		std::span<const std::string> startSpecies, std::span<const std::string> endSpecies,
		const glm::dmat3 &startCell, const glm::dmat3 &endCell, double cellTolerance)
	{
		if (startSpecies.size() != endSpecies.size())
			return EndpointCheck::AtomCountDiffers;
		for (int column = 0; column < 3; ++column)
			if (glm::length(startCell[column] - endCell[column]) > cellTolerance)
				return EndpointCheck::CellDiffers;
		if (std::equal(startSpecies.begin(), startSpecies.end(), endSpecies.begin()))
			return EndpointCheck::Ok;
		std::vector<std::string> a(startSpecies.begin(), startSpecies.end());
		std::vector<std::string> b(endSpecies.begin(), endSpecies.end());
		std::sort(a.begin(), a.end());
		std::sort(b.begin(), b.end());
		return a == b ? EndpointCheck::SpeciesOrderDiffers : EndpointCheck::SpeciesDiffer;
	}
} // namespace DefectStudio::Diffusion
