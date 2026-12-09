#include "Core/dspch.hpp"

#include "Presentation/Panels/VaspInputPanel.hpp"

#include <array>
#include <filesystem>
#include <format>
#include <numeric>

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "IO/IncarCalcTypesIO.hpp"
#include "IO/IncarTagsIO.hpp"
#include "IO/TextFileIO.hpp"
#include "IO/VaspFolder.hpp"

namespace DefectStudio
{
	namespace
	{
		[[nodiscard]] bool NonEmptyFile(const Path &file)
		{
			std::error_code ec;
			return std::filesystem::is_regular_file(file.Native(), ec) && std::filesystem::file_size(file.Native(), ec) > 0 && !ec;
		}

		[[nodiscard]] std::string LoadOrEmpty(const Path &file, bool &exists)
		{
			std::error_code ec;
			exists = std::filesystem::is_regular_file(file.Native(), ec);
			std::string text, error;
			if (exists && !TextFileIO::Load(file, text, error))
				text.clear();
			return text;
		}

		void DisabledReason(const char *reason)
		{
			if (reason != nullptr && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
				ImGui::SetTooltip("%s", reason);
		}
	} // namespace

	VaspInputPanel::VaspInputPanel(OpenTextFile openTextFile, std::string title, bool visibleByDefault)
		: IPanel(std::move(title), visibleByDefault), m_OpenTextFile(std::move(openTextFile))
	{
	}

	Ref<IPanel> VaspInputPanel::Clone() const
	{
		return CreateRef<VaspInputPanel>(*this);
	}

	void VaspInputPanel::Open(const Path &path)
	{
		SetVisible(true);
		std::error_code ec;
		const bool directory = std::filesystem::is_directory(path.Native(), ec);
		m_SelectKpointsTab = !directory && path.filename().Utf8() == "KPOINTS";
		load(directory ? path : path.parent_path());
	}

	void VaspInputPanel::load(const Path &folder)
	{
		m_Folder = folder;
		bool exists = false;
		m_DiskIncar = LoadOrEmpty(folder / "INCAR", exists);
		m_Incar = Vasp::IncarDocument::Parse(m_DiskIncar);
		m_DiskIncarDocument = m_Incar;
		m_RawIncar = m_DiskIncar;

		const std::string kpoints = LoadOrEmpty(folder / "KPOINTS", exists);
		m_Kpoints = exists ? Vasp::KpointsFile::Parse(kpoints) : Vasp::KpointsFile{};
		// Compared in serialized form, so a grid file written by hand is not "changed" just by being parsed.
		m_DiskKpoints = m_Kpoints.Serialize();

		m_Structure = ReadPoscarStructure(folder / "POSCAR");
		m_Context = {};
		if (m_Structure)
		{
			m_Context.atomCount = std::accumulate(m_Structure->counts.begin(), m_Structure->counts.end(), 0);
			m_Context.speciesCount = static_cast<int>(m_Structure->symbols.size());
		}
		m_Context.hasWavecar = NonEmptyFile(folder / "WAVECAR");
		m_Context.hasChgcar = NonEmptyFile(folder / "CHGCAR");
		m_Protected = VaspFolder::HoldsOutputs(folder);
		m_Status.clear();
		revalidate();
	}

	void VaspInputPanel::revalidate()
	{
		if (!m_TagsLoaded)
		{
			m_Tags = IncarTagsIO::LoadDefault(m_TagsError);
			m_CalcTypes = IncarCalcTypesIO::LoadDefault(m_CalcTypesError);
			m_TagsLoaded = true;
		}
		m_Problems = Vasp::ValidateIncar(m_Incar, m_Tags, m_Context);
		for (const Vasp::IncarCalcType *type : activeCalcTypes())
		{
			const std::vector<Vasp::IncarProblem> typeProblems = Vasp::CheckCalcType(m_Incar, *type);
			m_Problems.insert(m_Problems.begin(), typeProblems.begin(), typeProblems.end());
		}
		if (const auto marker = m_Incar.GetMarker(Vasp::CalcTypeMarkerKey); marker && currentCalcType() == nullptr)
			m_Problems.insert(m_Problems.begin(), {Vasp::IncarProblem::Severity::Warning, {},
				"nieznany typ obliczeń '" + *marker + "' (brak w calc_types.yaml)"});
	}

