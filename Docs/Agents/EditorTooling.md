# Editor tooling

Run from Git Bash in **your own checkout** (or a subdirectory); most tools need the editor open unless noted.
The gated Python tools also work from PowerShell. Every checkout needs an `Engine` symlink to the installed
engine (`editor.py` can also use Unreal's registry or an explicit `UE_ENGINE_DIR`).

## Starting, stopping, building

| Task | Command |
|---|---|
| Start the editor and wait until its tool servers answer | `Tools/editor.sh start` |
| Close only this checkout's editor (no forced shutdown) | `Tools/editor.sh stop` |
| Build the C++ (editor must be **closed**, it locks the DLL: LNK1104) | `Tools/puzzle.sh --build -seed=1` |

The build log is `Saved/PuzzleBuild.log`; look for `Result: Succeeded` and `error C`/`error LNK` lines.
After building, start the editor again and recompile any Widget Blueprints whose C++ parent changed.

## Editor gate: one editor per checkout

Each checkout runs **its own editor**, so agents in different checkouts (Claude in `E:\HappinessUE`, Codex in
`E:\Happiness_Art`) work at the same time. Within a checkout, one owner at a time uses that editor: an agent,
or the user taking it for a playtest (e.g. `ron-playtest`).

State lives in `%LOCALAPPDATA%/Happiness/AgentGate/gate.sqlite3`, one record per checkout: owner (agent, task,
heartbeat, editor PID), waiting requests, the tool call in progress, and the checkout's **Epic MCP port**. SQLite
transactions make acquisition atomic. Gate files are local runtime data, not Git artifacts.
`HAPPINESS_EDITOR_GATE_DIR` can override the directory; every agent must use the same absolute directory.

Choose one identity per active agent session, and keep it for subsequent shell calls:

```bash
export HAPPINESS_AGENT_ID=codex-art          # Claude uses claude-gameplay
Tools/editor.sh start --task "Inspect menu"  # takes this checkout's editor, launching it if needed
Tools/editor.sh status                       # every checkout: owner, requests, port
python Tools/umg.py set_target_umg_asset '{"asset_path":"/Game/General/UI/WBP_GameSelect"}'
# ...inspect/edit, compile, visually verify, save...
Tools/editor.sh release                      # the editor stays open for the next owner
```

In PowerShell use `$env:HAPPINESS_AGENT_ID = 'codex-art'` and `python Tools/editor.py start`.
Environment settings must be supplied again if your shell tool starts a fresh process each call.
`--agent` sets identity only for that invocation; UMG/MCP still need the environment variable.
An identity owns at most one checkout's editor at a time.

**Ports.** Each checkout is given its own MCP port the first time it's used (`E:\HappinessUE` 8000,
`E:\Happiness_Art` 8001). `start` launches the editor with `-ModelContextProtocolPort=<port>
-ModelContextProtocolStartServer` and also writes the port into the checkout's local
`Saved/Config/WindowsEditor/EditorPerProjectUserSettings.ini`, so an editor opened by hand on that checkout
serves on the same port. `mcp_call.py` targets its checkout's port automatically (`UE_MCP_URL` overrides it).
The UmgMcp plugin already picks a free port per editor and publishes it with the project path and PID.

**Waiting for an editor.** If another owner holds your checkout's editor, `start` fails without touching the
editor and records a request (or use `Tools/editor.sh request --task "..."`). Work on source/art meanwhile.
The owner checks `status` at least every 60 seconds and between asset edits; when someone is waiting, it
finishes the current operation, ends PIE, saves, and releases. Handoff is cooperative. A heartbeat is
refreshed by each tool call; use `heartbeat` while doing independent work.

**Rebuilding C++.** `Tools/editor.sh stop` closes only this checkout's editor and keeps ownership; build, then
`start` again. Other checkouts' editors keep running.

**Playtesting.** Take the checkout's editor before playing in it (`HAPPINESS_AGENT_ID=ron-playtest`,
`start --task "Playtest"`, `release` afterwards) so no agent edits under you. A **Standalone Game** launched
from an editor is a second `UnrealEditor.exe` for the same checkout, which blocks tool calls there until it
closes. A packaged build or a device doesn't affect the gate at all. Check for PIE with
`python Tools/mcp_call.py EditorToolset.EditorAppToolset IsPIERunning '{}'`.

**Routing checks.** UMG routing requires **both** exact `project_file` and live process ID in instance
metadata; stale discovery files and other checkouts' instances are ignored. Client IDs include agent and
checkout. Epic MCP requests verify that the checkout's port is owned by that checkout's editor PID. Tool calls
are serialized per checkout and ownership can't be released during a call. These wrappers are a cooperative
guard, not an OS security boundary: don't bypass them with raw sockets or start a second editor on the same
checkout.

