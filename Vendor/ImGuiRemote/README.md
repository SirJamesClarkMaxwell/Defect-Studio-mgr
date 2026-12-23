# Remote session: drive a Dear ImGui program from another process

No mouse, no keyboard focus, no OCR, the window may be hidden. Agents use it through the MCP server `gui-bridge` (`SST-Experiments/gui-bridge`, tools `launch(app, remote=True)`, `read`, `items`, `click`, `set_value`, `menu`, ...).

| File | Needs | What |
|---|---|---|
| `RemoteSession.*` | ImGui, Dear ImGui Test Engine, nlohmann json, C++20 | one endless test that runs the requests |
| `PipeServer.*` | Win32 | the named pipe, current Windows user only |
| `VisibleText.*` | ImGui (with `imgui_internal.h`) | the text a window really draws, read from its glyphs |
| `tests/` | GoogleTest | a program with a few widgets and no renderer; also the shortest example of the setup |

Written for ImGui 1.92.7 WIP docking and Test Engine v1.92.7. Keep both at the same version.
**Licence:** the Test Engine is free for persons, non-profit organisations, education, open source and companies with a turnover below 2 million USD (`Vendor/ImGuiTestEngine/LICENSE.txt`). A commercial release must check it. The normal programs do not contain it.

## Adding it to a program (Defect Studio)
1. Copy this folder and `Vendor/ImGuiTestEngine`. Make a second build of the program, for example `DefectStudioGuiTests`, and compile **everything** that includes ImGui (ImGui itself, ImPlot, the program) with one config:
   `IMGUI_USER_CONFIG="..."` that has `#define IMGUI_ENABLE_TEST_ENGINE`, `IMGUI_TEST_ENGINE_ENABLE_CAPTURE 1`, `IMGUI_TEST_ENGINE_ENABLE_STD_FUNCTION 1`, `IMGUI_TEST_ENGINE_ENABLE_COROUTINE_STDTHREAD_IMPL 1` (ours: `Core/Testing/GuiTestConfig.hpp`). A mix of two configs breaks memory.
2. After `ImGui::CreateContext()` and the backends:
   ```cpp
   io.ConfigFlags &= ~ImGuiConfigFlags_ViewportsEnable;      // everything in one frame; screenshots need it
   io.IniFilename = nullptr;                                 // do not touch the user's layout
   ImGuiTestEngine* engine = ImGuiTestEngine_CreateContext();
   ImGuiTestEngineIO& test = ImGuiTestEngine_GetIO(engine);
   test.ConfigRunSpeed = ImGuiTestRunSpeed_Fast;
   test.ConfigWatchdogKillTest = 120;                        // per request, but one long frame (network drive) counts too
   test.ConfigWatchdogKillApp = FLT_MAX;                     // the session leaves such a request itself: error timeout
   test.ScreenCaptureFunc = Capture;                         // read the pixels of your frame, see Capture() in GuiTestHarness.cpp
   ImGuiTestEngine_Start(engine, ImGui::GetCurrentContext());
   ImGuiRemote::Options options;
   options.name = nameFromCommandLine;                       // --remote <name>; without the option do nothing of this
   options.output = folder;
   options.commands = [&] { return std::vector<ImGuiRemote::Command>{{"open_structure", "Open a structure file", schema, [&](const json& a) { ... }}}; };
   options.runningJobs = [&] { return jobs.count(); };
   options.answerFileDialog = [&](const auto& paths) { nextDialogAnswer = paths; };  // your nfd wrapper returns it instead of opening a dialog
   ImGuiTestEngine_QueueTest(engine, ImGuiRemote::Register(engine, options), ImGuiTestRunFlags_RunFromCommandLine);
   ```
3. After every `SwapBuffers`: `ImGuiTestEngine_PostSwap(engine);`. When `ImGuiTestEngine_IsTestQueueEmpty(engine)` the client asked to quit: end the program.
   At the end: `ImGuiTestEngine_Stop(engine)`, `ImGui::DestroyContext()`, `ImGuiTestEngine_DestroyContext(engine)`, in this order.
4. Hide the window (`glfwHideWindow`), set a fixed size and swap interval 0. Use a separate settings folder.
5. Tell the server where the program is: environment variable `GUI_BRIDGE_REMOTE_DEFECT-STUDIO=<exe>` of the MCP server, then `launch("defect-studio", remote=True)`. The server starts `<exe> --remote <name> --output <folder> [--open <project>]`.
6. Text that the program paints into a draw list of its own and shows through `ImDrawList::AddCallback` (our plots do) is invisible to `text`. `options.drawnByCallback` names that list and its place on the screen.

