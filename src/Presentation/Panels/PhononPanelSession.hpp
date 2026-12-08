#pragma once

#include <array>
#include <cstdint>
#include <unordered_map>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <deque>
#include <variant>
#include <tuple>

#include <glm/glm.hpp>

#include "Domain/Vibrations/PhononModes.hpp"
#include "Domain/Vibrations/VibrationField.hpp"
#include "Domain/Vibrations/CcdAnalysis.hpp"
#include "IO/PhononPanelSettingsIO.hpp"
#include "IO/PhononDispersionIO.hpp"
#include "IO/ProjectRootsIO.hpp"
#include "IO/AnalysisDatasetIO.hpp"
#include "IO/PhononServerResultsIO.hpp"
#include "IO/PhononDefectFolderScan.hpp"
#include "IO/DataTableIO.hpp"
#include "Core/JobSystem/JobSystemTypes.hpp"
#include "Core/Utils/Memory.hpp"
#include "ScientificRuntime/Python/PhononAnalysisBridge.hpp"
#include "ScientificRuntime/Python/CcdAnalysisJob.hpp"
#include "ScientificRuntime/Python/ServerJobBridge.hpp"

namespace DefectStudio
{
	struct RendererWindowState;
	class EventBus;
	class JobSystem;
	class PhononModesPanel;
	class PhononAnalysisJob;
	class CcdInputsJob;
	class CcdAnalysisJob;
	class PhononDispersionJob;
	class PhononModeJob;
	class PhononModeVectorJob;
	class AnalysisDatasetScanJob;
	class ExperimentalSpectrumJob;
	namespace Tests { struct PhononBatchTestAccess; }
	namespace Tests { struct PhononDispersionTestAccess; }
	namespace Tests { struct PhononServerTestAccess; }
	namespace Tests { struct PhononModeVectorTestAccess; }

	enum class PhononBatchStep { Phonons, CcdAnalysis };
	enum class PhononCaseStatus { Idle, Queued, Running, Done, Failed, Cancelled };
	struct PhononCaseRun
	{
		PhononCaseStatus status = PhononCaseStatus::Idle;
		std::string message;
		Path output;
	};

	struct PhononFolderSelection
	{
		PhononFolderProposal proposal;
		bool selected = true;
		std::string existingCase;
		std::vector<bool> serverChecked, datasetChecked;
	};

	struct PhononNewServerResult
	{
		ServerHrResult result;
		bool updated = false;
	};

	struct PhononServerJobControls
	{
		int nMin = 10, nMax = 50;
		Path templates, output, result;
		std::string message;
	};

	struct PhononExperimentalData
	{
		ParsedDataTable table;
		std::string preview, error;
		std::optional<ExperimentalSpectrum> spectrum;
		bool loading = false;
	};

