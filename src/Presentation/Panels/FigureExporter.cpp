#include "Core/dspch.hpp"
#include "Presentation/Panels/FigureExporter.hpp"

#include <algorithm>
#include <cmath>
#include <imgui.h>
#include <nlohmann/json.hpp>
#include "Core/JobSystem/JobSystem.hpp"
#include "Core/Platform/ProcessRunner.hpp"
#include "IO/TextFileIO.hpp"
#include "Presentation/Panels/PropertyGrid.hpp"
#include "Presentation/Figures/FigureSpec.hpp"
#include "ScientificRuntime/Python/PythonScriptJob.hpp"
#include "ScientificRuntime/Python/ScriptBridgeUtils.hpp"

#if defined(DS_PLATFORM_WINDOWS)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <shellapi.h>
#undef GetJob // winspool.h macro, hides JobSystem::GetJob
#endif

namespace DefectStudio
{
	namespace
	{
		constexpr std::string_view ThesisStyle =
			"figure.facecolor: white\naxes.facecolor: white\nfont.size: 8\naxes.labelsize: 8\naxes.titlesize: 8\n"
			"legend.fontsize: 8\nxtick.labelsize: 8\nytick.labelsize: 8\naxes.linewidth: 0.8\n"
			"xtick.direction: in\nytick.direction: in\ntext.usetex: False\nmathtext.fontset: dejavusans\n";

		bool SaveSpec(const Path &project, const FigureSpec &spec, Path &path, std::string &error)
		{
			try
			{
				const auto json = SerializeFigureSpec(spec);
				FigureSpec checked;
				if (!ParseFigureSpec(json, checked, error)) return false;
				path = project.Join("figures") / Path::FromUtf8(spec.name + ".figure.json");
				const auto stylePath = path.parent_path() / Path::FromUtf8(spec.style + ".mplstyle");
				if (!FileSystem::Exists(stylePath.Native()) && !TextFileIO::Save(stylePath, ThesisStyle, error)) return false;
				const auto temporary = path.parent_path() / Path::FromUtf8(path.filename().Utf8() + ".tmp");
				if (!TextFileIO::Save(temporary, json, error))
				{
					(void)FileSystem::Remove(temporary.Native());
					return false;
				}
				std::error_code renameError;
				const bool saved = FileSystem::Rename(temporary.Native(), path.Native(), renameError);
				if (!saved)
				{
					error = renameError.message();
					(void)FileSystem::Remove(temporary.Native());
				}
				return saved;
			}
			catch (const std::exception &exception)
			{
				error = exception.what();
				return false;
			}
		}

		void OpenFiguresFolder(const Path &directory, std::string &message)
		{
			std::error_code error;
			FileSystem::CreateDirectories(directory.Native(), error);
			if (error) { message = error.message(); return; }
#if defined(DS_PLATFORM_WINDOWS)
			const auto result = ShellExecuteW(nullptr, L"open", directory.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
			if (reinterpret_cast<std::intptr_t>(result) <= 32) message = "Nie udało się otworzyć folderu figures.";
#else
			Platform::ProcessRunOptions options;
#if defined(DS_PLATFORM_MACOS)
			options.executable = Path("/usr/bin/open");
#else
			options.executable = Path("/usr/bin/xdg-open");
#endif
			options.arguments = {directory.Utf8()};
			const auto result = Platform::RunProcess(options);
			if (!result) message = result.Error().userMessage;
			else if (result->exitCode != 0) message = "Nie udało się otworzyć folderu figures.";
#endif
		}
	}

