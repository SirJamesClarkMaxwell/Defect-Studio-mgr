"""
---
name: Seria - zbieżność AEXX
description: SCF HSE z różnymi udziałami wymiany AEXX (parametr mieszania) z obliczenia źródłowego - do dopasowania przerwy. HSE - LHFCALC, HFSCREEN 0.2, ALGO Normal, PRECFOCK do wyboru. Każdy punkt ma run_computations, seria submit_all.sh i run_series. Nic nie wysyła.
category: Serie
target: folder
params:
  - {name: server, type: server, label: "Serwer"}
  - {name: values, type: string, default: "0.20 0.25 0.30 0.35 0.40", label: "Wartości AEXX"}
  - {name: precfock, type: choice, default: "Fast", choices: ["Fast", "Normal"], label: "PRECFOCK"}
  - {name: hfscreen, type: float, default: 0.2, min: 0.0, max: 1.0, label: "HFSCREEN (0.2 = HSE06)"}
  - {name: name, type: string, default: "aexx", label: "Nazwa folderu serii"}
  - {name: nodes, type: int, default: 0, min: 0, max: 64, label: "Węzły (0 = z profilu)"}
  - {name: walltime, type: string, default: "", label: "Czas (pusty = z profilu)"}
outputs: [series]
---
Punkt pojedynczy (NSW 0, IBRION -1) w strukturze źródłowej (CONTCAR, jeśli jest). Przerwa z każdego punktu w panelu
Serie (po zebraniu wyników), z linią przerwy docelowej (np. eksperymentalnej).
"""
import argparse
import sys

from _jobs import add_common_arguments, load_profile, new_job_dir, set_incar_tag
from _series import load_source, read_markers, summary, write_point, write_series


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate an AEXX (exact-exchange fraction) series.")
    add_common_arguments(parser)
    parser.add_argument("--values", default="0.20 0.25 0.30 0.35 0.40")
    parser.add_argument("--precfock", default="Fast")
    parser.add_argument("--hfscreen", type=float, default=0.2)
    args = parser.parse_args()
    values = sorted({round(float(value), 4) for value in args.values.split()})
    if not values or any(not 0.0 <= value <= 1.0 for value in values):
        print("AEXX musi być w [0, 1].", file=sys.stderr)
        return 2

    profile = load_profile(args.server)
    source = load_source(args.target)
    series = new_job_dir(args.out, args.name or "aexx")
    points = []
    for aexx in values:
        name = f"aexx_{aexx:.3f}"
        calc = source.copy()
        tags = {"LHFCALC": True, "HFSCREEN": args.hfscreen, "AEXX": aexx, "ALGO": "Normal", "PRECFOCK": args.precfock,
                "NSW": 0, "IBRION": -1, "LWAVE": False, "LCHARG": False}
        for tag, value in tags.items():
            set_incar_tag(calc.incar, tag, value)
        write_point(calc, series / name, args.target, {**read_markers(args.target), "typ": "aexx_convergence"})
        points.append({"name": name, "value": aexx})

    write_series(series, kind="aexx", parameter="AEXX", unit="", points=points, profile=profile,
                 job_prefix=args.target.name + "-aexx", script="series_aexx.py", params=vars(args), sources=[args.target],
                 nodes=args.nodes or None, walltime=args.walltime or None)
    print(summary(series, points, profile))
    return 0


if __name__ == "__main__":
    sys.exit(main())
