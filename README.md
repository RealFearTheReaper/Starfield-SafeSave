<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/pipeline-dark.svg">
  <img alt="SafeSave Papyrus-safe save deferral gate pipeline for Starfield" src="assets/pipeline-light.svg" width="100%">
</picture>

# SafeSave

**Papyrus-Safe Save Deferral Gate for Starfield (`1.16.244.0+`)**

SafeSave is a native Starfield Script Extender (SFSE) plugin that protects your save files from heavy mid-burst script activity. When you trigger a save while active Papyrus stacks or queued script calls are spiking, SafeSave holds the save briefly on the main thread. It commits as soon as script activity stays calm, or hits a hard timeout ceiling so saving is never blocked forever.

## Key Features

- **Covers every standard save path:** Gates QuickSave (`F5` and quick-full-save mods), AutoSave (cell transitions, rest, wait, travel), Pause Menu Manual Save and Overwrite, and console `save`.
- **Ignores sleeping timers:** Counts only active non-latent Papyrus stacks (`Running`, `WaitingOnOtherStack`, `WaitingOnGuard`) and queued zero-frame calls. Sleeping `Utility.Wait` and latent timers never delay a save.
- **Instant ExitSave bypass:** Quit to Main Menu and Quit to Desktop ExitSaves pass straight through with zero delay.
- **Safe cancellation:** Pending deferred saves cancel automatically if you load a save, revert, quit, or return to the main menu.
- **Drain-aware grace extension:** Extends waiting past the 30-second base timeout (up to a 60-second ceiling) while heavy bulk-transfer bursts are still actively draining. Commits immediately if load stalls for a full sample window.
- **Native HUD notifications:** Optional native Starfield HUD toasts report deferrals, long-drain progress, duplicate keypresses, settle times, and timeouts. Calm pass-through saves and ExitSaves stay completely silent.
- **Caller-aware diagnostics:** Timeout logs record initial, peak, and final active counts, drain-extension status, and SEH-guarded `CallerScript -> TargetScript` attribution.
- **Zero save dependency:** Pure C++ SFSE plugin with no `.esm` plugin and no third-party runtime DLLs.

## Requirements

- **Starfield** `1.16.244.0+`
- **Starfield Script Extender (SFSE)** `0.2.21+`
- **Address Library for SFSE Plugins** (Format 5)

## Installation

Download the latest FOMOD archive (`SafeSave_v1.1.0_FOMOD.zip`) from [GitHub Releases](https://github.com/RealFearTheReaper/Starfield-SafeSave/releases).

### Mod Manager (Recommended - Vortex or Mod Organizer 2)

Install the archive directly in Vortex or Mod Organizer 2. The built-in FOMOD installer places `SafeSave.dll` into `Data\SFSE\Plugins\` and lets you choose one of four configuration presets:

1. **Standard - HUD Toasts Enabled (Recommended):** Installs stock `v1.1.0` defaults with native HUD status toasts and clean logging.
2. **Silent HUD (No On-Screen Toasts):** Sets `[UI] bShowHudNotifications = false` while keeping identical deferral protection.
3. **Verbose Diagnostics (Troubleshooting):** Sets `[Logging] bVerboseLogging = true` for per-poll settle resets and `Save_Impl` telemetry.
4. **Skip INI (Keep Existing Config):** Installs only `SafeSave.dll` so an existing customized `SafeSave.ini` is preserved across updates.

### Manual Installation

Extract `00_Core\SFSE\Plugins\SafeSave.dll` and `01_Config_Default\SFSE\Plugins\SafeSave.ini` so the files land here:

```text
<Starfield>\Data\SFSE\Plugins\SafeSave.dll
<Starfield>\Data\SFSE\Plugins\SafeSave.ini
```

If `SafeSave.ini` is missing at launch, SafeSave generates a default file in the same folder.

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

With `bVerboseLogging = false`, the log records startup config, hook status, INI clamping warnings, deferrals, drain extensions, settlements, timeouts (with peak/initial/final counts and `CallerScript -> TargetScript` attribution), and ExitSave bypasses.

## Building & Packaging from Source

Requires Visual Studio 2022+ (MSVC x64 C++23), CMake 3.30+, Ninja, PowerShell 7, and `VCPKG_ROOT` configured with CommonLibSF dependencies (`vcpkg.json`).

```powershell
cmake --preset build-release
cmake --build --preset release
.\scripts\Package-Fomod.ps1 -Version 1.1.0
```

`Package-Fomod.ps1` validates `packaging\fomod\info.xml` and `packaging\fomod\ModuleConfig.xml`, generates the Silent HUD and Verbose Diagnostics INI presets, and outputs `dist\SafeSave_v1.1.0_FOMOD.zip`.

## License

Licensed under the [GNU General Public License v3.0](LICENSE) with the CommonLibSF [Modding & GPL-3.0 Linking Exceptions](EXCEPTIONS).
