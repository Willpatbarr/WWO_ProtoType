# Testing

There are no unit tests. The game tests itself: a command-line switch makes it play a scripted run, log
checks, save screenshots and quit with an exit code.

## Running a test

```
Tools/close_game.sh   # closes a running game (never pkill -f on the project name: it kills shells too)
"$UE/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$PROJ" /Game/WWO/Maps/L_Arena \
  -game -windowed -ResX=1600 -ResY=900 -WWOAutoTest -abslog=/tmp/run.log
```

- Result: the run ends with `AutoTest result: PASS` or `AutoTest result: FAIL (n)`; the exit code is 1 on
  failure. Find the failures with `grep "AutoTest.*FAIL" /tmp/run.log`.
- No run hangs: one still going after its limit (real time; 1200 s for the full run, 600 s for the others,
  `-WWOTestLimit=<s>` to change it) ends with `AutoTest: FAIL did not finish in N s`. The perf test, the
  joiner's stress log and the FootRace bot match keep their own limits. A `-WWOAutoTest...` switch that
  names no test (a typo) ends at once with `AutoTest: FAIL unknown test switch`.
- Your saved loadout is safe: a test run copies `Saved/SaveGames/Loadout.sav` aside as it starts and puts
  the same bytes back as the game closes (a `TestRun: saved loadout put back ...` line says when it had
  to). A run that is killed leaves `Loadout.autotest-backup` beside it; the next test run puts that back.
- Screenshots: `Saved/AutoTest/<NN>_<name>.png`. The number prefix groups them by test.
- Pick the narrowest switch that covers your change. The full run takes several minutes.
- **Without a window** (while someone is using the Mac): add `-nosplash -RenderOffScreen -unattended` (and
  `-nosound`). The game still draws at `-ResX`/`-ResY` and writes real screenshots, but opens no window and
  never takes focus; every autotest, two-copy ones included, runs this way (checked 2026-12-22). `-nullrhi` alone is not enough
  (its splash activates the app and makes a window). `Tools/regress.sh` does this for its no-draw mode always,
  and for the drawn mode with `WWO_OFFSCREEN=1`.

## Regression scenarios

