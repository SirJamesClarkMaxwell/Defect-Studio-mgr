#include "Core/dspch.hpp"

#include "Presentation/Panels/ElectronicStructureSession.hpp"

#include "Core/JobSystem/JobSystem.hpp"
#include "Core/Logging/Logger.hpp"
#include "ScientificRuntime/Python/VaspOrbitalGridBatchJob.hpp"
#include "ScientificRuntime/Python/VaspOrbitalGridConversion.hpp"

namespace DefectStudio
{
	void ElectronicStructureSession::applyGridResult(
		WindowState &state, RendererWindowState &windowState, std::uint64_t key,
		const VaspOrbitalGridData *grid, const std::string &error)
	{
		int matchingSlot = -1;
		for (int slot = 0; slot < 2; ++slot)
		{
			if (state.activeGridKeys[slot].has_value() && *state.activeGridKeys[slot] == key)
				matchingSlot = slot;
		}

		if (grid == nullptr)
		{
			state.gridFetchErrors[key] = error;
			if (matchingSlot >= 0)
				state.gridError = error;
			return;
		}

		OrbitalGridData domainGrid = ConvertVaspOrbitalGridDataToDomain(*grid);
		state.gridCache[key] = domainGrid;
		state.gridFetchErrors.erase(key);
		if (matchingSlot >= 0)
		{
			m_Layer.RegenerateOrbitalIsosurface(
				windowState.windowId, domainGrid, ResolveIsoValue(state, key), matchingSlot);
			state.gridError.clear();
		}
	}

	void ElectronicStructureSession::pollBatchJob(WindowState &state, RendererWindowState &windowState)
	{
		if (state.pendingBatchJob == nullptr)
			return;
		Ref<JobSystem> jobSystem = m_JobSystem.lock();
		if (jobSystem == nullptr)
			return;
		const std::optional<JobSnapshot> snapshot = jobSystem->GetJob(state.pendingBatchJobId);
		if (snapshot.has_value() && (snapshot->status == JobStatus::Queued || snapshot->status == JobStatus::Running))
			return;

		const std::optional<std::vector<VaspOrbitalGridBatchItem>> &items = state.pendingBatchJob->GetResult();
		std::string runError = "Wavefunction load completed with no result";
		if (!snapshot.has_value() || snapshot->status != JobStatus::Completed)
		{
			runError = snapshot.has_value() && !snapshot->errorMessage.empty() ? snapshot->errorMessage
																			   : "Wavefunction batch load failed";
			DS_LOG_ERROR("ElectronicStructureSession: VaspOrbitalGridBatchJob failed: {}", runError);
		}
		else if (items.has_value())
		{
			for (const VaspOrbitalGridBatchItem &item : *items)
			{
				const std::uint64_t key = PackGridKey(item.spinChannel, item.bandIndex);
				applyGridResult(state, windowState, key, item.data.has_value() ? &*item.data : nullptr, item.error);
				state.pendingGridJobs.erase(key);
			}
		}

		// Pairs the run did not report (whole-run failure) end as errors, so nothing stays pending forever.
		for (const auto &[spinChannel, band] : state.pendingBatchJob->GetSpinBandPairs())
		{
			const std::uint64_t key = PackGridKey(spinChannel, band);
			const auto it = state.pendingGridJobs.find(key);
			if (it == state.pendingGridJobs.end() || it->second != nullptr)
				continue;
			applyGridResult(state, windowState, key, nullptr, runError);
			state.pendingGridJobs.erase(it);
		}
		state.pendingBatchJob.reset();
		state.pendingBatchJobId = 0;
	}

	void ElectronicStructureSession::PrefetchAllOrbitals(WindowState &state, const std::vector<OrbitalRecord> &orbitals)
	{
		if (state.pendingBatchJob != nullptr)
			return;
		Ref<JobSystem> jobSystem = m_JobSystem.lock();
		if (jobSystem == nullptr)
		{
			state.gridError = "JobSystem unavailable";
			return;
		}

		// One Python process for every missing (spin, band): WAVECAR is opened once and every grid
		// lands in the on-disk volumetric cache, so later single clicks are cache hits.
		std::vector<std::pair<int, int>> pairs;
		for (const OrbitalRecord &record : orbitals)
		{
			for (int spinChannel = 0; spinChannel < 2; ++spinChannel)
			{
				const std::uint64_t key = PackGridKey(spinChannel, record.band);
				if (state.gridCache.contains(key) || state.pendingGridJobs.contains(key))
					continue;
				pairs.emplace_back(spinChannel, record.band);
				state.pendingGridJobs[key] = nullptr;
				state.gridFetchErrors.erase(key);
			}
		}
		if (pairs.empty())
			return;

		state.pendingBatchJob = CreateRef<VaspOrbitalGridBatchJob>(state.calculationDirectory, 0, std::move(pairs));
		state.pendingBatchJobId = jobSystem->Submit(state.pendingBatchJob, JobPriority::Normal);
	}
} // namespace DefectStudio
