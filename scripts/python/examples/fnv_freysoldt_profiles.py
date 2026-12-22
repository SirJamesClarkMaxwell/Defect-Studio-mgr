"""FNV lattice energy and planar profiles for FnvCorrectionBridge.

usage: fnv_freysoldt_profiles.py <defect LOCPOT> <bulk LOCPOT> <q> <epsilon> <fx,fy,fz> <encut_eV>

<epsilon> is one number (isotropic, pymatgen-analysis-defects) or a Cartesian tensor: three
values xx,yy,zz or six xx,yy,zz,yz,xz,xy (the sxdefectalign --tensor order). A tensor that is
not a multiple of the identity goes through `anisotropic_profiles` (own numpy, same Gaussian
model charge as pymatgen and sxdefectalign: rho(G) = exp(-beta^2 G^2 / 4), beta = 1 bohr).
"""
from __future__ import annotations

from contextlib import redirect_stdout
import json
import os
import re
from pathlib import Path
import sys

try:
    import numpy as np
    from pymatgen.io.vasp import Locpot
    from pymatgen.analysis.defects.corrections.freysoldt import get_freysoldt_correction
except ImportError as exc:
    print(f"pymatgen_defects_not_installed: {exc}", file=sys.stderr)
    raise SystemExit(1)

# "numpy" sends isotropic cases through anisotropic_profiles too (cross-check against pymatgen).
ENGINE = os.environ.get("DS_FNV_ENGINE", "")

def read_encut(incar_path: Path) -> float:
    # Not pymatgen's Incar: hand-written INCARs carry comments in any encoding (the Okeanos ones have
    # a truncated UTF-8 Polish letter), and only one number is needed.
    text = incar_path.read_bytes().decode("utf-8", errors="replace")
    match = re.search(r"^\s*ENCUT\s*=\s*([0-9.+\-eE]+)", text, flags=re.MULTILINE | re.IGNORECASE)
    return float(match.group(1)) if match else 520.0


def pymatgen_roll(x: np.ndarray, axbulk: float, length: float) -> tuple[int, float]:
    """The roll perform_pot_corr applies (first grid point strictly past the defect -> index 0,
    no roll for a defect at 0) and how far that grid point sits from the defect, in A.
    pymatgen builds V_model with the defect at index 0, so after undoing the roll the model peaks
    `offset` (0 .. one grid step) away from the true centre; shift_periodic moves it back."""
    if axbulk < 0:
        axbulk += length
    elif axbulk > length:
        axbulk -= length
    if not axbulk:
        return 0, 0.0
    i = next((k for k in range(len(x)) if axbulk < x[k]), len(x) - 1)
    return len(x) - i, float(x[i] - axbulk)


def shift_periodic(values: np.ndarray, offset: float, length: float) -> np.ndarray:
    """values(x + offset) for a smooth periodic profile, by a Fourier phase shift."""
    freq = np.fft.fftfreq(len(values), d=length / len(values))
    return np.fft.ifft(np.fft.fft(values) * np.exp(2j * np.pi * freq * offset)).real


BOHR = 0.529177210903       # A
HARTREE = 27.211386245988   # eV
BETA = 1.0                  # Gaussian model width, bohr (pymatgen QModel default = sxdefectalign)


def parse_dielectric(text: str) -> np.ndarray:
    """'e' | 'xx,yy,zz' | 'xx,yy,zz,yz,xz,xy' -> symmetric 3x3, positive definite."""
    v = [float(t) for t in text.split(",")]
    if len(v) == 1:
        eps = np.eye(3) * v[0]
    elif len(v) == 3:
        eps = np.diag(v)
    elif len(v) == 6:
        xx, yy, zz, yz, xz, xy = v
        eps = np.array([[xx, xy, xz], [xy, yy, yz], [xz, yz, zz]])
    else:
        raise ValueError("fnv_request_invalid: dielectric needs 1, 3 or 6 values")
    if not np.all(np.isfinite(eps)) or np.linalg.eigvalsh(eps).min() <= 0:
        raise ValueError("fnv_request_invalid: dielectric must be finite and positive definite")
    return eps


def angular_mean_inverse(eps: np.ndarray, n: int = 400) -> float:
    """<1 / (g.eps.g)> over the unit sphere (Gauss-Legendre in cos(theta) x uniform phi).
    1 / this is the effective scalar epsilon of an isolated spherical charge."""
    u, w = np.polynomial.legendre.leggauss(n)
    phi = (np.arange(2 * n) + 0.5) * np.pi / n
    s = np.sqrt(1.0 - u * u)[:, None]
    g = np.stack([s * np.cos(phi), s * np.sin(phi), np.broadcast_to(u[:, None], (n, 2 * n))], axis=-1)
    quad = np.einsum("...i,ij,...j->...", g, eps, g)
    return float((w[:, None] / quad).sum() / (2 * n) / 2.0)


