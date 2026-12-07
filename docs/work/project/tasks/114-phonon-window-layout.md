# Task 114: Phonon window - defect list + step tabs (layout only)

**Status 2026-12-07: plan only, not started in `src/`.** User: do it **without Codex** (by hand), and for now
only save the plan. A draft of the left list (`DrawPhononCases` rewritten) is parked in
`docs/work/project/tasks/114-draft/PhononModesPanelCases.cpp` - not compiled, review before use.
The Codex sections below ("Do NOT run MSBuild", report) apply only if the user later changes his mind.

## Implementation plan (by hand)

Findings from reading the code (2026-12-07):
- Main view today = `drawDatasets()` (calls `DrawPhononCases` + `Zestawy` table) → `drawInputs()` (Wejścia grid,
  ZPL, embedding, then `drawServerImport`, `DrawPhononExperimental`, `drawServerJob`, `Policz`, `Wczytaj
  wyniki...`, progress, blocker, error) → `drawCcd()` → `drawDispersion()`. ~1000 lines in 10 files.
- `ShowViews(true)` shows all three phonon windows (handler in `EditorLayerAnalysis.cpp:25`) - one header button.
- Popups opened from session flags must be drawn every frame, independent of the selected tab:
  `m_ServerPopupRequested` (`PhononModesPanelServer.cpp:61`) and `m_DefectFolderPopupRequested`
  (`PhononModesPanelDefectFolders.cpp:77`). The experimental import popup opens on click in the same function,
  so it may stay inside its tab.

Steps:
1. `PhononModesPanel.hpp`: add `drawMain()`, `drawDataTab()`, `drawSpectrumTab()`, `drawResultsTab()`,
   `drawStatusFooter()`, `drawServerImportPopup()`; members `int m_MainTabRequest = -1;`,
   `std::string m_LastMainCase;`. Remove `drawInputs()`.
2. `PhononModesPanel.cpp`: Main branch calls only `drawMain()`.
3. New `PhononModesPanelLayout.cpp` - `drawMain()`:
   - no cases → empty-state text + `DrawPhononDefectFolders` (button + its popup);
   - else `BeginChild("##defects", {260,0}, Borders | ResizeX)` → `DrawPhononCases`; `SameLine`;
     `BeginChild("##step")` → header (name + `Wykresy i mody` = `ShowViews(true)`), tab bar with stable IDs
     (`"3 Wyniki (N)###results"`), `ImGuiTabItemFlags_SetSelected` from `m_MainTabRequest` (set when the active
     case id changes: Wyniki if it has datasets, else Dane), then `drawStatusFooter()` below the tabs;
   - `drawServerImportPopup()` once per frame outside the tabs.
4. `PhononModesPanelCases.cpp`: list per draft - 2-line entries (name; `GS ES FC` tags coloured green when set,
   grey when not - **no `exists()` per frame**, P: is a network mount; `· N wyn.`, `· S x.xxx`, run status;
   "N nowych z serwera" + `Wczytaj`), `ukryte` separator, ↑/↓ when focused, RMB menu moved unchanged;
   bottom: `Policz zaznaczone (N)` with batch steps (fonony / analiza CCD) in its RMB popup, progress + cancel,
   `+ Z folderu…`, `+ Pusty`, `+ Z wyników` (only when unattached results exist).
5. `PhononModesPanelInputs.cpp`: split `drawInputs` into
   - `drawDataTab()`: FC, GS, ES, Tryplet (+ Usuń), FC bulku, E_es@gs, E_gs@es (from `Dodatkowe energie`), hint
     about Project Tree RMB;
   - `drawSpectrumTab()`: Metoda HR, HR cutoff, sigma, sigma_max, gamma, ZPL (`drawZplInputs` without the
     extra-energies header), Katalog wyników, Embedding; `Policz lokalnie` + blocker; then sub-sections
     `Zadanie na serwer` (`drawServerJob`), `CCD / PL 1D`, `Dyspersja bulku`;
   - `drawStatusFooter()`: pending-job progress + `Anuluj`, blocker, `m_Error` (always visible).
6. `PhononModesPanelDatasets.cpp` → `drawResultsTab()`: `Wczytaj wyniki z serwera…` + import status
   (`drawServerImport` minus popup), `Wczytaj wyniki...` (local folder), `Skanuj ponownie`, the table without
   `DrawPhononCases` and without its own header; group labels `Tego defektu` / `Proponowane` /
   `Inne defekty i nieprzypisane` / `Bulk`.
