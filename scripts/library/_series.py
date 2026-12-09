"""Shared helpers of the series generators (task 127). No manifest: not listed in the Scripts panel.

A series is one folder holding one flat folder per point (INCAR, KPOINTS, POSCAR, POTCAR, run_computations) plus:
  series.json    what the series scans (kind, parameter, unit, points) - read by the app's "Serie" panel
  submit_all.sh  submits every unfinished point as its own job (sbatch / qsub, from the server profile)
  run_series     one job running every unfinished point in turn; safe to resubmit after a timeout
A point counts as finished when its OUTCAR has VASP's closing "General timing and accounting" block.
The app never submits anything: these helpers only write new folders.
"""
from __future__ import annotations

import json
import shutil
import sys
from datetime import datetime
from pathlib import Path

from _jobs import job_values, render

RUN_FILE = "run_computations"
MARKER = "# DefectStudio:"  # app metadata in the INCAR (calculation type, addons), always at the top
DONE_MARKER = "General timing and accounting"
SUBMIT = {"slurm": "sbatch", "pbs": "qsub"}


def load_source(source: Path, use_contcar: bool = True):
    """VaspInput of a finished or prepared calculation; CONTCAR as the structure when present."""
    from puntukas.vasp import VaspInput

    source = Path(source)
    contcar = source / "CONTCAR"
    use = use_contcar and contcar.is_file() and contcar.stat().st_size > 0
    return VaspInput.from_directory(str(source), use_contcar=use, strict=False)


def read_markers(source: Path) -> dict:
    """{key: value} of the "# DefectStudio: key = value" lines of source/INCAR, file order."""
    markers = {}
    incar = Path(source) / "INCAR"
    if incar.is_file():
        for line in incar.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith(MARKER) and "=" in line:
                key, value = line[len(MARKER):].split("=", 1)
                markers[key.strip()] = value.strip()
    return markers


def write_markers(directory: Path, markers: dict) -> None:
    """Puts the marker lines first in directory/INCAR (puntukas writes the INCAR without comments, so they are
    restored here); an empty value drops that marker."""
    incar = Path(directory) / "INCAR"
    body = [line for line in incar.read_text(encoding="utf-8").splitlines() if not line.startswith(MARKER)]
    head = [f"{MARKER} {key} = {value}" for key, value in markers.items() if value]
    incar.write_text("\n".join(head + body) + "\n", encoding="utf-8", newline="\n")


def write_point(calc, directory: Path, potcar_from: Path | None, markers: dict | None = None) -> None:
    """INCAR/KPOINTS/POSCAR of `calc`; POTCAR copied byte for byte from `potcar_from` (same pseudopotentials as the
    source), or, when `potcar_from` is None, written from `calc.potcars` (set by the caller) with atoms grouped by
    species."""
    directory = Path(directory)
    if potcar_from is None:
        calc.write_input(str(directory), potcar=True, comments=False, sort=True)
        if markers:
            write_markers(directory, markers)
        return
    calc.write_input(str(directory), potcar=False, comments=False)
    if markers:
        write_markers(directory, markers)
    potcar = Path(potcar_from) / "POTCAR"
    if potcar.is_file():
        shutil.copy2(potcar, directory / "POTCAR")
    else:
        print(f"uwaga: brak POTCAR w {potcar_from} - dodaj go przed wysłaniem", file=sys.stderr)


def _skip_finished(point: str) -> str:
    return f'if grep -qs "{DONE_MARKER}" "{point}/OUTCAR"; then echo "{point}: skończony, pomijam"; continue; fi'


def write_series(series_dir: Path, *, kind: str, parameter: str, unit: str, points: list[dict], profile: dict,
                 job_prefix: str, script: str, params: dict, sources: list, nodes=None, walltime=None) -> None:
    """Writes run_computations into every point folder (already holding its inputs), the two series runners and
    series.json. `points`: [{"name": relative folder, "value": scanned value, ...extra columns}]."""
    series_dir = Path(series_dir)
    names = [point["name"] for point in points]
    for point in points:
        values = job_values(profile, f"{job_prefix}-{point['name'].replace('/', '-')}", nodes, walltime)
        values["run_lines"] = values["vasp_command"]
        text = render(profile["_template"].read_text(encoding="utf-8"), values)
        (series_dir / point["name"] / RUN_FILE).write_text(text, encoding="utf-8", newline="\n")

    submit = SUBMIT.get(str(profile.get("scheduler", "slurm")).lower(), "sbatch")
    loop = " ".join(f'"{name}"' for name in names)
    (series_dir / "submit_all.sh").write_text(
        "#!/bin/bash\n"
        f"# Seria {kind}: każdy nieskończony punkt jako osobne zadanie. Uruchom w tym folderze: bash submit_all.sh\n"
        'cd "$(dirname "$0")"\n'
        f"for point in {loop}; do\n"
        f"  {_skip_finished('$point')}\n"
        f'  (cd "$point" && {submit} {RUN_FILE})\n'
        "done\n",
        encoding="utf-8", newline="\n")

    values = job_values(profile, f"{job_prefix}-series", nodes, walltime)
    values["run_lines"] = (
        f"# Seria {kind}: punkty po kolei w jednym zadaniu; skończone są pomijane (można wysłać ponownie).\n"
        'cd "${SLURM_SUBMIT_DIR:-${PBS_O_WORKDIR:-$PWD}}"\n'
        f"for point in {loop}; do\n"
        f"  {_skip_finished('$point')}\n"
        '  echo "== $point $(date +%F_%T)"\n'
        f'  (cd "$point" && {values["vasp_command"]} > vasp.out 2>&1) || echo "$point: błąd (kod $?)"\n'
        "done\n")
    (series_dir / "run_series").write_text(render(profile["_template"].read_text(encoding="utf-8"), values),
                                           encoding="utf-8", newline="\n")

    record = {
        "kind": kind,
        "parameter": parameter,
        "unit": unit,
        "points": points,
        "script": script,
        "params": {key: str(value) for key, value in params.items()},
        "sources": [str(source) for source in sources],
        "profile": profile.get("name"),
        "created": datetime.now().isoformat(timespec="seconds"),
    }
    (series_dir / "series.json").write_text(json.dumps(record, indent=2, ensure_ascii=False), encoding="utf-8")


def summary(series_dir: Path, points: list[dict], profile: dict) -> str:
    return (f"Zapisano serię {series_dir} ({len(points)} punktów). Prześlij folder na {profile['name']} i uruchom "
            f"bash submit_all.sh (każdy punkt osobno) albo {SUBMIT.get(str(profile.get('scheduler')).lower(), 'sbatch')} "
            "run_series (po kolei).")
