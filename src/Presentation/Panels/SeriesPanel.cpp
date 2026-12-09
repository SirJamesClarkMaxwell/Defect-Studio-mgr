#include "Core/dspch.hpp"

#include "Presentation/Panels/SeriesPanel.hpp"

#include <cmath>
#include <format>
#include <map>

#include <imgui.h>
#include <implot.h>
#include <misc/cpp/imgui_stdlib.h>

#include "Core/JobSystem/JobSystem.hpp"
#include "Core/Platform/FileDialog.hpp"
#include "Domain/Series/SeriesAnalysis.hpp"
#include "IO/SeriesResultsIO.hpp"
#include "Presentation/Panels/PlotWidgets.hpp"
#include "ScientificRuntime/Python/LibraryScriptJob.hpp"
#include "ScientificRuntime/Python/ScriptBridgeUtils.hpp"

namespace DefectStudio
{
	namespace
	{
		constexpr const char *ResultsFile = "series_results.json";

		ImVec4 StatusColor(const std::string &status)
		{
			if (status == "ok")
				return ImVec4(0.45f, 0.85f, 0.45f, 1.0f);
			if (status == "w toku")
				return ImVec4(0.45f, 0.7f, 1.0f, 1.0f);
			if (status == "brak")
				return ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
			return ImVec4(1.0f, 0.5f, 0.4f, 1.0f); // niezbieżny, błąd
		}

		void OptionalCell(const std::optional<double> &value, const char *format)
		{
			ImGui::TableNextColumn();
			if (value)
				ImGui::Text(format, *value);
		}

		void HorizontalLine(const char *label, double y, ImVec4 color)
		{
			ImPlotSpec spec;
			spec.LineColor = color;
			spec.Flags = ImPlotInfLinesFlags_Horizontal;
			ImPlot::PlotInfLines(label, &y, 1, spec);
		}
	} // namespace

	SeriesPanel::SeriesPanel(WeakRef<JobSystem> jobSystem, std::function<Path()> projectDirectory, std::string title,
		bool visibleByDefault)
		: IPanel(std::move(title), visibleByDefault), m_JobSystem(std::move(jobSystem)),
		  m_ProjectDirectory(std::move(projectDirectory))
	{
	}

	Ref<IPanel> SeriesPanel::Clone() const
	{
		return CreateRef<SeriesPanel>(*this);
	}

	void SeriesPanel::Render()
	{
		ZoneScopedN("Panel.SeriesPanel.Render");
		if (!IsVisible())
			return;
		pollJob();
		bool open = true;
		ImGui::SetNextWindowSize(ImVec2(900.0f, 700.0f), ImGuiCond_FirstUseEver);
		if (!ImGui::Begin(GetTitle().c_str(), &open))
		{
			ImGui::End();
			SetVisible(open);
			return;
		}
		drawFolder();
		if (m_Job != nullptr)
			ImGui::TextDisabled("Python zbiera wyniki…");
		if (!m_Error.empty())
			ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", m_Error.c_str());
		if (!m_Message.empty())
			ImGui::TextWrapped("%s", m_Message.c_str());
		if (m_Loaded)
		{
			drawSummary();
			drawPlot();
			drawFits();
			drawTable();
		}
		ImGui::End();
		SetVisible(open);
	}

	Path SeriesPanel::resultsDirectory() const
	{
		const Path series = Path::FromUtf8(m_SeriesFolder);
		const std::string leaf = series.filename().Utf8();
		const Path project = m_ProjectDirectory ? m_ProjectDirectory() : Path{};
		if (!project.Empty())
			return project / "analysis" / "series" / leaf;
		return series.parent_path() / (leaf + "_wyniki");
	}

