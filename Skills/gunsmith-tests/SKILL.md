---
name: gunsmith-tests
description: Run Gunsmith determinism, smoothness and bandwidth tests in PIE through the GunsmithExamplesEditor MCP toolset, with up to 50 or more characters, and read the reports.
---

# Gunsmith determinism tests

Toolset: `GunsmithExamplesEditor.GunsmithTestToolset` (editor, UE 5.8+). The MCP server listens on port 8765.

Launch the editor with the server running:

```
D:\Dev\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe "C:\Dev\Gunsmith\GunsmithExamples.uproject" -ExecCmds="ModelContextProtocol.StartServer 8765"
```

While PIE loads, calls can return "slow task". Retry them.

Starting a test clears the editor's Output Log, as its old lines slow down every later test. The log file in `Saved/Logs` keeps them. The determinism lines of a test only go to its `logDirectory`, as writing them to the editor's log slowed the game down enough to cause divergences.

## Workflow

1. `StartTestSession` with `map`, `netMode` (`ListenServer`, `DedicatedServer`, `Standalone`), `numPlayers`, optional network emulation (`emulationProfile` or `minLatencyMs`/`maxLatencyMs`/`packetLossPercent`), `determinismLogLevel` (1, 2 or 3) and `warmupSeconds`.
   - To test lost inputs on Chaos, use `lostInputFrames` and `lostInputPeriod` instead of packet loss. The server loses the first `lostInputFrames` of every `lostInputPeriod` frames of shooting input, so the same frames are lost in every run. `4`/`15` hits a different part of the fire rate each time, `1`/`7` tests single frames and `12`/`45` tests long gaps.
   - `simulationRate` runs the session at another simulation rate, such as `30` or `120`, for both Chaos and Network Prediction. The project settings come back when the session ends. The last frame in Server.log shows whether it applied: about 12 s of play is 400 frames at 30 Hz and 1500 at 120 Hz.
2. `RunInputScript` with `steps` and `stopAfterSeconds`. It can be called right after the start: the script waits until every player has a pawn and the warmup has passed.
   - Each step has `time`, `duration`, `instance`, and either `action` + `value` (an Enhanced Input action found on the pawn or controller: property name, asset name or `IA_` name) or `command` (a console command run in that world).
3. Poll `GetTestSessionStatus` until `phase` is `Finished`. After `stopAfterSeconds` the session releases every input and waits until there have been no active projectiles for 0.5 seconds, as some apply damage or impulses when they're destroyed. It gives up after 10 seconds and adds a message to the status. It also lists each world, its frame, its local pawn, and any warnings or errors logged.
4. `GetDeterminismReport` with optional `maxDivergences`, `skipStages` and `ignoreFields` (comma lists; `Stage.Field` ignores a field in one stage only).

## Instances