`Tools/regress.sh` runs `-WWORegress`: a few hundred tiny scenarios ("one body shot with the rifle at a
dummy 10 m away", "the poison spike next to an other-team player", "Focus with 5 hits banked"), each set
up, run for a fixed number of ticks, recorded and torn down, and compared value for value with a golden
file in git, `Tools/regress/golden.json`. The numbers are exactly the same every run, so a refactor that
keeps behaviour passes with no differences at all; any difference is a change in behaviour.

**Before a refactor that touches gameplay logic, run `Tools/regress.sh`: it must pass before and after.**

**Which mode.** The default before / after check is the no-draw run, `Tools/regress.sh norender` (about
20 s, every scenario). When the change touches something that exists only when the game draws (the view,
the low reticle and target marks, the real grenade throw, the HUD or menus), also run `drawn-only`: the
drawn window, but only the scenarios whose numbers differ between the modes (the ones with `@render`
golden entries; 11 today, about 20 s). Every other scenario gives the same numbers in both modes, so the
slow full drawn run adds nothing for them. New scenarios get their golden entries with `update-new`. The
full `both` (about 14 min) only when the owner asks for it.

```
Tools/regress.sh norender           # the default: no rendering, every scenario (about 20 s)
Tools/regress.sh drawn-only         # the small window, only the per-mode scenarios (about 20 s)
Tools/regress.sh update-new area.,hp.   # golden entries for new scenarios (see "Updating the golden file")
Tools/regress.sh norender -WWORegressOnly=perk.,melee.   # the scenarios whose name contains "perk." or "melee."
Tools/regress.sh both               # both modes, every scenario (about 14 min; when the owner asks)
Tools/regress.sh render             # the small window, every scenario
```

- Output: one `Regress <name>: key=value ...` line per scenario in the log (`Saved/Regress/run-<mode>.log`),
  `Regress DIFF <name>.<key>: golden X, now Y` for each difference, then `Regress result: PASS` or
  `FAIL (n)`; exit code 1 on failure. With both modes the script also fails if the two modes disagree on a
  scenario that should give the same numbers in both (`Regress MODES DIFF ...`). Results:
  `Saved/Regress/results.json` (and `results-<mode>.json`), sorted, one value per line.
- The script never builds, and refuses (exit 2, "build first") when any `.cpp`, `.h` or `.cs` under
  `Source/` is newer than the game module, so a forgotten build can't pass on old code. A git checkout
  touches files too: build after one. `REGRESS_STALE_OK=1` runs anyway.
- A golden file that is not valid JSON is a FAIL (`Regress DIFF golden: ... is not valid JSON`) and is never
  rewritten, not even by an update. Every run first checks that the results text reads back exactly
  (values may hold quotes, apostrophes, backslashes, newlines: `Regress: results text round-trip ok`).
- Windows: `UnrealEditor.exe <proj> /Game/WWO/Maps/L_TestRange -game -nullrhi -nosound -WWORegress
  -abslog=<log>` (no rendering), or with `-windowed -ResX=640 -ResY=360` instead of `-nullrhi`; the exit code
  is the result. (The golden was recorded on the Mac; a Windows run is expected to match, but that has not
  been checked.)
- The saved loadout, settings and key bindings are never written; the run checks that `Loadout.sav` has
  the same bytes at the end (`Regress: saved loadout untouched`).

### What makes it exact

- **A fixed step**: the runner sets `FApp::SetUseFixedTimeStep` with 1/60 s, so every frame is 1/60 s of
  game time however long it takes, and runs as fast as the machine allows. Scenarios count ticks.
- **Gameplay's own random numbers**: gameplay draws through `WWO::FRand` / `FRandRange` / `RandRange` and
  `WWO::RandomInCone` (`WWOTypes.h`). In a normal run those are exactly `FMath`'s; under `-WWORegress`
  they come from a stream seeded at the start of every scenario from its name, so a scenario's numbers
  don't depend on what ran before it, on a filter, or on the order. The engine's shared generator is also
  drawn on by effects, sounds and (when the game draws) other threads, which is why it can't be used.
  Effects, flashes and sounds stay on `FMath` (they don't change any result).
- **The same start**: the empty south end of `L_TestRange` (its dummies, enemies and allies are removed as
  the run starts), the player reset (health, shield, gun, perks, kit charges, status, movement, view) and
  put on the same spot, a fixed loadout (first flora, first weapon, no mods, grenade, abilities or traits,
  Standard frame parts), the shipped settings (`Config/ShippedSettings.json` only), no real input (the
  input mappings are cleared), the HUD hidden, `-nosound` (the sound player's duplicate filter uses real
  time). Each scenario waits 45 ticks after its setup (the weapon swap, eased values at rest).
- **Teardown**: everything of this game's classes that wasn't there when the run started is destroyed
  (what the scenario spawned and what that left: grenades, pools, fog, walls, effects), tuned values put
  back, the player reset again.
- **Match flow** (`match.*`, `WWORegressMatch.cpp`): the range runs the waves, idle. A scenario switches a
  fresh rules object on (`M::Enter`: waves, team deathmatch or the tester, and the game mode's `Begin` under
  it), drives events directly (a hit, a kill, `OnDeath`, `SwitchTeam`, the roster's `Update`) and lets the
  game mode's own `Tick` run what crosses ticks (a wave round, the limits, a respawn); `M::Done` puts the
  level's rules, the roster, the restart timer and the game state's match fields back. In team deathmatch
  the player is never bound or rebalanced by the match (its death binding would outlive the scenario) and
  the roster adds no bots unless asked. A lost round's restart timer is cleared in the tick it is set (it
  would reload the level). The roster scenarios are `NoRenderOnly` (a bot's kit draws on `FMath`).
- Enemies and allies are inert (their data asset's `AiEnabled` is 0 for the scenario) and bots are parked
  with a fixed kit, except in the `enemy.<kind>.attacks`, `enemyhit.bite|leap.*` and `move.*` walk
  scenarios (AI on, unparked).
- **The navmesh** is built at run time and is still building when the run starts (and briefly after some
  teardowns). The `move.*` walks wait until no build is in progress before switching the AI on (logged as
  `Regress move.x: waited N ticks for the navmesh build`, never recorded); nothing builds during a walk.
- **Values are written exactly** (`%.9g`, every float bit), with three stated exceptions, each found by
  running the suite in reverse order (`-WWORegressReverse`): positions (`RecordVec`) to 0.01 cm and view
  angles (`kick_pitch`, `kick_yaw`) to 0.0001 degrees, because the player's eye height carries a float
  residue of about 6e-5 cm that depends on which scenarios ran before (the camera's relative height after
  some earlier scenarios; not pinned down further); and status timers (`slow_left`, `blind_left`) to
  0.1 s, because which of two actors ticks first in a frame is the engine's choice (the order of its tick
  set) and can change with what ran before, which moves a status by one tick. Within one order every
  value is bit-identical run to run. One known exception to "any order": `move.bot.wall` and
  `move.bot.roam` differ by a few millimetres in a reversed run, because there the `wave.*` scenarios
  (which spawn Soldiers through the game mode) run before them; in the normal order they pass. Every
  other scenario, `wave.*`, `loadout.*` and `match.*` included, gives the same numbers reversed. Narrowed down
  (not fixed): `-WWORegressReverse -WWORegressOnly=wave.spawn.soldier,move.bot.wall` alone reproduces it
  (24 differences from the first 30 ticks: a few mm, 0.02 degrees); `wave.spawn.swarm` or `wave.queue.1`
  before it don't, nor does `move.soldier.open` before it in the normal order (a Soldier the harness
  spawns, which lives and walks for 6 s). Ruled out: the navmesh (the body's shapes and the Soldier's gun
  have no collision, `WWOFX::AddShape` opts out of navigation, and the walk's count of ticks with a build
  in progress stays 0); the random streams (seeded per scenario); the Soldier's one static,
  `NextBurstTime` (read only by Soldiers that fire). What differs is a Soldier made by the game mode's
  deferred spawn and destroyed in the tick it was made. Remaining suspect, not confirmed: the engine's
  tick-function set (the Soldier's many component tick functions added and removed in one frame leave
  their slots free in another order, so the bot spawned later ticks at another place relative to the
  player). Nothing found in the harness's teardown or navmesh wait to fix.
- **The loadout scenarios** mute the loadout's `OnChanged` listeners while they equip (the body's grafts
  and the gun would rebuild), work on an empty set of saved configs (the owner's are put back in the same
  tick), hash a save from the class name on (the header before it lists the engine's custom versions loaded
  in the process), and read `Tools/regress/fixtures/Loadout.sav`, a copy of a real saved loadout, so the
  saved format is checked against a real file. A change to the save or net format shows as a different
  `save.md5` / `net.md5`.

### Modes

The suite runs without rendering (`-nullrhi`) and in a 640 x 360 window. Each scenario says whether its
numbers hold in both modes (`EWWORegressModes::Same`, the default), legitimately differ (`PerMode`: golden
keeps `<name>@norender` and `<name>@render`), or need rendering (`RenderOnly`: skipped, and logged as
skipped, without it), or repeat only without it (`NoRenderOnly`: skipped in the window). Today 11 scenarios
are `PerMode`, none `RenderOnly`, and one `NoRenderOnly`: `move.bot.fight`, because a bot's choices (its
reactions, strafes, jumps, bursts) draw on `FMath`'s generator, which a drawn game also draws on from other
threads (two window runs differ). The bots' other walks agree between the modes because no choice they
make there changes their path. Every other scenario gives identical numbers in both modes. Why the
per-mode ones differ:

