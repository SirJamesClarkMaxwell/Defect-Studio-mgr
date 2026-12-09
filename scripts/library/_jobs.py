"""Shared helpers of the cluster-job library scripts (task 118). No manifest: not listed in the Scripts panel.

Server profile = <name>.yaml + <name>.job.tmpl in install/users/<u>/scripts/servers/ (user assets, gitignored);
the neutral example lives in scripts/library/servers_example/. The template uses {{key}} placeholders filled from
the profile plus job_name, nodes, walltime, cores, vasp_command, modules_block. The app never submits a job:
these helpers only write new, portable folders.
"""
from __future__ import annotations

import json
import re
import shutil
import sys
from datetime import datetime
from pathlib import Path

import yaml

for _stream in (sys.stdout, sys.stderr):  # the Scripts panel reads the log as UTF-8
    _stream.reconfigure(encoding="utf-8")

PLACEHOLDER = re.compile(r"\{\{\s*([A-Za-z_][A-Za-z0-9_]*)\s*\}\}")
REQUIRED = ("name", "scheduler", "cores_per_node", "vasp_command")


def load_profile(path) -> dict:
    path = Path(path)
    profile = yaml.safe_load(path.read_text(encoding="utf-8")) or {}
    missing = [key for key in REQUIRED if key not in profile]
    if missing:
        raise ValueError(f"{path.name}: brak kluczy profilu: {', '.join(missing)}")
    profile["_template"] = path.with_name(path.stem + ".job.tmpl")
    if not profile["_template"].is_file():
        raise FileNotFoundError(f"brak szablonu {profile['_template']}")
    return profile


def render(template: str, values: dict) -> str:
    unknown = sorted({m.group(1) for m in PLACEHOLDER.finditer(template)} - set(values))
    if unknown:
        raise KeyError(f"nieznane pola szablonu: {', '.join(unknown)}")
    return PLACEHOLDER.sub(lambda m: str(values[m.group(1)]), template)


def job_values(profile: dict, job_name: str, nodes=None, walltime=None) -> dict:
    nodes = int(nodes or profile.get("default_nodes", 1))
    values = {key: value for key, value in profile.items() if not key.startswith("_") and key != "extra"}
    values.update(profile.get("extra") or {})
    values.update(
        job_name=job_name,
        nodes=nodes,
        walltime=walltime or profile.get("default_walltime", "24:00:00"),
        cores=nodes * int(profile["cores_per_node"]),
        modules_block="\n".join(f"module load {module}" for module in profile.get("modules") or []),
    )
    return values


def write_run_job(directory: Path, profile: dict, job_name: str, run_lines: str | None = None, **overrides) -> Path:
    """run_computations (the job script) from the profile template; `run_lines` (if given) replaces the {{run_lines}} placeholder."""
    values = job_values(profile, job_name, **overrides)
    values["run_lines"] = run_lines if run_lines is not None else values["vasp_command"]
    target = Path(directory) / "run_computations"
    target.write_text(render(profile["_template"].read_text(encoding="utf-8"), values), encoding="utf-8", newline="\n")
    return target


def new_job_dir(out: Path, name: str) -> Path:
    """A new folder under --out; refuses an existing one (PRIME RULE: never overwrite)."""
    directory = Path(out) / name
    if directory.exists():
        raise FileExistsError(f"{directory} już istnieje - wybierz inną nazwę")
    directory.mkdir(parents=True)
    return directory


def write_provenance(directory: Path, script: str, params: dict, sources: list, profile: dict | None) -> None:
    record = {
        "script": script,
        "params": {key: str(value) for key, value in params.items()},
        "sources": [str(source) for source in sources],
        "profile": profile.get("name") if profile else None,
        "created": datetime.now().isoformat(timespec="seconds"),
    }
    (Path(directory) / "job.json").write_text(json.dumps(record, indent=2, ensure_ascii=False), encoding="utf-8")


def set_incar_tag(incar, tag: str, value) -> None:
    """Set (None removes) a tag. Tags puntukas does not know (VTST: ICHAIN, SPRING, IOPT, LCLIMB) go to
    `incar.extras`, which puntukas writes back verbatim."""
    try:
        if value is None:
            if tag in incar:
                del incar[tag]
        else:
            incar[tag] = value
        return
    except KeyError:
        pass
    if value is None:
        incar.extras.pop(tag, None)
    else:
        incar.extras[tag] = (".TRUE." if value else ".FALSE.") if isinstance(value, bool) else str(value)


def prepare_from_calculation(source: Path, target: Path, incar_updates: dict, use_contcar: bool = True) -> None:
    """INCAR/KPOINTS/POSCAR via puntukas (CONTCAR as POSCAR when present), INCAR tags updated (None removes),
    POTCAR copied byte for byte from the source so the pseudopotentials stay identical."""
    from puntukas.vasp import VaspInput

    source = Path(source)
    calc = VaspInput.from_directory(str(source), use_contcar=use_contcar and (source / "CONTCAR").is_file(), strict=False)
    for tag, value in incar_updates.items():
        set_incar_tag(calc.incar, tag, value)
    calc.write_input(str(target), potcar=False, comments=False)
    if (source / "POTCAR").is_file():
        shutil.copy2(source / "POTCAR", Path(target) / "POTCAR")
    else:
        print(f"uwaga: brak POTCAR w {source} - dodaj go przed wysłaniem", file=sys.stderr)


def add_common_arguments(parser) -> None:
    parser.add_argument("--target", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--server", type=Path, required=True, help="profil serwera (.yaml)")
    parser.add_argument("--name", default="")
    parser.add_argument("--nodes", type=int, default=0)
    parser.add_argument("--walltime", default="")