def anisotropic_lattice_energy(lattice_bohr: np.ndarray, q: int, eps: np.ndarray, encut_ev: float) -> dict:
    """E_lat = E_iso - E_per of a Gaussian charge q in a medium eps (Hartree units inside).
    E_per = 2 pi / Omega * sum_{G != 0, G^2/2 < Ecut} q^2 rho(G)^2 / (G.eps.G)
    E_iso = A / pi * q^2 * int_0^gcut rho(g)^2 dg, A = <1 / (g.eps.g)>.
    Isotropic eps reproduces pymatgen perform_es_corr except its G = 0 term
    (4 pi q^2 rho'(0) / Omega / eps), which is returned separately as `g0` (Hartree, without
    the 1/eps) so the caller can pick a convention."""
    vol = abs(np.linalg.det(lattice_bohr))
    recip = 2 * np.pi * np.linalg.inv(lattice_bohr).T  # rows b_i
    gcut = np.sqrt(2.0 * encut_ev / HARTREE)
    nmax = [int(np.ceil(gcut / (2 * np.pi) * np.linalg.norm(lattice_bohr[i]))) + 1 for i in range(3)]
    idx = np.stack(np.meshgrid(*[np.arange(-m, m + 1) for m in nmax], indexing="ij"), -1).reshape(-1, 3)
    g = idx @ recip
    g2 = np.einsum("ij,ij->i", g, g)
    keep = (g2 > 0) & (g2 < gcut * gcut)
    g, g2 = g[keep], g2[keep]
    rho = np.exp(-0.25 * BETA * BETA * g2)
    geg = np.einsum("ij,jk,ik->i", g, eps, g)
    e_per = 2 * np.pi / vol * q * q * np.sum(rho * rho / geg)
    a = angular_mean_inverse(eps)
    # int_0^gcut exp(-beta^2 g^2 / 2) dg
    from math import erf, sqrt, pi
    radial = sqrt(pi / 2) / BETA * erf(BETA * gcut / sqrt(2))
    e_iso = a / np.pi * q * q * radial
    g0 = 4 * np.pi * q * q * (-0.25 * BETA * BETA) / vol
    return {"e_iso": e_iso, "e_per": e_per, "g0": g0, "angular_mean_inverse": a}


