# Report: task 119 - ShakeNBreak panel (read only) + generator script

Done by hand, 2026-12-08, branch `task/115-volumetric-cache-and-profiling`. Panel registered (menu Struktura,
`ShakeNBreak`).

## What

- Domain `src/Domain/Defects/ShakeNBreakResults.{hpp,cpp}` (pure, `ShakeNBreakResultsTests`, 5 tests):
  - `ParseRunName`: `Unperturbed`, `Rattled`, `Bond_Distortion_-30.0%[suffix]` (suffix kept, e.g. `_from_-1`);
  - `ParseChargeStateFolder`: `<defect>_<q>` with `0 / +1 / -2`;
  - `SortRuns`;
  - `Analyze`: ΔE vs Unperturbed in meV over converged runs only, lowest run, `lowersEnergy` above the
    threshold, mixed ISPIN.
- IO `src/IO/ShakeNBreakScan.{hpp,cpp}` (`ShakeNBreakScanTests`):
  - takes one charge-state folder or a folder of them;
  - reads each run through `VaspRunRecordIO::Read` (OUTCAR head/tail: TOTEN, finished, ionic convergence, ISPIN);
  - gives a status reason for unusable runs (no OUTCAR, not finished, relaxation not converged).
- Panel `ShakeNBreakPanel`:
  - folder plus `Skanuj` (job);
  - `Próg obniżenia` DragFloat, default 1 meV;
  - per defect: ImPlot of ΔE vs distortion, one line per charge, Rattled as a labelled cross at x = 0;
  - per charge: result line (green when a distortion beats Unperturbed), ISPIN warning, and a table where
    unconverged runs are greyed with the reason and the lowest run is highlighted;
  - `Pokaż w 3D` opens Unperturbed and the lowest structure in two windows (`OpenStructureRequested`);
  - `Kopiuj najniższą do nowego folderu…` creates a NEW `<picked>/<defect>_<q>_<distortion>/` with POSCAR (from
    CONTCAR) and INCAR/KPOINTS/POTCAR copied byte for byte, ready for `Zadanie - relaksacja`. It refuses an
    existing folder;
  - `Eksport TSV…` for all states.
- `scripts/library/snb_generate.py` (category ShakeNBreak):
  - runs `Distortions.from_structures(defect, bulk=bulk, bond_distortions?, stdev?)` and `apply_distortions()`;
  - output layout is `<name>/<defect>_<q>/<run>/`;
  - INCAR/KPOINTS come from the defect calculation through puntukas, and the POTCAR is copied. NELECT is set with
    `VaspInput.set_tot_charge(q)`, and IBRION=2/NSW=300/ISIF=2/EDIFFG=-0.01 are the same in every run;
  - `run.job` from the server profile in every run folder, plus `distortion_metadata.json` and `job.json`;
  - never calls `snb-run`;
  - atoms are grouped in the source POSCAR's species order, so the copied POTCAR stays valid;
  - without `shakenbreak` it exits with code 3 and a clear message, and writes nothing.
- `scripts/python/tests/test_snb_generate.py`: the missing-package test passes here; generation is skipped
  because shakenbreak is not installed.

## Deviations

- `Pokaż w 3D` only opens both structures; the per-atom difference is in the existing `Atoms Displacement` panel
  (not started automatically).
- Charges: ShakeNBreak decides which charge states it generates; `charges` filters them and warns about the
  requested ones it did not produce.
- The generator path is untested against real ShakeNBreak (not installed here). The output-dict handling accepts
  both the nested (`distortions`) and the flat layout.

## Click path

1. `ShakeNBreak` → folder with `<defect>_<q>/` → `Skanuj` → plot + tables.
2. A charge with a green line → `Pokaż w 3D` → two windows → `Kopiuj najniższą…` → project `snb/` folder.
3. Project Tree → RMB on the copied folder → `Uruchom skrypt…` → `Zadanie - relaksacja`.
