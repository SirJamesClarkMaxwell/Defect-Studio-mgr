#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Core/Utils/Path.hpp"

struct GLFWwindow;

namespace DefectStudio
{
	// Driving Defect Studio from another process without the mouse: a named pipe and the Dear ImGui
	// Test Engine (Vendor/ImGuiRemote, protocol in its README.md; MCP server: SST gui-bridge).
	// Only the remote build (premake DS_REMOTE=1) contains it; the normal build parses the options,
	// logs that it cannot do this and runs as usual.
	namespace RemoteControl
	{
		// `--remote <name> --output <folder>` (the gui-bridge launch line); nullopt without --remote.
		struct Options
		{
			std::string name;
			Path output;
		};
		[[nodiscard]] std::optional<Options> ParseArguments(int argc, char **argv);

		// An application action by name for the "commands" and "run" requests. `arguments` and the
		// result are JSON text; `parameters` is the JSON schema of the arguments ("{}" = none).
		// Runs on the main thread before a frame begins, like a keyboard shortcut.
		struct Command
		{
			std::string name, description, parameters = "{}";
			std::function<std::string(const std::string &arguments)> run;
		};
		struct Hooks
		{
			std::function<std::vector<Command>()> commands;
			std::function<std::size_t()> runningJobs;
			std::function<void(const std::vector<std::string> &paths)> answerFileDialog; // empty = forget
		};

		// After the ImGui context and its backends exist. Hides the window and gives it a fixed size.
		void Start(const Options &options, GLFWwindow *window, Hooks hooks);
		// After every buffer swap. True when the client asked the program to quit.
		[[nodiscard]] bool AfterSwap();
		// Before ImGui::DestroyContext.
		void Stop();
	} // namespace RemoteControl
} // namespace DefectStudio
