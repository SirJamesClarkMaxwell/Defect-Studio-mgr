#pragma once

#include <optional>
#include <string>

#include "Core/JobSystem/JobSystemTypes.hpp"
#include "Domain/Crystal/CrystalStructure.hpp"
#include "ScientificRuntime/Python/SupercellBridge.hpp"

namespace DefectStudio
{
	// SupercellBridge::StandardizeCell off the main thread (task 129, "Komórka" panel: primitive /
	// conventional cell of a bulk). Same Submit -> poll -> GetResult contract as GetSymmetryInfoJob;
	// Execute() throws on failure.
	class StandardizeCellJob final : public IJob
	{
	public:
		StandardizeCellJob(CrystalStructure structure, CellStandardization kind, float symprecAngstrom);

		[[nodiscard]] std::string GetName() const override;
		[[nodiscard]] std::string GetType() const override { return "StandardizeCellJob"; }
		void Execute(JobContext &context) override;

		[[nodiscard]] CellStandardization GetKind() const noexcept { return m_Kind; }
		[[nodiscard]] const std::optional<StandardizedCell> &GetResult() const noexcept { return m_Result; }

	private:
		CrystalStructure m_Structure;
		CellStandardization m_Kind;
		float m_SymprecAngstrom;
		SupercellBridge m_Bridge;
		std::optional<StandardizedCell> m_Result;
	};
} // namespace DefectStudio
