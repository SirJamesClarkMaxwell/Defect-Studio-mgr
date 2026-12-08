# Task 118: job / run_computations library per server and function

Plan: `docs/work/project/plans/2026-12-08-scripts-cache-snb-neb.md` section 3 (S2). Depends on task 117
(script library, manifest, `Skrypty` panel).

## Goal

Preparing a cluster job folder for a common computation is one library script run from `Skrypty`: pick a server
profile, a function (relaxation, SCF with WAVECAR/CHGCAR, phonon finite displacements, continuation), the source
calculation/structure and a few parameters → a new, portable job folder in the project's `scripts_output` that the
user uploads. The app still never connects to a server and never submits a job.

## Design (fixed)

- Server profiles (user assets, gitignored): `install/users/<u>/scripts/servers/<name>.yaml` +
  `<name>.job.tmpl`. YAML: `name, scheduler (slurm|pbs), partition, account, modules (list), vasp_command,
  cores_per_node, default_nodes, default_walltime, extra (map)`. The template is the batch header + run lines with
  `{{key}}` placeholders (profile keys + `job_name, nodes, walltime, cores, vasp_command, modules_block`).
  Repo ships ONE neutral example under `scripts/library/servers_example/` (`generic-slurm.yaml`,
  `generic-slurm.job.tmpl`) - no real cluster names, accounts or paths. Existing
  `install/users/default/scripts/server_templates/` (phonon HR, task 113d) stays as it is and keeps working.
- Manifest param type `server` (added to task 117's manifest): a Combo of the profile names found in the user's
  `servers/` folder (empty → the example folder, with a tooltip saying so); passed to the script as the profile
  YAML path.
- Shared helper `scripts/library/_jobs.py`: load profile, render template (`{{key}}` only, unknown key = error
  naming it), write job folder (new folder only; refuse when it exists), write `job.json` provenance (script,
  params, source paths, profile name, time). INCAR/KPOINTS/POSCAR/POTCAR via puntukas (CLAUDE.md library rule;
  POTCAR through the existing puntukas POTCAR path / `install/users/default/scripts/write_potcar.py` logic, do not
  re-implement).
- Library scripts (category `Serwer`): `job_relax.py` (from a structure file or a calculation folder's CONTCAR;
  ISIF/IBRION/EDIFFG/ENCUT/KPOINTS params), `job_scf.py` (from a relaxed folder; LWAVE/LCHARG/LVHAR switches),
  `job_continue.py` (copy INCAR/KPOINTS/POTCAR, CONTCAR→POSCAR, into `<name>-continuation-N` naming, never into the
  source), `job_phonon_fd.py` (phonopy displacements through dephonopy/phonopy, one subfolder per displacement +
  one array/loop job script), `job_neb.py` (target = an images folder written by the Diffusion panel, task 120:
  `00..NN/POSCAR`; copies them into a new job folder, INCAR from an endpoint calculation + `IMAGES=NN-1`,
  `ICHAIN=0`, `SPRING=-5`, `IBRION=3`, `POTIM=0`, `IOPT`, `LCLIMB` param (default false = plain NEB first),
  `ISYM=0`; endpoint OUTCARs copied into `00/` and `NN/` when given; warns when cores are not a multiple of
  images).
- Each script prints a short summary (folders written, what to upload) on stdout; `Skrypty` shows it.

## Files to create or change

- create `scripts/library/_jobs.py`, `scripts/library/job_relax.py`, `job_scf.py`, `job_continue.py`,
  `job_phonon_fd.py`, `scripts/library/servers_example/generic-slurm.{yaml,job.tmpl}`,
  `scripts/python/tests/test_job_library.py`
- change `src/Domain/Scripts/ScriptManifest.*`, `src/IO/ScriptManifestIO.*`, `src/Presentation/Panels/ScriptsPanel*`
  (param type `server` only), the matching tests, `.gitignore` (`install/users/*/scripts/servers/`)
- `docs/work/project/reports/task-118-job-library.md`

## Files that must NOT be touched

- `install/users/**` (user assets - never read into the repo, never written), `Vendor/**`, `premake5.lua`.
- `server_job.py`, `ServerJob*`, phonon panels.
- Calculation folders: read only.

## Acceptance criteria

1. Python tests: render with the example profile (all placeholders filled, unknown placeholder error), refuse an
   existing output folder, `job_relax.py` on a copied small calculation from `test-directory` writes INCAR, KPOINTS,
   POSCAR, POTCAR (skip POTCAR with a reason when no pseudopotential dir is configured), run.job, job.json.
2. GoogleTest for the `server` param type (parse + argument build).
3. Debug build of both exes.

## Constraints

As task 117 (layers, formatting, PowerShell, file size, regenerate projects).