	// task/104d: everything the Phonons panel does that is not ImGui - the loaded result, the
	// persisted settings, the mode list, and what goes into the bound renderer window (mode arrows
	// and animated atom positions). The panel only draws widgets and forwards intents here.
	//
	// Animation writes RendererWindowState::structure.atoms[i].cartesianPosition directly (the
	// same path an ImGuizmo drag uses; the backend's position hash redraws atoms and bonds). The
	// rest positions are captured at StartAnimation and written back by StopAnimation - which the
	// panel must call on: stop button, mode change, result change, panel hidden, window closed,
	// project change and before any project/structure save. RestPositionsCaptured() lets the panel
	// assert that.
	class PhononPanelSession final
	{
	public:
		PhononPanelSession();
		explicit PhononPanelSession(WeakRef<JobSystem> jobs, Ref<EventBus> eventBus = {});
		~PhononPanelSession();
		void Update(std::vector<RendererWindowState> &windows, double deltaSeconds, bool anyViewVisible);
		void Changed();
		void FlushChanges();
		[[nodiscard]] const PhononExperimentalData &Experimental(const ExperimentalSpectrumSource &source);
		void PollExperimentalSpectra();
		bool AddExperimentalSpectrum(ExperimentalSpectrumSource source);
		[[nodiscard]] std::uint64_t PlotRevision() const noexcept { return m_PlotRevision; }
		void InvalidatePlots() noexcept { ++m_PlotRevision; }
		void SetPlZpl(std::string choice);
		void SubmitComputation();
		void SubmitServerJob();
		[[nodiscard]] std::string ServerJobBlocker() const;
		[[nodiscard]] Path DefaultServerJobDirectory() const;
		[[nodiscard]] ServerJobRequest ServerJobInputs() const;
		PhononServerJobControls &ServerJobControls() { return m_ServerJobControls[ActiveCaseId()]; }
		void SubmitCcdInputs();
		void SubmitCcdAnalysis();
		void SubmitDispersion();
		void SubmitBulkMode();
		void SubmitModeVector(bool animate = false);
		void CancelModeVector();
		[[nodiscard]] std::string ModeVectorBlocker() const;
		void PickDispersionRow(std::size_t row, int band);
		[[nodiscard]] std::optional<std::size_t> DispersionRow();
		void CancelBulkMode();
		[[nodiscard]] bool IsBulkModeRunning() const noexcept { return m_PendingModeJob != nullptr; }
		[[nodiscard]] std::string BulkModeBlocker() const;
		[[nodiscard]] static bool ValidBulkSupercell(const std::string &value);
		[[nodiscard]] const std::optional<PhononModeField> &BulkMode() const noexcept { return m_BulkMode; }
		[[nodiscard]] const std::optional<PhononDispersion> &Dispersion() const noexcept { return m_Dispersion; }
		void SetBulkMode(PhononModeField mode);
		bool LoadBulkMode(const Path &directory, bool adoptControls = true);
		void OpenBulkSupercellWindow();
		void StartBatch(std::vector<std::string> caseIds, std::vector<PhononBatchStep> steps);
		void CancelBatch();
		[[nodiscard]] const PhononCaseRun &CaseRun(const std::string &caseId) const;
		[[nodiscard]] bool IsBatchRunning() const;
		[[nodiscard]] std::pair<std::size_t, std::size_t> BatchProgress() const;
		[[nodiscard]] std::string ComputationBlocker() const;
		[[nodiscard]] std::string ComputationBlocker(const PhononCaseSettings &settings, const std::string &caseId) const;
		[[nodiscard]] Path CaseOutputDirectory(const std::string &kindDirName,
			const PhononCaseSettings &settings, const std::string &caseId) const;
		[[nodiscard]] bool IsBusy() const noexcept
		{
			return IsBatchRunning() || m_PendingJob || m_PendingCcdJob || m_PendingCcdAnalysisJob || m_PendingDispersionJob || m_PendingModeJob || m_ServerJob || m_ModeVectorJob;
		}
		void SetPersistedState(PhononPanelSettings settings, Path projectDirectory);
		void SetProjectRoots(std::vector<ProjectRootEntry> roots);
		void SetDirectory(const std::string &role, const Path &directory);
		[[nodiscard]] const std::vector<PhononCase> &Cases() const;
		[[nodiscard]] const std::string &ActiveCaseId() const;
		std::string AddCase(std::string name, bool activate = true);
		void AddDefectFolders(std::vector<Path> roots);
		void RescanDefectFolders();
		void RemoveDefectRoot(const Path &root);
		std::vector<std::string> CreateCasesFromFolders(const std::vector<PhononFolderSelection> &selections);
		void ImportNewServerResults(const std::string &caseId);
		[[nodiscard]] const std::vector<PhononNewServerResult> &NewServerResults(const std::string &caseId) const;
		void SetCaseHidden(const std::string &id, bool hidden);
		[[nodiscard]] bool DatasetVisible(const Path &directory) const;
		[[nodiscard]] bool ActiveCaseVisible() const;
		void CompareAllVisibleCases();
		void ClearCompared();
		std::string DuplicateCase(const std::string &id);
		void RemoveCase(const std::string &id);
		void RenameCase(const std::string &id, std::string name);
		bool ActivateCase(const std::string &id);
		void AttachDataset(const std::string &caseId, const Path &directory);
		void DetachDataset(const std::string &caseId, const Path &directory);
		[[nodiscard]] std::vector<Path> ProposedDatasets(const std::string &caseId) const;
		std::vector<std::string> CreateCasesFromDatasets();
		[[nodiscard]] Path CaseOutputDirectory(const std::string &kindDirName) const;
		[[nodiscard]] std::string CaseWindowTitle() const;
		[[nodiscard]] bool CaseChecked(const std::string &id) const;
		void SetCaseChecked(const std::string &id, bool checked);
		[[nodiscard]] std::optional<std::reference_wrapper<const PhononAnalysisResult>> CachedCaseResult(const std::string &id) const;
		[[nodiscard]] bool HasUnattachedCaseDatasets() const;
		[[nodiscard]] std::string DatasetCaseId(const Path &directory) const;
		void StopAnimation();
		[[nodiscard]] const std::string &WindowId() const noexcept { return m_WindowId; }
		void SetSaveHandler(std::function<void(const PhononPanelSettings &)> handler) { m_SaveHandler = std::move(handler); }
		void SetShowViewsHandler(std::function<void(bool)> handler) { m_ShowViewsHandler = std::move(handler); }
		void ShowViews(bool visible) { if (m_ShowViewsHandler) m_ShowViewsHandler(visible); }
		void SetDatasets(std::vector<AnalysisDatasetRef> datasets);
		void AddDataset(AnalysisDatasetRef dataset);
		[[nodiscard]] const std::vector<AnalysisDatasetRef> &Datasets() const noexcept { return m_Datasets; }
		void SetCompared(const Path &directory, bool compared);
		[[nodiscard]] bool IsCompared(const Path &directory) const;
		// Selection only; the panel commits it after loading the requested result successfully.
		// Also makes it the current dataset: the one highlighted row, whatever its kind.
		bool SelectDataset(const Path &directory);
		[[nodiscard]] const Path &CurrentDataset() const noexcept { return m_CurrentDataset; }
		void SetCurrentDataset(Path directory) { m_CurrentDataset = std::move(directory); }
		[[nodiscard]] std::optional<std::reference_wrapper<const PhononAnalysisResult>> Spectra(
			const Path &directory, std::string &outError);
		[[nodiscard]] std::optional<std::reference_wrapper<const PhononAnalysisResult>> PlotModes(
			const Path &directory, std::string &outError);
		[[nodiscard]] std::optional<std::reference_wrapper<const CcdAnalysisResult>> Ccd(
			const Path &directory, std::string &outError);
		void SetCcdResult(CcdAnalysisResult result);
		void ClearCcdResult();
		[[nodiscard]] std::optional<std::reference_wrapper<const CcdAnalysisResult>> CcdResult() const noexcept;
		[[nodiscard]] static std::pair<double, double> UsefulRange(const CcdAnalysisResult &result);
		// Classical crossings around the branch minimum; absent if the sampled well does not bracket the level.
		[[nodiscard]] static std::optional<std::pair<double, double>> CcdLevelRange(
			const CcdAnalysisResult &result, bool excited, std::size_t n);
		void StartDatasetScan(WeakRef<JobSystem> jobs, std::vector<Path> roots);
		void CancelDatasetScan();
		bool PollDatasetScan(); // commits completed job on main thread, true if the list changed
		[[nodiscard]] bool IsScanningDatasets() const noexcept { return m_ScanJob != nullptr; }
		[[nodiscard]] const std::string &DatasetScanMessage() const noexcept { return m_ScanMessage; }
		[[nodiscard]] static std::string PlCurveChoice(const PhononAnalysisResult &result, std::string_view preferred);
		[[nodiscard]] static const std::vector<double> &PlCurve(const PhononAnalysisResult &result, std::string_view choice);
		// True also on path resolution failure: never enable a destructive output in that case.
		[[nodiscard]] static bool OutputContainsInput(const Path &output, const Path &input);
		// Same lexical containment rule as StoredPath: project first, then a labelled tree root.
		[[nodiscard]] static std::string DirectoryLabel(const Path &path, const Path &projectDirectory,
			const std::vector<ProjectRootEntry> &roots);
		// Pasted spaces/quotes are stripped; relative input is resolved against the project.
		[[nodiscard]] static Path ResolveDirectoryText(std::string_view text, const Path &projectDirectory);
		// Relative paths use the project directory; empty paths never match. Windows ignores case.
		[[nodiscard]] static bool SameFilePath(const Path &left, const Path &right, const Path &projectDirectory);
		// Sorted grid inside [minimum, maximum], with one sample on either side, clamped to the grid.
		[[nodiscard]] static std::pair<std::size_t, std::size_t> GridIndexRange(std::span<const double> grid,
			double minimum, double maximum);
		// Default x range of one result: modes (or where S(hw) > 1e-3 max) for S, PL rise .. ZPL + 0.15 eV for PL.
		[[nodiscard]] static std::pair<double, double> UsefulRange(const PhononAnalysisResult &result, bool pl, std::string_view plZpl);
		[[nodiscard]] std::pair<double, double> ModeEnergyRangeMeV() const;
		[[nodiscard]] std::pair<double, double> PlEnergyRangeEv() const;