	void FigureExporter::Draw(const PlotData &plot, const std::string &label, const Path &project)
	{
		ZoneScopedN("FigureExporter.Draw");
		if (m_Project != project)
		{
			Cancel();
			m_States.clear();
			m_Project = project;
		}
		ImGui::SameLine();
		ImGui::PushID(plot.id.c_str());
		auto &state = m_States[plot.id + label];
		const bool unavailable = project.Empty();
		const bool running = m_JobId != 0;
		const bool noData = plot.series.empty();
		ImGui::BeginDisabled(unavailable || running || noData);
		if (ImGui::SmallButton("Rycina…"))
		{
			if (state.name[0] == '\0')
			{
				std::string name = plot.id + "_" + label;
				for (auto &ch : name)
					if (static_cast<unsigned char>(ch) < 32 || std::string_view("<>:\"/\\|?*").find(ch) != std::string_view::npos) ch = '_';
				while (!name.empty() && (name.back() == '.' || name.back() == ' ')) name.pop_back();
				std::copy_n(name.begin(), std::min(name.size(), state.name.size() - 1), state.name.begin());
			}
			ImGui::OpenPopup("##figure");
		}
		ImGui::EndDisabled();
		ImGui::SetItemTooltip("%s", unavailable ? "Otwórz projekt, aby zapisać rycinę w jego folderze figures." :
			running ? "Trwa renderowanie rycin." : noData ? "Brak serii do eksportu." : "Zapisz snapshot wykresu i renderuj przez matplotlib.");
		ImGui::SameLine();
		ImGui::BeginDisabled(unavailable || running);
		if (ImGui::SmallButton("Renderuj wszystkie")) m_MessageOwner = plot.id + label, submit({}, true);
		ImGui::EndDisabled();
		ImGui::SetItemTooltip("%s", unavailable ? "Otwórz projekt, aby renderować ryciny." :
			running ? "Trwa renderowanie rycin." : "Renderuje ponownie wszystkie figures/*.figure.json z bieżącym plikiem stylu.");
		if (unavailable) ImGui::TextDisabled("Otwórz projekt, aby zapisać ryciny w folderze figures.");
		if (ImGui::BeginPopup("##figure"))
		{
			{
				PropertyGrid grid("##figureSize", PropertyGridLabelWidth({"Nazwa", "Szerokość [cm]", "Wysokość [cm]"}));
				if (grid)
				{
					grid.Row("Nazwa");
					ImGui::InputText("##name", state.name.data(), state.name.size());
					ImGui::SetItemTooltip("Nazwa pliku w folderze figures projektu (bez rozszerzenia).");
					grid.Row("Szerokość [cm]");
					ImGui::DragFloat("##width", &state.widthCm, 0.1f, 1.0f, 100.0f, "%.2f");
					ImGui::SetItemTooltip("Fizyczna szerokość ryciny; 8.5 cm = jedna kolumna, 16 cm = cała strona.");
					grid.Row("Wysokość [cm]");
					ImGui::DragFloat("##height", &state.heightCm, 0.1f, 1.0f, 100.0f, "%.2f");
					ImGui::SetItemTooltip("Fizyczna wysokość ryciny.");
				}
			}
			if (ImGui::Button("8.5 cm")) state.widthCm = 8.5f;
			ImGui::SameLine();
			if (ImGui::Button("16 cm")) state.widthCm = 16.0f;
			ImGui::Checkbox("PDF", &state.pdf); ImGui::SameLine();
			ImGui::Checkbox("SVG", &state.svg); ImGui::SameLine();
			ImGui::Checkbox("PNG", &state.png);
			if (plot.id == "CCD") ImGui::TextWrapped("Rycina CCD nie zawiera jeszcze strzałek, klamer i adnotacji.");
			const bool noFormat = !state.pdf && !state.svg && !state.png;
			ImGui::BeginDisabled(unavailable || running || noData || noFormat || m_JobSystem.expired());
			if (ImGui::Button("Zapisz i renderuj"))
			{
				FigureSpec spec;
				spec.name = state.name.data();
				spec.widthCm = state.widthCm; spec.heightCm = state.heightCm;
				spec.formats.clear();
				if (state.pdf) spec.formats.push_back("pdf");
				if (state.svg) spec.formats.push_back("svg");
				if (state.png) spec.formats.push_back("png");
				spec.plot = plot;
				spec.createdBy = "DefectStudio 0.1.0";
				Path path;
				m_MessageOwner = plot.id + label;
				if (SaveSpec(project, spec, path, m_Message)) submit(path, false);
			}
			ImGui::EndDisabled();
			ImGui::SetItemTooltip("%s", noFormat ? "Wybierz co najmniej jeden format." :
				m_JobSystem.expired() ? "JobSystem niedostępny." : "Zapisz dane i ustawienia, a następnie renderuj w tle.");
			ImGui::BeginDisabled(unavailable);
			if (ImGui::Button("Otwórz folder figures")) OpenFiguresFolder(project.Join("figures"), m_Message);
			ImGui::EndDisabled();
			if (!m_Message.empty()) ImGui::TextWrapped("%s", m_Message.c_str());
			ImGui::EndPopup();
		}
		if (!m_Message.empty() && m_MessageOwner == plot.id + label) // one line next to the buttons, all of it in the tooltip
		{
			ImGui::SameLine();
			std::string line = m_Message;
			std::replace(line.begin(), line.end(), '\n', ' ');
			ImGui::TextDisabled("%s", line.c_str());
			ImGui::SetItemTooltip("%s", m_Message.c_str());
		}
		ImGui::PopID();
	}