	void SeriesPanel::drawFolder()
	{
		ImGui::SetNextItemWidth(-1.0f);
		if (ImGui::InputTextWithHint("##seriesFolder", "Folder serii (z series.json)", &m_SeriesFolder,
				ImGuiInputTextFlags_EnterReturnsTrue))
			loadResults();
		ImGui::SetItemTooltip("%s", m_SeriesFolder.empty() ? "Folder zapisany przez generator z kategorii Serie."
			: m_SeriesFolder.c_str());
		if (ImGui::Button("Wybierz…##seriesFolder"))
			if (const auto picked = Platform::PickFolder(Path::FromUtf8(m_SeriesFolder)); picked && picked->has_value())
			{
				m_SeriesFolder = (*picked)->Utf8();
				loadResults();
			}
		ImGui::SameLine();
		std::error_code ec;
		const bool isSeries = !m_SeriesFolder.empty() &&
			std::filesystem::is_regular_file((Path::FromUtf8(m_SeriesFolder) / "series.json").Native(), ec);
		const char *blocker = m_Job != nullptr ? "Poprzednie zbieranie jeszcze działa." :
			m_SeriesFolder.empty() ? "Wybierz folder serii." :
			!isSeries ? "W folderze nie ma series.json (to nie jest seria z generatorów Serie)." : nullptr;
		ImGui::BeginDisabled(blocker != nullptr);
		if (ImGui::Button("Zbierz"))
			collect();
		ImGui::EndDisabled();
		ImGui::SetItemTooltip("%s", blocker != nullptr ? blocker :
			"Czyta OUTCAR / vasprun.xml każdego punktu (puntukas) i zapisuje series_results.json + .tsv\n"
			"do analysis/series/<seria>/ projektu. Folder serii zostaje bez zmian.");
		ImGui::SameLine();
		ImGui::BeginDisabled(m_SeriesFolder.empty());
		if (ImGui::Button("Wczytaj"))
			loadResults();
		ImGui::EndDisabled();
		ImGui::SetItemTooltip("Wczytaj ostatnio zebrane wyniki bez ponownego czytania obliczeń.");
	}

	void SeriesPanel::collect()
	{
		Ref<JobSystem> jobSystem = m_JobSystem.lock();
		if (jobSystem == nullptr)
			return;
		const PythonExampleScript script = ResolveLibraryScript("series_collect.py");
		m_Error.clear();
		m_Message.clear();
		m_Job = CreateRef<LibraryScriptJob>("Zbierz serię", script.scriptPath,
			std::vector<std::string>{"--target", m_SeriesFolder, "--out", resultsDirectory().Utf8()},
			script.workingDirectory);
		m_JobId = jobSystem->Submit(m_Job, JobPriority::Normal);
	}

	void SeriesPanel::pollJob()
	{
		if (m_Job == nullptr)
			return;
		Ref<JobSystem> jobSystem = m_JobSystem.lock();
		const std::optional<JobSnapshot> snapshot = jobSystem ? jobSystem->GetJob(m_JobId) : std::nullopt;
		if (snapshot.has_value() && (snapshot->status == JobStatus::Queued || snapshot->status == JobStatus::Running))
			return;
		const Ref<LibraryScriptJob> job = std::move(m_Job);
		m_Job.reset();
		m_JobId = 0;
		const auto &result = job->GetResult();
		if (!result.has_value())
		{
			m_Error = snapshot.has_value() && !snapshot->errorMessage.empty() ? snapshot->errorMessage : "Zbieranie nie ruszyło.";
			return;
		}
		if (result->exitCode != 0)
		{
			m_Error = "series_collect.py: " + result->standardError;
			return;
		}
		loadResults();
		m_Message = result->standardOutput + result->standardError;
	}

	void SeriesPanel::loadResults()
	{
		m_Error.clear();
		const Path file = resultsDirectory() / ResultsFile;
		std::error_code ec;
		if (!std::filesystem::is_regular_file(file.Native(), ec))
		{
			m_Loaded = false;
			m_Message = "Brak zebranych wyników - kliknij Zbierz.";
			return;
		}
		std::string error;
		m_Loaded = SeriesResultsIO::Load(file, m_Results, error);
		if (!m_Loaded)
			m_Error = error;
	}

