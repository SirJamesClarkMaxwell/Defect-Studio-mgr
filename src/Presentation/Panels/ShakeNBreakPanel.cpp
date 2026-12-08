#include "Core/dspch.hpp"

#include "Presentation/Panels/ShakeNBreakPanel.hpp"

#include <algorithm>
#include <filesystem>
#include <format>
#include <set>

#include <imgui.h>
#include <implot.h>
#include <misc/cpp/imgui_stdlib.h>

#include "Core/EventSystem/BusEventSystem/EventBus.hpp"
#include "Core/JobSystem/JobContext.hpp"
#include "Core/JobSystem/JobSystem.hpp"
#include "Core/Platform/FileDialog.hpp"
#include "Events/RendererEvents.hpp"
#include "IO/ShakeNBreakScan.hpp"
#include "IO/TextFileIO.hpp"

namespace DefectStudio
{
	class ShakeNBreakScanJob final : public IJob
	{
	public:
		explicit ShakeNBreakScanJob(Path root) : m_Root(std::move(root)) {}

		[[nodiscard]] std::string GetName() const override { return "ShakeNBreak: " + m_Root.String(); }
		[[nodiscard]] std::string GetType() const override { return "shakenbreak.scan"; }
		void Execute(JobContext &context) override
		{
			context.SetStage("Czytanie OUTCAR");
			m_Result = ShakeNBreakScan::Scan(m_Root, [&] { return context.IsCancellationRequested(); });
			context.ThrowIfCancellationRequested();
		}
		[[nodiscard]] std::optional<std::vector<ShakeNBreak::ChargeState>> &Result() noexcept { return m_Result; }

	private:
		Path m_Root;
		std::optional<std::vector<ShakeNBreak::ChargeState>> m_Result;
	};

	namespace
	{
		const ImVec4 WarningColor(1.0f, 0.5f, 0.4f, 1.0f);
		const ImVec4 GoodColor(0.45f, 0.9f, 0.5f, 1.0f);

		[[nodiscard]] std::filesystem::path StructureOf(const std::string &folder)
		{
			const std::filesystem::path directory = Path::FromUtf8(folder).Native();
			std::error_code ec;
			if (std::filesystem::file_size(directory / "CONTCAR", ec) > 0 && !ec)
				return directory / "CONTCAR";
			return directory / "POSCAR";
		}

		[[nodiscard]] std::string ChargeText(int charge) { return charge > 0 ? std::format("+{}", charge) : std::to_string(charge); }
	} // namespace

	ShakeNBreakPanel::ShakeNBreakPanel(WeakRef<JobSystem> jobSystem, Ref<EventBus> eventBus,
		std::function<Path()> projectDirectory, std::string title, bool visibleByDefault)
		: IPanel(std::move(title), visibleByDefault), m_JobSystem(std::move(jobSystem)), m_EventBus(std::move(eventBus)),
		  m_ProjectDirectory(std::move(projectDirectory))
	{
	}

	Ref<IPanel> ShakeNBreakPanel::Clone() const
	{
		return CreateRef<ShakeNBreakPanel>(*this);
	}

	void ShakeNBreakPanel::pollJob()
	{
		if (m_Job == nullptr)
			return;
		Ref<JobSystem> jobSystem = m_JobSystem.lock();
		const std::optional<JobSnapshot> snapshot = jobSystem ? jobSystem->GetJob(m_JobId) : std::nullopt;
		if (snapshot.has_value() && (snapshot->status == JobStatus::Queued || snapshot->status == JobStatus::Running))
			return;
		if (m_Job->Result().has_value())
		{
			m_States = std::move(*m_Job->Result());
			m_Message = m_States.empty() ? "Brak folderów ShakeNBreak (Unperturbed / Bond_Distortion_*%) w " + m_Folder
										 : std::format("Wczytano {} stanów ładunkowych.", m_States.size());
		}
		else
			m_Error = snapshot.has_value() && !snapshot->errorMessage.empty() ? snapshot->errorMessage : "Skan nie powiódł się.";
		m_Job.reset();
		m_JobId = 0;
	}

