# SafeSave

**Papyrus-Safe Save Deferral Gate for Starfield (1.16.244.0+)**

SafeSave is a native SFSE plugin that protects Starfield save files from mid-burst Papyrus script activity. When a QuickSave, AutoSave, or Manual Save is triggered while non-latent Papyrus stacks or queued zero-frame script calls exceed configurable thresholds, SafeSave defers the save on the main thread until script activity settles for a continuous calm window—or until a hard timeout cap is reached so saving is never blocked indefinitely.

## Features

- **Covers all standard save paths**: QuickSave (`F5` / quick-full-save mods), AutoSave (cell transitions, rest, wait, travel), Pause Menu Manual Save & Overwrite, and console `save`.
- **Excludes sleeping latent timers**: Only counts active non-latent Papyrus stacks (`Running`, `WaitingOnOtherStack`, `WaitingOnGuard`) and queued zero-frame calls; sleeping `Utility.Wait` / latent timers do not block saves.
- **Instant ExitSave bypass**: Quit to Main Menu and Quit to Desktop ExitSaves pass straight through with zero delay.
- **Safe cancellation**: Pending deferred saves are automatically cancelled if a load/revert, quit, or main-menu reset occurs.
- **Drain-aware grace extension**: Automatically extends waiting past the 30s base timeout (up to 60s hard ceiling) while heavy bulk-transfer script bursts are actively draining, and commits immediately if load stalls for a full sample window.
- **Native HUD notifications**: Optional native Starfield HUD toasts for deferral, periodic long-drain progress, duplicate save keypresses, clean settlement duration, and actionable timeout notices (zero toasts on calm pass-through saves and ExitSaves).
- **Caller-aware diagnostics**: Timeout logs include initial/peak/final active counts, drain-extension status, and SEH-guarded `CallerScript -> TargetScript` attribution.
- **Zero mod/ESP dependencies**: Pure C++ SFSE plugin with no `.esm` plugin and no third-party DLL dependencies.

## Requirements

- **Starfield** `1.16.244.0+`
- **Starfield Script Extender (SFSE)** `0.2.21+`
- **Address Library for SFSE Plugins** (Format 5)

## Installation

Install the release archive with your mod manager (Vortex or Mod Organizer 2), or extract manually so the files land at:

```text
<Starfield>\Data\SFSE\Plugins\SafeSave.dll
<Starfield>\Data\SFSE\Plugins\SafeSave.ini
```

If `SafeSave.ini` is missing on launch, SafeSave auto-generates a default configuration file in the same folder.

## Configuration (`SafeSave.ini`)

Edit `Data\SFSE\Plugins\SafeSave.ini` and restart Starfield to apply changes.

| Section | Key | Default | Description |
| --- | --- | --- | --- |
| `[General]` | `bEnabled` | `true` | Master enable switch; `false` passes all saves straight through. |
| `[General]` | `bGateQuickSave` | `true` | Gate QuickSaves when Papyrus activity exceeds thresholds. |
| `[General]` | `bGateAutoSave` | `true` | Gate AutoSaves when Papyrus activity exceeds thresholds. |
| `[General]` | `bGateManualSave` | `true` | Gate Pause Menu and console manual saves when Papyrus activity exceeds thresholds. |
| `[General]` | `bBypassExitSave` | `true` | Always allow ExitSaves straight through with zero delay. |
| `[Thresholds]` | `uMaxActiveStacks` | `12` | Max active non-latent Papyrus stacks allowed without deferring (range `0-10000`). |
| `[Thresholds]` | `uMaxQueuedCalls` | `2` | Max queued zero-frame script calls allowed without deferring (range `0-10000`). |
| `[Thresholds]` | `uSettleWindowMs` | `350` | Continuous calm duration (ms) required before committing a deferred save (range `100-5000`). |
| `[Thresholds]` | `uMaxWaitMs` | `30000` | Base timeout (ms) before checking drain extension or committing (range `1000-120000`). |
| `[Thresholds]` | `uPollIntervalMs` | `100` | Main-thread poll interval (ms) while waiting for scripts to settle (range `25-1000`). |
| `[Thresholds]` | `bEnableDrainExtension` | `true` | Extend waiting past `uMaxWaitMs` while `active + queued0` load is actively draining. |
| `[Thresholds]` | `uMaxDrainWaitMs` | `60000` | Absolute hard wait ceiling (ms) during drain extension (range `uMaxWaitMs-180000`). |
| `[Thresholds]` | `uDrainCheckIntervalMs` | `2000` | Rolling progress sample interval (ms) used to detect active draining vs. stalls (range `500-10000`). |
| `[Thresholds]` | `uMinDrainDrop` | `10` | Minimum net drop in `active + queued0` (or `>= 5%`) per sample window to count as draining (range `1-10000`). |
| `[UI]` | `bShowHudNotifications` | `true` | Show native HUD toasts on deferral, long drains, duplicate saves, completion, and timeout. |
| `[UI]` | `uHudProgressIntervalMs` | `5000` | Periodic HUD progress interval (ms) during long drains (`0` = disabled, range `2000-30000`). |
| `[Logging]` | `bVerboseLogging` | `false` | Log per-poll settle resets, pass-through saves, script samples on deferral/extension, and `Save_Impl` telemetry. |

## Logs

SafeSave writes its log to:

```text
Documents\My Games\Starfield\SFSE\Logs\SafeSave.log
```

With `bVerboseLogging = false`, the log records startup configuration/hook status (plus any INI clamping warnings), deferrals, drain extensions, settlements, timeouts (including peak/initial/final counts and `CallerScript -> TargetScript` attribution), and ExitSave bypasses.

## Building from Source

Requires Visual Studio 2022 (MSVC x64 C++23), CMake 3.30+, Ninja, and `VCPKG_ROOT` configured with CommonLibSF dependencies (`vcpkg.json`).

```powershell
cmake --preset build-release
cmake --build --preset release
```

## License

Licensed under the [GNU General Public License v3.0](LICENSE) with the CommonLibSF [Modding & GPL-3.0 Linking Exceptions](EXCEPTIONS).