	void SeriesPanel::drawSummary()
	{
		std::map<std::string, int> counts;
		for (const SeriesPoint &point : m_Results.points)
			++counts[point.status];
		ImGui::Separator();
		ImGui::Text("Seria: %s (%s)", m_Results.kind.c_str(), m_Results.parameter.c_str());
		for (const auto &[status, count] : counts)
		{
			ImGui::SameLine(0.0f, 16.0f);
			ImGui::TextColored(StatusColor(status), "%s: %d", status.c_str(), count);
		}
		for (const std::string &note : m_Results.notes)
			ImGui::TextDisabled("%s", note.c_str());
		if (m_Results.kind == "kpoints")
			drawKpointsControls();
		if (m_Results.kind == "aexx")
			drawAexxControls();
	}

	void SeriesPanel::drawKpointsControls()
	{
		ImGui::SetNextItemWidth(120.0f);
		ImGui::DragFloat("Tolerancja [meV/atom]", &m_ToleranceMeV, 0.05f, 0.01f, 100.0f, "%.2f");
		ImGui::SetItemTooltip("Siatka zbieżna: ta i wszystkie gęstsze mają |ΔE/atom| w tolerancji.");
		ImGui::SameLine(0.0f, 20.0f);
		if (const auto from = SeriesAnalysis::ConvergedFrom(m_Results, m_ToleranceMeV))
			ImGui::Text("Zbieżne od %.0f punktów k", *from);
		else
			ImGui::TextDisabled("Brak zbieżności w tolerancji");
		ImGui::SameLine(0.0f, 20.0f);
		ImGui::Checkbox("Skala log |ΔE|", &m_LogY);
		ImGui::SetItemTooltip("Oś y logarytmiczna z |ΔE/atom|; punkt odniesienia (ΔE = 0) jest wtedy pominięty.");
	}

	void SeriesPanel::drawAexxControls()
	{
		ImGui::Checkbox("Przerwa docelowa", &m_ShowTarget);
		ImGui::SameLine();
		ImGui::SetNextItemWidth(120.0f);
		ImGui::DragFloat("[eV]##targetGap", &m_TargetGap, 0.01f, 0.0f, 20.0f, "%.3f");
		ImGui::SetItemTooltip("Np. przerwa eksperymentalna; AEXX odczytane z interpolacji liniowej punktów.");
		if (m_ShowTarget)
		{
			ImGui::SameLine(0.0f, 20.0f);
			if (const auto aexx = SeriesAnalysis::XForTarget(m_Results, m_TargetGap))
				ImGui::Text("AEXX ≈ %.3f", *aexx);
			else
				ImGui::TextDisabled("Przerwa docelowa poza zakresem punktów");
		}
	}