	void ShakeNBreakPanel::Render()
	{
		ZoneScopedN("Panel.ShakeNBreakPanel.Render");
		if (!IsVisible())
			return;
		pollJob();
		bool open = true;
		if (!ImGui::Begin(GetTitle().c_str(), &open))
		{
			ImGui::End();
			SetVisible(open);
			return;
		}

		ImGui::SetNextItemWidth(-200.0f);
		ImGui::InputTextWithHint("##snbFolder", "Folder ShakeNBreak (<defekt>_<q>/ albo jeden stan)", &m_Folder);
		ImGui::SameLine();
		if (ImGui::Button("Wybierz…"))
			if (const auto picked = Platform::PickFolder(Path::FromUtf8(m_Folder)); picked && picked->has_value())
				m_Folder = (*picked)->Utf8();
		ImGui::SameLine();
		const char *blocker = m_Job != nullptr ? "Skan jeszcze działa." : m_Folder.empty() ? "Wybierz folder." : nullptr;
		ImGui::BeginDisabled(blocker != nullptr);
		if (ImGui::Button(m_States.empty() ? "Skanuj" : "Skanuj ponownie"))
			if (Ref<JobSystem> jobSystem = m_JobSystem.lock())
			{
				m_Error.clear();
				m_Message.clear();
				m_Job = CreateRef<ShakeNBreakScanJob>(Path::FromUtf8(m_Folder));
				m_JobId = jobSystem->Submit(m_Job, JobPriority::Normal);
			}
		ImGui::EndDisabled();
		if (blocker != nullptr)
			ImGui::SetItemTooltip("%s", blocker);

		ImGui::SetNextItemWidth(160.0f);
		ImGui::DragFloat("Próg obniżenia", &m_ThresholdMeV, 0.05f, 0.0f, 500.0f, "%.2f meV");
		ImGui::SameLine();
		ImGui::BeginDisabled(m_States.empty());
		if (ImGui::Button("Eksport TSV…"))
			exportTsv();
		ImGui::EndDisabled();
		if (m_Job != nullptr)
			ImGui::TextDisabled("Czytam OUTCAR…");
		if (!m_Error.empty())
			ImGui::TextColored(WarningColor, "%s", m_Error.c_str());
		if (!m_Message.empty())
			ImGui::TextWrapped("%s", m_Message.c_str());

		std::vector<std::string> defects;
		for (const ShakeNBreak::ChargeState &state : m_States)
			if (std::find(defects.begin(), defects.end(), state.defect) == defects.end())
				defects.push_back(state.defect);
		for (const std::string &defect : defects)
		{
			if (!ImGui::CollapsingHeader(defect.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
				continue;
			ImGui::PushID(defect.c_str());
			drawDefectPlot(defect);
			for (std::size_t i = 0; i < m_States.size(); ++i)
				if (m_States[i].defect == defect)
					drawChargeState(i);
			ImGui::PopID();
		}
		ImGui::End();
		SetVisible(open);
	}

	void ShakeNBreakPanel::drawDefectPlot(const std::string &defect)
	{
		if (!ImPlot::BeginPlot("##snbPlot", ImVec2(-1.0f, 230.0f)))
			return;
		ImPlot::SetupAxes("Zniekształcenie wiązań [%]", "ΔE [meV]", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
		for (const ShakeNBreak::ChargeState &state : m_States)
		{
			if (state.defect != defect)
				continue;
			const ShakeNBreak::Analysis analysis = ShakeNBreak::Analyze(state, m_ThresholdMeV);
			std::vector<double> xs;
			std::vector<double> ys;
			std::vector<std::pair<std::string, double>> markers; // Rattled / Dimer: no distortion %, drawn at x = 0
			for (std::size_t i = 0; i < state.runs.size(); ++i)
			{
				if (!analysis.deltaMeV[i])
					continue;
				const ShakeNBreak::Run &run = state.runs[i];
				if (run.name.kind == ShakeNBreak::RunKind::Rattled || run.name.kind == ShakeNBreak::RunKind::Dimer)
					markers.emplace_back(ShakeNBreak::RunLabel(run.name), *analysis.deltaMeV[i]);
				else if (run.name.suffix.empty())
				{
					xs.push_back(run.name.distortionPercent);
					ys.push_back(*analysis.deltaMeV[i]);
				}
			}
			// Unperturbed sits at x = 0 among the distortions; keep the line monotone in x.
			std::vector<std::size_t> order(xs.size());
			for (std::size_t i = 0; i < order.size(); ++i)
				order[i] = i;
			std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return xs[a] < xs[b]; });
			std::vector<double> sortedX;
			std::vector<double> sortedY;
			for (const std::size_t i : order)
			{
				sortedX.push_back(xs[i]);
				sortedY.push_back(ys[i]);
			}
			const std::string label = "q = " + ChargeText(state.charge);
			ImPlotSpec line;
			line.Marker = ImPlotMarker_Circle;
			ImPlot::PlotLine(label.c_str(), sortedX.data(), sortedY.data(), static_cast<int>(sortedX.size()), line);
			for (const auto &[name, value] : markers)
			{
				ImPlotSpec mark;
				mark.Marker = ImPlotMarker_Cross;
				mark.MarkerSize = 6.0f;
				mark.Flags = ImPlotItemFlags_NoLegend;
				const double x = 0.0;
				ImPlot::PlotScatter((label + " " + name).c_str(), &x, &value, 1, mark);
				ImPlot::PlotText(name.c_str(), 0.0, value, ImVec2(28.0f, 0.0f));
			}
		}
		ImPlot::EndPlot();
	}

	void ShakeNBreakPanel::drawChargeState(std::size_t index)
	{
		const ShakeNBreak::ChargeState &state = m_States[index];
		const ShakeNBreak::Analysis analysis = ShakeNBreak::Analyze(state, m_ThresholdMeV);
		ImGui::PushID(static_cast<int>(index));
		ImGui::SeparatorText(std::format("q = {}", ChargeText(state.charge)).c_str());
		ImGui::SetItemTooltip("%s", state.folder.c_str());
		if (analysis.lowest >= 0 && analysis.lowersEnergy)
			ImGui::TextColored(GoodColor, "Niższa struktura: %s, ΔE = %.1f meV",
				ShakeNBreak::RunLabel(state.runs[static_cast<std::size_t>(analysis.lowest)].name).c_str(),
				*analysis.deltaMeV[static_cast<std::size_t>(analysis.lowest)]);
		else
			ImGui::TextDisabled("Żadne zniekształcenie nie obniża energii o więcej niż %.2f meV.", m_ThresholdMeV);
		if (analysis.mixedIspin)
			ImGui::TextColored(WarningColor, "Różne ISPIN w obrębie tego ładunku - energie nieporównywalne.");

		if (ImGui::BeginTable("##runs", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
		{
			ImGui::TableSetupColumn("Struktura");
			ImGui::TableSetupColumn("E [eV]");
			ImGui::TableSetupColumn("ΔE [meV]");
			ImGui::TableSetupColumn("Stan");
			ImGui::TableHeadersRow();
			for (std::size_t i = 0; i < state.runs.size(); ++i)
			{
				const ShakeNBreak::Run &run = state.runs[i];
				ImGui::TableNextRow();
				if (static_cast<int>(i) == analysis.lowest)
					ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(ImGuiCol_Header));
				ImGui::BeginDisabled(!run.converged);
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(ShakeNBreak::RunLabel(run.name).c_str());
				ImGui::SetItemTooltip("%s", run.folder.c_str());
				ImGui::TableNextColumn();
				run.energy ? ImGui::Text("%.6f", *run.energy) : ImGui::TextUnformatted("—");
				ImGui::TableNextColumn();
				analysis.deltaMeV[i] ? ImGui::Text("%.1f", *analysis.deltaMeV[i]) : ImGui::TextUnformatted("—");
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(run.converged ? "OK" : run.status.c_str());
				ImGui::EndDisabled();
			}
			ImGui::EndTable();
		}

		const char *blocker = analysis.lowest < 0 ? "Brak zbieżnego obliczenia." : nullptr;
		ImGui::BeginDisabled(blocker != nullptr);
		if (ImGui::Button("Pokaż w 3D"))
			showIn3d(state, analysis);
		if (blocker == nullptr)
			ImGui::SetItemTooltip("Otwiera Unperturbed i najniższą strukturę w dwóch oknach; różnice: panel Atoms Displacement.");
		ImGui::SameLine();
		if (ImGui::Button("Kopiuj najniższą do nowego folderu…"))
			copyLowest(state, analysis);
		ImGui::EndDisabled();
		if (blocker != nullptr)
			ImGui::SetItemTooltip("%s", blocker);
		ImGui::PopID();
	}

	void ShakeNBreakPanel::showIn3d(const ShakeNBreak::ChargeState &state, const ShakeNBreak::Analysis &analysis)
	{
		if (m_EventBus == nullptr)
			return;
		std::set<std::size_t> runs = {static_cast<std::size_t>(analysis.lowest)};
		for (std::size_t i = 0; i < state.runs.size(); ++i)
			if (state.runs[i].name.kind == ShakeNBreak::RunKind::Unperturbed)
				runs.insert(i);
		for (const std::size_t i : runs)
		{
			RendererEvents::Windows::OpenStructureRequested request;
			request.filePath = Path::FromResolved(StructureOf(state.runs[i].folder));
			request.displayName = std::format("{}_{} {}", state.defect, ChargeText(state.charge), ShakeNBreak::RunLabel(state.runs[i].name));
			m_EventBus->Queue(request);
		}
	}

	void ShakeNBreakPanel::copyLowest(const ShakeNBreak::ChargeState &state, const ShakeNBreak::Analysis &analysis)
	{
		const ShakeNBreak::Run &run = state.runs[static_cast<std::size_t>(analysis.lowest)];
		const Path project = m_ProjectDirectory ? m_ProjectDirectory() : Path{};
		const auto picked = Platform::PickFolder(project.Empty() ? Path{} : project / "snb");
		if (!picked || !picked->has_value())
			return;
		const std::filesystem::path target = (*picked)->Native() / std::format("{}_{}_{}", state.defect,
			ChargeText(state.charge), run.name.kind == ShakeNBreak::RunKind::Distortion
				? std::format("{:+.1f}pct", run.name.distortionPercent) : ShakeNBreak::RunLabel(run.name));
		std::error_code ec;
		if (std::filesystem::exists(target, ec))
		{
			m_Error = "Folder już istnieje: " + Path::FromResolved(target).String();
			return;
		}
		std::filesystem::create_directories(target, ec);
		const std::filesystem::path source = Path::FromUtf8(run.folder).Native();
		std::filesystem::copy_file(StructureOf(run.folder), target / "POSCAR", ec);
		for (const char *name : {"INCAR", "KPOINTS", "POTCAR"})
			if (!ec && std::filesystem::exists(source / name))
				std::filesystem::copy_file(source / name, target / name, ec);
		if (ec)
			m_Error = "Kopiowanie nieudane: " + ec.message();
		else
			m_Message = "Zapisano " + Path::FromResolved(target).String() + " (POSCAR z CONTCAR, INCAR/KPOINTS/POTCAR). Dalej: skrypt 'Zadanie - relaksacja'.";
	}

	void ShakeNBreakPanel::exportTsv()
	{
		const auto picked = Platform::PickSaveFile(Path::FromUtf8(m_Folder), "shakenbreak.tsv", "TSV", "tsv");
		if (!picked || !picked->has_value())
			return;
		std::string text = "defect\tcharge\tstructure\tdistortion_percent\tenergy_eV\tdE_meV\tconverged\n";
		for (const ShakeNBreak::ChargeState &state : m_States)
		{
			const ShakeNBreak::Analysis analysis = ShakeNBreak::Analyze(state, m_ThresholdMeV);
			for (std::size_t i = 0; i < state.runs.size(); ++i)
			{
				const ShakeNBreak::Run &run = state.runs[i];
				text += std::format("{}\t{}\t{}\t{}\t{}\t{}\t{}\n", state.defect, state.charge, ShakeNBreak::RunLabel(run.name),
					run.name.kind == ShakeNBreak::RunKind::Distortion ? std::format("{:.1f}", run.name.distortionPercent) : std::string{},
					run.energy ? std::format("{:.6f}", *run.energy) : std::string{},
					analysis.deltaMeV[i] ? std::format("{:.3f}", *analysis.deltaMeV[i]) : std::string{}, run.converged ? 1 : 0);
			}
		}
		std::string error;
		m_Message = TextFileIO::Save(**picked, text, error) ? "Zapisano " + (*picked)->String() : "Zapis nieudany: " + error;
	}
} // namespace DefectStudio
