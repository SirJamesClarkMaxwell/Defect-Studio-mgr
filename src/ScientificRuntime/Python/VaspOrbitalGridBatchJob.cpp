#include "Core/dspch.hpp"

#include "ScientificRuntime/Python/VaspOrbitalGridBatchJob.hpp"

#include "Core/JobSystem/JobContext.hpp"

namespace DefectStudio
{
	VaspOrbitalGridBatchJob::VaspOrbitalGridBatchJob(
		Path calculationDirectory, int kpointIndex, std::vector<std::pair<int, int>> spinBandPairs)
		: m_CalculationDirectory(std::move(calculationDirectory)), m_KpointIndex(kpointIndex),
		  m_SpinBandPairs(std::move(spinBandPairs)) {}

	std::string VaspOrbitalGridBatchJob::GetName() const
	{
		return "Load Orbital Grids: " + m_CalculationDirectory.String() + " (" +
			std::to_string(m_SpinBandPairs.size()) + ")";
	}
	std::string VaspOrbitalGridBatchJob::GetType() const { return "VaspOrbitalGridBatchJob"; }

	void VaspOrbitalGridBatchJob::Execute(JobContext &context)
	{
		context.SetStage("vasp-orbital-grid-batch");
		context.SetMessage("Extracting orbital grids from WAVECAR via puntukas");
		context.SetProgress(0.0f, 1.0f);

		Result<std::vector<VaspOrbitalGridBatchItem>> loadResult =
			m_Bridge.LoadOrbitalGrids(m_CalculationDirectory, m_KpointIndex, m_SpinBandPairs);
		if (!loadResult)
			throw std::runtime_error(loadResult.Error().technicalDetails);

		m_Result = std::move(loadResult).Value();
		context.SetProgress(1.0f, 1.0f);
		context.SetMessage("Orbital grids loaded");
	}

	const std::vector<std::pair<int, int>> &VaspOrbitalGridBatchJob::GetSpinBandPairs() const noexcept
	{
		return m_SpinBandPairs;
	}
	const std::optional<std::vector<VaspOrbitalGridBatchItem>> &VaspOrbitalGridBatchJob::GetResult() const noexcept
	{
		return m_Result;
	}
} // namespace DefectStudio
