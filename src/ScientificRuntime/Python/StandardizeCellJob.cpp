#include "Core/dspch.hpp"

#include "ScientificRuntime/Python/StandardizeCellJob.hpp"

#include <stdexcept>
#include <utility>

#include "Core/JobSystem/JobContext.hpp"

namespace DefectStudio
{
	StandardizeCellJob::StandardizeCellJob(CrystalStructure structure, CellStandardization kind, float symprecAngstrom)
		: m_Structure(std::move(structure)), m_Kind(kind), m_SymprecAngstrom(symprecAngstrom)
	{
	}

	std::string StandardizeCellJob::GetName() const
	{
		return std::string(m_Kind == CellStandardization::Primitive ? "Komórka prymitywna: " : "Komórka konwencjonalna: ") +
			(m_Structure.name.empty() ? std::string("(bez nazwy)") : m_Structure.name);
	}

	void StandardizeCellJob::Execute(JobContext &context)
	{
		context.SetStage("standardize-cell");
		context.SetMessage("spglib (puntukas Symmetry)");
		context.SetProgress(0.0f, 1.0f);
		Result<StandardizedCell> result = m_Bridge.StandardizeCell(m_Structure, m_Kind, m_SymprecAngstrom);
		if (!result)
			throw std::runtime_error(result.Error().userMessage + "\n" + result.Error().technicalDetails);
		m_Result = std::move(result).Value();
		context.SetProgress(1.0f, 1.0f);
	}
} // namespace DefectStudio
