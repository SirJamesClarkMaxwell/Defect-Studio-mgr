"""
---
name: Seria - zbierz wyniki
description: Stan i wyniki każdego punktu serii (series.json) - energia, energia/atom, objętość, ciśnienie, przerwa, max siła, zbieżność - oraz wielkość wykreślana dla rodzaju serii (ΔE/atom KPOINTS, E(V) + dopasowania EOS, przerwa AEXX, energie względne podmian/SnB, E_defekt - E_bulk superkomórek). Wynik series_results.json + .tsv. Czyta panel Serie.
category: Serie
target: folder
params: []
outputs: [tsv]
---
Stan punktu: brak (bez OUTCAR), w toku (OUTCAR bez końcowego bloku VASP), ok, niezbieżny, błąd. Odczyt przez puntukas
VaspOutput. EOS: B0, B0' z puntukas fit_equation_of_state (E0, V0 z punktu x = 1; B0 także z P(V), gdy jest tensor
naprężeń) oraz V0, E0, B0 z dopasowania ase EquationOfState (Birch-Murnaghan, Vinet) - x0 = (V0 / V(x=1))^(1/3)
mówi, o ile przeskalować stałą sieci.
"""
from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

import numpy as np

from _series import DONE_MARKER
from _vasp_walk import write_tsv

COLUMNS = ["name", "status", "value", "x", "y", "energy_eV", "natoms", "energy_per_atom_eV", "volume_A3",
           "pressure_GPa", "gap_eV", "max_force_eV_A", "converged"]


def read_point(directory: Path) -> dict:
    outcar = directory / "OUTCAR"
    if not outcar.is_file():
        return {"status": "brak"}
    with outcar.open("rb") as handle:  # the closing block is in the last few kB
        handle.seek(max(0, outcar.stat().st_size - 65536))
        finished = DONE_MARKER.encode() in handle.read()
    from puntukas.vasp import VaspOutput

    try:
        output = VaspOutput(str(directory))
        energy = output.get_total_energy()
        atoms = output.get_atoms()
        converged = output.converged
        row = {
            "energy_eV": energy,
            "natoms": len(atoms) if atoms is not None else None,
            "volume_A3": float(atoms.cell.volume) if atoms is not None else None,
            "pressure_GPa": output.get_pressure("GPa"),
            "gap_eV": output.bandgap,
            "max_force_eV_A": output.get_max_force(),
            "converged": converged,
        }
    except Exception as error:  # one unreadable point must not stop the table
        return {"status": "błąd", "error": f"{type(error).__name__}: {error}"}
    if row["energy_eV"] is not None and row["natoms"]:
        row["energy_per_atom_eV"] = row["energy_eV"] / row["natoms"]
    row["status"] = "w toku" if not finished else ("ok" if converged is not False else "niezbieżny")
    return row


def done(point: dict) -> bool:
    return point.get("status") in {"ok", "niezbieżny"} and point.get("energy_eV") is not None


def derive_kpoints(points: list, result: dict) -> None:
    result.update(x_label="liczba punktów k (siatka)", y_label="ΔE/atom względem najgęstszej siatki [meV]")
    finished = [p for p in points if done(p) and p.get("energy_per_atom_eV") is not None]
    if not finished:
        return
    reference = max(finished, key=lambda p: p["value"])
    for p in finished:
        p["x"] = p["value"]
        p["y"] = (p["energy_per_atom_eV"] - reference["energy_per_atom_eV"]) * 1000.0


def derive_eos(points: list, result: dict) -> None:
    result.update(x_label="V [Å³]", y_label="E [eV]")
    finished = [p for p in points if done(p) and p.get("volume_A3")]
    for p in finished:
        p["x"], p["y"] = p["volume_A3"], p["energy_eV"]
    if len(finished) < 4:
        result["notes"].append("EOS: potrzeba co najmniej 4 skończonych punktów do dopasowania.")
        return
    volume = np.array([p["volume_A3"] for p in finished])
    energy = np.array([p["energy_eV"] for p in finished])
    grid = np.linspace(volume.min(), volume.max(), 120)
    reference = next((p for p in finished if abs(p["value"] - 1.0) < 1e-6), None)

    from ase.eos import EquationOfState
    from ase.units import GPa

    for name, label in (("birchmurnaghan", "Birch-Murnaghan"), ("vinet", "Rose-Vinet")):
        try:
            eos = EquationOfState(volume, energy, eos=name)
            v0, e0, b0 = eos.fit(warn=False)
        except Exception as error:
            result["notes"].append(f"{label} (ase): {error}")
            continue
        fit = {"curve": label, "V0_A3": float(v0), "E0_eV": float(e0), "B0_GPa": float(b0 / GPa)}
        if reference is not None:
            fit["x0"] = float((v0 / reference["volume_A3"]) ** (1 / 3))
        result["fits"].append(fit)
        result["curves"].append({"name": label, "x": grid.tolist(), "y": [float(eos.func(v, *eos.eos_parameters))
                                                                          for v in grid]})

    pressures = [p.get("pressure_GPa") for p in finished]
    if reference is None or any(p is None for p in pressures):
        return
    from puntukas.vasp._eos_fit import birch_murnaghan_energy, fit_equation_of_state, rose_vinet_energy

    try:
        curves = fit_equation_of_state([p["value"] for p in finished], pressures, volume, energy)
    except Exception as error:
        result["notes"].append(f"puntukas fit_equation_of_state: {error}")
        return
    for key, function, label in (("birch_murnaghan", birch_murnaghan_energy, "BM (puntukas, V0 z x=1)"),
                                 ("rose_vinet", rose_vinet_energy, "RV (puntukas, V0 z x=1)")):
        curve = curves[key]
        result["fits"].append({"curve": label, "V0_A3": curve.v0, "E0_eV": curve.e0, "B0_GPa": curve.b0_from_energy,
                               "B0p": curve.b0p_from_energy, "B0_from_P_GPa": curve.b0_from_pressure,
                               "B0p_from_P": curve.b0p_from_pressure})


