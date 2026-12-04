# Changelog

All notable changes to SafeSave are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [v1.0.0] - 2026-12-04

### Added
- Papyrus-safe save deferral gate for QuickSaves, AutoSaves, Pause Menu saves/overwrites, and console `save` on Starfield 1.16.244.0+ (SFSE 0.2.21+, Address Library Format 5).
- Non-latent stack and queued zero-frame call auditing (`Running`, `WaitingOnOtherStack`, `WaitingOnGuard`) with automatic exclusion of sleeping latent timers.
- Continuous settle window (`uSettleWindowMs = 350`), hard timeout cap (`uMaxWaitMs = 15000`) with top-active-script diagnostics, and immediate ExitSave bypass.
- Configurable `SafeSave.ini` with auto-generation, native Starfield HUD toast notifications, and clean default logging (`bVerboseLogging = false`).