**Recovery.** Heartbeats never automatically expire ownership. For a crashed agent/tool, first confirm that it
is gone and arrange a safe shutdown of that checkout's editor; then
`python Tools/editor_gate.py recover --confirm-abandoned` (from that checkout). Recovery refuses while that
checkout's editor or a recorded tool process is running. Never reclaim merely because a heartbeat is old.

## File locks

Each checkout has its own copy of every file, and git can't merge two checkouts' edits to the same `.uasset`.
So before changing an asset, lock it. Text files (source, docs, config) merge like any code: don't lock them. Locks live in the same gate database and are shared by every checkout;
each is held by one agent identity.

```bash
python Tools/editor_gate.py lock /Game/Happiness/UI/WBP_Happiness --task "Hint button art"
python Tools/editor_gate.py locks                     # every lock: path, agent, task, checkout
python Tools/editor_gate.py unlock /Game/Happiness/UI/WBP_Happiness
```

- **Names:** an asset as `/Game/Folder/Asset` (object paths like `.../WBP_X.WBP_X` and graph paths like
  `...:DoHint` count as the same asset) or as its file `Content/Folder/Asset.uasset`. Any other file by its path
  in the checkout, e.g. `Source/Happiness/UI/HintInfoWidget.cpp`. Git Bash rewriting `/Game/...` arguments into
  `C:/Program Files/Git/Game/...` is handled.
- **Enforced for assets.** `mcp_call.py` refuses any Epic MCP call that names an asset you haven't locked,
  unless the tool only reads (names starting `get`/`find`/`read`/`list`/`describe`/`search`/`query`/`is`, plus
  `RenderWidget` and the PIE tools). An import (`folder_path` + `asset_name`) needs the lock on the new asset.
  `umg.py` refuses commands that change a widget unless you hold the lock on the current
  `set_target_umg_asset` target; reading the tree and querying properties are free.
- **Keep the lock until your change is shared.** `unlock` refuses while the file has uncommitted or unpushed
  changes in your checkout, so the next agent never edits a stale copy. The user commits; unlock after the
  commit is pushed. `unlock --force` drops a lock regardless (for an abandoned change you've reverted).
- **Start from the latest version.** `lock` fetches and refuses if GitHub has a newer version of the file than
  your checkout: pull first.
- Locks don't expire. When you're blocked by a lock, do other work or ask the user; never edit around it.

All these scripts are versioned and work on the checkout they live in. `puzzle.sh` and `mcp.sh` get the
project and `Saved` paths from `Tools/checkout_env.sh`, and use the checkout's `Engine` symlink (every checkout
needs one, pointing at the installed engine). `puzzle.sh --build` refuses while this checkout's editor is open;
each agent builds only its own checkout.

- **One build at a time on this machine.** UnrealBuildTool keeps a single log for every checkout
  (`%LOCALAPPDATA%/UnrealBuildTool/Log.txt`), so a build started while another checkout is building fails at
  once. `puzzle.sh --build` waits (up to 30 minutes) for any other build to finish first.
- **Builds use the engine's real path.** `checkout_env.sh` resolves the `Engine` symlink (to
  `E:/UE4/UE_5.8/Engine`). Building through the symlink path one time and the real path another includes engine
  headers by two paths, which fails with redefinition errors (`'FGenericPlatformTypes': 'struct' type
  redefinition`, `PLATFORM_32BITS should not be defined`). If a checkout shows those, delete its `Intermediate`
  folders (project and `Plugins/*`) and build again.

## The two tool servers

The editor hosts two servers, each with a small command-line client in `Tools/`:

| Server | Client | Use it for |
|---|---|---|
| **Epic MCP** (HTTP, `http://127.0.0.1:<checkout port>/mcp`) | `python Tools/mcp_call.py <toolset> <tool> '<json>'` | Blueprint graphs, compiling, reparenting, saving, assets, importing, rendering |
| **UmgMcp** (third-party plugin, local socket) | `python Tools/umg.py <command> '<json>'` | Widget layouts: the designer hierarchy and widget properties (see [UMG.md](UMG.md)) |

Both clients take `--max N` to limit how much of the reply is printed.

### Finding Epic MCP tools and their arguments

Never call MCP `describe_toolset`: its schemas are huge (BlueprintTools alone is ~72K characters). Use the
lookup script instead:

```
Tools/mcp.sh -toolsets                                   # toolset names
Tools/mcp.sh -find=import                                # search tools by keyword
Tools/mcp.sh -list=editor_toolset.toolsets.asset.AssetTools
Tools/mcp.sh -describe=editor_toolset.toolsets.asset.AssetTools.save_assets
```

