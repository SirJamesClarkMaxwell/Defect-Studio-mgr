# Task 115: on-disk cache for WAVECAR band grids and CHGCAR/CHG components

Plan: `docs/work/project/plans/2026-12-08-scripts-cache-snb-neb.md` section 1 (C0 + C1).

## Goal

Loading the same orbital (spin, k-point, band) or the same CHGCAR/CHG component a second time must not read
WAVECAR/CHGCAR again and must not import puntukas: the real-space float32 grid is stored once in a user cache
and read back from it. "Load all orbitals from table" in the Electronic structure panel loads every missing
band in ONE Python process (one WAVECAR open, bands read one by one) instead of one process per band and spin.

## Design (fixed - do not redesign)

1. New module `scripts/python/examples/volumetric_cache.py` (stdlib + numpy only):
   - `cache_dir() -> Path`: env `DS_VOLUMETRIC_CACHE` if set, else `%LOCALAPPDATA%/DefectStudio/cache/volumetric`
     (fallback `~/.cache/defectstudio/volumetric` when LOCALAPPDATA is missing). Created on demand.
   - `make_key(source: str | Path, **params) -> str`: sha1 hex of resolved source path + file size +
     `st_mtime_ns` + `json.dumps(params, sort_keys=True)`. A changed source file gives a new key.
   - `lookup(key) -> tuple[Path, dict] | None`: returns (`<key>.bin` path, meta dict from `<key>.json`) when both
     exist and the .bin size equals `prod(meta["dims"]) * 4`; touches both files (mtime) on a hit; otherwise None.
   - `store(key, grid: np.ndarray, meta: dict) -> Path`: writes float32 C-order `<key>.bin` and `<key>.json`
     (meta + `"dims"`) via temp file + `os.replace` (atomic; a crash never leaves a half file under the final
     name), then calls `evict()`.
   - `evict(max_bytes=None)`: cap from env `DS_VOLUMETRIC_CACHE_MAX_GB` (default 20); while the total size of
     `*.bin` + `*.json` in the cache dir exceeds the cap, delete the oldest pair by mtime. Only files in
     `cache_dir()` with a 40-hex-char stem are ever deleted.
   - Any cache I/O error (read-only dir, disk full) must not fail the load: fall back to the uncached path and
     write a warning to stderr.
2. `scripts/python/examples/vasp_orbital_grid_load.py`: key = `make_key(<dir>/WAVECAR, kind="orbital",
   spin=ispin, kpoint=ikpt, band=band)`. On a hit print the payload with `"gridPath"` = the cached .bin,
   `"keepGrid": true`, `"cached": true` and the cached dims/cell/energy/occupation, WITHOUT importing puntukas
   (move the import into the miss path). On a miss compute as today, `store()`, and print the cached path with
   `"keepGrid": true` (if `store` failed: temp file + `"keepGrid": false` as today). Locate WAVECAR the same way
   `VaspOutput.from_directory` does for the key (plain `<dir>/WAVECAR`; if absent, keep today's behaviour and
   do not cache).
3. `scripts/python/examples/vasp_density_grid_load.py`: cache each `(file, component)` raw component grid
   (key `make_key(path, kind="density", component=component)`), meta = dims, cell, dV, atomCount. With a
   reference, both components come from the cache (or are computed and stored), the difference is written to a
   temp file with `"keepGrid": false` as today. Without a reference the cached .bin is returned with
   `"keepGrid": true`. Stats (integral, absIntegral, min, max) are computed from the grid in both cases (cheap).
   On a full hit puntukas is not imported.
4. New script `scripts/python/examples/vasp_orbital_grid_batch.py <dir> <ikpt> <spin:band>...`: for every pair,
   cache hit or compute + store (open `VaspOutput`/WAVECAR once, only when at least one pair misses). Prints ONE
   JSON line `{"grids": [{"spin", "band", "gridPath", "keepGrid", "dims", "cell", "energy", "occupation"} ...],
   "errors": [{"spin", "band", "message"} ...]}`. A failing pair (e.g. spin 1 of a non-spin-polarized WAVECAR)
   goes to `errors`, the rest still loads. Shares the per-pair code with `vasp_orbital_grid_load.py` (import the
   function, do not copy it).
