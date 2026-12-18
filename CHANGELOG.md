# Changelog

All notable changes to SafeSave are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- **FOMOD Mod Manager Installer (`packaging/fomod/info.xml`, `packaging/fomod/ModuleConfig.xml`)**: Added Vortex and Mod Organizer 2 FOMOD packaging targeting `SFSE\Plugins\` relative to `Data\` with four configuration presets (`Standard - HUD Toasts Enabled`, `Silent HUD`, `Verbose Diagnostics`, and `Skip INI`).
- **Repeatable FOMOD Packager (`scripts/Package-Fomod.ps1`)**: Added a PowerShell 7 packager that validates FOMOD XML, checks `Data\`-relative destinations, generates the Silent HUD and Verbose Diagnostics INI presets, and builds `dist/SafeSave_v<Version>_FOMOD.zip` with SHA-256 verification.

## [v1.1.0] - 2026-12-05

### Added
- Drain-aware grace extension (`bEnableDrainExtension = true`, `uMaxDrainWaitMs = 60000`, `uDrainCheckIntervalMs = 2000`, `uMinDrainDrop = 10`) that extends waiting past `uMaxWaitMs` while `active + queued0` load is actively draining, and commits immediately if a full sample window stalls.
- Startup INI range clamping with `[warning]` logs for out-of-range numeric settings.
- Expanded native HUD toasts (`uHudProgressIntervalMs = 5000`): periodic progress updates during long drains, duplicate save-keypress acknowledgment, clean settlement duration confirmation, and actionable timeout guidance.
- SEH-guarded caller-to-target stack attribution (`CallerScript -> TargetScript`), `queued0=<N> (pending event calls)` reporting when no named frames exist, and peak/initial/final/extended metrics on every `Settled` and `Timeout` log line.

### Changed
- Increased default base wait timeout `uMaxWaitMs` from `15000` ms to `30000` ms.
- Updated `SafeSave.ini` with self-documenting units, defaults, and safe clamped ranges.

## [v1.0.0] - 2026-12-04

### Added
- Papyrus-safe save deferral gate for QuickSaves, AutoSaves, Pause Menu saves/overwrites, and console `save` on Starfield 1.16.244.0+ (SFSE 0.2.21+, Address Library Format 5).
- Non-latent stack and queued zero-frame call auditing (`Running`, `WaitingOnOtherStack`, `WaitingOnGuard`) with automatic exclusion of sleeping latent timers.
- Continuous settle window (`uSettleWindowMs = 350`), hard timeout cap (`uMaxWaitMs = 15000`) with top-active-script diagnostics, and immediate ExitSave bypass.
- Configurable `SafeSave.ini` with auto-generation, native Starfield HUD toast notifications, and clean default logging (`bVerboseLogging = false`).