Toolset names are long, e.g. `editor_toolset.toolsets.blueprint.BlueprintTools`. Object arguments are
`{"refPath": "/Game/Path/Asset.Asset"}`. In the project's own tools (`HappinessMCPLookup.*`), optional string
arguments still have to be passed (use `""`).

### Common calls

```bash
B=editor_toolset.toolsets.blueprint.BlueprintTools
python Tools/mcp_call.py $B compile_blueprint '{"blueprint": {"refPath": "/Game/Happiness/UI/WBP_Happiness.WBP_Happiness"}}'
python Tools/mcp_call.py $B get_parent       '{"blueprint": {"refPath": "/Game/Happiness/UI/WBP_X.WBP_X"}}'
python Tools/mcp_call.py $B set_parent       '{"blueprint": {"refPath": "/Game/Happiness/UI/WBP_X.WBP_X"}, "parent_class": {"refPath": "/Script/Happiness.MyWidgetClass"}}'
python Tools/mcp_call.py editor_toolset.toolsets.asset.AssetTools save_assets '{"asset_paths": ["/Game/Happiness/UI/WBP_X"]}'
python Tools/mcp_call.py editor_toolset.toolsets.asset.AssetTools duplicate   '{"path": "/Game/Happiness/UI/WBP_A", "new_path": "/Game/Happiness/UI/WBP_B"}'
```

- **Compile results:** `compile_blueprint` returns nothing useful. Check the log instead: note the line count of
  `Saved/Logs/Happiness.log` before compiling and grep the new lines for `error|warning`.
- **Changing an array length and its entries:** ObjectTools.set_properties can reject a full replacement as an ambiguous ArrayAdd. Clear the array with [] first, then set the complete new entries (for example, replacing an eight-icon set with twelve gems).
- **Saving:** save every asset you changed with `AssetTools.save_assets`. A duplicated asset exists only in
  memory until saved. Saving fails while PIE is running.

## Rendering a widget to PNG

```bash
python Tools/mcp_call.py HappinessMCPLookup.HappinessUIToolset RenderWidget \
  '{"widgetBlueprintPath": "/Game/Happiness/UI/WBP_EndScreen", "width": 1920, "height": 1080, "outputFile": ""}'
# -> E:/HappinessUE/Saved/WidgetRenders/WBP_EndScreen.png
```

- The game is landscape, so render at **1920 × 1080** (and check wider mobile aspect ratios when relevant).
- For a populated board layout check, pass `previewPuzzleSize: 3` (3–8) to `RenderWidget` with `WBP_GameSelect`, `WBP_Happiness`, or `WBP_GamePanel`. It creates sample cells and icons only in the render instance, using the actual widget classes and native panel sizing. This checks layout, not puzzle generation or interaction; no asset visibility needs to be changed.
- For hint placement, render WBP_Happiness with previewPuzzleSize: 4 and bPreviewHint: true. This hides popup overlays and shows the hint only in the render instance.
- Native C++ screens can be rendered with their class path in `widgetBlueprintPath`, e.g. `/Script/Happiness.PlayerInfoPanel`. For Player Info, `bPreviewMasterRewards: true` shows five earned gems and seven locked gems only in the render instance.
- It renders the **designer** state: placeholder texts, default visibility, no game running. Anything set at
  runtime (scores, which buttons are locked, mode-dependent tick marks) won't show.

`Tools/render_ui.sh /Game/Path/WBP_Name [w] [h]` does the same through the gate in the current checkout: it starts
the editor if needed, defaults to landscape, and leaves the editor open.

## Work without the editor UI

Source artwork (PNG generation, illustration, typography, palette studies) needs no Unreal process or gate.
Unreal assets must still be loaded/edited/saved through Unreal APIs, never patched as binary files.