- `view.reticle_and_marks.*`: without rendering the viewport has no size, so the low reticle's angle is 0
  and nothing is marked (marking works in HUD pixels on the screen).
- `grenade.<id>.throw`: the grenade leaves from a point fixed to the camera, which the reticle angle tilts,
  so with no viewport it leaves about 5 cm lower and lands elsewhere.

The window mode runs at the display's 60 Hz (about real time: the fixed step doesn't help when each frame
waits for the screen), so it is the slow half. Never use `-fullscreen` (it hangs on the Mac).

### Adding a scenario

A scenario is an `FWWORegressScenario` (`Player/WWORegress.h`): a name, `bPvP`, `Setup` (spawn what it
needs with `SpawnDummy` / `SpawnEnemy` / `SpawnAlly` / `SpawnBot`, equip with `EquipWeapon`, `EquipMod`,
`EquipFlora`, `EquipGrenade`, `EquipAbility`, change a float tunable for this scenario only with `Tune`) and
`Step` (called every tick from 0; script input with `Press` / `Hold` / `Move` / `AimAt`; `Record` the
numbers; return true when done). Add it to the list in one of the family files
(`Player/WWORegressGuns.cpp`, `WWORegressKit.cpp`, `WWORegressCombat.cpp`, `WWORegressArea.cpp`, `WWORegressLife.cpp`, `WWORegressMove.cpp`, `WWORegressWaves.cpp`, `WWORegressLoadout.cpp`, `WWORegressMatch.cpp`), generating from the catalogs
where it is natural. Family functions are members of `FWWORegress`, which the gameplay classes name as a
friend, so a scenario can set a perk's private state (`G.PerkState.HitStreak = 5`) or call the host's
checks directly (`AWWOCharacter::GunLimits`, `CheckGunHit`, `ServerGunShot_Implementation`: the
`hostcheck.*` and `hostshot.*` scenarios). See `RECIPES.md`.

