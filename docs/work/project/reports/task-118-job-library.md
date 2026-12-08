# Report: task 118 - cluster-job library per server

Done by hand, 2026-12-08, branch `task/115-volumetric-cache-and-profiling`.

## What

- Server profile = `<name>.yaml` + `<name>.job.tmpl` in `install/users/default/scripts/servers/` (user asset,
  gitignored). The repo ships only a neutral example in `scripts/library/servers_example/generic-slurm.*`.
  The template uses `{{key}}` placeholders (profile keys + `job_name`, `nodes`, `cores`, `walltime`,
  `modules_block`, `run_lines`); an unknown placeholder is an error, not an empty string.
- New manifest param type `server` (C++ `IsKnownScriptParamType`, `ScriptsPanel`): Combo of the user's profiles,
  falling back to the repo examples with a tooltip saying where to copy them. The value passed to the script is
  the `.yaml` path. `Uruchom` is disabled with the reason when no profile exists.
- `scripts/library/_jobs.py` (helper, no manifest): `load_profile`, `render`, `write_run_job`, `new_job_dir`
  (refuses an existing folder), `write_provenance` (`job.json`), `prepare_from_calculation` (INCAR/KPOINTS/POSCAR
  through puntukas `VaspInput`, CONTCAR as POSCAR, POTCAR copied byte for byte), `set_incar_tag` (tags puntukas
  does not know, the VTST `ICHAIN/IOPT/LCLIMB`, go to `incar.extras`, which puntukas writes back verbatim).
- Scripts, category `Serwer`, each writes ONE new folder under the run's output folder and never submits:
  - `job_relax.py`: ISIF/IBRION/NSW/EDIFFG;
  - `job_scf.py`: NSW=0, LWAVE/LCHARG/LVHAR;
  - `job_continue.py`: `<name>-continuation-N`, optional WAVECAR + ISTART=1;
  - `job_phonon_fd.py`: phonopy displacements `disp-NNN/` + `phonopy_disp.yaml`, NSW=0, one `run.job` that
    loops over all displacements;
  - `job_neb.py`: images `00..NN` from the Diffusion panel output, INCAR from the endpoint calculation with
    IMAGES/ICHAIN=0/SPRING/IBRION=3/POTIM=0/IOPT/LCLIMB/ISYM=0, endpoint OUTCARs copied to `00/` and `NN/`, and a
    warning when the core count does not divide by IMAGES.
- Tests: `scripts/python/tests/test_job_library.py`, 7 tests. They run every script on a real Ge calculation from
  `test-directory` and check that the source folder's mtimes are unchanged. Also GoogleTest
  `ScriptManifestIOTests.EveryShippedLibraryScriptParses`, which parses all of `scripts/library` with a `server`
  param present.

## Deviations

- `dephonopy.generate_finite_displacements` does not run with the puntukas rewrite: `VaspInput` has no
  `reset_structural_relaxation`, and dephonopy's `isinstance` dispatch misses the new class. `job_phonon_fd.py`
  therefore calls phonopy directly, which is what dephonopy wraps, and the code carries a `ponytail:` comment to switch back.
  The output is standard phonopy (`phonopy -f disp-*/vasprun.xml`), not `dephonopy_disp.yaml`.
- For `dim != 1 1 1` the unit-cell KPOINTS are copied with a warning; the user scales the mesh by hand.

## Click path

1. Copy `scripts/library/servers_example/generic-slurm.*` to `install/users/default/scripts/servers/`, edit them.
2. Project Tree → RMB on a relaxed calculation → `Uruchom skrypt…` → `Zadanie - SCF` → server Combo shows the
   profile → `Uruchom` → `Otwórz folder wyników` → `scf/` with INCAR, KPOINTS, POSCAR, POTCAR, run.job, job.json.
3. Same with `Zadanie - fonony`: `phonons/disp-001…`, one `run.job`.
