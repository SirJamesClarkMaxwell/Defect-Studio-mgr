"""
---
name: Zadanie - kontynuacja
description: Kontynuacja obliczenia w NOWYM folderze <nazwa>-continuation-N (CONTCAR jako POSCAR, te same INCAR/KPOINTS/POTCAR). Źródło tylko czytane.
category: Serwer
target: folder
params:
  - {name: server, type: server, label: "Serwer"}
  - {name: copy_wavecar, type: bool, default: false, label: "Kopiuj WAVECAR (ISTART=1)"}
  - {name: nodes, type: int, default: 0, min: 0, max: 64, label: "Węzły (0 = z profilu)"}
  - {name: walltime, type: string, default: "", label: "Czas (pusty = z profilu)"}
outputs: [job folder]
---
"""
import argparse
import shutil
import sys

from _jobs import add_common_arguments, load_profile, new_job_dir, prepare_from_calculation, write_provenance, write_run_job


def next_name(out, base: str) -> str:
    index = 1
    while (out / f"{base}-continuation-{index}").exists():
        index += 1
    return f"{base}-continuation-{index}"


def main() -> int:
    parser = argparse.ArgumentParser(description="Prepare a continuation of a VASP run in a new folder.")
    add_common_arguments(parser)
    parser.add_argument("--copy_wavecar", action="store_true")
    args = parser.parse_args()

    profile = load_profile(args.server)
    job = new_job_dir(args.out, args.name or next_name(args.out, args.target.name))
    updates = {}
    if args.copy_wavecar and (args.target / "WAVECAR").is_file():
        shutil.copy2(args.target / "WAVECAR", job / "WAVECAR")
        updates["ISTART"] = 1
    prepare_from_calculation(args.target, job, updates)
    write_run_job(job, profile, job.name, nodes=args.nodes or None, walltime=args.walltime or None)
    write_provenance(job, "job_continue.py", vars(args), [args.target], profile)
    print(f"Zapisano {job}. Prześlij folder na {profile['name']}.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
