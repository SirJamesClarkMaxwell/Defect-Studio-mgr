#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Core/JobSystem/JobSystemTypes.hpp"
#include "Core/Utils/Path.hpp"
#include "ScientificRuntime/Python/VaspOrbitalGridBridge.hpp"

namespace DefectStudio
{
	// Many orbital grids in one Python process (VaspOrbitalGridBridge::LoadOrbitalGrids) off the main
	// thread - same convention as VaspOrbitalGridJob. Per-pair failures are items with `error` set;
	// only a whole-run failure makes Execute() throw.
	class VaspOrbitalGridBatchJob final : public IJob
	{
	public:
		VaspOrbitalGridBatchJob(Path calculationDirectory, int kpointIndex, std::vector<std::pair<int, int>> spinBandPairs);

		[[nodiscard]] std::string GetName() const override;
		[[nodiscard]] std::string GetType() const override;
		void Execute(JobContext &context) override;

		[[nodiscard]] const std::vector<std::pair<int, int>> &GetSpinBandPairs() const noexcept;
		[[nodiscard]] const std::optional<std::vector<VaspOrbitalGridBatchItem>> &GetResult() const noexcept;

	private:
		Path m_CalculationDirectory;
		int m_KpointIndex;
		std::vector<std::pair<int, int>> m_SpinBandPairs;
		VaspOrbitalGridBridge m_Bridge;
		std::optional<std::vector<VaspOrbitalGridBatchItem>> m_Result;
	};
} // namespace DefectStudio
