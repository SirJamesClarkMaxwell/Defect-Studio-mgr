# Task 120: Diffusion (NEB) panel - read results, build images (linear / IDPP / scene curve)

Plan: `docs/work/project/plans/2026-12-08-scripts-cache-snb-neb.md` section 5 (D0, D1, D1b). D2/D3 later.

## Goal

A new `Dyfuzja (NEB)` panel with two tabs:
- `Wyniki`: pick a NEB folder (subfolders `00..NN`) → energy profile E(reaction coordinate), forward/backward
  barrier, table, TSV export for Origin, and an image slider/play that shows image k in the 3D view.
- `Generuj`: two endpoint structures from the project → N images by linear interpolation (MIC), IDPP, or along a
  scene curve (ScenePath) drawn by the user for the migrating atom, with non-uniform sampling → `00..NN/POSCAR` in
  a NEW folder inside the project (never next to the source calculations). INCAR/run.job come later from the job
  library (task 118, `job_neb.py`), not from this panel.

## Design (fixed)

### Domain (`src/Domain/Diffusion/`, pure, tested)
- `NebProfile BuildNebProfile(const std::vector<NebImage>&)`: `NebImage {int index; std::optional<double> energy;
  std::vector<glm::dvec3> cartesian; glm::dmat3 cell;}`; reaction coordinate = cumulative sum over images of the
  MIC-wrapped Euclidean distance of all atoms between consecutive images (sqrt of sum of squared displacements,
  Å); energies relative to image 00 (meV and eV); barrier forward = max − E(00), backward = max − E(NN); index of
  the highest image; missing energies are kept as gaps (endpoints often have no OUTCAR - the UI lets the user pick
  an endpoint calculation folder to take its TOTEN from).