Unreal supports headless Python asset processing through `UnrealEditor-Cmd.exe <project.uproject>
-run=pythonscript -script=<script.py>` when the Python Editor Script plugin is enabled. The project's
`.uproject` currently does not explicitly enable that plugin; availability needs checking before using it.
See [Epic's Python scripting documentation](https://dev.epicgames.com/documentation/unreal-engine/scripting-the-unreal-editor-using-python).

Texture import/settings and Blueprint asset inspection/compilation can be implemented as commandlet jobs.
Arbitrary Blueprint graph and UMG widget-tree authoring needs editor APIs/custom project tooling; our current
`umg.py` and Blueprint MCP wrappers talk to live editor servers and do not have a headless backend.
Our `RenderWidget` implementation currently depends on `GEditor`, an editor world, Slate and a GPU render
target. A rendering commandlet would need explicit world/Slate/RHI setup and visual verification; `-nullrhi`
cannot render PNG previews. None of those new authoring/rendering commandlets has been implemented or tested.

For asset-writing or rendering commandlets, use the shared gate as well and keep the same checkout's editor
closed during the job. Read-only puzzle logic jobs can run separately when they don't write assets.

## Importing images

```bash
python Tools/mcp_call.py editor_toolset.toolsets.texture.TextureTools import_file \
  '{"folder_path": "/Game/Happiness/UI/Textures", "asset_name": "T_TitleBackground", "source_file": "E:/path/to/image.png"}'
```

Then save the new asset. Use a `T_` prefix for textures.

## Assets to handle with care

- **Never put copies of existing Blueprint classes into `Content/`** for comparison (for example an old
  version extracted from git). Deleting such copies through `AssetTools.delete` crashed the editor (World
  Partition class registry assertion). Compare old versions some other way.
- `AssetTools.delete` permanently removes an asset; only delete what you created.

## Logs and crashes

- Editor log: `Saved/Logs/Happiness.log` (runtime Blueprint errors show as `Blueprint Runtime Error` /
  `Accessed None`).
- Crash reports: `Saved/Crashes/`.

## Puzzle test harness (no editor needed)

`Tools/puzzle.sh` runs the puzzle commandlet headless and prints only its result:

```
Tools/puzzle.sh -seeds=1-200 -size=6 -diff=2              # batch: failures + SUMMARY line
Tools/puzzle.sh -seed=42 -size=5 -mode=show|trace          # one puzzle in detail
Tools/puzzle.sh -seeds=1-40 -size=6 -diff=2 -explain -mode=trace   # hint explanations per clue type
Tools/puzzle.sh -lesson=all -stage=0 -seeds=0-9            # lesson puzzles for every clue type
Tools/puzzle.sh -lesson=all -campaignmode -stage=6 -seeds=0-4      # campaign puzzles
Tools/puzzle.sh -lesson=Chain -size=4 -diff=0 -seed=193 -tutorial  # a lesson tutorial's generated steps (C<n>: the clue)
Tools/puzzle.sh ... -tutorial -premoves=e:2:3:0/s:2:2:2      # the steps after these moves (eliminate/set:row:col:icon, from 0; '/' between)
Tools/hint_audit.sh [-auditseeds=N]                           # hint audit page: Saved/HintAudit/index.html (every kind of hint per clue type, with example boards)
Tools/puzzle.sh -seeds=1-50 -size=6 -only=NextTo,Span | -exclude=Chain   # free play clue selection
```

Generation's solvability checks skip clues whose inputs have not changed. Constraint clues track row/icon revisions;
legacy analyzers conservatively track entire rows. Revisions are local to each solve, and captured before evaluation
so a clue's own deductions keep it dirty. Add `-nodirtyclues` to use the original full-scan solver. Compare seeded
`-mode=show` outputs with/without that flag when changing this optimization; solutions, ordered clues and solve
results must match (timings will differ).

Each puzzle is solved twice (full clue analysis, and hint by hint with every hint checked against the
solution). A healthy run shows `hintFail=0 withErrors=0`; with `-explain`, the `EXPLAIN` line should report 0
unexplained hints. Difficulty: 0 easy, 1 normal, 2 hard. Sizes 3–8.

### Pre-generated Master pool

`Tools/build_master_pool.py` builds `HappinessClassic/MasterPuzzlePoolData.inl`: 100 single candidates for each
Master clue/stage, retaining the 20 with most solve steps (rating, then source seed break ties), hardest first.
Only the 760 generation seeds are compiled into the game (3,040 bytes); selected puzzles are regenerated once.
No solutions, clue lists or cached ratings are shipped in the table, and no assets or loose files need cooking.
Close this checkout's editor and build HappinessEditor before generation, then run:

```
python Tools/build_master_pool.py --workers 4
# Incrementally rebuild HappinessEditor to include the generated table, then:
python Tools/build_master_pool.py --verify --workers 4
Tools/puzzle.sh -masterpooltest
```

The commandlet's `-nomasterpool` bypasses seed selection. `-masterpoolout=<path>` exports full candidate records;
combined, they use the original contiguous sample-seed range. `--reuse-finished` resumes interrupted batches.
Raw candidates, selected records and validation reports stay in `Saved/MasterPool`. `--write-selected` rewrites
the seed table from those existing selected records without generating candidates again. Regenerate deliberately
when changing clue encoding, Master stage definitions or difficulty scoring. Full pool verification compares
solutions, ordered clue IDs, score, solve steps and RNG state with the selected offline candidates and runs
the ordinary analyze/hint validation. Counter 20 and above use new live seeds beyond the sample range.

## Testing in the game

- Happiness.PreviewMasterTransition [column 1-12] previews the pencil erasing Campaign controls, flipping, and drawing Master Mode controls. No progress is saved. Defaults to column 1; menu only.

- Happiness.PreviewMasterReward [column 1-12] opens the completed Master popup from the menu; press Return to Campaign to preview its collapse into the gem. Append close (Happiness.PreviewMasterReward 1 close) to play the Return action automatically. Happiness.MasterCollapseDuration controls the suction duration (default 0.6 seconds). Defaults to column 1; temporary display state only, no saved progress changes. Development builds only.

- PIE console (`~`) command `Happiness.CompleteAllLessons` marks every lesson complete, which unlocks Campaign
  mode. Development builds only.
- `Happiness.Lessons.*` and `Happiness.Campaign.*` set lesson progress in Lessons and Campaign mode, switching to that
  mode first (`Campaign.*` completes every lesson first if Campaign is still locked; the full list and arguments are at the top of
  `Source/Happiness/HappinessClassic/CampaignDebugCommands.cpp`): `List`, `Reset`, `Clear <Lesson>`,
  `Points <Lesson> <N>`, `Stage <Lesson> <Stage>`, `ToFinal [Lesson]`, `Complete [Lesson]`, `ToColumn <Column>`.
  A lesson is its enum name (`NextTo`) or number; left out, the first unfinished one. `Complete` with the lessons
  screen open plays the completion animation, as if back from its final. `Happiness.Campaign.Master <Lesson> <N>` completes a
  clue and sets its Master Mode puzzles solved; `Happiness.Campaign.MasterAll` does that for every clue with all of them solved. They save the progress: back up
  `Saved/SaveGames/HappinessSave.sav` first if it matters. Development builds only.
- To see a fast UI animation, slow it on the live PIE widget (`ObjectTools.set_properties` on its transient path
  from `obj list class=<Class>`) and take screenshots with the PIE console command `shot showui`: full
  resolution, in `Saved/Screenshots/WindowsEditor/`, far faster than `CaptureEditorImage` (~3.5 s per call).
- `Happiness.SolvePuzzle` fills the open puzzle with its solution and finishes it as if the player had: the
  end screen, scoring, progress and save all run normally. Development builds only.

### Driving PIE from a tool

Start PIE, run console commands in it, click, capture what's on screen, and stop it, all without the editor UI:

```bash
A=EditorToolset.EditorAppToolset
I=HappinessMCPInput.HappinessMCPInputToolset
python Tools/mcp_call.py $A StartPIE '{"options": {"bSimulate": false, "playMode": "PlayMode_InViewPort"}}'
python Tools/mcp_call.py $A IsPIERunning '{}'          # poll until true, then give the game a few seconds to load
python Tools/mcp_call.py $I ExecPIECommand '{"command": "Happiness.SolvePuzzle"}'
python Tools/mcp_call.py $I ClickViewport '{"x": 0.18, "y": 0.08, "button": "Left"}'   # normalized viewport coords
python Tools/mcp_call.py $I TapViewport '{"x": 0.18, "y": 0.08}'   # a finger: touch events, like a phone
python Tools/mcp_call.py $I SetPIEProperty '{"className": "PC_Happiness_C", "propertyName": "InputMode", "value": "NewEnumerator0"}'
python Tools/mcp_call.py $A CaptureEditorImage '{}'    # the whole editor window as a base64 PNG ("data")
python Tools/mcp_call.py $A StopPIE '{}'
```

- **`ExecPIECommand`** runs a console command in the PIE world, as if typed in the game's console (`~`): the game's
  dev commands, engine commands (`slomo 0.5`, `stat fps`), console variables (`Happiness.PreviewAdLayout 1`) and
  log verbosity (`log LogTemp Verbose`). It returns false when PIE isn't running.
- **The game's dev commands** (development builds only): `Happiness.SolvePuzzle`, `Happiness.CompleteAllLessons`, `Happiness.Lessons.*`, `Happiness.Campaign.*`,
  `Happiness.DailyDate`, `Happiness.ResetDaily`, `Happiness.StreakSaver.Set`, `Happiness.Reminder.Test`, `Happiness.PreviewAdLayout`, `Happiness.Ads`,
  `Happiness.LargeBanner`, `Happiness.RemoveAdsToken`, `Happiness.TestAd`. Find them all with
  `grep -rhn 'TEXT("Happiness\.' Source/Happiness`.
- **Taps can stop working in an editor session**: the button gets the press and release (Slate debugger) but
  nothing happens, in every new PIE too, after `LogSlate: Error: SlateUser [0] notified of a touch starting for pointer
  [0] without finding out it ever ended`. Restarting the editor fixes it.
- **`CaptureEditorImage` can return a stale picture** of PIE (seen when the editor window isn't in front: the game
  had moved on to another screen, the capture still showed the old one). `ExecPIECommand` `shot showui` always shows
  the current frame (`Saved/Screenshots/WindowsEditor/`).
- **`CaptureEditorImage` is for screens, not motion.** Each capture takes long enough that an animation or effect
  lasting under a second or so is over before it's taken: a 0.5 s Niagara pulse never showed in any capture. Check
  short effects in the logs, or ask the user to look.
- **`ClickViewport`** uses coordinates normalized to the PIE viewport (0 to 1). To aim from a capture, subtract the
  viewport's top-left corner in the capture and divide by the viewport's size there.
- **Store screenshots at an exact size:** set `NewWindowWidth`/`NewWindowHeight`/`NewWindowPosition` on `/Script/UnrealEd.Default__LevelEditorPlaySettings` (ObjectTools.set_properties), start PIE with `PlayMode_InEditorFloating`, run `Happiness.HideVersionLabel 1`, and take `shot showui`. The PNG is the whole window: crop the side borders and title bar to the requested size. The input tools find a floating PIE window too, and `ScrollViewport` (x, y, delta; negative scrolls down) turns the mouse wheel there, for scroll boxes such as the icon sets list. `Happiness.IconSets.SimulateStore 1` shows the Purchase sets as unbought (reopen the screen).
- **`ClickViewport` can miss buttons.** Its mouse up lands a frame after the down, by when the real cursor's position
  has taken the button's hover away, and a mouse click only counts while hovered: a button gets both events (the
  Slate debugger shows them) and does nothing. `TapViewport` sends touch events, which don't need hover, so its taps
  land every time. Prefer it for pressing buttons.