7. `PhononModesPanelExperimental.cpp`: drop the `CollapsingHeader`, always draw the list.
8. `PhononModesPanelDefectFolders.cpp`: button text `+ Z folderu…`, popup `Nowe defekty z folderu`; remembered
   roots + `Sprawdź nowe wyniki` under a `TreeNode("Zapamiętane foldery (N)")`.
9. Strings: przypadek → defekt, zestaw → wynik in all touched files (also grep the Plots view - the user was
   confused by the terms, consistency matters more than the Main-view-only scope above).
10. Regenerate projects (new `.cpp`), build Debug + tests, Release app, launch for the user's GUI check.

## Goal

The `Fonony` window today stacks ten collapsing headers (Przypadki, Zestawy, Inne, Wejścia, Dodatkowe energie,
Serwer, PL eksperymentalne, CCD / PL 1D, Dyspersja bulku, ...) with ~55 buttons. The user (2026-12-07) did not
know where to start, what a "przypadek" vs a "zestaw" is, how to compute, and saw everything at once.
Rebuild the **Main view only** as the user chose: a defect list on the left and step tabs on the right, like the
energetics module. This is a **re-arrangement of existing widgets**: every feature that exists today must stay
reachable; no session/domain/IO behaviour changes.

User's main workflows (in order): read finished server results, compare defects, overlay experimental PL.
Local computing is secondary.

## Target layout (Main view)

```
┌ Defekty ──────────────┐┌ <active defect name>          [Wykresy] [Mody i animacja] ┐
│ ☑ ● dimer CH0 9x9     ││ 1 Dane ✓ | 2 Widmo | 3 Wyniki (51) | 4 Eksperyment (1)    │
│     GS✓ ES✓ FC✓ · 51  ││                                                           │
│ ☑ ○ V2CBCN            ││  (tab content)                                            │
│     GS✓ ES✓ FC–  · 0  ││                                                           │
│ ─ ukryte ─            ││                                                           │
│ [+ Z folderu…] [+ Pusty]                                                           │
└───────────────────────┘└───────────────────────────────────────────────────────────┘
```