	void SeriesPanel::drawPlot()
	{
		const std::vector<const SeriesPoint *> points = SeriesAnalysis::Plotted(m_Results);
		if (points.empty())
		{
			ImGui::TextDisabled("Brak skończonych punktów do wykresu.");
			return;
		}
		const bool logY = m_Results.kind == "kpoints" && m_LogY;
		std::vector<double> xs, ys;
		std::vector<const char *> labels;
		for (const SeriesPoint *point : points)
		{
			if (logY && std::abs(*point->y) <= 0.0)
				continue;
			xs.push_back(*point->x);
			ys.push_back(logY ? std::abs(*point->y) : *point->y);
			labels.push_back(point->name.c_str());
		}
		if (!ImPlot::BeginPlot("##seriesPlot", ImVec2(-1.0f, m_PlotHeight)))
			return;
		ImPlot::SetupAxes(m_Results.xLabel.c_str(), logY ? "|ΔE/atom| [meV]" : m_Results.yLabel.c_str(),
			ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
		if (logY)
			ImPlot::SetupAxisScale(ImAxis_Y1, ImPlotScale_Log10);
		if (m_Results.categorical)
			ImPlot::SetupAxisTicks(ImAxis_X1, xs.data(), static_cast<int>(xs.size()), labels.data());
		for (const SeriesCurve &curve : m_Results.curves)
			if (curve.x.size() == curve.y.size() && !curve.x.empty())
				ImPlot::PlotLine(curve.name.c_str(), curve.x.data(), curve.y.data(), static_cast<int>(curve.x.size()));
		ImPlotSpec data;
		data.Marker = ImPlotMarker_Circle;
		data.MarkerSize = 5.0f;
		if (m_Results.categorical)
			ImPlot::PlotScatter("punkty", xs.data(), ys.data(), static_cast<int>(xs.size()), data);
		else
			ImPlot::PlotLine("punkty", xs.data(), ys.data(), static_cast<int>(xs.size()), data);
		for (const SeriesPoint *point : points)
			if (point->lowest)
			{
				ImPlotSpec lowest;
				lowest.Marker = ImPlotMarker_Diamond;
				lowest.MarkerSize = 8.0f;
				lowest.MarkerFillColor = ImVec4(1.0f, 0.35f, 0.3f, 1.0f);
				lowest.Flags = ImPlotItemFlags_NoLegend;
				ImPlot::PlotScatter("##lowest", &*point->x, &*point->y, 1, lowest);
			}
		if (m_Results.kind == "kpoints")
		{
			HorizontalLine("tolerancja", m_ToleranceMeV, ImVec4(0.9f, 0.7f, 0.3f, 1.0f));
			if (!logY)
				HorizontalLine("##-tolerancja", -m_ToleranceMeV, ImVec4(0.9f, 0.7f, 0.3f, 1.0f));
		}
		if (m_Results.kind == "aexx" && m_ShowTarget)
			HorizontalLine("przerwa docelowa", m_TargetGap, ImVec4(0.9f, 0.7f, 0.3f, 1.0f));
		ImPlot::EndPlot();
		PlotHeightHandle("##seriesPlotHeight", m_PlotHeight);
	}

	void SeriesPanel::drawFits()
	{
		for (const SeriesFit &fit : m_Results.fits)
		{
			std::string line = fit.curve + ":";
			for (const auto &[key, value] : fit.values)
				line += std::format("  {} = {:.5g}", key, value);
			ImGui::TextUnformatted(line.c_str());
		}
		if (m_Results.kind == "eos" && !m_Results.fits.empty())
			ImGui::TextDisabled("x0 = (V0 / V(x=1))^(1/3): mnożnik stałej sieci obliczenia źródłowego.");
	}

	void SeriesPanel::drawTable()
	{
		constexpr int columns = 9;
		if (!ImGui::BeginTable("##seriesPoints", columns, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
				ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable, ImVec2(0.0f, ImGui::GetContentRegionAvail().y)))
			return;
		ImGui::TableSetupScrollFreeze(0, 1);
		for (const char *header : {"Punkt", "Stan", "Wartość", "E [eV]", "Atomy", "Wykres y", "Przerwa [eV]",
				 "Max F [eV/Å]", "P [GPa]"})
			ImGui::TableSetupColumn(header);
		ImGui::TableHeadersRow();
		for (const SeriesPoint &point : m_Results.points)
		{
			ImGui::TableNextRow();
			if (point.lowest)
				ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(ImGuiCol_Header));
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(point.name.c_str());
			ImGui::SetItemTooltip("%s", point.name.c_str());
			ImGui::TableNextColumn();
			ImGui::TextColored(StatusColor(point.status), "%s", point.status.c_str());
			if (!point.error.empty())
				ImGui::SetItemTooltip("%s", point.error.c_str());
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(point.value.c_str());
			OptionalCell(point.energy, "%.6f");
			OptionalCell(point.natoms, "%.0f");
			OptionalCell(point.y, "%.4g");
			OptionalCell(point.gap, "%.4f");
			OptionalCell(point.maxForce, "%.4f");
			OptionalCell(point.pressure, "%.3f");
		}
		ImGui::EndTable();
	}
} // namespace DefectStudio