- **Testing the phone's touch input.** PIE runs in mouse mode (`PC_Happiness.InputMode`, set to touch at BeginPlay
  only on Android and iOS; the grid, icons and clues pick their behaviour from it, and the game panel wires each
  cell for it when the grid is built). Set it with `Happiness.InputMode [touch|mouse]` in the PIE console (left out,
  it toggles) or `SetPIEProperty` (above; the console's `set` is refused in the
  editor) **before** the grid is built: start a new puzzle from the main menu, since Reset Puzzle keeps the cells.
  Then `TapViewport`. `SetPIEProperty` changes the objects in the PIE world only, never class defaults or assets.
- **Which widget took an input:** `SlateDebugger.Event.EnableAllInputFilters`, `SlateDebugger.Event.LogInputEvent 1`,
  `SlateDebugger.Event.InputRoutingModeEnabled 1` (the whole widget path) and `SlateDebugger.Event.Start` through
  `ExecPIECommand`, then read `LogSlateDebugger` in `Saved/Logs/Happiness.log`.
- Moves made this way change the player's save. Undo them before stopping PIE.
- Stop PIE before saving assets. Dev test code must not keep PIE objects alive past PIE (a global
  `TStrongObjectPtr` to a widget in the play world): ending PIE then fails with a fatal "world leaked" error.