1. **Left: `Defekty`** (child window, resizable width, default ~260 px, min 180):
   - One entry per case = one defect (one GS→ES transition). UI text says **defekt**, never "przypadek"
     (code names stay `Case`). Two lines per entry: line 1 = compute checkbox (existing `CaseChecked`), name;
     line 2 (disabled-colour text) = input status `GS✓ ES✓ FC✓` (✓ set and exists, – not set, ! set but missing)
     and the number of results, plus the existing "N nowych wyników" server badge if present.
   - Active defect = existing accent row highlight (`ImGuiCol_CheckMark` at 0.35, one layer). Hidden defects at
     the bottom under a `ukryte` separator, dimmed (as today). ↑/↓ moves the active defect when the list is focused.
   - RMB menu = today's case menu (Zmień nazwę, Duplikuj, Ukryj/Pokaż, Usuń z listy) - move it, do not copy it.
   - Bottom row: `+ Z folderu…` (today's `Dodaj defekt z folderu…` flow, unchanged) and `+ Pusty`
     (today's "Nowy przypadek"). Batch "Policz zaznaczone" for checked defects goes here too (one row).
   - **Empty state** (no cases): instead of the tabs, centred text: "Dodaj defekt: wskaż folder z obliczeniami
     (lokalny albo z serwera, np. P:/PL-spectra). Aplikacja znajdzie GS, ES, FC i gotowe wyniki." + the
     `+ Z folderu…` button.

2. **Right: header row** = active defect name + `Wykresy` and `Mody i animacja` buttons (they show the existing
   `Fonony: wykresy` / `Fonony: mody` windows; replaces "Pokaż okna fononów").

3. **Right: tab bar** (labels carry state; the selected tab is remembered per session, default `Wyniki` when the
   defect has results, else `Dane`):
   - **1 Dane** (`✓` when GS, ES and defect FC are set and exist): today's input folders from `Wejścia`
     (GS, ES, triplet, FC defektu, FC bulku, "GS w geometrii ES" for `forces`) as one row each:
     `rola | ścieżka względna (pełna w tooltipie) | status | [...]`. Below: `Skanuj ponownie` + scan message.
   - **2 Widmo**: everything that turns HR factors into spectra and applies to local **and** server results:
     metoda HR, cutoff, σ, σ_max, γ, ZPL (presets + `Dodatkowe energie`), embedding n. Then one primary button
     `Policz lokalnie` with the existing blocker text when inputs are missing ("Brakuje: ES - zakładka Dane").
     Below, collapsed by default: `Na serwerze` (today's `Serwer` job generator), `CCD / PL 1D`, `Dyspersja bulku`.
   - **3 Wyniki (N)**: one table of this defect's results - today's `Zestawy` rows of the active case plus the
     server-results table (`drawServerImport`) - columns: porównaj ☐, źródło (lokalny/serwer), n, metoda, cutoff,
     S, status/akcja (`Wczytaj` for server results not imported yet). Clicking a row makes it the shown result
     (today's dataset activation). Datasets of other defects / unassigned (`Inne`) go under a collapsed
     `Nieprzypisane` at the bottom, with today's attach action.
   - **4 Eksperyment (N)**: today's `PL eksperymentalne` content without its collapsing header.

4. **Terminology everywhere in the Main view**: przypadek → defekt, zestaw → wynik. Tooltips updated accordingly.
   Do not rename code identifiers, settings keys or files.

## Files to create or change

- `src/Presentation/Panels/PhononModesPanel.cpp` (Main view branch of `Render`)
- `src/Presentation/Panels/PhononModesPanel.hpp` (new private draw functions / widget state only)
- `src/Presentation/Panels/PhononModesPanelCases.cpp` (becomes the left list)
- `src/Presentation/Panels/PhononModesPanelDatasets.cpp`, `PhononModesPanelInputs.cpp`, `PhononModesPanelServer.cpp`,
  `PhononModesPanelServerJob.cpp`, `PhononModesPanelExperimental.cpp`, `PhononModesPanelCcd.cpp`,
  `PhononModesPanelDispersion.cpp`, `PhononModesPanelDefectFolders.cpp` - remove their own collapsing headers
  where the tab now provides the frame; split a function only where a tab needs part of it.
- New `src/Presentation/Panels/PhononModesPanelLayout.cpp` if the tab/list code does not fit the files above.
- `PhononPanelSession.{hpp,cpp}`: only read-only helpers if needed (e.g. `CaseInputStatus(caseId)` returning
  per-role set/exists flags), with a GoogleTest in `tests/Presentation/Panels/`.
- `docs/work/project/reports/task-114-phonon-window-layout.md` (report: what moved where, click path).

## Files that must NOT be touched

- `src/Domain/**`, `src/IO/**`, `src/ScientificRuntime/**`, `scripts/**`, `src/App/**`
- The `Modes` and `Plots` views (`PhononModesPanelView.cpp`, `PhononModesPanelPlots.cpp`, `...Comparison.cpp`,
  `...Convergence.cpp`, `...CcdPlot*.cpp`, `...DispersionPlot.cpp`, `...Figure.cpp`) except a call-site move.
- `phonon_panel.yaml` format (`PhononPanelSettingsIO`) - no new persisted keys.
- `Vendor/**`, `install/**`.

## Acceptance criteria

1. Builds (Debug); all existing tests pass unchanged; any new session helper has a test.
2. Every button/field that existed in the Main view before is reachable in exactly one place in the new layout
   (report has a before → after table of all ~55 actions; none dropped, none duplicated).
3. No collapsing header remains at the top level of the Main view.
4. Main-view strings contain no "przypadek"/"Przypadki"/"zestaw" (grep in the touched files).
5. Empty project shows the empty state; a project with cases opens on `Wyniki` or `Dane` as specified.
6. Each `.cpp` stays under ~500 lines.

## Constraints

- STYLE RULE: keep the existing code style and formatting; do not reformat lines you do not change.
- Do NOT run MSBuild (the orchestrator builds). If something cannot be done as specified, document the deviation
  in the report and continue.
- UI rules: labels left, one row per parameter, tooltips on every control, disabled controls say why,
  paths relative to the project (full in tooltip), one accent highlight, no new modal dialogs.
- Presentation must not mutate other modules silently; all actions go through the existing session calls.
- Windows headers: if any file includes `<Windows.h>`, add `#undef GetJob` after it.
