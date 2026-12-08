"""Shared helpers of the VASP library scripts (no manifest: not listed in the Scripts panel)."""
from __future__ import annotations

import csv
import sys
from pathlib import Path

# The Scripts panel reads the log as UTF-8; a piped Windows Python would write the ANSI code page.
for _stream in (sys.stdout, sys.stderr):
    _stream.reconfigure(encoding="utf-8")


def calculation_dirs(root: Path, max_depth: int, marker: str = "OUTCAR"):
    """Folders under root (root included) that contain `marker`, at most max_depth levels down, sorted."""
    root = Path(root)
    found = []
    for path in root.rglob(marker):
        if path.is_file() and len(path.parent.relative_to(root).parts) <= max_depth:
            found.append(path.parent)
    return sorted(set(found))


def incar_value(directory: Path, tag: str):
    """INCAR tag through puntukas (None when INCAR or the tag is missing)."""
    from puntukas.vasp import Incar
    incar = directory / "INCAR"
    if not incar.is_file():
        return None
    return getattr(Incar.from_file(str(incar)), tag, None)


def write_tsv(path: Path, header: list[str], rows: list[list]) -> None:
    with open(path, "w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle, delimiter="\t", lineterminator="\n")
        writer.writerow(header)
        writer.writerows(rows)
