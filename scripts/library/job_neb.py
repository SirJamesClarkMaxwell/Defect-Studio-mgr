"""
---
name: Zadanie - NEB
description: Zadanie NEB (VTST) z folderu obrazów 00..NN z panelu Dyfuzja; INCAR z obliczenia końca, OUTCAR końców do 00/ i NN/.
category: Serwer
target: folder
params:
  - {name: server, type: server, label: "Serwer"}
  - {name: endpoint, type: folder, default: "", label: "Obliczenie końca (INCAR/KPOINTS/POTCAR)"}
  - {name: final_endpoint, type: folder, default: "", label: "Obliczenie drugiego końca (OUTCAR)"}
  - {name: name, type: string, default: "neb", label: "Nazwa folderu"}
  - {name: climb, type: bool, default: false, label: "LCLIMB (CI-NEB)"}
  - {name: spring, type: float, default: -5.0, min: -20.0, max: 0.0, label: "SPRING"}
  - {name: iopt, type: choice, default: "3", choices: ["0", "1", "2", "3", "7"], label: "IOPT"}
  - {name: nodes, type: int, default: 0, min: 0, max: 64, label: "Węzły (0 = z profilu)"}
  - {name: walltime, type: string, default: "", label: "Czas (pusty = z profilu)"}
outputs: [job folder]
---
Najpierw zwykły NEB (LCLIMB wyłączone), potem CI-NEB jako kontynuacja w nowym folderze.
"""
import argparse
import re
import shutil
import sys
from pathlib import Path

from _jobs import add_common_arguments, load_profile, new_job_dir, set_incar_tag, write_provenance, write_run_job


def main() -> int:
    parser = argparse.ArgumentParser(description="Prepare a VTST NEB job from an images folder.")
    add_common_arguments(parser)
    parser.add_argument("--endpoint", type=Path, required=True)
    parser.add_argument("--final_endpoint", type=Path)
    parser.add_argument("--climb", action="store_true")
    parser.add_argument("--spring", type=float, default=-5.0)
    parser.add_argument("--iopt", default="3")
    args = parser.parse_args()

    images = sorted(p for p in args.target.iterdir() if p.is_dir() and re.fullmatch(r"\d{2}", p.name))
    if len(images) < 3 or any(not (p / "POSCAR").is_file() for p in images):
        raise SystemExit(f"{args.target}: potrzebne podfoldery 00..NN z POSCAR (co najmniej 3)")
    profile = load_profile(args.server)
    job = new_job_dir(args.out, args.name or "neb")

    from puntukas.vasp import VaspInput
    calc = VaspInput.from_directory(str(args.endpoint), strict=False)
    for tag, value in {"IMAGES": len(images) - 2, "ICHAIN": 0, "SPRING": args.spring, "IBRION": 3, "POTIM": 0,
                       "IOPT": int(args.iopt), "LCLIMB": args.climb, "ISYM": 0, "EDIFFG": -0.03, "NSW": 500}.items():
        set_incar_tag(calc.incar, tag, value)
    calc.write_input(str(job), potcar=False, poscar=False, comments=False)
    if (args.endpoint / "POTCAR").is_file():
        shutil.copy2(args.endpoint / "POTCAR", job / "POTCAR")
    else:
        print(f"uwaga: brak POTCAR w {args.endpoint}", file=sys.stderr)
    for image in images:
        (job / image.name).mkdir()
        shutil.copy2(image / "POSCAR", job / image.name / "POSCAR")
    for endpoint, image in ((args.endpoint, images[0]), (args.final_endpoint, images[-1])):
        if endpoint is not None and (endpoint / "OUTCAR").is_file():
            shutil.copy2(endpoint / "OUTCAR", job / image.name / "OUTCAR")

    values_note = ""
    cores = (args.nodes or int(profile.get("default_nodes", 1))) * int(profile["cores_per_node"])
    if cores % (len(images) - 2):
        values_note = f" UWAGA: {cores} rdzeni nie dzieli się przez IMAGES={len(images) - 2}."
    write_run_job(job, profile, f"neb-{job.name}", nodes=args.nodes or None, walltime=args.walltime or None)
    write_provenance(job, "job_neb.py", vars(args), [args.target, args.endpoint, args.final_endpoint], profile)
    print(f"Zapisano {job}: IMAGES={len(images) - 2}, LCLIMB={args.climb}.{values_note}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