	void VaspInputPanel::saveInPlace()
	{
		if (m_Protected || m_Folder.Empty())
			return;
		std::string error;
		if (incarChanged() && !TextFileIO::Save(m_Folder / "INCAR", m_Incar.Serialize(), error))
		{
			m_Status = "Zapis INCAR nieudany: " + error;
			return;
		}
		if (kpointsChanged() && !TextFileIO::Save(m_Folder / "KPOINTS", m_Kpoints.Serialize(), error))
		{
			m_Status = "Zapis KPOINTS nieudany: " + error;
			return;
		}
		load(m_Folder);
		m_Status = "Zapisano.";
	}

	void VaspInputPanel::saveAsNewCalculation()
	{
		const Path target = VaspFolder::NextFreeSibling(m_Folder);
		std::map<std::string, std::string> overrides;
		if (incarChanged())
			overrides["INCAR"] = m_Incar.Serialize();
		if (kpointsChanged())
			overrides["KPOINTS"] = m_Kpoints.Serialize();
		std::string error;
		if (!VaspFolder::CreateInputCopy(m_Folder, target, m_ContcarAsPoscar, overrides, error))
		{
			m_Status = "Nowe obliczenie nieudane: " + error;
			return;
		}
		load(target);
		m_Status = "Utworzono " + target.filename().Utf8() + ".";
	}

	void VaspInputPanel::drawHeader()
	{
		ImGui::TextUnformatted(m_Folder.filename().Utf8().c_str());
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("%s", m_Folder.String().c_str());
		if (m_Protected)
		{
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "obliczenie z wynikami - plików nie nadpisuję");
		}

		const bool changed = incarChanged() || kpointsChanged();
		const char *saveBlocked = m_Protected ? "Folder ma wyniki VASP (PRIME RULE): zapisz jako nowe obliczenie."
								  : !changed  ? "Brak zmian względem dysku."
											  : nullptr;
		ImGui::BeginDisabled(saveBlocked != nullptr);
		if (ImGui::Button("Zapisz"))
			saveInPlace();
		ImGui::EndDisabled();
		DisabledReason(saveBlocked);

		ImGui::SameLine();
		const std::string newName = VaspFolder::NextFreeSibling(m_Folder).filename().Utf8();
		if (ImGui::Button(std::format("Zapisz jako nowe obliczenie ({})", newName).c_str()))
			saveAsNewCalculation();
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("Nowy folder obok: INCAR, KPOINTS, POSCAR, POTCAR (+ zmiany z edytora).");
		ImGui::SameLine();
		ImGui::Checkbox("CONTCAR jako POSCAR", &m_ContcarAsPoscar);
		ImGui::SameLine();
		if (ImGui::Button("Przeładuj"))
			load(m_Folder);
		if (m_OpenTextFile)
		{
			ImGui::SameLine();
			if (ImGui::Button("INCAR jako tekst"))
				m_OpenTextFile(m_Folder / "INCAR");
		}
		if (!m_Status.empty())
			ImGui::TextDisabled("%s", m_Status.c_str());
	}

