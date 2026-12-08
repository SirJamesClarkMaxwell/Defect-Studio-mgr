#include "Core/dspch.hpp"

#include "ScientificRuntime/Python/LibraryScriptJob.hpp"

#include "Core/JobSystem/JobContext.hpp"

namespace DefectStudio
{
	LibraryScriptJob::LibraryScriptJob(
		std::string name, Path scriptPath, std::vector<std::string> arguments, Path workingDirectory)
		: m_Name(std::move(name)), m_ScriptPath(std::move(scriptPath)), m_Arguments(std::move(arguments)),
		  m_WorkingDirectory(std::move(workingDirectory))
	{
	}

	std::string LibraryScriptJob::GetName() const
	{
		return "Skrypt: " + m_Name;
	}

	std::string LibraryScriptJob::GetType() const
	{
		return "LibraryScriptJob";
	}

	void LibraryScriptJob::Execute(JobContext &context)
	{
		ZoneScopedN("Python.LibraryScriptJob.Execute");
		context.SetStage("library-script");
		context.SetMessage("Running " + m_Name);
		context.SetProgress(0.0f, 1.0f);

		ScriptRunOptions options;
		options.scriptPath = m_ScriptPath;
		options.arguments = m_Arguments;
		options.workingDirectory = m_WorkingDirectory;
		options.requireZeroExitCode = false;
		options.shouldCancel = [&context]() { return context.IsCancellationRequested(); };

		const auto started = std::chrono::steady_clock::now();
		Result<ScriptRunResult> runResult = m_ScriptRunner.RunFile(options);
		m_DurationSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
		if (!runResult)
		{
			if (runResult.Error().category == ErrorCategory::Cancelled)
				throw JobCancelledException(runResult.Error().technicalDetails);
			throw std::runtime_error(runResult.Error().technicalDetails);
		}
		m_Result = std::move(runResult).Value();
		context.SetProgress(1.0f, 1.0f);
		context.SetMessage(m_Name + ": exit " + std::to_string(m_Result->exitCode));
	}
} // namespace DefectStudio