		[[nodiscard]] PhononPanelSettings &Settings() noexcept { return m_Settings; }
		[[nodiscard]] const PhononPanelSettings &Settings() const noexcept { return m_Settings; }

		// Replaces the loaded result; keeps Settings().selectedMode if it is still a valid,
		// non-translation mode, otherwise selects the non-translation mode with the largest S_k
		// (-1 when there is none).
		void SetResult(PhononAnalysisResult result);
		void ClearResult();
		[[nodiscard]] const PhononAnalysisResult *Result() const noexcept;

		// Mode indices for the table: translations left out, Settings().irrepFilter applied
		// (empty = all) and minHuangRhys applied, in ascending frequency order. Selection is retained.
		[[nodiscard]] std::vector<std::size_t> VisibleModes() const;
		// Distinct irreps of the non-translation modes, sorted, for the filter combo.
		[[nodiscard]] std::vector<std::string> Irreps() const;

		// Ignored for an invalid index or a translation.
		void SelectMode(int modeIndex);
		[[nodiscard]] std::optional<std::size_t> SelectedMode() const;

		void SetMixAngle(double radians);
		[[nodiscard]] double MixAngle() const;
		[[nodiscard]] std::optional<std::size_t> DegeneratePartnerOfSelected() const;
		[[nodiscard]] const VibrationField &Field() const;
		[[nodiscard]] std::string CcdDirectionBlocker() const;
		void SetAnimationSource(std::string source);
		void SetCcdMotion(std::string motion);
		void SetCcdSweepQ(RendererWindowState &window, double q);
		void SetCcdExtent(double extent);
		[[nodiscard]] double CcdSweepMaximum() const;

