"""
---
name: Zadanie - fonony (przemieszczenia skończone)
description: Przemieszczenia skończone w nowym folderze, INCAR bez relaksacji, run_computations z profilu serwera liczy je po kolei. Domyślnie stary dephonopy (generate_finite_displacements na starym puntukas); "Nowa wersja" = phonopy na puntukas_tools2 (disp-NNN/ + phonopy_disp.yaml).
category: Serwer
target: folder
params:
  - {name: server, type: server, label: "Serwer"}
  - {name: name, type: string, default: "phonons", label: "Nazwa folderu"}
  - {name: dim, type: string, default: "1 1 1", label: "Superkomórka (dim)"}
  - {name: distance, type: float, default: 0.01, min: 0.001, max: 0.1, label: "Przemieszczenie [Å]"}
  - {name: new_dephonopy, type: bool, default: false, label: "Nowa wersja (puntukas_tools2 + phonopy)"}
  - {name: nodes, type: int, default: 0, min: 0, max: 64, label: "Węzły (0 = z profilu)"}
  - {name: walltime, type: string, default: "", label: "Czas (pusty = z profilu)"}
outputs: [job folder]
---
Stara wersja szuka starego pakietu puntukas (puntukas_tools, bez puntukas.core) w zmiennej DS_OLD_PUNTUKAS albo
w Vendor/puntukas_tools i uruchamia dephonopy w osobnym procesie z tym pakietem na PYTHONPATH.
Po obliczeniach (nowa wersja): `phonopy -f disp-*/vasprun.xml` w folderze zadania.
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

import numpy as np

from _jobs import add_common_arguments, load_profile, new_job_dir, set_incar_tag, write_provenance, write_run_job

REPO = Path(__file__).resolve().parents[2]
OLD_PUNTUKAS_ENV = "DS_OLD_PUNTUKAS"

# Runs in a separate interpreter so `import puntukas` resolves to the old package (PYTHONPATH beats the editable
# puntukas_tools2 install). dephonopy master supports both puntukas generations; only the old one has the
# GenericCalculationInput.reset_structural_relaxation that generate_finite_displacements needs.
OLD_CODE = """
import sys
from pathlib import Path
import puntukas
if (Path(puntukas.__file__).parent / "core").is_dir():
    sys.exit("to nie jest stary puntukas: " + puntukas.__file__)
from dephonopy.displacements.displacements import generate_finite_displacements
generate_finite_displacements(sys.argv[1], sys.argv[2], dim=tuple(int(v) for v in sys.argv[3].split()),
                              distance=float(sys.argv[4]), calculator="vasp")
"""


def old_puntukas_root() -> Path | None:
    """Folder to put on PYTHONPATH: holds puntukas/ (old layout, no puntukas/core)."""
    for candidate in (os.environ.get(OLD_PUNTUKAS_ENV), REPO / "Vendor" / "puntukas_tools"):
        if not candidate:
            continue
        for root in (Path(candidate), Path(candidate) / "src"):
            package = root / "puntukas"
            if (package / "__init__.py").is_file() and not (package / "core").is_dir():
                return root
    return None


def generate_old(args, job: Path, old_root: Path) -> list[str]:
    env = dict(os.environ, PYTHONPATH=os.pathsep.join(filter(None, [str(old_root), os.environ.get("PYTHONPATH")])))
    done = subprocess.run([sys.executable, "-c", OLD_CODE, str(args.target), str(job), args.dim, str(args.distance)],
                          env=env)
    if done.returncode != 0:
        raise SystemExit(f"stary dephonopy zakończył się kodem {done.returncode}; częściowy wynik w {job}")
    names = sorted(p.name for p in job.iterdir() if p.is_dir() and (p / "INCAR").is_file())
    if (job / "run.job").is_file():
        (job / "run.job").rename(job / "run.dephonopy.job")  # dephonopy's own script; ours comes from the profile
    return names


def generate_new(args, job: Path, dim: list[int]) -> list[str]:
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
    phonon.save(str(job / "phonopy_disp.yaml"))
    for tag, value in {"NSW": 0, "IBRION": -1, "ISIF": None, "EDIFFG": None, "POTIM": None}.items():
        set_incar_tag(calc.incar, tag, value)
    names = []
    for index, cell in enumerate(phonon.supercells_with_displacements, start=1):
        names.append(f"disp-{index:03d}")
        calc.atoms = Atoms(symbols=list(cell.symbols), cell=cell.cell, scaled_positions=cell.scaled_positions)
        calc.write_input(str(job / names[-1]), potcar=False, comments=False)
    return names


def main() -> int:
    parser = argparse.ArgumentParser(description="Prepare finite-displacement phonon jobs.")
    add_common_arguments(parser)
    parser.add_argument("--dim", default="1 1 1")
    parser.add_argument("--distance", type=float, default=0.01)
    parser.add_argument("--new_dephonopy", action="store_true",
                        help="phonopy on puntukas_tools2 instead of old dephonopy")
    args = parser.parse_args()

    dim = [int(value) for value in args.dim.split()]
    if len(dim) != 3:
        raise SystemExit("dim: podaj trzy liczby, np. '1 1 1'")
    profile = load_profile(args.server)
    old_root = None
    if not args.new_dephonopy:
        old_root = old_puntukas_root()
        if old_root is None:
            print(f"Brak starego pakietu puntukas (puntukas_tools): ustaw {OLD_PUNTUKAS_ENV} albo sklonuj go do "
                  f"{REPO / 'Vendor' / 'puntukas_tools'}. Albo zaznacz 'Nowa wersja'.", file=sys.stderr)
            return 3

    job = new_job_dir(args.out, args.name or "phonons")
    names = generate_old(args, job, old_root) if old_root else generate_new(args, job, dim)
    if (args.target / "POTCAR").is_file():
        for name in names:
            if not (job / name / "POTCAR").is_file():
                shutil.copy2(args.target / "POTCAR", job / name / "POTCAR")
    else:
        print(f"uwaga: brak POTCAR w {args.target} - dodaj go do podfolderów przed wysłaniem", file=sys.stderr)
    if dim != [1, 1, 1]:
        print("uwaga: sprawdź KPOINTS - siatka komórki elementarnej jest za gęsta dla superkomórki", file=sys.stderr)

    run_lines = "\n".join(f'(cd "{name}" && {profile["vasp_command"]})' for name in names)
    write_run_job(job, profile, f"{args.target.name}-{job.name}", run_lines=run_lines,
                  nodes=args.nodes or None, walltime=args.walltime or None)
    write_provenance(job, "job_phonon_fd.py", vars(args), [args.target], profile)
    backend = "nowa wersja (phonopy)" if args.new_dephonopy else "stary dephonopy"
    print(f"Zapisano {job} [{backend}]: {len(names)} przemieszczeń, run_computations liczy je po kolei. "
          f"Prześlij folder na {profile['name']}.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
