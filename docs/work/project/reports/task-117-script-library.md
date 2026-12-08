# Report: task 117 - script library ("Skrypty") + Python editor

Done by hand, 2026-12-08, branch `task/115-volumetric-cache-and-profiling`.

## What

- Manifest = YAML block between `---` lines at the start of a script's docstring
  (`Domain/Scripts/ScriptManifest`, parser `IO/ScriptManifestIO` on yaml-cpp). Param types string, int, float,
  bool, choice, folder, file; `target: folder | file | none`. Errors name the file line.
- Libraries: `scripts/library/` (repo examples) and `install/users/default/scripts/library/` (user, gitignored);
  the user's file overrides a repo file with the same stem. Files without a manifest (`_vasp_walk.py`) are helpers.
- Panel `Skrypty` (menu Projekt): list by category with a filter, description, form from the manifest
  (DragInt/DragScalar with min/max, Checkbox, Combo, text + `Wybierz…` pickers), target picker, `Uruchom` (disabled
  with the reason), `Anuluj`, last run: exit code, duration, stdout + stderr, `Otwórz folder wyników`.
  `Edytuj` opens the script in the text editor; `Nowy skrypt…` copies `_template.py` into the user library.
- Run: `LibraryScriptJob` (JobSystem; keeps exit code/stdout/stderr also for a non-zero exit), working directory
  = the script's folder, arguments `--target <t> --out <dir> --<param> <value>` (bool = flag).
  Output folder `<project>/scripts_output/<script>/<YYYYMMDD-HHMMSS>/` (no project: `%LOCALAPPDATA%`), created by
  the app; the target is only read.
- Project Tree: RMB on a folder → `Uruchom skrypt…` (event `ScriptRunRequested`, target = folder).
- Text editor: Python highlighting for `.py`, F5 = save + open the script in `Skrypty`, opening another file with
  unsaved changes asks `Zapisz / Odrzuć / Anuluj`.
- Examples: `_template.py`, `collect_energies.py` (TOTEN, converged, max force, ISPIN, NIONS, ENCUT → TSV),
  `relaxation_check.py` (status OK / NIEZBIEŻNA / SIŁA vs EDIFFG → TSV), `structure_diff.py` (per-atom minimum-image
  displacement between two structures → TSV). All read through puntukas (`VaspOutput`, `Incar`,
  `Atoms.displacements_from`); they set stdout to UTF-8 so the panel log shows Polish text.

## Deviations

- No live log while a script runs (ScriptRunner returns output at the end); the terminal panel stays the place for
  interactive work.
- `Nowy skrypt…` names the copy by file name only; the manifest `name` is set to the same text.

## Click path

1. Project Tree → RMB on a calculation folder → `Uruchom skrypt…` → `Skrypty` opens with the folder as target.
2. Pick `Zbierz energie` → `Uruchom` → log shows `N obliczeń -> …energies.tsv` → `Otwórz folder wyników`.
3. `Edytuj` → editor with Python colours → change the description → F5 → back in `Skrypty`, `Odśwież` shows it.
4. `Nowy skrypt…` → name → editor opens the copy in `install/users/default/scripts/library/`.