		// Readouts for the selected mode: arrows that pass the participation threshold, and
		// AtomsCarryingFraction(Settings().carriedFraction). 0 without a selection.
		[[nodiscard]] std::size_t ArrowCount() const;
		[[nodiscard]] std::size_t AtomsCarryingSelectedFraction() const;

		// The window shows this result if it has the same atom count and the same element per atom
		// (RendererAtomData::element vs symbols, in order). outError says what differs.
		[[nodiscard]] bool WindowMatches(const RendererWindowState &window, std::string &outError) const;
		// Title of the window the panel opens; a restored window keeps it.
		static constexpr std::string_view SupercellWindowTitle = "Superkomórka (fonony)";
		// The panel drives a window opened from `supercell`, or its own supercell window (title) showing
		// these atoms - restored from a project saved with another result of the same structure.
		[[nodiscard]] bool CanBindWindow(const RendererWindowState &window, const Path &supercell,
			const Path &projectDirectory) const;

		// Rebuilds window.modeArrows from the selected mode and Settings() (threshold, arrow length,
		// colours, showArrows). During animation, arrowsFollowPhase scales vectors by cos(Phase()).
		// Clears it (nullopt) when there is no selection, showArrows is false or
		// the window does not match. Returns false (outError set) only for a mismatch.
		bool ApplyArrows(RendererWindowState &window, std::string &outError) const;

