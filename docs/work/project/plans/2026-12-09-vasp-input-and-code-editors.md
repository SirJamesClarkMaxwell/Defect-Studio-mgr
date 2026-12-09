# Plan 2026-12-09: VASP input editors (INCAR, KPOINTS) and a better code editor

User request (2026-12-09): an INCAR editor (most important), a KPOINTS editor, and a more sensible code editor for
adapting library scripts to specific needs. Implemented by hand on `task/122-vasp-input-editors`.

## 122 - PRIME RULE guard for in-place saves

The text editor saves into any file, including the INCAR of a finished calculation. A folder that holds VASP
outputs (OUTCAR, OSZICAR, vasprun.xml, non-empty CONTCAR) is a calculation: files in it are never overwritten
from the app. Saving there offers "Zapisz jako nowe obliczenie…" instead (new sibling folder, inputs copied).
The same rule applies to the INCAR/KPOINTS editors.

## 123 - INCAR editor

- Domain `Vasp/IncarDocument`: parse/serialize that keeps comments, order and `;`-joined lines; an untouched
  document round-trips byte for byte.
- `install/app/data/vasp/incar_tags.yaml`: tag database (type, default, allowed values, category, short Polish
  description). It ships with the app, and the user can extend it.
- Domain `Vasp/IncarValidation`: type and allowed-value checks, unknown tags, and consistency checks against the
  POSCAR next to it: MAGMOM count, LDAU array lengths, NSW/IBRION, ICHARG/ISTART needing files, HSE ALGO.
- Panel `Wejście VASP`: opened for a folder, or by double-clicking INCAR/KPOINTS in the tree.
  - INCAR tab: tags grouped by category with typed widgets, a description and default for each, and add-tag
    search over the database.
  - Presets: relax, SCF, DOS, HSE06, LOCPOT/FNV, NEB, phonon FD.
  - Problems list, highlighting of what changed against disk, and a raw text view.

## 124 - KPOINTS editor

- Domain `Vasp/KpointsFile`: automatic (length), Gamma/Monkhorst-Pack grid + shift, explicit list and line mode.
  The last two are kept as raw text.
- Grid helper from the POSCAR cell: N_i = max(1, ceil(|b_i| / spacing)), with a table for several spacings and
  the k-point count.

## 125 - code editor and script library

- Text editor:
  - tabs (several files);
  - toolbar: save / save as / find / replace / comment / whitespace / minimap;
  - Python syntax check on save (py_compile in a job), with a marker on the error line;
  - F5 run errors from a traceback mark the line too.
- Scripts panel:
  - "Dostosuj" copies a shipped script into the user library and opens it;
  - "Nowy skrypt" starts from `_template.py`;
  - "Otwórz folder biblioteki".

Not now: autocomplete beyond the editor's built-in support, a Python language server.