def derive_aexx(points: list, result: dict) -> None:
    result.update(x_label="AEXX", y_label="przerwa [eV]")
    for p in points:
        if done(p) and p.get("gap_eV") is not None:
            p["x"], p["y"] = p["value"], p["gap_eV"]


def derive_relative(points: list, result: dict, group_key: str) -> None:
    """Energies relative to the lowest finished point of the same composition (same `group_key` value)."""
    result.update(x_label="punkt", y_label="E - E_min (ten sam skład) [meV]", categorical=True)
    groups: dict = {}
    for p in points:
        if done(p):
            groups.setdefault(p.get(group_key, ""), []).append(p)
    for members in groups.values():
        lowest = min(p["energy_eV"] for p in members)
        for p in members:
            p["y"] = (p["energy_eV"] - lowest) * 1000.0
            p["lowest"] = p["energy_eV"] == lowest
    for index, p in enumerate(points):
        p["x"] = index


def derive_supercell(points: list, result: dict) -> None:
    result.update(x_label="atomy superkomórki", y_label="E_defekt - E_bulk [eV]")
    bulk = {p["value"]: p for p in points if p.get("role") == "bulk" and done(p)}
    for p in points:
        if p.get("role") == "defect" and done(p) and p["value"] in bulk:
            p["x"], p["y"] = p["value"], p["energy_eV"] - bulk[p["value"]]["energy_eV"]
    if not any("y" in p for p in points):
        finished = [p for p in points if done(p)]
        for p in finished:  # bulk only: energy per atom vs size
            p["x"], p["y"] = p["value"], p["energy_per_atom_eV"]
        if finished:
            result["y_label"] = "E/atom [eV]"


def collect(series: Path) -> dict:
    record = json.loads((series / "series.json").read_text(encoding="utf-8"))
    kind = record.get("kind", "")
    points = []
    for point in record.get("points", []):
        points.append({**point, **read_point(series / point["name"])})
    result = {"series": str(series), "kind": kind, "parameter": record.get("parameter", ""), "x_label": "",
              "y_label": "", "categorical": False, "points": points, "curves": [], "fits": [], "notes": []}
    if kind == "kpoints":
        derive_kpoints(points, result)
    elif kind == "eos":
        derive_eos(points, result)
    elif kind == "aexx":
        derive_aexx(points, result)
    elif kind == "substitution":
        derive_relative(points, result, "element")
    elif kind == "supercell":
        derive_supercell(points, result)
    else:  # snb and anything else: one composition
        derive_relative(points, result, "_all")
    return result


def clean(value):
    if isinstance(value, float) and not math.isfinite(value):
        return None
    if isinstance(value, (np.floating, np.integer, np.bool_)):
        return value.item()
    return value


def main() -> int:
    parser = argparse.ArgumentParser(description="Collect the results of a calculation series.")
    parser.add_argument("--target", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    if not (args.target / "series.json").is_file():
        print(f"Brak series.json w {args.target} - to nie jest folder serii.", file=sys.stderr)
        return 2

    result = collect(args.target)
    result["points"] = [{key: clean(value) for key, value in p.items()} for p in result["points"]]
    args.out.mkdir(parents=True, exist_ok=True)
    (args.out / "series_results.json").write_text(json.dumps(result, indent=1, ensure_ascii=False, default=clean),
                                                  encoding="utf-8")
    write_tsv(args.out / "series_results.tsv", COLUMNS,
              [[p.get(column, "") if p.get(column) is not None else "" for column in COLUMNS] for p in result["points"]])
    counts = {}
    for p in result["points"]:
        counts[p["status"]] = counts.get(p["status"], 0) + 1
    print(f"{result['kind']}: " + ", ".join(f"{status} {n}" for status, n in counts.items())
          + f" -> {args.out / 'series_results.json'}")
    for note in result["notes"]:
        print(note, file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
