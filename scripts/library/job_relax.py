"""
---
name: Zadanie - relaksacja
description: Nowy folder zadania relaksacji z obliczenia źródłowego (CONTCAR jako POSCAR, ten sam POTCAR). Nic nie wysyła.
category: Serwer
target: folder
params:
  - {name: server, type: server, label: "Serwer"}
  - {name: name, type: string, default: "relax", label: "Nazwa folderu"}
  - {name: isif, type: choice, default: "2", choices: ["2", "3"], label: "ISIF"}
  - {name: ibrion, type: choice, default: "2", choices: ["1", "2", "3"], label: "IBRION"}
  - {name: nsw, type: int, default: 200, min: 1, max: 2000, label: "NSW"}
  - {name: ediffg, type: float, default: -0.01, min: -1.0, max: 0.0, label: "EDIFFG"}
  - {name: nodes, type: int, default: 0, min: 0, max: 64, label: "Węzły (0 = z profilu)"}
  - {name: walltime, type: string, default: "", label: "Czas (pusty = z profilu)"}
outputs: [job folder]
---
"""
import argparse
import sys

from _jobs import add_common_arguments, load_profile, new_job_dir, prepare_from_calculation, write_provenance, write_run_job


def main() -> int:
    parser = argparse.ArgumentParser(description="Prepare a VASP relaxation job folder.")
    add_common_arguments(parser)
    parser.add_argument("--isif", default="2")
    parser.add_argument("--ibrion", default="2")
    parser.add_argument("--nsw", type=int, default=200)
    parser.add_argument("--ediffg", type=float, default=-0.01)
    args = parser.parse_args()

    profile = load_profile(args.server)
    job = new_job_dir(args.out, args.name or "relax")
    prepare_from_calculation(args.target, job, {"IBRION": int(args.ibrion), "ISIF": int(args.isif),
                                                "NSW": args.nsw, "EDIFFG": args.ediffg})
    write_run_job(job, profile, f"{args.target.name}-{job.name}", nodes=args.nodes or None, walltime=args.walltime or None)
    write_provenance(job, "job_relax.py", vars(args), [args.target], profile)
    print(f"Zapisano {job} (INCAR, KPOINTS, POSCAR, POTCAR, run_computations). Prześlij folder na {profile['name']}.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
