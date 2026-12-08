# Task 116: Tracy zones in the frame, panels, renderer and Python bridges

Plan: `docs/work/project/plans/2026-12-08-scripts-cache-snb-neb.md` section 2 (step 1 only: instrumentation).

## Goal

A Tracy capture of the running app (Release, `tracy-capture.exe` + `tracy-csvexport.exe` from
`Vendor/Binaries/Tracy/Windows/`) shows where a frame's time goes: per frame phase, per panel, per renderer
window/pass, and how long every Python subprocess bridge call takes. Today only App bootstrap, JobSystem,
EventBus and ProgressTracker have zones; Presentation, Renderer, IO, Domain and ScientificRuntime have none.

## What to add

`ZoneScopedN("<Owner>.<Function>")` (the macros come from `Core/dspch.hpp`, which already includes
`<tracy/Tracy.hpp>` under `TRACY_ENABLE` - do not add includes; follow the naming style of
`src/App/ApplicationBootstrap.cpp`). Static string literals only.

1. Frame loop (`src/App/Application.cpp` and what it calls each frame): one zone per phase - event dispatch,
   layer update, ImGui frame build, render of each renderer window, ImGui render/present, job polling.
2. Every panel's per-frame entry point in `src/Presentation/Panels/` (the `Render`/`OnImGuiRender`/`Draw`
   function the layer calls each frame - one zone at its top). Plus these heavier draw functions:
   `PhononModesPanel::drawMain`, `drawResultsTab`, `drawSpectrumTab`, the phonon plots/comparison draw entry
   points, `ProjectTreePanel` tree build, the energetics panel's plot and table draw.
3. Renderer (`src/Renderer/`): per-window frame render, scene snapshot/build (`StructureRendererDataBuilder`),
   isosurface (marching cubes) generation, path/stroke meshing cache rebuilds, text/label pass.
4. Python bridges: `ScriptRunner` run functions (`RunFile` and siblings) get a zone plus
   `ZoneText(name.data(), name.size())` with the script file name, so each subprocess call shows with its name
   and duration. `PythonScriptJob::Execute` too.
5. IO: project load and save entry points, VASP structure/OUTCAR loaders called on the main thread.
6. `TracyPlot` is allowed for two counters only if trivial: number of running jobs, number of renderer windows.

Do NOT add zones inside tight per-atom/per-vertex loops (a zone costs ~20 ns; only per-call granularity).

## Files to create or change

- `src/App/Application.cpp` (+ the files it calls per frame in `src/App/` if the phases live there)
- `src/Presentation/Panels/*.cpp` EXCEPT the excluded files below
- `src/Renderer/**/*.cpp`, `src/IO/**/*.cpp` (project load/save, VASP loaders only)
- `src/ScientificRuntime/Python/ScriptRunner*.cpp`, `src/ScientificRuntime/Python/PythonScriptJob.cpp`
- `docs/work/project/reports/task-116-tracy-zones.md` (list of zones added, grouped by layer, and the exact
  command to take a 10 s capture and export it to CSV with the two Vendor tools)

## Files that must NOT be touched

- `src/Presentation/Panels/ElectronicStructurePanel*.cpp`, `src/Presentation/Panels/ElectronicStructureSession*.cpp`
- `src/ScientificRuntime/Python/VaspOrbitalGrid*`, `src/ScientificRuntime/Python/VaspDensityGrid*`
- `scripts/python/**` (task 115 runs in parallel on those files)
- `premake5.lua` (Tracy is already enabled there), `Vendor/**`, `install/users/**`, `tests/**`
- No behaviour change anywhere: zones only. No new files under `src/`.

## Acceptance criteria

1. `git diff --stat` shows only added `ZoneScopedN`/`ZoneText`/`TracyPlot` lines (plus the report); verify with
   `git diff -U0 | Select-String '^[+-]' ` that no other line changed.
2. Debug build of `DefectStudio.exe` and `DefectStudioTests.exe` compiles (I build and run the full suite after
   you; if MSBuild cannot write `build/**/*.tlog` - sandbox - report it, do not fight it).
3. Every panel registered in the panel layer has exactly one top-level zone (list them in the report).

## Constraints

- Keep existing formatting: insert one line per zone, no reformatting, no blank-line removal, no joined `if`s.
- Zone names unique per function (`Panel.PhononModes.DrawMain` style), ASCII only.
- Use PowerShell built-ins, not Git Bash tools (they crash in the sandbox).
