# Report: task 116 - Tracy zones

Done by hand, 2026-12-08, branch `task/115-volumetric-cache-and-profiling`. Zones only, no behaviour change
(`ZoneText` fallback added to `Core/dspch.hpp` for builds without `TRACY_ENABLE`).

## Zones added

| Layer | Zones |
|---|---|
| Frame (`App/Application.cpp`) | `Frame.Update`, `Frame.LayersUpdate`, `Frame.PollEvents`, `Frame.ProcessEvents`, `Frame.ImGuiBegin`, `Frame.LayersImGuiRender`, `Frame.ImGuiEndAndRender`, `Frame.SwapBuffers` (+ existing `FrameMark`, `FPS` plot) |
| Panels | `Panel.<Class>.Render` at the top of every panel's `Render()` (28 panels) + `Panel.EditorLayer.OnImGuiRender`, `Panel.ImGuiLayer.Render/OnImGuiRender` |
| Heavy panel draws | every member `draw*` / `render*` function of `PhononModesPanel*`, `DefectEnergeticsPanel*`, `CalculationSummaryPanel*` (`Panel.<Class>.<function>`) |
| Renderer | `Renderer.RenderWindow` (per window), `Renderer.Layer.OnUpdate`, `Renderer.BuildStructureData`, `Renderer.Isosurface.Generate/GenerateIndexed`, `Renderer.Path.BuildStroke` |
| Python | `Python.ScriptRunner.RunFile` with the script file name as zone text (every subprocess bridge call), `Python.ScriptJob.Execute` |
| IO | `IO.ProjectManifest.Load/Save` |

Not instrumented: per-atom/per-vertex loops (zone cost ~20 ns), JobSystem/EventBus (already had zones).

## Taking a measurement

```powershell
# 1. start the Release app (TRACY_ON_DEMAND: nothing is recorded until a client connects)
build\bin\Release-windows-x86_64\DefectStudio\DefectStudio.exe
# 2. capture 10 s while doing the action to measure (open project, switch phonon tabs, rotate view)
Vendor\Binaries\Tracy\Windows\tracy-capture.exe -o capture.tracy -s 10
# 3. per-zone statistics as CSV (count, total, mean, max per zone name)
Vendor\Binaries\Tracy\Windows\tracy-csvexport.exe capture.tracy > zones.csv
```

Or interactively: `scripts\Windows\RunWithTracy.bat --config Release`.

## Next (plan section 2)

One Release capture on a typical project (hBN, phonons loaded): rank zones by share of frame time, fix only
what takes > 5 % of a frame; separately the project-open time and the subprocess start (`Python.ScriptRunner.RunFile`
durations). Not done yet: needs the app running on the user's desktop.
