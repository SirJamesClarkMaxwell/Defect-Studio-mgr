"""
---
name: Zadanie - SCF (WAVECAR / CHGCAR)
description: Nowy folder obliczenia SCF na zrelaksowanej strukturze (NSW=0) z wyborem plików do zapisania.
category: Serwer
target: folder
params:
  - {name: server, type: server, label: "Serwer"}
  - {name: name, type: string, default: "scf", label: "Nazwa folderu"}
  - {name: lwave, type: bool, default: true, label: "LWAVE (WAVECAR)"}
  - {name: lcharg, type: bool, default: true, label: "LCHARG (CHGCAR)"}
  - {name: lvhar, type: bool, default: false, label: "LVHAR (LOCPOT dla FNV)"}
  - {name: nodes, type: int, default: 0, min: 0, max: 64, label: "Węzły (0 = z profilu)"}
  - {name: walltime, type: string, default: "", label: "Czas (pusty = z profilu)"}
outputs: [job folder]
---
"""
import argparse
import sys

from _jobs import add_common_arguments, load_profile, new_job_dir, prepare_from_calculation, write_provenance, write_run_job


def main() -> int:
    parser = argparse.ArgumentParser(description="Prepare a VASP single-point (SCF) job folder.")
    add_common_arguments(parser)
    parser.add_argument("--lwave", action="store_true")
    parser.add_argument("--lcharg", action="store_true")
    parser.add_argument("--lvhar", action="store_true")
    args = parser.parse_args()

    profile = load_profile(args.server)
    job = new_job_dir(args.out, args.name or "scf")
    prepare_from_calculation(args.target, job, {"NSW": 0, "IBRION": -1, "ISIF": None, "EDIFFG": None,
                                                "LWAVE": args.lwave, "LCHARG": args.lcharg,
                                                "LVHAR": True if args.lvhar else None})
    write_run_job(job, profile, f"{args.target.name}-{job.name}", nodes=args.nodes or None, walltime=args.walltime or None)
    write_provenance(job, "job_scf.py", vars(args), [args.target], profile)
    print(f"Zapisano {job}. Prześlij folder na {profile['name']}.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