### Testing on the Android emulator

Bugs that only happen on a phone can usually be reproduced on the emulator, driven entirely from the shell.

- **Device:** AVD `HappinessPhone` (Android 14 Google Play image, x86_64, 1080x2412 like the user's phone); start it with
  `"$ANDROID_HOME/emulator/emulator.exe" -avd HappinessPhone -no-snapshot -gpu host` and wait for
  `adb -e shell getprop sys.boot_completed` to be 1. `HappinessPhone17` (Android 17) also exists.
- **Build:** the normal APK is arm64 only, and the emulator's ARM translation crashes in UE's startup (SIGILL on an
  `FRSQRTE` it doesn't implement). `bash Saved/package_emu.sh` builds the dev package for x86_64 and installs it on
  `emulator-5554` (`Config/DefaultEngine.ini` is changed for the build only). Always pass `-s emulator-5554` to adb:
  the user's phone may be connected too.
- **Drive it:** `adb shell input tap X Y` (screen pixels), `adb exec-out screencap -p > shot.png`, the game's log with
  `adb logcat -d` (UE lines are tagged `UE`; each carries the frame number, so a frame number that stops advancing
  means a stuck game thread).
- **Console commands:** this build has no console broadcast receiver. Put a command line in
  `/sdcard/Android/data/com.ronsgames.happiness.dev/files/UnrealGame/Happiness/UECommandLine.txt`
  (`../../../Happiness/Happiness.uproject -ExecCmds="cmd1,cmd2"`) and restart the app; delete it afterwards. The Slate
  debugger commands (above) then log which widget each touch reaches.

### Niagara effects in UMG

Niagara draws inside widgets through `Plugins/NiagaraUIRenderer`, a **project fork** of Epic's experimental UE 5.8
plugin. It has the same name, so it replaces the engine copy. The fork adds a material user parameter binding to
the UI sprite renderer (each component can draw with its own material instance), exports `UNiagaraUIWidget` with
`SetNiagaraSystem` / `GetNiagaraComponent`, fixes sprite sizes (scaled to the screen, and full size rather than
double), and takes `SpriteRotation` in degrees like the other renderers (the engine version used radians). Each change is marked "Happiness fork" in the source; reapply them if the plugin is updated from the
engine.

The engine's `NiagaraToolsets` plugin (enabled, editor-only) adds MCP tools to create and edit Niagara systems
(`NiagaraToolsets.NiagaraToolset_System.*`). Its guidance lives in
`Engine/Plugins/Experimental/Toolsets/NiagaraToolsets/Content/Python/skills/`. Example: `NS_IconPulse`, the
icon pulse each grid cell plays when its icon is set (`UGameCellWidget`).

- A UI sprite needs a **UI-domain** material, or nothing is drawn and nothing is reported.
- Templates made from `DirectionalBurst` and similar systems play **once for 1 s**: check the system's Loop
  Behavior and Loop Duration.
- `UNiagaraComponent::ResetSystem` doesn't restart a component that has finished; use `Activate(true)`.
- **`AddSetParameterEntry` crashed the editor** (assertion `!IsRooted()` in `UNiagaraNodeAssignment::GenerateScript`)
  when adding to an existing SetParameters module. Add a new SetParameters module with `AddSetParametersModule` instead.
- The particle VM has no integer `%`: use `x - n * floor(x / n)` on floats in HLSL expressions.
- Examples: `NS_IconShatter` breaks an eliminated candidate icon into a 6×6 grid of falling, spinning pieces (SubUV
  tiles of the icon). `NS_IconFirework`, a copy of it on a 10�10 grid, bursts a solved puzzle's icons outward (velocity away from
  the icon's center, a Drag module ending the burst) and lets them fall slowly as confetti (gravity over drag sets
  the fall speed; each piece's width swings with a cosine so it seems to flip).
- **Unity builds put several `.cpp` files in one translation unit,** so names in their anonymous namespaces can
  clash (C2374 "redefinition"): two end screens both defined `Ink`. Give file-level constants distinctive names.

### Bulk icon-set imports

A one-off Python commandlet can enable Python without editing the project: pass
`-EnablePlugins=PythonScriptPlugin -run=pythonscript -script=<project script.py>`.
Close this checkout's editor, hold editor ownership, and lock all destination assets first.
For Blueprint-defined data assets, `unreal.ToolsetLibrary.get_object_properties` and
`set_object_properties` accept the same JSON as ObjectTools, including texture `refPath` values.
Duplicate an existing icon-set asset, clear `Icons` with `[]`, then assign the new entries and `Id`.
Import production icons at 512x512, use UI/TC_EditorIcon/NoMipmaps settings, save every asset,
and verify eight distinct IDs and valid texture references per set. Keep the full-resolution originals
and preview sheets under `output/imagegen`. These imports do not require collection or unlock-table edits.

### Moving textures referenced by native defaults

AssetTools cancels unattended moves when a native CDO holds the texture (RenameCDOReferences).
Update the constructor paths and rebuild first, then complete the move in a Python commandlet
before reopening the editor. The fresh editor reconstructs the defaults from the new paths.
Private native UPROPERTY defaults cannot be cleared through ObjectTools or Python editor properties.
If Unreal reports deleting an old unreferenced texture but its file remains, resave that old asset
with `save_loaded_asset(asset, only_if_is_dirty=False)` before `delete_loaded_asset(asset)`.
This resolved the legacy 8ball package without raw filesystem edits to a uasset.

- Icon Sets catalogue render: `RenderWidget` accepts `/Script/Happiness.IconSetsPanel` and `previewIconSetIndex` (0 enabled, 1 disabled, 2 purchase, 3 achievement, 5 twelve icons). These are editor-only sample entries, never saved. Render once more after initial asset loading if a sample texture is not ready.

- Remove Ads preview: render `WBP_HappinessMode` with `bPreviewRemoveAds: true`. Only the render instance opens the dialog and shows its normal purchase face; the editor has no phone store. Runtime purchase availability is unchanged.

- Streak Saver shop render: use `/Script/Happiness.StreakSaverPanel` with `previewStreakSaverState` 0 (normal), 1 (broken streak), 2 (pending payment), or 3 (store unavailable). The flag opens only the render instance and supplies sample text with no purchases or save changes.

## Android release builds (Google Play)

Raise `StoreVersion` in `Config/DefaultEngine.ini` first (Play needs a higher version code each upload). Then, with the
editor closed:

```bash
env -u NoDefaultCurrentDirectoryInExePath "/e/UE4/UE_5.8/Engine/Build/BatchFiles/RunUAT.bat" BuildCookRun \
  -project=E:/HappinessUE/Happiness.uproject -platform=Android -cookflavor=ASTC -clientconfig=Shipping -distribution \
  -build -nocompileeditor -cook -stage -pak -package -archive -archivedirectory=E:/HappinessUE/Saved/PlayRelease \
  -utf8output -nop4 -unattended > Saved/PlayRelease.log 2>&1
```

The bundle is `Saved/PlayRelease/Android_ASTC/Happiness-Android-Shipping.aab`; copy it to `Saved/PlayRelease/Happiness-v<N>.aab`.
- Run UAT from `E:/UE4/UE_5.8`, not through the checkout's `Engine` symlink: through the symlink it also sees the
  engine's targets and stops with "multiple Game targets ... no DefaultGameTarget".
- Unset `NoDefaultCurrentDirectoryInExePath` (as for `Tools/ios_package.sh`): with it set, the last Gradle step
  fails with `'gradlew.bat' is not recognized` after the bundle is already signed.
- Extra manifest elements (`<uses-feature>`, ...) go in `Build/Android/ManifestRequirementsAdditions.txt`, one per line. `ExtraManifestNodeTags` in the ini adds attributes to the `<manifest>` tag: elements there fail the package step ("AndroidManifest.xml is invalid ... Name cannot begin with the '<' character").
- The Android compile groups files into different unity units than the editor build, so a file-local name clash
  can show up only here (see the unity build note in AGENTS.md).
- **Rebuild the editor (`Tools/puzzle.sh --build`) after every pull, before a release build.** The cook runs in the
  editor DLL (`-nocompileeditor`) but the game binary is compiled fresh. If a pull changed a class's UPROPERTYs and the
  DLL is older, the cooked Blueprint defaults follow the old layout and the game aborts at startup in
  `FExportArchive::HandleBadExportIndex` (iOS 0.51 and 0.53, Nov 2026). A full cook doesn't help. A Development build
  writes the asset that failed to `Documents/Happiness/Saved/Logs/Happiness.log`; copy it off with `xcrun devicectl
  device copy from --domain-type appDataContainer --domain-identifier com.ronsgames.happiness`.

## iOS builds (Mac mini remote build)

`bash Tools/ios_package.sh [Development|Shipping]` builds, cooks and packages `Saved/IOSPackage/Happiness.ipa`. The PC
cooks; the Mac mini (`ronohara@192.168.2.129`, key in `%APPDATA%\Unreal Engine\UnrealBuildTool\SSHKeys\192.168.2.129\ronohara`)
compiles and signs through Unreal's remote build. Settings: `Config/DefaultEngine.ini` `[/Script/IOSRuntimeSettings.IOSRuntimeSettings]`.
To install on the iPad (plugged into the Mac): `scp` the .ipa to the Mac, then
`xcrun devicectl device install app --device 00008110-0009504A2650401E <ipa>` and
`xcrun devicectl device process launch --device 00008110-0009504A2650401E com.ronsgames.happiness`.

Shipping builds strip the executable's symbol table between the build and the packaging step (`strip_stub` in the
script; `IOS_STRIP=1` does it for Development too, `IOS_STRIP=0` turns it off). Unreal's own iOS strip keeps every
global symbol, about 95 MB of names (239 MB executable, 144 MB stripped). The script keeps the undefined symbols and the
exported `operator new`/`delete`, and fails the build if the export table changes. Shipping builds print no log, so
crash reports from them have no function names either way.

What it needs, each learned the hard way:
- UE 5.8.4 or later: 5.8.3's ".app finalize" step fails on macOS 27 ("Touch UBT generated tiles", no error text; UE-396802).
  5.8.4 also uses the UIScene lifecycle, without which builds don't run on iOS 27.
- iTunes on the PC (the Microsoft Store one is fine). Without it the cook fails: "Failed to SetupSDK for platform 'IOS'".
- A manually managed provisioning profile from developer.apple.com (Development: "Happiness Development") in
  `%LOCALAPPDATA%\Apple Computer\MobileDevice\Provisioning Profiles`, and the Apple Development certificate with an
  exportable private key in the PC's CurrentUser\My store. Unreal on Windows always signs manually; Xcode-managed profiles fail.
- The Xcode app closed on the Mac during builds (the script quits it): it regenerates profiles when the build swaps the
  keychain list. The Mac builds with Xcode 27.2 (`xcode-select`; Xcode 26.1.1 is also installed, as `/Applications/Xcode-26.1.1.app`).
- `MarketplaceRules.dll`/`.pdb` (the Fab plugins' build rules) copied from `%LOCALAPPDATA%\UnrealEngine\Intermediate\Build\BuildRules`
  to the Mac's `~/Library/Application Support/Epic/UnrealEngine/Intermediate/Build/BuildRules` after each engine update.
- `OnlineSubsystemGooglePlay` is allowed only on Android/Win64 in `Happiness.uproject` (its engine folder isn't sent to the Mac).
