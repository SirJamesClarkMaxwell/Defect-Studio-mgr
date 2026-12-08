# Report: task 114 - Phonon window as defect list + step tabs

Done by hand (no Codex), 2026-12-08, branch `task/109-phonon-workspace`.

## What changed

- `PhononModesPanel.cpp`: the Main view calls only `drawMain()`.
- New `PhononModesPanelLayout.cpp` (`drawMain`): empty state (text + add buttons) or left child `##defects`
  (260 px, resizable, min 180) with the defect list, right child `##step` with the defect name, `Wykresy i mody`
  (= old `Pokaż okna fononów`, `ShowViews(true)`), status line, tab bar `1 Dane / 2 Widmo / 3 Wyniki (N) /
  4 Eksperyment (N)` (stable `###` IDs). A newly active defect opens on Wyniki when it has results, else on Dane;
  afterwards ImGui keeps the user's tab. `drawServerImportPopup()` runs every frame outside the tabs.
- `PhononModesPanelCases.cpp`: the parked draft list (2-line entries, GS/ES/FC tags set/unset without `exists()`,
  `· N wyn.`, `· S`, run status, `N nowych z serwera` + `Wczytaj`, `ukryte` separator, Up/Down, same RMB menu),
  batch `Policz zaznaczone (N)` with steps in its RMB popup, `+ Z folderu…`, `+ Pusty`, `+ Z wyników` (only when
  unattached results exist). Split into `DrawPhononCaseList` / `DrawPhononBatch` (friends of the session).
- `PhononModesPanelInputs.cpp`: `drawInputs` → `drawDataTab` (FC, GS, ES, Tryplet + Usuń, FC bulku, E_es@gs,
  E_gs@es), `drawSpectrumTab` (Metoda HR, cutoff, σ, σ_max, γ, Katalog wyników, ZPL, Embedding, `Policz lokalnie`
  + blocker, then collapsed `Zadanie na serwer`, `CCD / PL 1D`, `Dyspersja bulku`), `drawStatusFooter` (job
  progress + Anuluj, `m_Error`, `m_CcdAnalysisError`).
- `PhononModesPanelDatasets.cpp`: `drawDatasets` → `drawResultsTab` (toolbar + table); group labels `Tego defektu`
  / `Proponowane` / `Inne defekty i nieprzypisane` / `Bulk (współdzielone wyniki)`. `Dodatkowe energie` header
  removed from `drawZplInputs` (rows moved to Dane).
- `PhononModesPanelServer.cpp`: toolbar `Wczytaj wyniki z serwera…` | `Wczytaj wynik z folderu…` (was `Wczytaj
  wyniki...` under Policz) | `Skanuj ponownie` + scan message; popup split into `drawServerImportPopup()`;
  `serverImportBlocker()` shared.
- `PhononModesPanelDefectFolders.cpp`: `DrawPhononDefectFolderButton` (`+ Z folderu…`) and
  `DrawPhononDefectFolderRoots` (`Zapamiętane foldery (N)` tree with x / `Sprawdź nowe wyniki`, cancel scan,
  scan message, popup `Nowe defekty z folderu`).
- `PhononModesPanelExperimental.cpp`: no collapsing header.
- Terminology przypadek → defekt, zestaw → wynik in all phonon panels, plots, session messages and the
  comparison export header (`Defekt`, `Wynik`); default name of a migrated v1 case `Defekt 1`
  (`PhononPanelSettingsIOCases.cpp`). Three test expectations updated to the new texts.

## Before → after (Main view)

| Before | After |
|---|---|
| `Pokaż okna fononów` | header `Wykresy i mody` |
| Przypadki table: checkbox, select, RMB (rename, duplicate, hide, remove), `Wczytaj` new server results | left list, same actions |
| `Kroki: fonony / analiza CCD` checkboxes | RMB on `Policz zaznaczone` |
| `Policz zaznaczone`, batch progress, `Anuluj` | bottom of the list |
| `Nowy przypadek` / `Dodaj defekt z folderu…` / `Przypadki z zestawów` | `+ Pusty` / `+ Z folderu…` / `+ Z wyników` |
| remembered roots, `Sprawdź nowe wyniki`, `Anuluj skan folderów` | `Zapamiętane foldery (N)` under the list |
| Zestawy: `Skanuj ponownie`, table, attach/detach, compare | tab Wyniki |
| Wejścia: FC, GS, ES, Tryplet, Usuń tryplet, FC bulku | tab Dane |
| Wejścia: Metoda HR, cutoff, σ, σ_max, γ, Katalog wyników, ZPL, Embedding | tab Widmo |
| Dodatkowe energie: E_es@gs, E_gs@es | tab Dane |
| `Wczytaj wyniki z serwera…`, import progress, cancel, popup | tab Wyniki (popup every frame) |
| PL eksperymentalne | tab Eksperyment |
| Serwer (job generator) | tab Widmo → `Zadanie na serwer` |
| `Policz` | tab Widmo → `Policz lokalnie` |
| `Wczytaj wyniki...` | tab Wyniki → `Wczytaj wynik z folderu…` |
| job progress, `Anuluj`, blocker, error | status line above the tabs (blocker next to `Policz lokalnie`) |
| CCD / PL 1D, Dyspersja bulku | tab Widmo, collapsed sections |

## Deviations

- The status line is **above** the tabs (always visible without scrolling), not below.
- One header button `Wykresy i mody` instead of two (`ShowViews` shows both windows at once).
- No ✓ in tab labels (glyph not guaranteed in the UI font); input state is shown by the coloured GS/ES/FC tags.
- No new session helper, so no new test (status tags read the settings directly).

## Click path (GUI check)

1. Open a project without phonon defects → empty state text + `+ Z folderu…`.
2. `+ Z folderu…` → pick `P:/…` defect folder → popup `Nowe defekty z folderu` → `Utwórz zaznaczone`.
3. List shows the defect (GS/ES/FC tags), right side opens on Wyniki if results were imported.
4. Wyniki: click a row (loads it), tick `porównaj`, `Wczytaj wyniki z serwera…` → popup → import.
5. Widmo: change σ, see `Policz lokalnie` blocker when inputs are missing; open `Zadanie na serwer`.
6. Eksperyment: `Wczytaj widmo…`, ZPL `z maksimum`.
7. `Wykresy i mody` → plot and mode windows; Up/Down in the list switches defects.
