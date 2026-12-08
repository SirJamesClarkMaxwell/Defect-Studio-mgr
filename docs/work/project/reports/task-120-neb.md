# Report: task 120 - Diffusion (NEB) panel

Done by hand, 2026-12-08, branch `task/115-volumetric-cache-and-profiling`. Panel registered (menu Struktura,
`Dyfuzja (NEB)`).

## What

- Domain `src/Domain/Diffusion/Neb.{hpp,cpp}` (pure, `DiffusionTests`, 8 tests):
  - `MinimumImage`: checks the 27 neighbours, so it is exact in skewed (hexagonal) cells;
  - `WrapIntoCell`;
  - `BuildNebProfile`: cumulative MIC distance of all atoms; ΔE vs 00; forward/backward barrier; highest image;
    gaps when an image has no energy;
  - `SampleCurveParameters`: Uniform; Clustered (inverse CDF of 1 + strength·gaussian; strength 0 = uniform);
    AtNodes; Manual. All modes are sorted, include both ends, and keep the ends fixed;
  - `InterpolateImages`: linear MIC, unwrapped;
  - `PlaceMigratingAtom`;
  - `NearestContact`: MIC distance and distance / (r_i + r_j);
  - `CheckEndpoints`: atom count, species, species order, cell.
- Python `scripts/python/examples/neb_images.py` (`test_neb_images.py`, 3 tests):
  - `read`: structures of `00..NN` through puntukas, CONTCAR when it is non-empty, else POSCAR;
  - `build`: ASE `idpp_interpolate` on the given images, not re-interpolated, with `FixAtoms` on the curve atoms;
    then `out/00..NN/POSCAR` in the start structure's atom order (no sorting) plus `neb_images.json`. The script
    refuses a non-empty output folder.
- Bridge + job `ScientificRuntime/Python/NebImagesBridge.{hpp,cpp}` (`NebImagesJob`): energies per image come from
  `VaspRunRecordIO::Read` (OUTCAR head/tail) on the worker thread.
- Panel `Presentation/Panels/DiffusionPanel{,Results,Generate}.cpp`:
  - `Wyniki`:
    - folder plus `Wczytaj` / `Skanuj ponownie`;
    - barrier text;
    - ImPlot profile (ΔE vs reaction coordinate, highest image marked, current image as a vertical line);
    - table, where a row click selects the image;
    - `Eksport TSV…` (`image, reaction_coordinate_A, energy_eV, dE_meV`);
    - slider plus `Odtwórz` and frames per second, which move the atoms of the chosen renderer window. This is the
      same mechanism as the phonon animation. The slider is disabled with the reason when the atom count differs.
      `Przywróć` restores the window.
  - `Generuj`:
    - start/end windows, with the validation message shown;
    - `Liniowo (MIC)` / `Wzdłuż krzywych`. In curve mode each path selected in the start window drives one atom:
      the atom bound to the path's first node, else the nearest atom; `DragInt` overrides it;
    - sampling Combo `Równomiernie / Zagęszczenie / W węzłach krzywej / Ręcznie`, with the note about the
      constant-spring NEB;
    - `IDPP`;
    - `Podgląd`: a table with the migrating atom position and the worst contact (red below 0.7). A row click shows
      that image in the start window;
    - output folder (default `<project>/neb/<start>-<end>-<N>img`) and `Zapisz obrazy`.
  - The ends of the curve images are always exactly the endpoint structures, and the curve drives only the
    interior images. A warning appears when the curve's end is more than 0.1 Å from the atom in the end structure.

## Deviations

- Endpoints are taken from two renderer windows, not from a project structure list: curve mode needs the start
  window anyway, and this avoids a second structure loader.
- `PoscarWriter` is not used: it sorts atoms by species and coordinates, which breaks the atom correspondence
  between images. The images are written by ASE in `neb_images.py`.
- No `Dopasuj kolejność` button yet. When the species order differs, the panel says so and the user fixes the
  POSCAR order. `SolveStructureComparison` needs CrystalStructure inputs and the scipy bridge; add the button when
  this case actually shows up.
- Preview in 3D = the start window's atoms are moved to the selected image (restorable), not a separate overlay.
- Endpoint energies: `job_neb.py` copies the endpoint OUTCARs into `00/` and `NN/` (VTST convention), so `Wyniki`
  reads them from there. There is no separate endpoint-calculation picker.

## Click path

1. Open the start and end structures in two windows; draw a path in the start window from the vacancy neighbour
   to the vacancy, bound to the atom; select it.
2. `Dyfuzja (NEB)` → `Generuj` → start/end windows → `Wzdłuż krzywych` → `Zagęszczenie` center 0.5, strength 4,
   IMAGES 7 → `Podgląd` → click rows (the atom follows the curve), check the contact column.
3. `Zapisz obrazy` → `neb/<...>/00..08/POSCAR` + `neb_images.json`.
4. Project Tree → RMB on that folder → `Uruchom skrypt…` → `Zadanie - NEB` (endpoint calculation as `endpoint`).
5. After the run: `Wyniki` → the folder → `Wczytaj` → profile, barriers, slider through the images.
