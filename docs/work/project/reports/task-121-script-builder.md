# Report: task 121 - script builder (plan S3)

Done by hand, 2026-12-08, branch `task/115-volumetric-cache-and-profiling`. No separate task file: plan section 3
S3 was the spec. The open question "generate code or run steps" was decided by the plan's own proposal: the builder
generates code.

## What

- `Skrypty` panel → tab `Builder`: chain name, a linear list of steps (`+ Dodaj krok…` lists the library by category,
  without chains), per step the parameter form from its manifest (same widgets as `Biblioteka`, `server` included),
  `Na wyniku poprzedniego kroku` (`--target` = previous step's output folder), `^` and `Usuń`.
- `Zapisz i otwórz w edytorze` writes `install/users/default/scripts/library/chain_<name>.py`, rescans and opens
  it in the text editor; it appears in `Biblioteka` under `Łańcuchy` and runs on a folder like any script.
- Domain: `GenerateChainScript` + `BuildParamArguments` in `Domain/Scripts/ScriptManifest`. The generated script
  has its own manifest (`target: folder`, no params) and a `STEPS` list (absolute script paths, target mode,
  arguments as Python string literals). Each step writes to `<out>/<NN>_<stem>/`, and the chain stops at the first
  non-zero exit. Test `ScriptManifestTests.GeneratedChainIsALibraryScript` parses the generated code back as a
  manifest and checks quoting.

## Deviations / limits

- A linear list only, with no node graph (the plan says: a graph only when the list is not enough).
- "Previous output" is the previous step's output folder; for job scripts that is the parent of the job folder
  (`<out>/relax/`). Fine for scripts that walk folders (collect energies, relaxation check).
- The chain stores absolute script paths: moving the repo needs a re-save from the builder.
