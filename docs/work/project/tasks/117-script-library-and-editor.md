# Task 117: script library ("Skrypty" panel) + Python editor

Plan: `docs/work/project/plans/2026-12-08-scripts-cache-snb-neb.md` section 3 (S0 + S1).

## Goal

Recurring work is a parameterised Python script in a library. The user picks a script in a new `Skrypty` panel
(or right-clicks a folder in the Project Tree → `Uruchom skrypt…`), fills a form generated from the script's
manifest, and runs it on the chosen folder. Output goes to a new folder inside the project, never into the
source folder. Scripts open in the text editor with Python highlighting; F5 runs the open script through the
same form.

## Design (fixed)

### Manifest

A library script is a `.py` file whose module docstring starts with a YAML block between `---` lines:

```python
"""
---
name: Zbierz energie
description: TOTEN, zbieżność i ISPIN dla każdego obliczenia VASP w drzewie folderu.
category: VASP
target: folder            # folder | file | none - what the script runs on (passed as --target)
params:
  - {name: pattern, type: string, default: "OUTCAR", label: "Plik"}
  - {name: max_depth, type: int, default: 4, min: 1, max: 20, label: "Głębokość"}
  - {name: only_converged, type: bool, default: false, label: "Tylko zbieżne"}
outputs: [tsv]           # informative
---
Free text below the block is ignored by the app.
"""
```

Param types: `string`, `int`, `float`, `bool`, `choice` (with `choices: [...]`), `folder`, `file`.
Invocation: `python <script> --target <path> --out <output_dir> --<name> <value> ...` (bool → `--<name>` flag
only when true). Scripts use argparse with these names. `<output_dir>` =
`<project>/scripts_output/<script stem>/<YYYYMMDD-HHMMSS>/` (created by the app; without an open project:
`%LOCALAPPDATA%/DefectStudio/scripts_output/...`). Scripts must write only into `--out`.

### Library locations (both scanned, user overrides repo by file stem)

- `scripts/library/` - examples, committed.
- `install/users/<current user>/scripts/library/` - the user's own scripts (add the path to `.gitignore`).

### Code

- Domain `src/Domain/Scripts/ScriptManifest.hpp` (plain structs: `ScriptParam {name, type, label, defaultValue
  (string), min, max, choices}`, `ScriptManifest {name, description, category, target, params, outputs, path}`) +
  `BuildScriptArguments(const ScriptManifest&, const std::map<std::string,std::string> &values, const Path
  &target, const Path &outDir) -> std::vector<std::string>` (pure, tested).
- IO `src/IO/ScriptManifestIO.{hpp,cpp}`: `ParseScriptManifest(std::string_view fileText, const Path &path) ->
  Result<ScriptManifest>` (yaml-cpp, already a dependency; error = `StructuredError` with the YAML line) and
  `ScanScriptLibrary(const std::vector<Path> &dirs) -> std::vector<ScriptManifest>` (non-recursive `*.py`; files
  without a manifest skipped; later dir overrides earlier by stem; sorted by category, then name).
- Presentation `src/Presentation/Panels/ScriptsPanel.{hpp,cpp}` (title `Skrypty`, registered like the other panels
  and listed in the View/panels menu): left list grouped by category with a filter box, right side description,
  form (DragInt/DragFloat with min/max, Checkbox, Combo, InputText, folder/file pickers using the existing file
  dialog helper), target picker, `Uruchom` (disabled with the reason when target/required values are missing),
  `Anuluj` while running, last run: exit code, duration, stdout/stderr in a read-only scrolling child,
  `Otwórz folder wyników`. Runs through `PythonScriptJob` (or `ScriptRunner` in a job, with `shouldCancel`) on the
  `JobSystem`; only the main thread writes panel state. `Odśwież` rescans the library. `Edytuj` opens the script in
  the text editor. `Nowy skrypt…` copies `scripts/library/_template.py` to the user library under a new name and
  opens it.
- Project Tree: right-click on a folder → `Uruchom skrypt…` opens `Skrypty` with that folder as target (through
  the existing panel-request/event mechanism the tree already uses to open other panels - do not call the panel
  directly if the tree does not do that today).
- Text editor (`TextEditorPanel`): `.py` files get `TextEditor::Language::Python()` (as `CalculatorConsolePanel`
  does); F5 with a library script open = save + open `Skrypty` with that script selected. Closing a dirty file /
  opening another one while dirty asks `Zapisz / Odrzuć / Anuluj`. No tabs, no LSP.
- Examples in `scripts/library/` (each runs on real VASP folders, read-only, through puntukas where it can -
  CLAUDE.md library rule; pymatgen/ASE otherwise; no hand-rolled OUTCAR parsing if puntukas reads it):
  `_template.py` (minimal manifest + argparse), `collect_energies.py` (tree walk, one TSV row per calculation:
  path, TOTEN, converged, ISPIN, NIONS, ENCUT), `relaxation_check.py` (max force / last ionic steps / warning when
  not converged, TSV), `structure_diff.py` (target = folder with two structures or two `file` params: per-atom
  displacement TSV with minimum image).

## Files to create or change

- create: `src/Domain/Scripts/ScriptManifest.{hpp,cpp}`, `src/IO/ScriptManifestIO.{hpp,cpp}`,
  `src/Presentation/Panels/ScriptsPanel.{hpp,cpp}` (split if > ~450 lines), `scripts/library/*.py` (4 files above),
  `tests/Domain/ScriptManifestTests.cpp`, `tests/IO/ScriptManifestIOTests.cpp`,
  `scripts/python/tests/test_script_library.py` (each example: `--help` works, manifest parses with PyYAML if
  installed, `collect_energies.py` on a temp tree with a copied small OUTCAR from `test-directory` if present)
- change: panel registration file(s), `src/Presentation/Panels/ProjectTreePanel.cpp` (menu item only),
  `src/Presentation/Panels/TextEditorPanel.{hpp,cpp}`, `.gitignore` (user library line)
- `docs/work/project/reports/task-117-script-library.md` (what, deviations, click path)

## Files that must NOT be touched

- `Vendor/**`, `install/users/**` (except nothing - the user library folder is created at runtime), `premake5.lua`.
- `ServerJob*`, `server_job.py`, server templates (task 118).
- Calculation folders: read only. The app never writes into a script's target.

## Acceptance criteria

1. GoogleTest: manifest parse (all param types, missing block → no manifest, malformed YAML → error with line),
   library override by stem, `BuildScriptArguments` (bool flag, choice, quoting of paths with spaces is NOT done
   here - arguments are a vector).
2. Python tests pass with the repo `.venv` python.
3. Debug build of both exes (I run the full suite after you).

## Constraints

- Layers: Domain no IO/UI; IO parses only; Presentation submits jobs; main thread commits state.
- UI rules (memory `ui-conventions`): disabled buttons say why (tooltip), project-relative paths shown,
  DragFloat/DragInt for numbers. Polish UI strings.
- Keep existing formatting in touched files; diff = semantic change only. `.cpp` < ~500 lines.
- Regenerate projects (`scripts\Windows\GenerateProjects.bat`, `DS_TOOLSET=msc-v143`) after adding files.
- PowerShell built-ins, not Git Bash tools.