### A 3D view
`ImGui::Image` or an `InvisibleButton` is one item: the tool sees no atoms in it. Two commands in `options.commands` make it testable:
- a read-only one that lists what is in view with its place in the frame, for example `atoms_in_view` with the result `[{"index": 12, "element": "N", "x": 640, "y": 352, "visible": true}, ...]`. Coordinates are pixels of the frame, as in `click` and `rect`: project with the camera, then add the position of the image, `ImGui::GetItemRectMin() - ImGui::GetMainViewport()->Pos`. `visible` = not hidden behind another atom;
- the semantic one, for example `select_atom`.

A test then clicks at `x`,`y`, asks for the selection, and compares it with what `select_atom` does. The command alone would not notice a broken hit test.

## Protocol
Pipe `\\.\pipe\imgui-remote-<name>`, one JSON object per line, UTF-8. One client at a time; a client may open the pipe for one request only. Opening it again at once can answer `ERROR_PIPE_BUSY` for a moment: wait (`WaitNamedPipe`) and retry.
Request `{"op": ..., "id": any}`; answer `{"id", "ok", "result", "changed", "warnings"}` or `{"ok": false, "error": {"code", "message"}, "changed"}` with code `not_found`, `bad_request`, `failed` or `timeout`. An error never ends the session. `timeout` comes from `wait`, or from a request that ran longer than `ConfigWatchdogKillTest`.
`changed` = `opened`, `closed`, `moved` (windows), `focus`, and `text`: per window the lines that disappeared (`- x,y text`) and appeared; lines that only moved are counted (`~ 7 lines moved`).
`ref` = `//Window/item`, `//Window/**/item`, or the id `#1A2B3C4D` from `items`. Coordinates are pixels of the frame. `/` inside a name is written `\/`.
- Window: the visible title is enough, and a trailing ` *` (unsaved changes) does not matter. `###id` of its name or its `#1A2B3C4D` do too.
- `//Window/item` is the path of ImGui IDs: a row `Sample 1###row` is `//Window/###row` there.
- `//Window/**/item` is the name a person sees, at any depth: `//Project/**/Sample 1`. When it is not among the items, the window and its panels are scrolled through, up to 200 pages, so rows of an `ImGuiListClipper` list are found too. Several items with that name are an error `failed` with their ids, none is `not_found` with the closest names. Closed tree rows are searched only when the path names them: `//Project/**/Models/One diode`. The Test Engine keeps 31 bytes of a label; a longer name is compared with the text on the screen, so it has to fit into its panel; when it does not, take the id from the closest names in the error.

| op | arguments |
|---|---|
| `windows` | |
| `items` | `ref` window or item, `depth` |
| `text` | `window` (all when missing) |
| `click` | `ref` or `x`,`y`; `button` left, right, middle; `double` |
| `hover` | `ref` or `x`,`y`: waits for the tooltip, which comes back in `changed` |
| `set` | `ref`, `value`: check box or tree row bool, field number or text, list option by name; `enter` false = do not confirm |
| `type`, `key` | `text`; `chord` such as `Ctrl+S`, `count` |
| `menu` | `path` list of visible names, `window` (main menu bar when missing) |
| `drag` | `from` {`ref` or `x`,`y`}, `to` {`ref`, `x`,`y` or `dx`,`dy`}, `button` |
| `scroll` | `ref` or `x`,`y`; `amount`, `x_amount` |
| `focus`, `close` | `window` |
| `wait` | until no job runs and the text stands still, or `text` is shown, or `gone` is not; `timeout_s` up to 600 |
| `screenshot` | `file` (a name, written to the output folder), `window` |
| `commands`, `run` | ; `name`, `arguments` |
| `hello` | gives `protocol` (1), `pid`, `frame` |
| `quit` | |

Every request that acts (`click`, `menu`, `key`, `run`, ...) may carry `file_dialog`: a list of paths. A native file dialog opened by this request returns them at once; they do not wait for a later dialog.
A click goes to the item as a person would: it opens the tree rows named in the path, scrolls, brings the window to the front. It never moves or resizes windows and never closes a dialog; an item that is disabled, covered, blocked by a modal dialog or shares its ID with another widget is an error that says so.
Rows of an `ImGuiListClipper` list exist only while they are in view: `items` does not list the others, use `//Window/**/row` or `scroll`.
Every request is logged to `<output>/requests.jsonl` with its time and error. The program ends by itself after 30 minutes without a client.

Application code (commands, shortcuts, file dialog answers, `runningJobs`) runs on the main thread before `NewFrame`, like the handler of a keyboard shortcut. A command that calls ImGui (`OpenPopup`, `SetWindowFocus`) must keep that for its next frame, exactly as for a shortcut.