def anisotropic_model_profile(lattice_bohr: np.ndarray, axis: int, n: int, q: int,
                              eps: np.ndarray, frac: float, eps_g0: float) -> np.ndarray:
    """Planar average (over the plane of the other two lattice vectors) of the model potential
    on grid points f = i / n of lattice vector `axis`, defect at fractional `frac`, in eV.
    Only G = m b_axis survive the planar average. Same sign as pymatgen (-q: potential energy
    of an electron). The G = 0 term is 4 pi (-q) rho'(0) / Omega / eps_g0."""
    vol = abs(np.linalg.det(lattice_bohr))
    b = 2 * np.pi * np.linalg.inv(lattice_bohr).T[axis]
    m = np.fft.fftfreq(n, 1.0 / n)  # 0, 1, ..., -1
    g2 = m * m * float(b @ b)
    geg = m * m * float(b @ eps @ b)
    v_g = np.empty(n)
    v_g[0] = 4 * np.pi * -q * (-0.25 * BETA * BETA) / eps_g0
    v_g[1:] = 4 * np.pi * -q * np.exp(-0.25 * BETA * BETA * g2[1:]) / geg[1:]
    if n % 2 == 0:
        v_g[n // 2] = 0.0
    f = np.arange(n) / n
    phase = np.exp(2j * np.pi * np.outer(f - frac, m))
    return (phase @ v_g).real / vol * HARTREE


def anisotropic_profiles(defect, bulk, q: int, eps: np.ndarray, centre: list[float], encut: float) -> dict:
    lattice_bohr = np.asarray(defect.structure.lattice.matrix) / BOHR
    lat = anisotropic_lattice_energy(lattice_bohr, q, eps, encut)
    eps_eff = 1.0 / lat["angular_mean_inverse"]
    # pymatgen convention: every term divided by (here: effective) epsilon, G = 0 included.
    e_lat = (lat["e_iso"] - lat["e_per"] - lat["g0"] / eps_eff) * HARTREE
    axes = []
    for a in range(3):
        n = defect.dim[a]
        dv = np.asarray(defect.get_average_along_axis(a)) - np.asarray(bulk.get_average_along_axis(a))
        vr = anisotropic_model_profile(lattice_bohr, a, n, q, eps, centre[a] % 1.0, eps_eff)
        axes.append({"length": float(defect.structure.lattice.abc[a]), "deltaV": dv.tolist(),
                     "modelPotential": vr.tolist()})
    return {"electrostatic": float(e_lat), "energyCutoff": float(encut),
            "dielectricEffective": float(eps_eff),
            "modelPotentialMean": float(np.mean(np.concatenate([x["modelPotential"] for x in axes]))),
            "axes": axes}


def load(defect_path: str, bulk_path: str, q: int, eps_text: str,
         centre: list[float], encut: float) -> dict:
    eps_tensor = parse_dielectric(eps_text)
    isotropic = np.allclose(eps_tensor, np.eye(3) * eps_tensor[0, 0], rtol=0, atol=1e-12)
    eps = float(eps_tensor[0, 0])
    if q == 0:
        raise ValueError("fnv_request_invalid: charge must be nonzero and dielectric positive and finite")
    if len(centre) != 3 or not np.all(np.isfinite(centre)) or not np.isfinite(encut):
        raise ValueError("fnv_request_invalid: expected three finite centre coordinates and a finite cutoff")
    if encut <= 0:
        incar_path = Path(defect_path).parent / "INCAR"
        encut = read_encut(incar_path) if incar_path.is_file() else 520.0
    if not np.isfinite(encut) or encut <= 0:
        raise ValueError("fnv_request_invalid: ENCUT must be positive and finite")

    defect = Locpot.from_file(defect_path)
    bulk = Locpot.from_file(bulk_path)
    if defect.dim != bulk.dim:
        raise ValueError(f"locpot_mismatch: grid shapes {defect.dim} and {bulk.dim} differ")
    if not np.allclose(defect.structure.lattice.matrix, bulk.structure.lattice.matrix, atol=1e-4):
        raise ValueError("locpot_mismatch: defect and bulk lattice matrices differ")

    if not isotropic or ENGINE == "numpy":
        return anisotropic_profiles(defect, bulk, q, eps_tensor, centre, encut)

    res = get_freysoldt_correction(q=q, dielectric=eps, defect_locpot=defect,
                                  bulk_locpot=bulk, defect_frac_coords=centre,
                                  energy_cutoff=encut)
    axes = []
    for a in range(3):
        pd = res.metadata["plot_data"][a]["pot_plot_data"]
        x = np.asarray(pd["x"])
        length = defect.structure.lattice.abc[a]
        roll, offset = pymatgen_roll(x, centre[a] * length, length)
        dv = np.roll(pd["dft_diff"], -roll)
        vr = shift_periodic(np.roll(pd["Vr"], -roll), offset, length)
        axes.append({"length": float(length), "deltaV": dv.tolist(), "modelPotential": vr.tolist()})
    return {
        "electrostatic": float(res.metadata["electrostatic"]),
        "energyCutoff": float(encut),
        "dielectricEffective": eps,
        "modelPotentialMean": float(np.mean(np.concatenate([axis["modelPotential"] for axis in axes]))),
        "axes": axes,
    }


def selftest() -> None:
    length, n = 14.0, 180
    x = np.arange(n) * length / n
    gauss = lambda c: sum(np.exp(-((x - c + k * length) ** 2) / 0.5) for k in (-1, 0, 1))
    # pymatgen's model sits on grid point 91 for a defect at 6.95 A; moving it back lands on 6.95
    roll, offset = pymatgen_roll(x, 6.95, length)
    assert roll == n - 90 and abs(offset - (x[90] - 6.95)) < 1e-12
    assert np.abs(shift_periodic(gauss(x[90]), offset, length) - gauss(6.95)).max() < 1e-9
    assert pymatgen_roll(x, 0.0, length) == (0, 0.0)
    assert pymatgen_roll(x, x[-1] + 0.01, length)[0] == 1  # past the last point: pymatgen rolls by 1
    # <1/(g.eps.g)>: isotropic 1/eps; uniaxial (a, a, b), b < a: atanh(sqrt(1 - b/a)) / sqrt(a (a - b))
    assert abs(angular_mean_inverse(np.eye(3) * 5.0) - 0.2) < 1e-12
    a_, b_ = 6.93, 3.76
    exact = np.arctanh(np.sqrt(1 - b_ / a_)) / np.sqrt(a_ * (a_ - b_))
    assert abs(angular_mean_inverse(np.diag([a_, a_, b_])) - exact) < 1e-12
    assert abs(1 / exact - 5.69967) < 1e-5  # sxdefectalign "Spherical harmonic average"
    assert np.allclose(parse_dielectric("1,2,3,0.1,0.2,0.3"), [[1, .3, .2], [.3, 2, .1], [.2, .1, 3]])
    # planar-average model: a defect at f0 peaks at f0 and its mean is the G = 0 term / volume
    lat = np.diag([20.0, 20.0, 30.0])
    prof = anisotropic_model_profile(lat, 2, 120, -1, np.diag([a_, a_, b_]), 0.25, 1 / exact)
    assert int(np.argmax(prof)) == 30
    assert abs(prof.mean() - 4 * np.pi * 1 * (-0.25) / (1 / exact) / 12000.0 * HARTREE) < 1e-12
    print("ok")


def main() -> int:
    if sys.argv[1:] == ["--selftest"]:
        selftest()
        return 0
    if len(sys.argv) != 7:
        print(__doc__.splitlines()[2], file=sys.stderr)
        return 1
    try:
        with redirect_stdout(sys.stderr):
            payload = load(sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4],
                           [float(value) for value in sys.argv[5].split(",")], float(sys.argv[6]))
        output = json.dumps(payload, allow_nan=False)
    except Exception as exc:
        print(str(exc), file=sys.stderr)
        return 1
    print(output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