	void VaspInputPanel::drawKpointsTab()
	{
		using Mode = Vasp::KpointsFile::Mode;
		static constexpr std::array<const char *, 4> kModes{"Gamma", "Monkhorst-Pack", "Auto (R_k)", "Tekst"};
		int mode = static_cast<int>(m_Kpoints.mode);
		ImGui::SetNextItemWidth(180.0f);
		if (ImGui::Combo("Tryb", &mode, kModes.data(), static_cast<int>(kModes.size())))
		{
			if (static_cast<Mode>(mode) == Mode::Raw)
				m_Kpoints.raw = m_Kpoints.Serialize();
			m_Kpoints.mode = static_cast<Mode>(mode);
		}
		if (m_Kpoints.mode == Mode::Raw)
		{
			ImGui::TextDisabled("Lista jawna, tryb liniowy lub wektory generujące: edycja tekstu.");
			ImGui::InputTextMultiline("##KpointsRaw", &m_Kpoints.raw, ImVec2(-1.0f, -1.0f));
			return;
		}
		ImGui::SetNextItemWidth(-1.0f);
		ImGui::InputText("##Comment", &m_Kpoints.comment);
		if (m_Kpoints.mode == Mode::AutoLength)
		{
			ImGui::SetNextItemWidth(180.0f);
			ImGui::InputDouble("R_k [Å]", &m_Kpoints.length, 1.0, 5.0, "%.1f");
			m_Kpoints.length = std::max(1.0, m_Kpoints.length);
		}
		else
		{
			ImGui::SetNextItemWidth(180.0f);
			if (ImGui::InputInt3("Siatka", m_Kpoints.grid.data()))
				for (int &n : m_Kpoints.grid)
					n = std::max(1, n);
			ImGui::SetNextItemWidth(180.0f);
			ImGui::InputScalarN("Przesunięcie", ImGuiDataType_Double, m_Kpoints.shift.data(), 3, nullptr, nullptr, "%.2f");
			ImGui::TextDisabled("%d k-punktów przed symetrią", m_Kpoints.grid[0] * m_Kpoints.grid[1] * m_Kpoints.grid[2]);
		}

		ImGui::SeparatorText("Siatka z gęstości (POSCAR)");
		if (!m_Structure)
		{
			ImGui::TextDisabled("Brak czytelnego POSCAR (VASP 5) w folderze - pomocnik niedostępny.");
			return;
		}
		ImGui::SetNextItemWidth(180.0f);
		ImGui::DragFloat("Odstęp [1/Å, z 2π jak KSPACING]", &m_Spacing, 0.005f, 0.05f, 1.0f, "%.3f");
		static constexpr std::array<double, 7> kSpacings{0.5, 0.4, 0.3, 0.25, 0.2, 0.15, 0.1};
		if (ImGui::BeginTable("##Spacings", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingFixedFit))
		{
			ImGui::TableSetupColumn("Odstęp [1/Å]");
			ImGui::TableSetupColumn("Siatka");
			ImGui::TableSetupColumn("k-punkty");
			ImGui::TableSetupColumn("");
			ImGui::TableHeadersRow();
			const auto row = [&](double spacing, bool current) {
				const std::array<int, 3> grid = Vasp::KpointGridForSpacing(m_Structure->lattice, spacing);
				ImGui::PushID(static_cast<int>(spacing * 10000.0) + (current ? 1 : 0));
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::Text(current ? "%.3f (wybrany)" : "%.3f", spacing);
				ImGui::TableNextColumn();
				ImGui::Text("%d × %d × %d", grid[0], grid[1], grid[2]);
				ImGui::TableNextColumn();
				ImGui::Text("%d", grid[0] * grid[1] * grid[2]);
				ImGui::TableNextColumn();
				const bool same = grid == m_Kpoints.grid && m_Kpoints.mode != Mode::AutoLength;
				ImGui::BeginDisabled(same);
				if (ImGui::SmallButton("Użyj"))
				{
					m_Kpoints.grid = grid;
					if (m_Kpoints.mode == Mode::AutoLength)
						m_Kpoints.mode = Mode::Gamma;
				}
				ImGui::EndDisabled();
				DisabledReason(same ? "Ta siatka jest już ustawiona." : nullptr);
				ImGui::PopID();
			};
			row(m_Spacing, true);
			for (const double spacing : kSpacings)
				row(spacing, false);
			ImGui::EndTable();
		}
	}

	void VaspInputPanel::Render()
	{
		ZoneScopedN("Panel.VaspInputPanel.Render");
		if (!IsVisible())
			return;
		const bool unsaved = !m_Folder.Empty() && (incarChanged() || kpointsChanged()); // no folder = nothing to save
		const std::string label = GetTitle() + (unsaved ? " *" : "") + "###VaspInputPanel";
		bool open = true;
		if (!ImGui::Begin(label.c_str(), &open))
		{
			ImGui::End();
			SetVisible(open);
			return;
		}
		if (m_Folder.Empty())
			ImGui::TextDisabled("Dwuklik na INCAR lub KPOINTS w drzewie projektu otwiera tu jego folder.");
		else
		{
			drawHeader();
			if (ImGui::BeginTabBar("##VaspInputTabs"))
			{
				if (ImGui::BeginTabItem(incarChanged() ? "INCAR *###Incar" : "INCAR###Incar"))
				{
					drawIncarTab();
					ImGui::EndTabItem();
				}
				const ImGuiTabItemFlags kpointsFlags = m_SelectKpointsTab ? ImGuiTabItemFlags_SetSelected : 0;
				m_SelectKpointsTab = false;
				if (ImGui::BeginTabItem(kpointsChanged() ? "KPOINTS *###Kpoints" : "KPOINTS###Kpoints", nullptr, kpointsFlags))
				{
					drawKpointsTab();
					ImGui::EndTabItem();
				}
				ImGui::EndTabBar();
			}
		}
		ImGui::End();
		SetVisible(open);
	}
} // namespace DefectStudio