PIE instance 0 is the server (the listen server's own player) and its log net is `Server`. Instance N is the client logged as `ClientN`. With a dedicated server, the clients start at instance 1.

## Animation differences

`GetAnimationReport` lists every anim blueprint variable, montage and anim node that differed between the server and a client on the same simulation frame, with its values on the first frame. Use it to find graph values that are read from live state instead of the frame being animated.

- It needs `determinismLogLevel` 3, which is slow enough to change the result: inputs arrive late and poses are merged. Set `Gunsmith.Animation.MaxPoseTicksPerUpdate 16` for the session so that poses aren't merged, set it back to 0 afterwards, and don't judge `GetDeterminismReport` from a level 3 run.
- `firstFrame` skips differences left over from when players joined, such as turn in place timers.
- `filter` limits it to names containing some text, such as `Node`, `Montage` or a variable name.

## Smoothness

`GetMotionReport` measures how smoothly each client drew every player. Call it after a run, like the other reports. It counts jumps, which are frames that were out of line with the frames on either side.

- Compare the client's own player (`bLocal`) with the other players in the same run. Low frame rates and quick animations also cause jumps, so the count is never zero.
- `OnScreen` is the head relative to the camera, which is what the player sees. If it jumps while `Mesh` and `View` are smooth, the camera and the character aren't drawn at the same time.
- With Network Prediction, `Body` always moves in whole steps. Use `Mesh`.
- Every frame is written to `Motion.csv` in the test's log directory.

## Bandwidth

`GetNetworkReport` measures how much the server sent to each client while the script ran. Start the session with these options:

- `numBots` spawns moving AI characters on the server, near the first player. Use `warmupSeconds` 6 or so with many bots. The count doesn't include the players.
- `bUpdateAnimations` false stops character animation, which is slow with many characters and doesn't change what is sent. Don't use it for determinism, hit or animation tests.
- `timeDilation` runs the script in slow motion. If `simulationFramesPerFrame` in the report is more than about 1, updates were sent together and the result is too low, so lower it. `0.12` works for 50 characters. Script times and `stopAfterSeconds` are in game time, so 3 seconds takes 25.
- `bLimitBandwidth` false ignores the connection's limit. Always use it for this, then compare `kilobytesPerSecond` with `limitKilobytesPerSecond`. The limit applies to each rendered frame, so with it on a slow editor sends less than a real server would.

For 50 characters: `L_TestGym_Chaos`, `DedicatedServer`, `numPlayers` 1, `numBots` 49, `simulationRate` 30, `packetLossPercent` 1, `determinismLogLevel` 0, `warmupSeconds` 6, `bUpdateAnimations` false, `timeDilation` 0.12, `bLimitBandwidth` false, a `Gunsmith.Debug.MoveCharacter 1` step and `stopAfterSeconds` 3. Results vary between runs, so alternate the settings being compared and run each at least 3 times.

## Useful console commands for steps

- `Gunsmith.Debug.LookAt <ActorName or name prefix [height offset] | X Y Z>` aims that instance's local character at another actor or a location. The aim goes through normal input, so the server sees it like a real player's.
- `Gunsmith.Debug.MoveCharacter 1` moves the local character back and forth.
- `Gunsmith.Debug.DeterminismLogPrecision <n>` sets the decimal places of logged vectors (default 3). The cvar is global to the editor process, so set it back afterwards. Raise it when a value sits on a rounding boundary.
- Log level 2 adds an `OwnerPos` line per shooting component per frame (the shooter transform the shot starts from). Skip it with `skipStages` when it isn't needed.

## Maps

- `/Game/Maps/Tests/L_TestGym_Chaos`: async Chaos physics. Slots 0-3 (`IA_EquipWeaponSlot0..3`) hold `WD_Rifle_Chaos` (projectile), `WD_Shotgun` (volume emitter), `WD_BeamRifle` (beam emitter) and `WD_RocketLauncher`. `IA_Grenade` throws `WD_Grenade_Chaos` from the separate grenade component. Physics targets are `BP_Test_Chaos_Sphere_C` and the stack `BP_Test_Chaos_Cube_C_1..6`. Pawns spawn facing +Y, so aim with `LookAt` first.
- `/Game/Maps/Tests/L_TestGym_HitResponse`: every player except player 0 auto-shoots player 0, and four `BP_ShootingActor` AI shooters also fire. Run `Gunsmith.Debug.MoveCharacter 1` on instance 0 to move player 0.

## Reading the report

- `bPassed` means every client compared events and none involving its own pawn diverged.
- Each divergence is `bLocal` (it involves the client's own pawn, which it predicts) or remote (other actors, which the client only sees through replication). Local ones come first, then remote ones, then corrected predictions.
- Kinds:
  - `Mismatch`: the final client value differs.
  - `FrameShift`: the same event happened on another frame. The `F` field gives both frames.
  - `MissingOnClient` / `ExtraOnClient`: the event only happened on one side.
  - `Corrected`: the client's first prediction differed and a resim fixed it.
- Expected differences: a `SimulatedPredicted` + `ForwardSimulate` projectile (the rocket) runs its hit effects everywhere except on the shooter's client, which only applies its damage to its own character. Its lines have `ServerApplied=1`, and the report accepts `Applies=0` and `Impulses=0` on the shooter's client for them. The server's `RadialOverlap`, `RadialVictim` and `Impulse` lines from those hits are counted as `serverOnly` in the client's summary instead of as divergences.
- Values are compared exactly. Don't add tolerances without asking the user.
- Actor names are mapped to the same name on both sides: `Class@P<PlayerId>` for pawns, `Class@G<NetGUID>` for other replicated actors (`Class@H<NetRefHandle>` when Iris is on), and the class name for an actor that is the only one of its class in a world.
- `logDirectory` (`Saved/Gunsmith/Tests/<timestamp>`) holds one log per net, sorted by frame, for grepping the lines around a divergence. `Timeline.log` has every line in the order it was logged, with its time and engine frame.
- To test recovery from a stall, add script steps that run `t.MaxFPS 8` and then `t.MaxFPS 0` about 1.5 s later. Always include the second one, as the cap stays on after the test.

## Live Coding

`LiveCodingToolset.LiveCodingToolset.CompileLiveCoding` recompiles .cpp changes in the running editor. Header and UPROPERTY changes still need a close, build and relaunch.
