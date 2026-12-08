"""
---
name: Zadanie - fonony (przemieszczenia skończone)
description: Przemieszczenia phonopy w nowym folderze (disp-NNN/ + phonopy_disp.yaml), INCAR bez relaksacji, run.job z profilu serwera liczy je po kolei.
category: Serwer
target: folder
params:
  - {name: server, type: server, label: "Serwer"}
  - {name: name, type: string, default: "phonons", label: "Nazwa folderu"}
  - {name: dim, type: string, default: "1 1 1", label: "Superkomórka (dim)"}
  - {name: distance, type: float, default: 0.01, min: 0.001, max: 0.1, label: "Przemieszczenie [Å]"}
  - {name: nodes, type: int, default: 0, min: 0, max: 64, label: "Węzły (0 = z profilu)"}
  - {name: walltime, type: string, default: "", label: "Czas (pusty = z profilu)"}
outputs: [job folder]
---
Po obliczeniach: `phonopy -f disp-*/vasprun.xml` w folderze zadania.
"""
import argparse
import shutil
import sys

import numpy as np

from _jobs import add_common_arguments, load_profile, new_job_dir, set_incar_tag, write_provenance, write_run_job


def main() -> int:
    parser = argparse.ArgumentParser(description="Prepare finite-displacement phonon jobs (phonopy).")
    add_common_arguments(parser)
    parser.add_argument("--dim", default="1 1 1")
    parser.add_argument("--distance", type=float, default=0.01)
    args = parser.parse_args()

    dim = [int(value) for value in args.dim.split()]
    if len(dim) != 3:
        raise SystemExit("dim: podaj trzy liczby, np. '1 1 1'")
    profile = load_profile(args.server)

    # ponytail: dephonopy.generate_finite_displacements does not run against the puntukas rewrite
    # (VaspInput lost reset_structural_relaxation); phonopy directly is what it wraps. Switch back once fixed.
    from phonopy import Phonopy
    from phonopy.structure.atoms import PhonopyAtoms
    from puntukas.core import Atoms
    from puntukas.vasp import VaspInput

    calc = VaspInput.from_directory(str(args.target), use_contcar=(args.target / "CONTCAR").is_file(), strict=False)
    unit = calc.atoms
    phonon = Phonopy(PhonopyAtoms(symbols=list(unit.symbols), cell=np.asarray(unit.cell),
                                  scaled_positions=np.asarray(unit.scaled_positions)),
                     supercell_matrix=np.diag(dim))
    phonon.generate_displacements(distance=args.distance, is_plusminus="auto")

    job = new_job_dir(args.out, args.name or "phonons")
    phonon.save(str(job / "phonopy_disp.yaml"))
    for tag, value in {"NSW": 0, "IBRION": -1, "ISIF": None, "EDIFFG": None, "POTIM": None}.items():
        set_incar_tag(calc.incar, tag, value)
    names = []
    for index, cell in enumerate(phonon.supercells_with_displacements, start=1):
        names.append(f"disp-{index:03d}")
        calc.atoms = Atoms(symbols=list(cell.symbols), cell=cell.cell, scaled_positions=cell.scaled_positions)
        calc.write_input(str(job / names[-1]), potcar=False, comments=False)
        if (args.target / "POTCAR").is_file():
            shutil.copy2(args.target / "POTCAR", job / names[-1] / "POTCAR")
    if not (args.target / "POTCAR").is_file():
        print(f"uwaga: brak POTCAR w {args.target} - dodaj go do disp-*/ przed wysłaniem", file=sys.stderr)
    if dim != [1, 1, 1]:
        print("uwaga: KPOINTS skopiowane z komórki elementarnej - zmniejsz siatkę dla superkomórki", file=sys.stderr)

    run_lines = "\n".join(f'(cd "{name}" && {profile["vasp_command"]})' for name in names)
    write_run_job(job, profile, f"{args.target.name}-{job.name}", run_lines=run_lines,
                  nodes=args.nodes or None, walltime=args.walltime or None)
    write_provenance(job, "job_phonon_fd.py", vars(args), [args.target], profile)
    print(f"Zapisano {job}: {len(names)} przemieszczeń, run.job liczy je po kolei. Prześlij folder na {profile['name']}.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