### Updating the golden file

**New scenarios**: `Tools/regress.sh update-new <names>` (names or name prefixes, comma-separated). It runs
every scenario without drawing and the named ones in the window, both with `-WWORegressUpdateNew`: an entry
the golden lacks is added (`Regress: golden gains <key>`), every existing entry is left as it is and
compared as usual, then the two modes are compared on the named scenarios. A new scenario marked `Same` that
disagrees between the modes fails (`Regress MODES DIFF`, and a `DIFF` in the window run against the entry
the no-draw run just added): find what drawing changes, or mark it `PerMode` and delete its shared entry by
hand before running `update-new` again. Check with `git diff Tools/regress/golden.json` that the commit only
adds entries.

**Changed behaviour**: `Tools/regress.sh both -WWORegressUpdate` rewrites the golden entries this run produced (a filtered run only
its own). **Only for an intended behaviour change** (a new scenario, a retune, a fix), in its own commit
that says what changed and why, never to make a refactor pass: a refactor that needs a new golden changed
behaviour. Run the suite again afterwards; it must pass.

## Switches

### Scripted tests

| Switch | Covers | Map |
|---|---|---|
| `-WWOAutoTest` | Everything below in one run: fire, ADS, movement, jumps, every gun, grenade, melee, ability and ult, menus, bodies, grafts, maps, mods | `L_Arena` |
| `-WWOAutoTestMenus` | Both menus by injected controller and keyboard input (about 30 s) | any |
| `-WWOAutoTestBody` | Body states, your own body in third person, first-person hands (about 1 min) | `L_Arena` |
| `-WWOAutoTestBody -WWOBodyFlora=<id>` | The same, wearing that flora for the third-person shots (its grafts on the moving body; the loadout guard puts yours back). `-WWOBodyClose`: those shots from about half as far | `L_Arena` |
| `-WWOAutoTestGrafts` | Eight loadouts in the character preview (about 35 s). `-WWOGraftsYaw=<deg>`: its whole-body front shots (34_*_front) from that angle (90: the side, to see how the robot stands). `-WWOGraftsCloseYaw=<deg>`: its close-ups (35_*) from that angle instead of -35 (55: the robot's left side, to see how flush pieces sit) | any |
| `-WWOAutoTestMaps` | Fixed camera views of the level (about 25 s) | every map |
| `-WWOAutoTestMods` | Weapon mods and perks against the mod data | `L_TestRange` |
| `-WWOAutoTestGuns`, `-WWOAutoTestHidden`, `-WWOAutoTestFrames` | Variants inside the mods test: gun screenshots, hidden aim assist, the newer frames and burst counts | `L_TestRange` |
| `-WWOAutoTestTabs` | Character menu's Weapon, Shell and Flora (picker open) tabs fit on one screen; the Weapon tab with each weapon (`80_tab_weapon_<id>`, the gun's render) | any |
| `-WWOAutoTestHover` | Character menu's hover rows with 3, 12 and 40 saved configs (in memory only, never saved; every third a long name): each Loadout tile's row and every choice inside the window, no overlaps, the row stays open from a weapon slot to its last choice and that click lands; Weapon tab fits, mod lists open inside the window (`90_hover_*`, `91_hover_*`; about 2 min). `-WWOHoverCounts=150` (or any list): a weapon row too long to fit, which scrolls. `-WWOHoverGC`: a forced garbage collection before each walk, the repro of the Metal RHI's "Resource is being deleted" crash in the base pass (fixed: `UWWOLoadoutSubsystem::KeepBodyModelsLoaded` keeps body models and every material parameter collection loaded; try `-WWOHoverCounts=3,3,3 -WWOHoverGC` to check it stays fixed) | any |
| `-WWOAutoTestVignette`, `-WWOAutoTestPose` | Low-health vignette steps; your body seen from outside | any |
| `-WWOAutoTestTitle` | Launch screen, a local PvP match, quit to title, host (no map on the command line) | none |
| `-WWOAutoTestTitleJoin`, `-WWOAutoTestTitleJoinFail` | A second copy joins the first (from the list; with `-WWOTitleJoinAddress=<address>` through the "join by address" box, a typo turned away first); a join that fails (with `-WWOTitleJoinAddress=<host> -WWOFakeBuild=x`: a real host on another build refuses it and the title says why) | none |
| `-WWOAutoTestNet`, `-WWOAutoTestPvP` | Host and joiner: co-op, and team deathmatch with forged-shot checks | two copies |
| `-WWOAutoTestFootRace` | FootRace's breach portals and energy: placing in the team's spawn room, the hub refused without energy, an enemy kill's energy, room doorway to the hub and back, the drain, another team's doorway does nothing, running out sends you back, a death in the hub costs a share, the kill feed (no AI kills; breaches and doors), no stall when a door opens or Room3's first Tank comes, doors and levers (all five per team; a shut door blocks, a lever goes live on a breach from its room, the pull, the frozen pool and the split hub kill, one door per breach, the pools swapping, landing in the furthest room), hijacking with two parked bots (the other team's hub doorway refused before a kill; a breacher's kill opens it to the killer's whole team, in the feed; going in lands at the other team's furthest opened room and ends the breach at no cost; the kill bonus both ways; a death ends a hijack; time up brings a hijacker home; the doorway closes after `HijackOpenTime`), the lane rooms' enemies (Room3 fills and refills; each comes out within 1.5 m of a wall marker, at least 8 markers used), the boss room full as soon as the boss is up and kept full (no stall as it fills; refilled at `BossRoomRefill`), stealing a core (taken from its spot; out through your own doorway it heals nothing; into theirs it heals and is spent, the thief goes in as a hijacker; both in the feed), the boss and its cores (only the last door brings it; on its platform and in sight from the floor; shielded; the core and its wave; delivery opens a window; a carrier's death drops it; the other team's delivery heals, never past full; the next window a third longer; the kill wins) (about 60 s) | `L_FootRaceTest` |
| `-WWOAutoTestSurfaces` | Grenades that need a surface on the dressed FootRace map: a pool grenade, a tripmine and a Spore Patches grenade at seven spots (open floor, beside cover and thrown at its face, on top of cover, a side wall's foot, the boss platform, its ramp, the hub); each pool and patch on the surface under it (one landing on cover settles on the floor below), each mine stuck; screenshots `87_surfaces_<spot>` (about 55 s) | `L_FootRaceTest` |
| `-WWOAutoTestLobby` | FootRace's lobby: open with nothing started, the player listed on its team, default bot counts, switching team, the host's bot steppers, a non-host start refused, START RACE (bots per team, everyone in their spawn room, Room1s filling); screenshot `90_footrace_lobby` (about 10 s). `-WWOFootRaceLobby` opens the lobby in any other run (any `-WWO` switch skips it otherwise) | `L_FootRaceTest` |
| `-WWOAutoTestFootRaceBots -WWOBots=7` | A FootRace bot match (4 v 4 with the parked player) played to a win; logs `FootRaceBots:` every 10 s (and `FootRaceBots frames:` avg and worst frame and the enemies alive) (`-WWOFootRaceBotsTime=S`, 1500 by default; about 1040 s with five rooms and the 27000 boss) | `L_FootRaceTest` |
| `-WWOTester -WWOAutoTestTester` | The firing tester (`-WWOTesterGun=<id>`, `-WWOTesterFrames=N`, `-WWOTesterHip`, `-WWOTesterStrafe`, `-WWOTesterNoShot`, `-WWOTesterNoMods`) | `L_TestRange` |
| `-WWOWaveTest` | All 8 waves with god mode; logs AI state and flags anyone stuck (about 4.5 min) | `L_Arena` |
| `-WWORegress` | The regression scenarios against `Tools/regress/golden.json` (`-WWORegressOnly=<a,b>`, `-WWORegressPerModeOnly`, `-WWORegressUpdate`, `-WWORegressUpdateNew`, `-WWORegressReverse`); run it through `Tools/regress.sh` | `L_TestRange` |
| `-WWOTestScoreboard` | Match-end scoreboard (`-WWOKillTarget=N`) | PvP |

### Bot matches and stress

| Switch | Does |
|---|---|
| `-WWOHost`, `-WWOHostPvP`, `-WWOJoin[=address]` | Host co-op, host PvP, join |
| `-WWOBots=N` | Number of bots (PvP) |
| `-WWOStress`, `-WWOStressTime=S` | Timed bot match; logs `Bots:` lines every 10 s. Also turns off mouse, sticks and saved keybinds |
| `-WWOBotsIdle`, `-WWOBotsPeace`, `-WWOBotsLineUp`, `-WWOBotsMarch`, `-WWOBotsStopGo`, `-WWOBotsBusy` | Canned bot behaviour: stand still, don't fight, line up, walk, stop and go, throw and cast constantly |
| `-WWOBotShots`, `-WWOStressShots`, `-WWOFxShots`, `-WWOFxGallery` | Screenshot runs: PvP views, gun effects, the effects gallery |
| `-WWOTestKills`, `-WWOTestFog`, `-WWOTestCharge` | Kill feed and popups; spore fog damage; Static Charge (the last two equip an ability; the loadout guard puts the saved loadout back) |

### Performance

| Switch | Does |
|---|---|
| `-WWOPerfTest` | Walks the map views, logs frame, game-thread, render-thread and GPU time per view (`PerfTest ...`), then quits |
| `-WWOPerfSweep="cvar value\|cvar value,cvar value"` | Holds one view (`-WWOPerfView=N`) and prints each entry's frame time against the plain view |
| `-WWOPerfMove`, `-WWOPerfCsv`, `-WWOProfileGPU` | Swing the camera while measuring; record the engine's CSV profile; dump `profilegpu` |

Timed functions are wrapped in `WWO_PROF` (`Player/WWOProf.h`) and show as `PerfTest code ...` lines.

### Other

`-WWOTitle` forces the launch screen. `-WWOGamerTag=<name>` sets the tag for one run; `-WWONoTestTag`
leaves it empty. `-WWOTimeLimit=S` sets the PvP time limit. Console: `wwo.SkipWave`, `wwo.Wave <n>`, `wwo.BossWindow [team]` (FootRace: drop a boss's shield for its next window), `wwo.Shell <n>` or `wwo.Shell <head> <core> <arms> <legs>` (every robot's shell parts; `-WWOShell=`), `wwo.ShellColor <head|core|arms|legs|skeleton|all> <primary|secondary|glow> <hex|default>` (your loadout's shell part colours, as the Shell tab's picker sets them, saved with the loadout and sent to the other players; `skeleton` is the bare skeleton under the parts: its primary is the frame (joints, struts, hands, and the frame pieces on the parts), its secondary its plates, and `all` is the four parts without it; `default` gives that part its own colour back; `-WWOShellColor=<slot>:<role>:<hex|default>[,...]`, e.g. `-WWOShellColor=all:primary:B3261E,arms:glow:30E0FF`, sets them for one run in memory only: the loadout is not saved that run), `wwo.ShellAnchors 0|1|2` (draw the robots' graft anchors; 2 adds their paths; not in shipping builds), `wwo.AnchorGrafts 0|1` (flora grafts from the anchors, `Config/GraftRecipes.json`; -1 per model, CharacterModels.json `anchor_grafts`, on for the three floras; 0 puts every robot back on the old fitted grafts; `-WWOAnchorGrafts`), `wwo.AnchorVineJoints 0|1` (their vines posed between the two bones where they pass a joint, the default, or rigid on each bone: to see the gaps that opens; the body test logs `Vine joints on ...` with how wide those would be). Each anchor-graft build logs `anchor grafts for ...` with how many pieces were seated (and their mean gap before and after), kept off the face, and pushed or left out by the parts' obstacles, its triangles at each of the three detail levels (by material; VeilSpore's split into kit and mycelium) and how long it took on its worker thread; with `-LogCmds="LogWWO Verbose"` it also logs every plate's and pod's gap (`Anchor seat:` seated, `Anchor fit:` not). `Anchor grafts ready (...)` says how many frames making its meshes took and the longest; `anchor grafts given (built|cached|joined a build)` what giving them to a robot cost; `Anchor grafts: the longest frame ...` each time the dearest frame so far grows; `anchor grafts level a -> b (robot LOD n) at d m from the camera` a robot's grafts stepping with its LOD (the first 12 per robot); `Anchor grafts follow SK_RobotSkeleton's LODs ...` the screen sizes they start at (CharacterModels.json `shell_lod_screen_sizes`) and the distances that makes at 90 degrees and at the camera's field of view. `wwo.AnchorGraftLevel 0|1|2` (`-WWOAnchorGraftLevel=`) shows that level on every robot (-1: each at its own LOD, the default); `wwo.AnchorGraftBudgetMs` (2.5) is how long a frame may spend making their meshes and handing them out. The graft test with `-WWOGraftsLevels` adds each close-up at levels 1 and 2 (`35_grafts_*_close_L1`, `_L2`).

**Any `-WWO...` switch on the command line skips the launch screen**, and a switch containing
`WWOAutoTest` marks the run as a test run (keybinds are not loaded or saved, the gamer tag is `tester`,
the scoreboard is suppressed, the ult starts full).

Code reads switches through `WWOSwitches` (`Has`, `Value`), never `FParse` directly. `WWOSwitches.h`
lists every switch in a comment table, and has one named predicate for each meaning of "test run"
(they match different text: read the comments before picking one). A new switch goes in that table and,
if a person would type it, in the tables above.

## How a scripted test is built

- All test state and code is in the test driver, `FWWOAutoTest` (`Player/WWOAutoTest.h`), not in the
  player controller. `AWWOPlayerController::BeginPlay` calls `FWWOAutoTest::MakeIfAsked`, which reads the
  switches (`FWWOAutoTestModes::Read`, through `WWOSwitches::Has`) and makes a driver only when one asks
  for a test; the controller keeps that one pointer and calls `AutoTest->Tick` once a frame from its own
  `Tick`. With no test switch there is no driver. `FWWOAutoTest::Tick` calls the one `UpdateAuto*Test` for
  the mode. Each test lives in its own `Player/WWOAutoTest<Name>.cpp` (the perf test in `WWOPerfTest.cpp`).
- The driver reaches its controller through `PC->` and is a `friend` of it: tests write the controller's
  input arrays (`PC->Held`, `PC->JustPressed`, `PC->MoveValue`, `PC->LookValue`) and use its menus and
  widgets directly. Actors a test spawns and keeps are referenced in `AddReferencedObjects`.
- The full run is a ladder of timed steps in `UpdateAutoTest` (`WWOAutoTest.cpp`): a step id is seconds
  x 10, tested with `At(T)` / `Next(T)`. Sub-tests return `true` when done.
- Sub-tests with their own clock step with `WWOTest::Crossed(Before, Now, T)`: true on the one frame
  the clock passes `T`.
- `Shot(name)` saves `Saved/AutoTest/<name>.png` and logs the frame's timings. Leave a gap after it: a
  screenshot frame is long. Outside the driver (game mode test code): `WWOTest::Shot(name)`, or
  `WWOTest::ShotPath(name)` for a picture taken later from a timer.
- A check fails by logging to `LogWWO` a line containing both `AutoTest` and `FAIL`:
  `WWOTest::Check(TEXT("<name>"), bOk, What)` writes `AutoTest <name>: <What> ok` or `... FAIL`.
  `WWOTest::Watch` counts them; `WWOTest::Exit` logs the result and sets the exit code
  (`Player/WWOTestRun.*`).
- The loadout: `WWOTest::GuardLoadout` runs when any `-WWOAutoTest...` run starts (once a process, so it
  holds over map loads) and restores `Loadout.sav` at shutdown, after the game's own last save. A test
  equips what it needs and does not back anything up. One that is done with the loadout mid-run can
  call `WWOTest::RestoreLoadout()` to put the file back at once. Test code under any other switch that
  changes the loadout calls `GuardLoadout()` first (the stress harness does for `-WWOTestFog` / `-WWOTestCharge`).
- The game mode's stress and screenshot runs are `FWWOStressHarness` (`Game/WWOGameModeStress.*`), made
  only when the command line has a `WWOStress` switch; the wave test is `Game/WWOGameModeWaveTest.cpp`.
  Neither goes through `WWOTest::Exit`: they print no result line and exit 0.
- What gameplay counts for a test (the host's tally of a joiner's shots, corrections, what a machine drew
  for the host, hits marked) is `FWWOTestTally` (`Player/WWOTestTally.h`): a new test counter is a field
  there, bumped with one `FWWOTestTally::Count(...)` line where it happens and read with
  `FWWOTestTally::Get()`; gameplay never reads it. The writes are empty in a shipping build.
- Tests run on real time (`FApp::GetDeltaTime`), because menus pause the game.
- Test state that must survive a map load has to be file-scope static, not a driver member: the
  controller, and its driver with it, is recreated with the map.
- `JustPressed` is cleared at the top of `PlayerTick`; tests set input from the controller's `Tick`
  (where the driver is ticked). `PlayerTick` does not run while paused, `Tick` does.

Adding a test: see `RECIPES.md`.