	void FigureExporter::submit(const Path &specPath, bool all)
	{
		if (m_JobId || m_Project.Empty()) return;
		const auto jobs = m_JobSystem.lock();
		if (!jobs) { m_Message = "JobSystem niedostępny."; return; }
		try
		{
			const auto script = ResolvePythonExampleScript("render_figure.py");
			const auto arguments = all ? std::vector<std::string>{"--all", m_Project.Join("figures").Utf8()} :
				std::vector<std::string>{specPath.Utf8()};
			m_JobId = jobs->Submit(CreateRef<PythonScriptJob>("Renderowanie rycin", script.scriptPath,
				arguments, script.workingDirectory), JobPriority::Normal);
			m_Message = all ? "Renderowanie wszystkich rycin…" : "Renderowanie: " + PlotSourceComment(specPath, m_Project);
		}
		catch (const std::exception &error)
		{
			m_Message = error.what();
		}
	}

	void FigureExporter::Poll()
	{
		if (!m_JobId) return;
		const auto jobs = m_JobSystem.lock();
		const auto snapshot = jobs ? jobs->GetJob(m_JobId) : std::nullopt;
		if (snapshot && (snapshot->status == JobStatus::Queued || snapshot->status == JobStatus::Running)) return;
		m_Message = snapshot && !snapshot->errorMessage.empty() ? snapshot->errorMessage : "Renderowanie rycin przerwane.";
		// PythonScriptJob retains stdout in the existing job log; no second result channel is needed.
		if (snapshot && snapshot->status == JobStatus::Completed)
		{
			try
			{
				std::string json;
				for (const auto &entry : jobs->GetLogs(m_JobId))
					if (entry.message.starts_with("python stdout: ")) json = ExtractJsonLineFromOutput(entry.message.substr(15));
				const auto result = nlohmann::json::parse(json);
				if (!result.at("ok").get<bool>()) m_Message = result.at("error").get<std::string>();
				else
				{
					m_Message = "Zapisano:";
					for (const auto &output : result.at("outputs"))
						m_Message += "\n" + PlotSourceComment(Path::FromUtf8(output.get<std::string>()), m_Project);
					if (result.at("outputs").empty()) m_Message = "Brak plików figures/*.figure.json.";
				}
			}
			catch (const std::exception &error)
			{
				m_Message = "Nieprawidłowy wynik renderera: " + std::string(error.what());
			}
		}
		m_JobId = 0;
	}

	void FigureExporter::Cancel()
	{
		if (const auto jobs = m_JobSystem.lock(); jobs && m_JobId)
			(void)jobs->RequestCancel(m_JobId);
		m_JobId = 0;
		m_Message.clear();
	}
}