- `std::vector<double> SampleCurveParameters(SamplingMode, int imageCount, ...)` returns normalized arc-length
  positions in [0,1] including both ends: `Uniform`; `Clustered {double center; double strength}` (density peaks at
  `center`, strength 0 = uniform; monotone, ends fixed - e.g. inverse of a CDF of 1 + strength·gaussian); `AtNodes`
  (the curve's node arc lengths, imageCount ignored); `Manual {std::vector<double>}` (sorted, clamped).
- `std::vector<std::vector<glm::dvec3>> InterpolateImages(start, end, cell, count)` linear with MIC (displacement
  wrapped to the nearest image) and `PlaceMigratingAtom(images, atomIndex, std::vector<glm::dvec3> curvePoints)`.
  Unwrapped positions are kept for preview; wrapping into the cell happens only when writing POSCAR.
- `NearestContact(image, atomIndex, cell, radii) -> {otherIndex, distance, ratio}` (ratio = distance / (r_i+r_j)
  with covalent radii the app already has; warning threshold 0.7).
- Validation: same atom count and same species order in both endpoints, same cell (tolerance 1e-3 Å); if the
  species multiset matches but order differs, offer `Dopasuj kolejność` using the existing
  `SolveStructureComparison` (ScientificRuntime) to permute the end structure.

### Curve (D1b)
- In `Generuj`, mode `Krzywa`: the user selects a ScenePath in the renderer window showing the START structure.
  Migrating atom = `binding.atomIndex` of the path's first node if bound, else the atom nearest to the first node
  (show which, editable as a DragInt atom index). Curve points are obtained with `ResolveNodePositions` +
  `CumulativeLengths` + `SegmentParamAtLength` + `EvaluateSegment` (`src/Renderer/Path/PathEvaluator.hpp`,
  `PathBindingResolver.hpp`), at the arc-length fractions from `SampleCurveParameters`. Warn when the curve's last
  point is > 0.1 Å from the migrating atom's position in the END structure (MIC).
- Several selected paths = several migrating atoms (each path its own atom); all use the same parameters.
- Other atoms: linear MIC interpolation between endpoints. Option `IDPP dla reszty` (Python, below) with the
  migrating atoms fixed.
- Sampling UI: Combo `Równomiernie / Zagęszczenie / W węzłach / Ręcznie`; for Zagęszczenie DragFloat center
  (0-1) + strength; for Ręcznie a list of DragFloat positions with `+`/`-`. A note under non-uniform modes:
  `NEB ze stałą sprężyną wyrównuje odstępy - rozkład startowy zmieni się w trakcie obliczeń.`
- Preview: list of images with the migrating atom position, nearest contact and ratio (red when < 0.7), and a
  preview in the 3D view if an existing overlay/marker mechanism lets Presentation draw extra points in a renderer
  window (search first: scene markers, ghost atoms, path decorations). If none exists, the table only - document it.

### IDPP (Python)
- `scripts/python/examples/neb_idpp.py <request.json>`: ASE `NEB(images).interpolate('idpp', mic=True)` (or
  `idpp_interpolate`) with `FixAtoms` on the migrating atoms when given; input/output JSON with cartesian
  positions; result on stdout as one JSON line (same contract style as other bridges). Bridge class
  `NebIdppBridge` + job in `src/ScientificRuntime/Python/`.

### Reading results (D0)
- Subfolders matching `^\d{2}$`; per image: structure CONTCAR (else POSCAR) through the existing VASP structure
  loader the app uses, energy from OUTCAR through `ParseOutcar` (`src/IO/VaspRunRecordIO.hpp`) on a worker job
  (P: is a network mount - no per-frame filesystem calls; scan once, `Skanuj ponownie` button).
- Plot: ImPlot line + markers like `CalculationSummaryPanelPlots.cpp:87-94`; x = reaction coordinate (Å), y = ΔE
  (meV); highest image highlighted; barrier text. TSV export (`image, reaction_coordinate_A, energy_eV,
  dE_meV`) the same way the energetics panel writes TSV.
- Image slider + play: show image k in the 3D view using the same mechanism `PhononPanelSession::StartAnimation`
  (`PhononPanelSessionModeVector.cpp:164`) uses to move atoms in a renderer window; the structure open in the
  window must be one of the images/endpoints (same atom count) - otherwise the slider is disabled with the reason.

### Writing images
- `Zapisz obrazy…` → folder picker inside the project (default `<project>/neb/<start>-<end>-<N>img/`); refuse an
  existing non-empty folder; `00..NN/POSCAR` via `PoscarWriter::Write` (wrapped positions); `neb_images.json`
  provenance (endpoints, mode, sampling parameters, migrating atoms, curve id).

## Files to create or change

- create `src/Domain/Diffusion/*.{hpp,cpp}`, `src/Presentation/Panels/DiffusionPanel*.{hpp,cpp}` (split per tab,
  each < ~450 lines), `src/ScientificRuntime/Python/NebIdppBridge.{hpp,cpp}` (+ job),
  `scripts/python/examples/neb_idpp.py`, `tests/Domain/DiffusionTests.cpp`,
  `scripts/python/tests/test_neb_idpp.py`, `docs/work/project/reports/task-120-neb.md`
- Do NOT register the panel yourself: `src/Presentation/EditorLayerPanels.cpp` is being edited by task 117 in
  parallel. Put the exact `registerPanel<DiffusionPanel>(...)` line (and any include) in your report; I add it.

## Files that must NOT be touched

- `src/Presentation/EditorLayerPanels.cpp`, `ProjectTreePanel*`, `TextEditorPanel*`, `ScriptsPanel*`,
  `src/Domain/Scripts/**`, `src/IO/ScriptManifestIO*`, `scripts/library/**` (task 117 in parallel).
- `src/Renderer/Path/**` (read and call only), `Vendor/**`, `install/users/**`, `premake5.lua`.
- Calculation folders: read only.

## Acceptance criteria

1. GoogleTest `DiffusionTests`: profile (coordinates, barriers, gaps), MIC interpolation across the cell boundary,
   each sampling mode (ends fixed, monotone, Clustered denser near center, strength 0 = uniform), curve placement,
   contact ratio, endpoint validation errors.
2. `test_neb_idpp.py`: 3-image IDPP on a small periodic cell; fixed atom stays on its given positions (skip with a
   reason if ASE is missing).
3. Debug build of both exes compiles with the panel not yet registered.

## Constraints

- Layers: Domain pure; IO parsing only; Presentation submits jobs; main thread commits state; no exceptions in
  render paths. Reading a ScenePath from Presentation goes through the accessor other panels use
  (`windowState.paths->Store()`, see `SceneOutlinerRender.cpp:32`).
- UI rules: disabled buttons say why (tooltip), project-relative paths, DragFloat/DragInt, Polish strings.
- Keep existing formatting in touched files; `.cpp` < ~500 lines; regenerate projects after adding files
  (`scripts\Windows\GenerateProjects.bat`, `DS_TOOLSET=msc-v143`); PowerShell built-ins, not Git Bash tools.