		// Animation. Start captures the rest positions (no-op if already animating or no valid
		// selection / mismatching window). Advance moves the phase by 2*pi*dt/period and writes the
		// frame and arrows; SetPhase writes both for a given phase (the paused slider). Stop writes the rest
		// positions back and forgets them. Advance/SetPhase do nothing unless animating.
		void StartAnimation(RendererWindowState &window);
		void AdvanceAnimation(RendererWindowState &window, double deltaSeconds);
		void SetPhase(RendererWindowState &window, double phaseRadians);
		void StopAnimation(RendererWindowState &window);
		[[nodiscard]] bool IsAnimating() const noexcept { return m_RestPositions.has_value(); }
		[[nodiscard]] bool RestPositionsCaptured() const noexcept { return m_RestPositions.has_value(); }
		[[nodiscard]] double Phase() const noexcept { return m_Phase; }

	private:
		friend void DrawPhononExperimental(PhononPanelSession &session,
			std::unordered_map<std::string, std::pair<std::vector<char>, bool>> &edits);
		void clearExperimentalSpectra();
		struct CachedExperimental
		{
			std::filesystem::file_time_type modified{};
			PhononExperimentalData data;
			Ref<ExperimentalSpectrumJob> job;
			JobId jobId = 0;
		};
		std::map<std::tuple<std::string, int, int, std::string>, CachedExperimental> m_ExperimentalSpectra;
		ExperimentalSpectrumSource m_ExperimentalImport;
		std::string m_ExperimentalImportCase;
		friend class PhononModesPanel;
		void pollServerJob();
		void cancelServerJob();
		Ref<ServerJob> m_ServerJob;
		JobId m_ServerJobId = 0;
		std::string m_ServerJobCase;
		std::map<std::string, PhononServerJobControls> m_ServerJobControls;
		friend void DrawPhononCaseList(PhononPanelSession &session, const std::vector<PhononCase> &cases);
		friend void DrawPhononBatch(PhononPanelSession &session);
		friend void DrawPhononDefectFolderButton(PhononPanelSession &session);
		friend void DrawPhononDefectFolderRoots(PhononPanelSession &session);
		friend class AnalysisDatasetScanJob;
		friend struct Tests::PhononBatchTestAccess;
		friend struct Tests::PhononServerTestAccess;
		friend struct Tests::PhononModeVectorTestAccess;
		void pollModeVectorJob();
		void restoreModeVectors();
		bool cacheModeVector(const Path &dataset, Ref<const PhononModeVector> vector);
		void touchModeVector(std::size_t mode);
		struct CachedModeVector
		{
			Path dataset;
			Ref<const PhononModeVector> vector;
			std::filesystem::file_time_type summaryModified{};
		};
		std::deque<CachedModeVector> m_ModeVectorCache;
		Ref<PhononModeVectorJob> m_ModeVectorJob;
		JobId m_ModeVectorJobId = 0;
		Path m_ModeVectorDataset, m_ServerEmbeddedDirectory;
		std::size_t m_ModeVectorIndex = 0;
		std::string m_ModeVectorCase, m_ModeVectorError, m_ServerEmbeddedError, m_ModeVectorAnimateWindow;
		static constexpr std::string_view ServerVectorsUnavailable = "Wczytaj wektor tego modu z modes.h5.";
		void startServerScan(const Path &root);
		void importServerResults();
		bool queueServerResults(const std::string &caseId, const std::vector<ServerHrResult> &results);
		void startDefectFolderScan(std::vector<Path> roots, bool proposals);
		void commitDefectFolderScan(std::vector<PhononFolderProposal> proposals,
			std::map<std::string, std::vector<PhononNewServerResult>> newResults);
		static std::map<std::string, std::vector<PhononNewServerResult>> findNewServerResults(
			const std::vector<PhononFolderProposal> &proposals, const std::vector<PhononCase> &cases,
			const Path &project, const std::function<bool()> &cancelled);
		std::vector<PhononFolderSelection> m_DefectFolderSelections;
		std::map<std::string, std::vector<PhononNewServerResult>> m_NewServerResults;
		std::vector<Path> m_DefectFolderScanRoots;
		bool m_ScanningDefectFolders = false, m_ProposeDefectFolders = false, m_DefectFolderPopupRequested = false;
		[[nodiscard]] Path serverOutputPath(const ServerHrResult &hit) const;
		std::vector<ServerHrResult> m_ServerResults;
		std::vector<bool> m_ServerChecked;
		std::map<std::string, PhononCaseRun> m_ServerRuns;
		bool m_ScanningServer = false, m_ServerPopupRequested = false;
		void pollBulkModeJob();
		void loadCaseBulk();
		void selectCaseDispersion();
		[[nodiscard]] bool bulkWindowMatches(const RendererWindowState &window, std::string &error) const;
		[[nodiscard]] bool isBulkWindow(const RendererWindowState &window, const Path &projectDirectory) const;
		Ref<PhononModeJob> m_PendingModeJob;
		JobId m_PendingModeJobId = 0;
		std::string m_PendingModeCaseId, m_PendingDispersionCaseId;
		std::optional<PhononModeField> m_BulkMode;
		std::string m_BulkModeError;
		std::map<std::string, std::string> m_BulkWindows;
		friend struct Tests::PhononDispersionTestAccess;
		void submitBulkMode(const std::string &supercell);
		[[nodiscard]] std::string bulkModeSupercellForPick();
		[[nodiscard]] Path bulkModeOutputPath(const std::string &supercell) const;
		bool applyBulkModeResult(std::uint64_t requestId, const std::string &caseId, const Path &output);
		std::uint64_t m_ModeRequestId = 0, m_PendingModeRequestId = 0;
		std::optional<std::size_t> m_PickedDispersionRow;
		int m_PickedDispersionSegment = 0;
		Path m_PickedDispersionDirectory;
		std::uint32_t m_DispersionInputPlot = 0;
		bool m_DispersionClickArmed = false, m_DispersionDragHeld = false;
		std::map<std::string, std::array<int, 3>> m_BulkWindowSizes;
		void submitFigure(const Path &specPath, bool all);
		void pollFigureJob();
		void cancelFigureJob();
		JobId m_FigureJobId = 0;
		std::string m_FigureMessage;
		struct BatchEntry
		{
			std::string caseId;
			std::variant<PhononAnalysisRequest, CcdAnalysisRequest> request;
		};
		[[nodiscard]] PhononAnalysisRequest computationRequest(const PhononCaseSettings &settings, const std::string &caseId) const;
		[[nodiscard]] CcdAnalysisRequest ccdAnalysisRequest(const PhononCaseSettings &settings, const std::string &caseId) const;
		[[nodiscard]] Path computationOutputPath(const PhononCaseSettings &settings, const std::string &caseId) const;
		[[nodiscard]] Path ccdAnalysisOutputPath(const PhononCaseSettings &settings, const std::string &caseId) const;
		[[nodiscard]] std::string ccdAnalysisBlocker(const PhononCaseSettings &settings, const std::string &caseId,
			bool plannedPhonons = false) const;
		void submitComputation(PhononAnalysisRequest request, const std::string &caseId);
		void submitCcdAnalysis(CcdAnalysisRequest request, const std::string &caseId);
		void submitNextBatch();
		void finishCaseJob(PhononBatchStep step, const std::string &caseId, const Path &output, JobStatus status,
			std::string message);
		[[nodiscard]] std::string commitCaseOutput(const std::string &caseId, PhononBatchStep step, const Path &output);
		[[nodiscard]] JobId submitCaseJob(const Ref<IJob> &job);
		std::deque<BatchEntry> m_BatchQueue;
		std::optional<BatchEntry> m_BatchEntry;
		std::map<std::string, PhononCaseRun> m_CaseRuns;
		std::size_t m_BatchDone = 0, m_BatchTotal = 0;
		bool m_BatchCancelling = false;
		bool m_BatchPhonons = true, m_BatchCcdAnalysis = false;
		// Originating case of each job slot (the slots can overlap, so one shared id would mix them up).
		std::string m_PendingCaseId, m_PendingCcdInputsCaseId, m_PendingCcdAnalysisCaseId;
		// Tests replace only execution; requests and main-thread completion use the real session flow.
		std::function<JobId(const Ref<IJob> &)> m_CaseJobSubmitter;
		void loadResult(const Path &directory);
		void cacheActiveResult();
		void scanDatasets();
		[[nodiscard]] Path defaultDatasetPath(const std::vector<Path> &inputs, const std::string &kind) const;
		[[nodiscard]] Path computationOutputPath() const;
		void cancelJob();
		void cancelCaseJobs();
		void cancelJob(JobId id);
		void pollJob();
		[[nodiscard]] Path dispersionOutputPath() const;
		bool loadDispersion(const Path &directory);
		void pollDispersionJob();
		[[nodiscard]] Path ccdOutputPath() const;
		void pollCcdJob();
		[[nodiscard]] Path ccdAnalysisOutputPath() const;
		[[nodiscard]] std::string ccdAnalysisBlocker() const;
		bool loadCcdResult(const Path &directory);
		void pollCcdAnalysisJob();
		[[nodiscard]] std::optional<std::reference_wrapper<RendererWindowState>> targetWindow();
		void clearWindow();
		[[nodiscard]] Path supercellPath() const;
		void openSupercellWindow();
		void syncWindow(double deltaSeconds); // finds the bound window, applies arrows, advances the animation
		void loadEmbeddingSummary(const Path &directory);
		WeakRef<JobSystem> m_JobSystem;
		Ref<EventBus> m_EventBus;
		std::function<void(const PhononPanelSettings &)> m_SaveHandler;
		std::function<void(bool)> m_ShowViewsHandler;
		bool m_Changed = false;
		std::uint64_t m_PlotRevision = 1;
		std::string m_ObservedPlZpl = "computed";
		// The renderer owns this vector for the session's lifetime; only Update installs the binding.
		std::optional<std::reference_wrapper<std::vector<RendererWindowState>>> m_Windows;
		Path m_ProjectDirectory;
		std::vector<ProjectRootEntry> m_ProjectRoots;
		mutable std::unordered_map<std::string, Path> m_DefaultDatasetDirectories;
		mutable std::unordered_map<std::string, Path> m_CaseOutputDirectories;
		std::map<std::string, std::string> m_CaseWindows;
		std::map<std::string, bool> m_CheckedCases;
		std::string m_WindowId;
		std::vector<std::string> m_WindowsBeforeOpen;
		Ref<PhononAnalysisJob> m_PendingJob;
		JobId m_PendingJobId = 0;
		Ref<CcdInputsJob> m_PendingCcdJob;
		JobId m_PendingCcdJobId = 0;
		Ref<CcdAnalysisJob> m_PendingCcdAnalysisJob;
		JobId m_PendingCcdAnalysisJobId = 0;
		Ref<PhononDispersionJob> m_PendingDispersionJob;
		JobId m_PendingDispersionJobId = 0;
		std::optional<PhononDispersion> m_Dispersion;
		std::string m_DispersionError;
		std::array<int, 3> m_EmbeddingMult = {12, 12, 1};
		std::string m_EmbeddingSummary;
		std::string m_CcdInputsResult;
		std::string m_CcdError;
		std::string m_CcdAnalysisError;
		std::string m_Error;
		std::string m_WindowError;
		bool m_BindRequested = false;
		bool m_Paused = false;

