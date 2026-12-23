#include "Core/dspch.hpp"

#include "App/RemoteControl.hpp"

#include <cfloat>
#include <string_view>
#include <utility>

#include "Core/Logging/Logger.hpp"

#if defined(DS_REMOTE)
#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_te_engine.h>
#include <nlohmann/json.hpp>

#include "RemoteSession.hpp"
#endif

namespace DefectStudio::RemoteControl
{
	std::optional<Options> ParseArguments(int argc, char **argv)
	{
		std::optional<Options> options;
		Path output;
		for (int index = 1; argv != nullptr && index + 1 < argc; ++index)
		{
			const std::string_view argument = argv[index];
			if (argument == "--remote")
				options = Options{argv[index + 1], {}};
			else if (argument == "--output")
				output = Path::FromResolved(std::string(argv[index + 1]));
		}
		if (options)
			options->output = output.Empty() ? Path::FromResolved(std::filesystem::current_path() / "remote") : output;
		return options;
	}

#if defined(DS_REMOTE)
	namespace
	{
		GLFWwindow *s_Window = nullptr;
		ImGuiTestEngine *s_Engine = nullptr;

		// The frame the client sees, top row first (the Test Engine's ScreenCaptureFunc).
		bool Capture(ImGuiID, int x, int y, int w, int h, unsigned int *pixels, void *)
		{
			int width = 0, height = 0;
			glfwGetFramebufferSize(s_Window, &width, &height);
			if (x < 0 || y < 0 || x + w > width || y + h > height)
				return false;
			glReadBuffer(GL_FRONT);
			glPixelStorei(GL_PACK_ALIGNMENT, 1);
			glReadPixels(x, height - y - h, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
			for (int row = 0; row < h / 2; ++row)
				for (int col = 0; col < w; ++col)
					std::swap(pixels[row * w + col], pixels[(h - row - 1) * w + col]);
			return true;
		}
	} // namespace

	void Start(const Options &options, GLFWwindow *window, Hooks hooks)
	{
		s_Window = window;
		ImGuiIO &io = ImGui::GetIO();
		io.ConfigFlags &= ~ImGuiConfigFlags_ViewportsEnable;
		// A fixed, hidden frame: the client works in frame pixels and never needs the screen.
		glfwSetWindowSize(window, 1600, 1000);
		glfwHideWindow(window);
		glfwSwapInterval(0);

		s_Engine = ImGuiTestEngine_CreateContext();
		ImGuiTestEngineIO &test = ImGuiTestEngine_GetIO(s_Engine);
		test.ConfigRunSpeed = ImGuiTestRunSpeed_Fast;
		// Per request. Long: a single frame that opens structures over SSHFS can take more than 10 s.
		test.ConfigWatchdogKillTest = 120.0f;
		test.ConfigWatchdogWarning = 30.0f;
		test.ConfigWatchdogKillApp = FLT_MAX; // one very long frame must not end the program
		test.ScreenCaptureFunc = Capture;
		ImGuiTestEngine_Start(s_Engine, ImGui::GetCurrentContext());

		ImGuiRemote::Options remote;
		remote.name = options.name;
		remote.output = options.output.Native();
		remote.commands = [commands = std::move(hooks.commands)] {
			std::vector<ImGuiRemote::Command> result;
			if (!commands)
				return result;
			for (Command &command : commands())
				result.push_back({command.name, command.description, nlohmann::json::parse(command.parameters),
					[run = std::move(command.run)](const nlohmann::json &arguments) {
						return nlohmann::json::parse(run(arguments.dump()));
					}});
			return result;
		};
		remote.runningJobs = std::move(hooks.runningJobs);
		remote.answerFileDialog = std::move(hooks.answerFileDialog);
		ImGuiTestEngine_QueueTest(s_Engine, ImGuiRemote::Register(s_Engine, std::move(remote)), ImGuiTestRunFlags_RunFromCommandLine);
		DS_LOG_INFO("Remote control: pipe \\\\.\\pipe\\imgui-remote-{}, output {}", options.name, options.output.Utf8());
	}

	bool AfterSwap()
	{
		if (s_Engine == nullptr)
			return false;
		ImGuiTestEngine_PostSwap(s_Engine);
		return ImGuiTestEngine_IsTestQueueEmpty(s_Engine);
	}

	void Stop()
	{
		if (s_Engine == nullptr)
			return;
		ImGuiTestEngine_Stop(s_Engine);
	}

	// ImGuiTestEngine_DestroyContext must follow ImGui::DestroyContext; the process ends right after,
	// so the engine context is left to the OS. ponytail: one leak at exit, destroy it if Stop moves earlier.
#else
	void Start(const Options &options, GLFWwindow *, Hooks)
	{
		DS_LOG_WARN("Remote control '{}' requested, but this build has none (build with premake DS_REMOTE=1).", options.name);
	}

	bool AfterSwap() { return false; }

	void Stop() {}
#endif
} // namespace DefectStudio::RemoteControl
