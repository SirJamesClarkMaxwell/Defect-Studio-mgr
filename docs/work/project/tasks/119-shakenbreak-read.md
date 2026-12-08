# Task 119: ShakeNBreak results panel (read only) + generator script

Plan: `docs/work/project/plans/2026-12-08-scripts-cache-snb-neb.md` section 4 (N0, N1). Runs after task 118
(job library) because the generator is a library script using `_jobs.py`.

## Goal

- N0: a `ShakeNBreak` panel reads a ShakeNBreak folder tree (`<defect>_<q>/{Unperturbed, Rattled,
  Bond_Distortion_<x>%, ...}/`, optional `distortion_metadata.json`) and shows, per defect and charge, ΔE vs
  bond distortion relative to Unperturbed (meV), marks distortions that lower the energy by more than a threshold
  (DragFloat, default 1 meV), a table, TSV export, and `Pokaż w 3D` (Unperturbed vs lowest, through the existing
  open-structure request and structure comparison). `Kopiuj najniższą do nowego folderu…` writes the lowest
  CONTCAR as POSCAR into a NEW folder in the project (never next to the source), ready for `job_relax.py`.
- N1: library script `scripts/library/snb_generate.py` (category `ShakeNBreak`, needs `shakenbreak` installed -
  when missing it exits with a clear message; the app does not install it): relaxed defect + bulk + charges +
  distortion list + rattle std → ShakeNBreak `Distortions` API → our folder layout, INCAR/KPOINTS/POTCAR through
  `_jobs.py`/puntukas (identical settings in every distortion), `run.job` from the chosen server profile in every
  subfolder. Never calls `snb-run` (it submits jobs itself).

## Design notes

- Energies: OUTCAR via `ParseOutcar` (`src/IO/VaspRunRecordIO.hpp`) on a worker job; not converged runs shown
  greyed with the reason; compare energies only within one defect+charge; warn when ISPIN differs between
  distortions of one charge (INCAR read the same way the calculation catalogue does).
- Plot: ImPlot line + markers per charge (like `CalculationSummaryPanelPlots.cpp:87-94`), x = distortion (%),
  Rattled/Unperturbed as separate labelled points at x = 0.
- Domain: `src/Domain/Defects/ShakeNBreakResults.{hpp,cpp}` (pure: folder-name parsing
  `Bond_Distortion_-30.0%` → -30.0, grouping, ΔE, lowest, threshold flag) with tests.

## Files to create or change

- create `src/Domain/Defects/ShakeNBreakResults.{hpp,cpp}`, `src/IO/ShakeNBreakScan.{hpp,cpp}` (folder scan +
  OUTCAR read, no domain logic), `src/Presentation/Panels/ShakeNBreakPanel*.{hpp,cpp}`,
  `tests/Domain/ShakeNBreakResultsTests.cpp`, `scripts/library/snb_generate.py`,
  `scripts/python/tests/test_snb_generate.py` (skip when shakenbreak missing), report
  `docs/work/project/reports/task-119-shakenbreak.md`
- register the panel in `src/Presentation/EditorLayerPanels.cpp` (one line)

## Files that must NOT be touched

`Vendor/**`, `install/users/**`, `premake5.lua`, other panels, calculation folders (read only).

## Acceptance criteria

1. GoogleTest: name parsing (negative/positive/decimal distortions, Rattled, Unperturbed, unknown names skipped),
   ΔE and lowest, threshold flag, mixed ISPIN warning.
2. Debug build of both exes; Python test passes or skips with the reason.

## Constraints

As task 120 (layers, UI rules, formatting, file size, regenerate projects, PowerShell).
