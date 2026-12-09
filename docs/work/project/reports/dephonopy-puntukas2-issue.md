# Issue draft for dephonopy: `generate_finite_displacements` fails with the puntukas_tools2 rewrite

Ready to paste into the dephonopy issue tracker. Found 2026-12-08 (DefectStudio task 118), written up 2026-12-09.

**Versions:** dephonopy e536d1a (2026-09-28), puntukas_tools2 38ea7ad (2026-09-28), Windows 11, Python 3.

**What happens:** `dephonopy.generate_finite_displacements(...)` given a VASP input folder (or a
`puntukas.vasp.input.VaspInput` from puntukas_tools2) stops before writing any displacement.

**Two causes in `dephonopy/displacements/displacements.py`:**

1. Line 214: `calc_input.reset_structural_relaxation()`. The new `puntukas.vasp.input.VaspInput`
   (`src/puntukas/vasp/input.py:111`) has no such method, so the call raises `AttributeError`.
2. Lines 170-184 and 552-554 dispatch on `isinstance(calc_input, VaspInput / EspressoInput / CP2KInput)` with
   the classes from the old puntukas package. The rewrite's `VaspInput` is a different class. A folder-loaded
   input therefore falls through every branch.

**Expected:** displacements and `dephonopy_disp.yaml` are written as with the old puntukas.

**Suggested fix:**
- Make `reset_structural_relaxation` a dephonopy helper that sets `IBRION = -1`, `NSW = 0` and removes `ISIF` on the
  INCAR tags, or add it to puntukas_tools2's `VaspInput`.
- Dispatch on the calculator name, or on both old and new classes, instead of `isinstance` against one package.

**Workaround in DefectStudio:**
- Phonon FD jobs use the old dephonopy and the old puntukas by default.
- The "Nowa wersja" checkbox calls phonopy directly on puntukas_tools2.