5. C++ (ScientificRuntime):
   - `VaspOrbitalGridBridge.cpp`, `VaspDensityGridBridge.cpp`: delete the grid file after reading ONLY when the
     payload has no `"keepGrid": true` (missing key = delete, as today).
   - `VaspOrbitalGridBridge.hpp` gains exactly:
     ```cpp
     struct VaspOrbitalGridBatchItem
     {
         int spinChannel = 0;
         int bandIndex = 0;
         std::optional<VaspOrbitalGridData> data;
         std::string error;
     };
     [[nodiscard]] Result<std::vector<VaspOrbitalGridBatchItem>> LoadOrbitalGrids(
         const Path &calculationDirectory, int kpointIndex,
         const std::vector<std::pair<int, int>> &spinBandPairs) const;
     ```
     (whole-run failure = error Result; per-pair failure = item with `error` set and no `data`). Share the JSON
     item parsing with `LoadOrbitalGrid` (one helper in the .cpp, no copy).
   - New `VaspOrbitalGridBatchJob.{hpp,cpp}` next to `VaspOrbitalGridJob`, same shape (constructor takes dir,
     kpoint, pairs; `GetResult()` returns `const std::optional<std::vector<VaspOrbitalGridBatchItem>> &`).
6. Presentation: `ElectronicStructureSession::PrefetchAllOrbitals` submits ONE `VaspOrbitalGridBatchJob` for all
   missing keys (both spin channels, as today) instead of one job per key; while it runs those keys count as
   pending (the existing "Loading... (%d left)" text and per-row spinner keep working); on completion every item
   fills `state.gridCache` / `state.gridFetchErrors` exactly as `pollGridJobs` does for single jobs, including
   regenerating the isosurface of an active slot. Single clicks keep using `VaspOrbitalGridJob` (now a cache hit
   after a batch).

## Files to create or change

- create `scripts/python/examples/volumetric_cache.py`, `scripts/python/examples/vasp_orbital_grid_batch.py`
- change `scripts/python/examples/vasp_orbital_grid_load.py`, `scripts/python/examples/vasp_density_grid_load.py`
- create `scripts/python/tests/test_volumetric_cache.py`
- change `src/ScientificRuntime/Python/VaspOrbitalGridBridge.{hpp,cpp}`, `src/ScientificRuntime/Python/VaspDensityGridBridge.cpp`
- create `src/ScientificRuntime/Python/VaspOrbitalGridBatchJob.{hpp,cpp}`
- change `src/Presentation/Panels/ElectronicStructureSession.{hpp,cpp}` (and `ElectronicStructurePanel.cpp` only
  if the pending count needs it)
- create or extend one GoogleTest file under `tests/ScientificRuntime/` for the batch JSON parsing if a parsing
  helper is testable without Python (optional)

## Files that must NOT be touched

- Anything under `Vendor/` (puntukas_tools2 is a private repo - read it, never edit it).
- Every other file under `src/` - in particular all other `src/Presentation/Panels/*` files and all `ZoneScoped`
  instrumentation (task 116 runs in parallel on those files).
- `install/users/**`, `premake5.lua`, `.gitignore`.
- Calculation folders anywhere (`P:`, `O:`, `test-directory/**` source data): read only. The cache only ever
  writes and deletes inside `cache_dir()`.

## Acceptance criteria

1. `scripts/python/tests/test_volumetric_cache.py` (unittest, run with the repo `.venv` python) passes and covers:
   key changes when the source file mtime/size changes; store/lookup round trip (bytes equal); lookup rejects a
   truncated .bin; eviction deletes oldest pairs only and never a file with a non-40-hex stem; density load twice
   on a small CHGCAR written in a temp dir (puntukas `VolumetricFile`/`Chgcar` writer if available, else skip
   with a reason) gives identical payload numbers and the second run reports `"cached": true`. Use
   `DS_VOLUMETRIC_CACHE` pointing at a temp dir in every test.
2. If a WAVECAR exists under `test-directory/` (search; skip with a reason otherwise): orbital load twice, the
   second has `"cached": true` and identical grid bytes; batch script with two pairs returns two grids.
3. `DefectStudio.exe` and `DefectStudioTests.exe` build in Debug (I build and run the full suite myself after you;
   you may build, but if MSBuild cannot write `build/**/*.tlog` files - sandbox - do not fight it, report it).
4. Report: measured wall time of the orbital script first vs second call on the test WAVECAR (if found).

## Constraints

- Keep existing formatting in every file you touch: no blank-line removal, no joined `if` lines, no brace-style
  change; the diff is the semantic change only.
- Layers: ScientificRuntime has no ImGui; Presentation submits jobs through `JobSystem`, only the main thread
  writes `state.*`.
- `.cpp` files stay under ~500 lines (ElectronicStructureSession.cpp is ~700 already: put the new batch polling
  in a new `ElectronicStructureSessionGrids.cpp` if it grows, and regenerate projects).
- Regenerate projects with `scripts\Windows\GenerateProjects.bat` (env `DS_TOOLSET=msc-v143`) after adding a .cpp.
- Use PowerShell built-ins, not Git Bash tools (they crash in the sandbox).
- No new Python dependencies.
