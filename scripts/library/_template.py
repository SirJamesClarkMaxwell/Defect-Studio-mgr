"""
---
name: Nowy skrypt
description: Opis, co skrypt robi. Pokazywany w panelu Skrypty.
category: Moje
target: folder            # folder | file | none - na czym działa (--target)
params:
  - {name: pattern, type: string, default: "OUTCAR", label: "Plik"}
  - {name: max_depth, type: int, default: 3, min: 1, max: 20, label: "Głębokość"}
  - {name: verbose, type: bool, default: false, label: "Szczegóły"}
outputs: [tsv]
---
Skrypt biblioteki DefectStudio. Aplikacja uruchamia go jako:
    python <skrypt> --target <folder> --out <folder wyników> --<param> <wartość> ...
Zapisuj wyniki tylko do --out (nowy folder w projekcie); --target jest tylko do odczytu.
"""
import argparse
import sys
from pathlib import Path


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")  # the Scripts panel reads the log as UTF-8

    parser = argparse.ArgumentParser(description=__doc__.split("---")[2].strip().splitlines()[0])
    parser.add_argument("--target", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--pattern", default="OUTCAR")
    parser.add_argument("--max_depth", type=int, default=3)
    parser.add_argument("--verbose", action="store_true")
    args = parser.parse_args()

    found = [p for p in args.target.rglob(args.pattern)
             if len(p.relative_to(args.target).parts) <= args.max_depth]
    (args.out / "files.tsv").write_text("path\n" + "".join(f"{p}\n" for p in found), encoding="utf-8")
    print(f"{len(found)} plików {args.pattern} -> {args.out / 'files.tsv'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
