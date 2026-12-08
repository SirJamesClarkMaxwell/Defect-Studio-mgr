#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "Core/JobSystem/JobSystemTypes.hpp"
#include "Core/Utils/Path.hpp"
#include "ScientificRuntime/Python/ScriptRunner.hpp"

namespace DefectStudio
{
	// Runs one library script (task 117) and keeps its full outcome - exit code, stdout, stderr,
	// duration - also for a non-zero exit, which the Scripts panel shows instead of a bare failure.
	// Throws only when the process could not run at all (or was cancelled).
	class LibraryScriptJob final : public IJob
	{
	public:
		LibraryScriptJob(std::string name, Path scriptPath, std::vector<std::string> arguments, Path workingDirectory);

		[[nodiscard]] std::string GetName() const override;
		[[nodiscard]] std::string GetType() const override;
		void Execute(JobContext &context) override;

		[[nodiscard]] const std::optional<ScriptRunResult> &GetResult() const noexcept { return m_Result; }
		[[nodiscard]] double GetDurationSeconds() const noexcept { return m_DurationSeconds; }

	private:
		std::string m_Name;
		Path m_ScriptPath;
		std::vector<std::string> m_Arguments;
		Path m_WorkingDirectory;
		ScriptRunner m_ScriptRunner;
		std::optional<ScriptRunResult> m_Result;
		double m_DurationSeconds = 0.0;
	};
} // namespace DefectStudio