		std::vector<AnalysisDatasetRef> m_Datasets;
		Path m_CurrentDataset;
		struct CachedPhonons
		{
			std::optional<PhononAnalysisResult> result;
			std::string error;
			bool modesRequested = false;
			std::string modesError;
		};
		std::map<std::string, CachedPhonons> m_Spectra;
		struct CachedCcd
		{
			std::optional<CcdAnalysisResult> result;
			std::string error;
			std::array<std::filesystem::file_time_type, 2> modified{};
		};
		std::map<std::string, CachedCcd> m_CcdResults;
		std::optional<CcdAnalysisResult> m_CcdResult;
		WeakRef<JobSystem> m_ScanJobs;
		Ref<AnalysisDatasetScanJob> m_ScanJob;
		JobId m_ScanJobId = 0;
		std::string m_ScanMessage;
		mutable PhononPanelSettings m_Settings;
		std::optional<PhononAnalysisResult> m_Result;
		void rebuildField() const;
		mutable VibrationField m_Field;
		mutable std::optional<std::size_t> m_FieldMode;
		mutable double m_MixAngle = 0.0;
		mutable std::string m_FieldSource, m_FieldMotion, m_FieldCase;
		mutable std::uint64_t m_FieldRevision = 0;
		std::string m_AnimationSource;
		std::optional<std::vector<glm::vec3>> m_RestPositions;
		double m_Phase = 0.0;
	};
} // namespace DefectStudio
