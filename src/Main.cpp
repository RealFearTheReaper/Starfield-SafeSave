// SafeSave v1.1.0 — Papyrus-Safe Save Deferral Gate, Drain Extension & Native HUD Toasts
// Target: Starfield 1.16.244.0+ (SFSE 0.2.21+, Address Library Format 5)
//
// End-user runtime dependencies ONLY:
//   1. Starfield Script Extender (SFSE)
//   2. Address Library for SFSE Plugins (Format 5)
// Compile-time only (statically linked):
//   - CommonLibSF (SFSE::Trampoline, spdlog, REX::W32) + SimpleIni (header-only)
// Zero dependency on any .esm or third-party SFSE plugin.
//
// Verified Starfield 1.16.244.0 Ghidra anchors (Starfield_1_16_244.gpr + versionlib-1-16-244-0.bin):
//   - ADDRLIB_99392  (RVA 0x18844B0): Main::Update
//       +0x205 (RVA 0x18846B5): E8 F6 BA FC FF -> CALL ADDRLIB_98691 (BGSSaveLoadManager::ProcessQueues)
//       Runs every frame on the main thread when not on loading screen (ADDRLIB_883330 == 0),
//       BEFORE isGameMenuPaused (+0x448), so it ticks in both live gameplay and PauseMenu.
//   - ADDRLIB_98691  (RVA 0x18501B0): BGSSaveLoadManager::ProcessQueues()
//       queuedTasks (+0x50): 0x0001 AutoSaveStage1, 0x0002 ForceSave, 0x0004 LoadMostRecent,
//         0x0008 QuickSaveStage1, 0x0010 QuickLoad, 0x0040 LoadGame, 0x0080 LoadNamed,
//         0x0100 AutoSaveStage2, 0x0200 QuickSaveStage2, 0x1000 ExitSaveMenu,
//         0x2000 ExitSaveDesktop, 0x4000 LoadSpecial.
//       countdown (+0x54): int32 frame countdown between Stage 1 and Stage 2.
//   - ADDRLIB_883588 (RVA 0x5E6D6E8): BGSSaveLoadManager** singleton
//   - ADDRLIB_883591 (RVA 0x5E6D700): Main** singleton (quitGame +0x28, resetGame +0x2E)
//   - ADDRLIB_98622  (RVA 0x183C590): BGSSaveLoadManager::SaveGame_Impl(mgr, saveName, deviceID, unk4)
//       +0xCD  (RVA 0x183C65D): E8 CE 01 00 00 -> CALL ADDRLIB_98623 (Save_Impl)
//   - ADDRLIB_98623  (RVA 0x183C830): BGSSaveLoadManager::Save_Impl(mgr, saveFile, deviceID, unk4)
//   - ADDRLIB_98621  (RVA 0x183C3C0): BGSSaveLoadManager::OverwriteGeneratedSave(unused, oldName, deviceID)
//   - ADDRLIB_98657  (RVA 0x1846EF0): BGSSaveLoadManager::IsSavingAllowed(mgr, arg2)
//   - ADDRLIB_93661  (RVA 0x166C190): PauseMenu Save Handler
//       +0x2E  (RVA 0x166C1BE): E8 CD 03 1D 00 -> CALL ADDRLIB_98622 (New Manual Save)
//       +0xCE  (RVA 0x166C25E): E8 5D 01 1D 00 -> CALL ADDRLIB_98621 (Overwrite Generated Save)
//       +0xE6  (RVA 0x166C276): E8 15 03 1D 00 -> CALL ADDRLIB_98622 (Overwrite Custom Save)
//   - ADDRLIB_67151  (RVA 0x0C87EE0): Console Save Handler
//       +0x27  (RVA 0x0C87F07): E8 84 46 BB 00 -> CALL ADDRLIB_98622 (Console 'save')
//   - ADDRLIB_91191  (RVA 0x15CABD0): DebugNotification(text, sound, canThrottle, isWarning)
//       Publishes ShowHUDMessageEvent via ADDRLIB_86800 + ADDRLIB_123824.
//   - ADDRLIB_937585 (RVA 0x5FD9B90): GameVM** singleton (VirtualMachine* at +0xE0)
//   - ADDRLIB_36021  (RVA 0x02C5C60): BSReadWriteLock::UnlockRead(BSReadWriteLock*)
//   - ADDRLIB_138430 (RVA 0x284E8C0): VM +0x3CC8 runningStacksLock, +0x3CD0 allRunningStacks BSTHashMap
//   - ADDRLIB_138030/138486/138032: BSScript::Stack (+0x68 topFrame, +0xB0 frames, +0xB4 stackID,
//       +0xB8 state, +0xBC freezeState); StackFrame (+0x18 owningObjectType);
//       ObjectTypeInfo (+0x10 name BSStringPool::Entry*); Entry (+0x08 next, +0x14 flags, +0x18 inline ASCII).

#include <PCH.h>

#pragma warning(push, 0)
#include <SimpleIni.h>
#pragma warning(pop)

#include <spdlog/sinks/basic_file_sink.h>

namespace SafeSave
{
	// =========================================================================
	// 1. VERIFIED STARFIELD 1.16.244.0 ADDRESS LIBRARY IDs & STRUCT OFFSETS
	// =========================================================================
	namespace Offsets
	{
		// Main::Update -> CALL BGSSaveLoadManager::ProcessQueues (per-frame main-thread tick)
		inline constexpr std::uint32_t  kProcessQueuesSiteID  = 99392;
		inline constexpr std::ptrdiff_t kProcessQueuesSiteOff = 0x205;
		inline constexpr std::uint32_t  kProcessQueuesID      = 98691;

		// Singletons & BGSSaveLoadManager helpers
		inline constexpr std::uint32_t  kSaveLoadMgrSingletonID = 883588;
		inline constexpr std::uint32_t  kMainSingletonID        = 883591;
		inline constexpr std::uint32_t  kSaveGameImplID         = 98622;
		inline constexpr std::ptrdiff_t kSaveImplSiteOff        = 0xCD;
		inline constexpr std::uint32_t  kSaveImplID             = 98623;
		inline constexpr std::uint32_t  kOverwriteGenSaveID     = 98621;
		inline constexpr std::uint32_t  kIsSavingAllowedID      = 98657;

		// Direct Manual / Console Save call sites (all verified 0xE8 CALL rel32)
		inline constexpr std::uint32_t  kPauseMenuSaveID             = 93661;
		inline constexpr std::ptrdiff_t kPauseNewSaveSiteOff         = 0x2E;
		inline constexpr std::ptrdiff_t kPauseOverwriteGenSiteOff    = 0xCE;
		inline constexpr std::ptrdiff_t kPauseOverwriteCustomSiteOff = 0xE6;

		inline constexpr std::uint32_t  kConsoleSaveID      = 67151;
		inline constexpr std::ptrdiff_t kConsoleSaveSiteOff = 0x27;

		// Native HUD toast notification (ShowHUDMessageEvent publisher)
		inline constexpr std::uint32_t kDebugNotificationID = 91191;

		// BGSSaveLoadManager member offsets
		inline constexpr std::ptrdiff_t kSaveMgrQueuedTasksOff = 0x50;  // uint32_t
		inline constexpr std::ptrdiff_t kSaveMgrCountdownOff   = 0x54;  // int32_t

		// Main member offsets (verified in CommonLibSF Main.h + ADDRLIB_98691)
		inline constexpr std::ptrdiff_t kMainQuitGameOff  = 0x28;  // uint8_t
		inline constexpr std::ptrdiff_t kMainResetGameOff = 0x2E;  // uint8_t

		// BGSSaveLoadManager::queuedTasks bitmask (verified in ADDRLIB_98691)
		inline constexpr std::uint32_t kTaskAutoSaveStage1     = 0x0001u;
		inline constexpr std::uint32_t kTaskForceSave          = 0x0002u;
		inline constexpr std::uint32_t kTaskLoadMostRecent     = 0x0004u;
		inline constexpr std::uint32_t kTaskQuickSaveStage1    = 0x0008u;
		inline constexpr std::uint32_t kTaskQuickLoad          = 0x0010u;
		inline constexpr std::uint32_t kTaskLoadGame           = 0x0040u;
		inline constexpr std::uint32_t kTaskLoadNamed          = 0x0080u;
		inline constexpr std::uint32_t kTaskAutoSaveStage2     = 0x0100u;
		inline constexpr std::uint32_t kTaskQuickSaveStage2    = 0x0200u;
		inline constexpr std::uint32_t kTaskExitSaveMenu       = 0x1000u;
		inline constexpr std::uint32_t kTaskExitSaveDesktop    = 0x2000u;
		inline constexpr std::uint32_t kTaskLoadSpecial        = 0x4000u;
		inline constexpr std::uint32_t kTaskExitSaveMask       = kTaskExitSaveMenu | kTaskExitSaveDesktop;
		inline constexpr std::uint32_t kTaskLoadMask           = kTaskLoadMostRecent | kTaskQuickLoad | kTaskLoadGame | kTaskLoadNamed | kTaskLoadSpecial;
		inline constexpr std::uint32_t kTaskDeferrableSaveMask = kTaskAutoSaveStage1 | kTaskForceSave | kTaskQuickSaveStage1 | kTaskAutoSaveStage2 | kTaskQuickSaveStage2;

		// Papyrus VM & BSReadWriteLock anchors (verified in Phase 1)
		inline constexpr std::uint32_t  kVmSingletonID      = 937585;
		inline constexpr std::ptrdiff_t kGameVmImplOff      = 0xE0;
		inline constexpr std::uint32_t  kRwLockUnlockReadID = 36021;

		inline constexpr std::ptrdiff_t kVmStackLockOff     = 0x3CC8;
		inline constexpr std::ptrdiff_t kRwLockWordOff      = 0x04;
		inline constexpr std::ptrdiff_t kVmRunningMapOff    = 0x3CD0;
		inline constexpr std::ptrdiff_t kMapTableOff        = 0x18;
		inline constexpr std::ptrdiff_t kMapSizeOff         = 0x20;
		inline constexpr std::ptrdiff_t kMapFreeOff         = 0x28;
		inline constexpr std::size_t    kMapEntryStride     = 0x18;
		inline constexpr std::ptrdiff_t kMapEntryValueOff   = 0x08;
		inline constexpr std::ptrdiff_t kMapEntryNextIdxOff = 0x10;

		// BSScript::Stack & StackFrame layout (verified in ADDRLIB_138030 / 138486 / 138032 + CommonLibSF)
		inline constexpr std::ptrdiff_t kStackTopFrameOff        = 0x68;
		inline constexpr std::ptrdiff_t kStackFramesOff          = 0xB0;
		inline constexpr std::ptrdiff_t kStackIDOff              = 0xB4;
		inline constexpr std::ptrdiff_t kStackStateOff           = 0xB8;
		inline constexpr std::ptrdiff_t kStackFreezeOff          = 0xBC;
		inline constexpr std::ptrdiff_t kFrameParentOff          = 0x00;
		inline constexpr std::ptrdiff_t kFramePrevFrameOff       = 0x08;
		inline constexpr std::ptrdiff_t kFrameOwningObjTypeOff   = 0x18;
		inline constexpr std::ptrdiff_t kObjTypeNameEntryOff     = 0x10;
		inline constexpr std::ptrdiff_t kStrEntryNextOff         = 0x08;
		inline constexpr std::ptrdiff_t kStrEntryFlagsOff        = 0x14;
		inline constexpr std::ptrdiff_t kStrEntryInlineOff       = 0x18;

		// BSScript::Stack::State enum values
		inline constexpr std::uint32_t kStateRunning                   = 0;
		inline constexpr std::uint32_t kStateWaitingOnLatent           = 3;
		inline constexpr std::uint32_t kStateWaitingOnStackCall        = 4;
		inline constexpr std::uint32_t kStateWaitingOnStack            = 5;
		inline constexpr std::uint32_t kStateWaitingOnStackReturnNoPop = 6;
		inline constexpr std::uint32_t kStateWaitingOnGuard            = 9;
		inline constexpr std::uint32_t kStateWaitingOnStackGuard       = 10;

		// BSReadWriteLock::m_lock bit masks
		inline constexpr std::uint32_t kRwLockReaderMask = 0x00000FFFu;
		inline constexpr std::uint32_t kRwLockWriterMask = 0xFFC00000u;
	}

	// =========================================================================
	// 2. CONFIGURATION (SafeSave.ini via SimpleIni)
	// =========================================================================
	struct Config
	{
		// [General]
		bool bEnabled        = true;
		bool bGateQuickSave  = true;
		bool bGateAutoSave   = true;
		bool bGateManualSave = true;
		bool bBypassExitSave = true;

		// [Thresholds]
		std::uint32_t uMaxActiveStacks      = 12;
		std::uint32_t uMaxQueuedCalls       = 2;
		std::uint32_t uSettleWindowMs       = 350;
		std::uint32_t uMaxWaitMs            = 30000;
		std::uint32_t uPollIntervalMs       = 100;
		bool          bEnableDrainExtension = true;
		std::uint32_t uMaxDrainWaitMs       = 60000;
		std::uint32_t uDrainCheckIntervalMs = 2000;
		std::uint32_t uMinDrainDrop         = 10;

		// [UI]
		bool          bShowHudNotifications  = true;
		std::uint32_t uHudProgressIntervalMs = 5000;

		// [Logging]
		bool bVerboseLogging = false;
	};

	inline constexpr const char* kDefaultIniTemplate =
		"; SafeSave v1.1.0 -- Papyrus-Safe Save Deferral Gate for Starfield 1.16.244.0+\n"
		"; Auto-generated default configuration. Edit and restart Starfield to apply changes.\n"
		"; Out-of-range numeric values are clamped safely at startup (logged as [warning]).\n"
		"\n"
		"[General]\n"
		"; Master enable switch (default: true). Set false to pass all saves straight through.\n"
		"bEnabled = true\n"
		"; Gate QuickSaves, AutoSaves, and Pause Menu / console Manual Saves (default: true).\n"
		"bGateQuickSave = true\n"
		"bGateAutoSave = true\n"
		"bGateManualSave = true\n"
		"; Always allow Quit-to-Menu / Quit-to-Desktop ExitSaves through with zero delay (default: true).\n"
		"bBypassExitSave = true\n"
		"\n"
		"[Thresholds]\n"
		"; Max active non-latent Papyrus stacks allowed without deferring (default: 12, range: 0-10000).\n"
		"; Sleeping/latent timers (Utility.Wait, etc.) are excluded automatically.\n"
		"uMaxActiveStacks = 12\n"
		"\n"
		"; Max queued zero-frame script calls allowed without deferring (default: 2, range: 0-10000).\n"
		"uMaxQueuedCalls = 2\n"
		"\n"
		"; Continuous calm window required before committing a deferred save (unit: ms, default: 350, range: 100-5000).\n"
		"uSettleWindowMs = 350\n"
		"\n"
		"; Base timeout before checking drain extension or committing (unit: ms, default: 30000, range: 1000-120000).\n"
		"uMaxWaitMs = 30000\n"
		"\n"
		"; Main-thread poll cadence while waiting for scripts to settle (unit: ms, default: 100, range: 25-1000).\n"
		"uPollIntervalMs = 100\n"
		"\n"
		"; Extend wait past uMaxWaitMs while active+queued0 load is actively draining (default: true).\n"
		"bEnableDrainExtension = true\n"
		"\n"
		"; Absolute hard ceiling when drain extension is active (unit: ms, default: 60000, range: uMaxWaitMs-180000).\n"
		"uMaxDrainWaitMs = 60000\n"
		"\n"
		"; Rolling sample window for measuring drain progress (unit: ms, default: 2000, range: 500-10000).\n"
		"uDrainCheckIntervalMs = 2000\n"
		"\n"
		"; Min net drop in (active + queued0) per window (or >= 5%) to count as draining (default: 10, range: 1-10000).\n"
		"uMinDrainDrop = 10\n"
		"\n"
		"[UI]\n"
		"; Show native Starfield HUD toasts on deferral, long drains, completion, and timeout (default: true).\n"
		"; Calm pass-through saves and ExitSaves never show HUD toasts.\n"
		"bShowHudNotifications = true\n"
		"\n"
		"; Periodic HUD progress toast interval during long drains (unit: ms, default: 5000, 0 = disabled, range: 2000-30000).\n"
		"uHudProgressIntervalMs = 5000\n"
		"\n"
		"[Logging]\n"
		"; Logs startup, deferrals, drain extensions, settlements, timeouts (with caller->target scripts), and ExitSave bypasses.\n"
		"; Set true to also log per-poll settle resets, pass-through saves, and Save_Impl telemetry (default: false).\n"
		"bVerboseLogging = false\n";

	inline std::uint32_t ReadIniUIntClamped(
		const CSimpleIniA&  a_ini,
		const char*         a_sec,
		const char*         a_key,
		const std::uint32_t a_default,
		const std::uint32_t a_min,
		const std::uint32_t a_max)
	{
		const long raw = a_ini.GetLongValue(a_sec, a_key, static_cast<long>(a_default));
		if (raw < 0) {
			spdlog::warn("Config: [{}] {}={} out of range [{}, {}]; clamped to {}", a_sec, a_key, raw, a_min, a_max, a_min);
			return a_min;
		}
		const auto val     = static_cast<std::uint32_t>(raw);
		const auto clamped = std::clamp(val, a_min, a_max);
		if (clamped != val) {
			spdlog::warn("Config: [{}] {}={} out of range [{}, {}]; clamped to {}", a_sec, a_key, val, a_min, a_max, clamped);
		}
		return clamped;
	}

	inline std::uint32_t ReadIniHudProgressInterval(const CSimpleIniA& a_ini, const std::uint32_t a_default)
	{
		const long raw = a_ini.GetLongValue("UI", "uHudProgressIntervalMs", static_cast<long>(a_default));
		if (raw < 0) {
			spdlog::warn("Config: [UI] uHudProgressIntervalMs={} out of range (0 or [2000, 30000]); clamped to 0 (disabled)", raw);
			return 0u;
		}
		if (raw == 0) {
			return 0u;
		}
		const auto val     = static_cast<std::uint32_t>(raw);
		const auto clamped = std::clamp(val, 2000u, 30000u);
		if (clamped != val) {
			spdlog::warn("Config: [UI] uHudProgressIntervalMs={} out of range (0 or [2000, 30000]); clamped to {}", val, clamped);
		}
		return clamped;
	}

	inline Config LoadConfig()
	{
		Config cfg{};

		const auto exePathStr = REX::W32::GetProcPath(nullptr);
		if (exePathStr.empty()) {
			spdlog::warn("Config: failed to query Starfield path; using built-in defaults.");
			return cfg;
		}

		const std::filesystem::path iniPath =
			std::filesystem::path{ exePathStr }.parent_path() / "Data" / "SFSE" / "Plugins" / "SafeSave.ini";

		std::error_code ec;
		if (!std::filesystem::exists(iniPath, ec)) {
			std::filesystem::create_directories(iniPath.parent_path(), ec);
			std::ofstream out(iniPath, std::ios::binary | std::ios::trunc);
			if (out.is_open()) {
				out.write(kDefaultIniTemplate, static_cast<std::streamsize>(std::strlen(kDefaultIniTemplate)));
				out.close();
				spdlog::info("Config: auto-generated default INI at '{}'", iniPath.string());
			} else {
				spdlog::warn("Config: failed to create default INI at '{}'; using built-in defaults.", iniPath.string());
			}
		}

		CSimpleIniA ini;
		ini.SetUnicode();
		const SI_Error rc = ini.LoadFile(iniPath.c_str());
		if (rc < 0) {
			spdlog::warn("Config: failed to load '{}' (SI_Error={}); using built-in defaults.", iniPath.string(), static_cast<int>(rc));
		} else {
			cfg.bEnabled        = ini.GetBoolValue("General", "bEnabled", cfg.bEnabled);
			cfg.bGateQuickSave  = ini.GetBoolValue("General", "bGateQuickSave", cfg.bGateQuickSave);
			cfg.bGateAutoSave   = ini.GetBoolValue("General", "bGateAutoSave", cfg.bGateAutoSave);
			cfg.bGateManualSave = ini.GetBoolValue("General", "bGateManualSave", cfg.bGateManualSave);
			cfg.bBypassExitSave = ini.GetBoolValue("General", "bBypassExitSave", cfg.bBypassExitSave);

			cfg.uMaxActiveStacks      = ReadIniUIntClamped(ini, "Thresholds", "uMaxActiveStacks", cfg.uMaxActiveStacks, 0u, 10000u);
			cfg.uMaxQueuedCalls       = ReadIniUIntClamped(ini, "Thresholds", "uMaxQueuedCalls", cfg.uMaxQueuedCalls, 0u, 10000u);
			cfg.uSettleWindowMs       = ReadIniUIntClamped(ini, "Thresholds", "uSettleWindowMs", cfg.uSettleWindowMs, 100u, 5000u);
			cfg.uMaxWaitMs            = ReadIniUIntClamped(ini, "Thresholds", "uMaxWaitMs", cfg.uMaxWaitMs, 1000u, 120000u);
			cfg.uPollIntervalMs       = ReadIniUIntClamped(ini, "Thresholds", "uPollIntervalMs", cfg.uPollIntervalMs, 25u, 1000u);
			cfg.bEnableDrainExtension = ini.GetBoolValue("Thresholds", "bEnableDrainExtension", cfg.bEnableDrainExtension);
			cfg.uDrainCheckIntervalMs = ReadIniUIntClamped(ini, "Thresholds", "uDrainCheckIntervalMs", cfg.uDrainCheckIntervalMs, 500u, 10000u);
			cfg.uMinDrainDrop         = ReadIniUIntClamped(ini, "Thresholds", "uMinDrainDrop", cfg.uMinDrainDrop, 1u, 10000u);

			if (cfg.uMaxWaitMs < cfg.uSettleWindowMs) {
				spdlog::warn(
					"Config: [Thresholds] uMaxWaitMs={} < uSettleWindowMs={}; raised to {}",
					cfg.uMaxWaitMs,
					cfg.uSettleWindowMs,
					cfg.uSettleWindowMs);
				cfg.uMaxWaitMs = cfg.uSettleWindowMs;
			}

			cfg.uMaxDrainWaitMs = ReadIniUIntClamped(ini, "Thresholds", "uMaxDrainWaitMs", cfg.uMaxDrainWaitMs, cfg.uMaxWaitMs, 180000u);

			cfg.bShowHudNotifications  = ini.GetBoolValue("UI", "bShowHudNotifications", cfg.bShowHudNotifications);
			cfg.uHudProgressIntervalMs = ReadIniHudProgressInterval(ini, cfg.uHudProgressIntervalMs);
			cfg.bVerboseLogging        = ini.GetBoolValue("Logging", "bVerboseLogging", cfg.bVerboseLogging);
			spdlog::info("Config: loaded '{}'", iniPath.string());
		}

		spdlog::info(
			"Config [General]    bEnabled={} bGateQuickSave={} bGateAutoSave={} bGateManualSave={} bBypassExitSave={}",
			cfg.bEnabled,
			cfg.bGateQuickSave,
			cfg.bGateAutoSave,
			cfg.bGateManualSave,
			cfg.bBypassExitSave);
		spdlog::info(
			"Config [Thresholds] uMaxActiveStacks={} uMaxQueuedCalls={} uSettleWindowMs={} uMaxWaitMs={} uPollIntervalMs={}",
			cfg.uMaxActiveStacks,
			cfg.uMaxQueuedCalls,
			cfg.uSettleWindowMs,
			cfg.uMaxWaitMs,
			cfg.uPollIntervalMs);
		spdlog::info(
			"Config [DrainExt]   bEnableDrainExtension={} uMaxDrainWaitMs={} uDrainCheckIntervalMs={} uMinDrainDrop={}",
			cfg.bEnableDrainExtension,
			cfg.uMaxDrainWaitMs,
			cfg.uDrainCheckIntervalMs,
			cfg.uMinDrainDrop);
		spdlog::info(
			"Config [UI/Logging] bShowHudNotifications={} uHudProgressIntervalMs={} bVerboseLogging={}",
			cfg.bShowHudNotifications,
			cfg.uHudProgressIntervalMs,
			cfg.bVerboseLogging);

		return cfg;
	}

	// =========================================================================
	// 3. FORMAT-5 ADDRESS LIBRARY RESOLVER (Starfield 1.15.216+ / 1.16.244.0+)
	// =========================================================================
	class AddrLibFormat5
	{
	public:
		bool Load(const REL::Version a_runtimeVersion)
		{
			const auto exePathStr = REX::W32::GetProcPath(nullptr);
			if (exePathStr.empty()) {
				spdlog::error("AddrLib: failed to query Starfield executable path.");
				return false;
			}

			std::filesystem::path binPath{ exePathStr };
			binPath = binPath.parent_path() / "Data" / "SFSE" / "Plugins" /
			          std::format("versionlib-{}-{}-{}-{}.bin",
			              a_runtimeVersion.major(),
			              a_runtimeVersion.minor(),
			              a_runtimeVersion.patch(),
			              a_runtimeVersion.build());

			std::ifstream in(binPath, std::ios::binary | std::ios::ate);
			if (!in.is_open()) {
				spdlog::error("AddrLib: failed to open '{}'", binPath.string());
				return false;
			}

			const auto fileSize = static_cast<std::size_t>(in.tellg());
			if (fileSize < 96) {
				spdlog::error("AddrLib: file '{}' too small ({} bytes)", binPath.string(), fileSize);
				return false;
			}

			in.seekg(0, std::ios::beg);
			std::uint32_t hdr[24]{};
			in.read(reinterpret_cast<char*>(hdr), 96);
			if (!in) {
				spdlog::error("AddrLib: failed reading header of '{}'", binPath.string());
				return false;
			}

			const std::uint32_t format      = hdr[0];
			const std::uint32_t dataFormat  = hdr[22];
			const std::uint32_t offsetCount = hdr[23];
			if (format != 5 || dataFormat != 0) {
				spdlog::error("AddrLib: unsupported format={} dataFormat={} (expected format=5, dataFormat=0)", format, dataFormat);
				return false;
			}

			const std::size_t maxEntries = (fileSize - 96) / sizeof(std::uint32_t);
			const std::size_t count      = (offsetCount > 0 && offsetCount <= maxEntries) ? static_cast<std::size_t>(offsetCount) : maxEntries;

			_offsets.resize(count);
			in.read(reinterpret_cast<char*>(_offsets.data()), static_cast<std::streamsize>(count * sizeof(std::uint32_t)));
			if (!in) {
				spdlog::error("AddrLib: failed reading {} offset entries", count);
				_offsets.clear();
				return false;
			}

			_gameBase = REL::Module::get().base();
			spdlog::info("AddrLib: loaded '{}' ({} entries, base=0x{:X})", binPath.filename().string(), count, _gameBase);
			return true;
		}

		[[nodiscard]] std::uintptr_t Resolve(const std::uint32_t a_id) const noexcept
		{
			if (_gameBase == 0 || a_id >= _offsets.size() || _offsets[a_id] == 0) {
				return 0;
			}
			return _gameBase + static_cast<std::uintptr_t>(_offsets[a_id]);
		}

		[[nodiscard]] std::uintptr_t Base() const noexcept { return _gameBase; }

	private:
		std::uintptr_t             _gameBase{ 0 };
		std::vector<std::uint32_t> _offsets;
	};

	// =========================================================================
	// 4. GLOBAL RUNTIME STATE & FUNCTION POINTERS
	// =========================================================================
	struct RuntimeState
	{
		using UnlockReadFn        = void (*)(void*);
		using IsSavingAllowedFn   = bool (*)(void*, bool);
		using DebugNotificationFn = void (*)(const char*, const char*, bool, bool);
		using SaveGameImplFn      = bool (*)(void*, const char*, std::int32_t, std::uint32_t);
		using OverwriteGenSaveFn  = void (*)(void*, const char*, std::int32_t);

		Config         config{};
		AddrLibFormat5 addrLib;

		// Singletons
		std::uintptr_t gameVmSlotAddr{ 0 };
		std::uintptr_t saveLoadMgrSlotAddr{ 0 };
		std::uintptr_t mainSlotAddr{ 0 };

		// Hook call sites
		std::uintptr_t processQueuesSiteAddr{ 0 };
		std::uintptr_t expectedProcessQueuesAddr{ 0 };
		std::uintptr_t pauseNewSaveSiteAddr{ 0 };
		std::uintptr_t pauseOverwriteGenSiteAddr{ 0 };
		std::uintptr_t pauseOverwriteCustomSiteAddr{ 0 };
		std::uintptr_t consoleSaveSiteAddr{ 0 };
		std::uintptr_t saveImplSiteAddr{ 0 };
		std::uintptr_t expectedSaveImplAddr{ 0 };

		// Direct callable engine functions
		UnlockReadFn        unlockReadFn{ nullptr };
		IsSavingAllowedFn   isSavingAllowedFn{ nullptr };
		DebugNotificationFn debugNotificationFn{ nullptr };
		SaveGameImplFn      saveGameImplFn{ nullptr };
		OverwriteGenSaveFn  overwriteGenSaveFn{ nullptr };

		std::atomic<bool> hooksInstalled{ false };
	};

	inline RuntimeState g_state;

	// =========================================================================
	// 5. LOGGING (Documents\My Games\Starfield\SFSE\Logs\SafeSave.log)
	// =========================================================================
	inline void InitLogger()
	{
		auto path = SFSE::log::log_directory();
		if (!path) {
			return;
		}
		std::error_code ec;
		std::filesystem::create_directories(*path, ec);
		*path /= "SafeSave.log";

		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
		auto log  = std::make_shared<spdlog::logger>("global log", std::move(sink));

		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(log));
		spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
	}

	// =========================================================================
	// 6. NON-BLOCKING BSReadWriteLock TRY-READ GUARD, VM AUDIT & SCRIPT SAMPLER
	// =========================================================================
	struct StackAuditSnapshot
	{
		bool          lockAcquired{ false };
		bool          sehFault{ false };
		std::uint32_t totalStacks{ 0 };
		std::uint32_t expectedActive{ 0 };
		std::uint32_t running{ 0 };
		std::uint32_t waitingOnStack{ 0 };
		std::uint32_t waitingOnLatent{ 0 };
		std::uint32_t waitingOnGuard{ 0 };
		std::uint32_t queuedZeroFrame{ 0 };
		std::int64_t  elapsedMicros{ 0 };

		[[nodiscard]] constexpr std::uint32_t ActiveCount() const noexcept
		{
			return running + waitingOnStack + waitingOnGuard;
		}

		[[nodiscard]] constexpr std::uint32_t TotalLoad() const noexcept
		{
			return ActiveCount() + queuedZeroFrame;
		}
	};

	inline constexpr bool HasMeaningfulDrain(
		const std::uint32_t a_baselineLoad,
		const std::uint32_t a_currentLoad,
		const std::uint32_t a_minDrop) noexcept
	{
		if (a_currentLoad >= a_baselineLoad) {
			return false;
		}
		const std::uint32_t drop = a_baselineLoad - a_currentLoad;
		if (drop >= a_minDrop) {
			return true;
		}
		// >= 5% net drop relative to rolling baseline (drop / baseline >= 1/20)
		return (static_cast<std::uint64_t>(drop) * 20u) >= static_cast<std::uint64_t>(a_baselineLoad);
	}

	struct ActiveScriptSampleBuf
	{
		static constexpr std::size_t kMaxSamples    = 128;
		static constexpr std::size_t kMaxSingleLen  = 64;
		static constexpr std::size_t kMaxNameLen    = 160;
		static constexpr std::uint32_t kMaxWalkHops = 8;

		std::uint32_t count{ 0 };
		std::uint32_t queuedZeroCount{ 0 };
		bool          sehFault{ false };
		char          names[kMaxSamples][kMaxNameLen]{};
	};

	class ScopedTryReadLock
	{
	public:
		explicit ScopedTryReadLock(const std::uintptr_t a_rwLockAddr, const int a_maxSpins = 64) noexcept
			: _rwLockAddr(a_rwLockAddr)
		{
			if (!_rwLockAddr || !g_state.unlockReadFn) {
				return;
			}
			auto* lockWord = reinterpret_cast<std::atomic<std::uint32_t>*>(_rwLockAddr + Offsets::kRwLockWordOff);
			for (int i = 0; i < a_maxSpins; ++i) {
				std::uint32_t cur = lockWord->load(std::memory_order_acquire);
				if ((cur & Offsets::kRwLockWriterMask) == 0 && (cur & Offsets::kRwLockReaderMask) < 0xFFEu) {
					if (lockWord->compare_exchange_weak(cur, cur + 1u, std::memory_order_acquire, std::memory_order_relaxed)) {
						_owned = true;
						return;
					}
				}
			}
		}

		~ScopedTryReadLock() noexcept
		{
			if (_owned && _rwLockAddr && g_state.unlockReadFn) {
				g_state.unlockReadFn(reinterpret_cast<void*>(_rwLockAddr));
			}
		}

		[[nodiscard]] bool owns_lock() const noexcept { return _owned; }

		ScopedTryReadLock(const ScopedTryReadLock&)            = delete;
		ScopedTryReadLock& operator=(const ScopedTryReadLock&) = delete;

	private:
		std::uintptr_t _rwLockAddr{ 0 };
		bool           _owned{ false };
	};

	inline void ScanRunningStacksSEH(const std::uintptr_t a_vmAddr, StackAuditSnapshot* a_snap) noexcept
	{
		__try {
			const std::uintptr_t mapAddr = a_vmAddr + Offsets::kVmRunningMapOff;
			const std::uintptr_t table   = *reinterpret_cast<const std::uintptr_t*>(mapAddr + Offsets::kMapTableOff);
			const std::uint64_t  cap     = *reinterpret_cast<const std::uint64_t*>(mapAddr + Offsets::kMapSizeOff);
			const std::uint64_t  freeCnt = *reinterpret_cast<const std::uint64_t*>(mapAddr + Offsets::kMapFreeOff);

			a_snap->expectedActive = (cap >= freeCnt) ? static_cast<std::uint32_t>(cap - freeCnt) : 0u;
			if (table == 0 || cap == 0 || cap > 0x1000000u) {
				return;
			}

			for (std::uint64_t i = 0; i < cap; ++i) {
				const std::uintptr_t entryAddr = table + static_cast<std::size_t>(i) * Offsets::kMapEntryStride;
				const std::int32_t   nextIndex = *reinterpret_cast<const std::int32_t*>(entryAddr + Offsets::kMapEntryNextIdxOff);
				if (nextIndex == -1) {
					continue;
				}

				++a_snap->totalStacks;
				const std::uintptr_t stackAddr = *reinterpret_cast<const std::uintptr_t*>(entryAddr + Offsets::kMapEntryValueOff);
				if (stackAddr == 0) {
					continue;
				}

				const std::uint32_t frames = *reinterpret_cast<const std::uint32_t*>(stackAddr + Offsets::kStackFramesOff);
				const std::uint32_t state  = *reinterpret_cast<const std::uint32_t*>(stackAddr + Offsets::kStackStateOff);

				if (state == Offsets::kStateRunning) {
					++a_snap->running;
					if (frames == 0) {
						++a_snap->queuedZeroFrame;
					}
				} else if (state == Offsets::kStateWaitingOnStackCall ||
				           state == Offsets::kStateWaitingOnStack ||
				           state == Offsets::kStateWaitingOnStackReturnNoPop ||
				           state == Offsets::kStateWaitingOnStackGuard) {
					++a_snap->waitingOnStack;
				} else if (state == Offsets::kStateWaitingOnLatent) {
					++a_snap->waitingOnLatent;
				} else if (state == Offsets::kStateWaitingOnGuard) {
					++a_snap->waitingOnGuard;
				}
			}
		} __except (1) {
			a_snap->sehFault = true;
		}
	}

	// Must only be called inside an active __try block (no C++ unwinding).
	inline std::size_t ReadFrameScriptNameUnsafe(
		const std::uintptr_t a_frameAddr,
		char*                a_out,
		const std::size_t    a_outCap) noexcept
	{
		if (a_frameAddr < 0x10000u || !a_out || a_outCap < 2u) {
			return 0;
		}

		const std::uintptr_t objType = *reinterpret_cast<const std::uintptr_t*>(a_frameAddr + Offsets::kFrameOwningObjTypeOff);
		if (objType < 0x10000u) {
			return 0;
		}

		std::uintptr_t strEntry = *reinterpret_cast<const std::uintptr_t*>(objType + Offsets::kObjTypeNameEntryOff);
		for (int hop = 0; hop < 2 && strEntry >= 0x10000u; ++hop) {
			const std::uint32_t flags = *reinterpret_cast<const std::uint32_t*>(strEntry + Offsets::kStrEntryFlagsOff);
			if ((flags & 2u) == 0) {
				break;
			}
			strEntry = *reinterpret_cast<const std::uintptr_t*>(strEntry + Offsets::kStrEntryNextOff);
		}
		if (strEntry < 0x10000u) {
			return 0;
		}

		const std::uint32_t leafFlags = *reinterpret_cast<const std::uint32_t*>(strEntry + Offsets::kStrEntryFlagsOff);
		if ((leafFlags & 2u) != 0) {
			return 0;
		}

		const auto* src = reinterpret_cast<const char*>(strEntry + Offsets::kStrEntryInlineOff);
		std::size_t len = 0;
		for (; len + 1 < a_outCap; ++len) {
			const unsigned char ch = static_cast<unsigned char>(src[len]);
			if (ch == '\0') {
				break;
			}
			if (ch < 0x20u || ch > 0x7Eu) {
				return 0;
			}
			a_out[len] = static_cast<char>(ch);
		}
		a_out[len] = '\0';
		return len;
	}

	inline void SampleActiveScriptNamesSEH(const std::uintptr_t a_vmAddr, ActiveScriptSampleBuf* a_buf) noexcept
	{
		__try {
			const std::uintptr_t mapAddr = a_vmAddr + Offsets::kVmRunningMapOff;
			const std::uintptr_t table   = *reinterpret_cast<const std::uintptr_t*>(mapAddr + Offsets::kMapTableOff);
			const std::uint64_t  cap     = *reinterpret_cast<const std::uint64_t*>(mapAddr + Offsets::kMapSizeOff);
			if (table == 0 || cap == 0 || cap > 0x1000000u) {
				return;
			}

			for (std::uint64_t i = 0; i < cap && a_buf->count < ActiveScriptSampleBuf::kMaxSamples; ++i) {
				const std::uintptr_t entryAddr = table + static_cast<std::size_t>(i) * Offsets::kMapEntryStride;
				const std::int32_t   nextIndex = *reinterpret_cast<const std::int32_t*>(entryAddr + Offsets::kMapEntryNextIdxOff);
				if (nextIndex == -1) {
					continue;
				}

				const std::uintptr_t stackAddr = *reinterpret_cast<const std::uintptr_t*>(entryAddr + Offsets::kMapEntryValueOff);
				if (stackAddr < 0x10000u) {
					continue;
				}

				const std::uint32_t state = *reinterpret_cast<const std::uint32_t*>(stackAddr + Offsets::kStackStateOff);
				const bool          isActive =
					(state == Offsets::kStateRunning) ||
					(state == Offsets::kStateWaitingOnStackCall) ||
					(state == Offsets::kStateWaitingOnStack) ||
					(state == Offsets::kStateWaitingOnStackReturnNoPop) ||
					(state == Offsets::kStateWaitingOnGuard) ||
					(state == Offsets::kStateWaitingOnStackGuard);
				if (!isActive) {
					continue;
				}

				const std::uint32_t frames = *reinterpret_cast<const std::uint32_t*>(stackAddr + Offsets::kStackFramesOff);
				if (frames == 0) {
					++a_buf->queuedZeroCount;
					continue;
				}

				const std::uintptr_t topFrame = *reinterpret_cast<const std::uintptr_t*>(stackAddr + Offsets::kStackTopFrameOff);
				if (topFrame < 0x10000u) {
					continue;
				}

				char        targetName[ActiveScriptSampleBuf::kMaxSingleLen]{};
				std::size_t targetLen = ReadFrameScriptNameUnsafe(topFrame, targetName, sizeof(targetName));

				char        callerName[ActiveScriptSampleBuf::kMaxSingleLen]{};
				std::size_t callerLen = 0;

				if (frames >= 2u) {
					const std::uint32_t maxHops  = (frames - 1u < ActiveScriptSampleBuf::kMaxWalkHops) ? (frames - 1u) : ActiveScriptSampleBuf::kMaxWalkHops;
					std::uintptr_t      curFrame = topFrame;
					for (std::uint32_t hop = 0; hop < maxHops; ++hop) {
						const std::uintptr_t prevFrame = *reinterpret_cast<const std::uintptr_t*>(curFrame + Offsets::kFramePrevFrameOff);
						if (prevFrame < 0x10000u || (prevFrame & 0x7u) != 0 || prevFrame == curFrame || prevFrame == topFrame) {
							break;
						}
						// Verify parent stack pointer matches to avoid walking stale/unrelated memory
						const std::uintptr_t parentStack = *reinterpret_cast<const std::uintptr_t*>(prevFrame + Offsets::kFrameParentOff);
						if (parentStack != stackAddr) {
							break;
						}

						char              candName[ActiveScriptSampleBuf::kMaxSingleLen]{};
						const std::size_t candLen = ReadFrameScriptNameUnsafe(prevFrame, candName, sizeof(candName));
						if (candLen > 0) {
							if (targetLen == 0) {
								std::memcpy(targetName, candName, candLen + 1u);
								targetLen = candLen;
							} else if (std::strcmp(candName, targetName) != 0) {
								std::memcpy(callerName, candName, candLen + 1u);
								callerLen = candLen;
								break;
							}
						}
						curFrame = prevFrame;
					}
				}

				if (targetLen == 0) {
					continue;
				}

				char*       dst = a_buf->names[a_buf->count];
				std::size_t pos = 0;
				if (callerLen > 0 && (callerLen + 4u + targetLen + 1u <= ActiveScriptSampleBuf::kMaxNameLen)) {
					std::memcpy(dst + pos, callerName, callerLen);
					pos += callerLen;
					std::memcpy(dst + pos, " -> ", 4u);
					pos += 4u;
					std::memcpy(dst + pos, targetName, targetLen);
					pos += targetLen;
					dst[pos] = '\0';
				} else {
					const std::size_t copyLen = (targetLen + 1u <= ActiveScriptSampleBuf::kMaxNameLen) ? targetLen : (ActiveScriptSampleBuf::kMaxNameLen - 1u);
					std::memcpy(dst, targetName, copyLen);
					dst[copyLen] = '\0';
				}
				++a_buf->count;
			}
		} __except (1) {
			a_buf->sehFault = true;
		}
	}

	inline std::uintptr_t ResolveVirtualMachineSEH(const std::uintptr_t a_gameVmSlotAddr) noexcept
	{
		__try {
			if (a_gameVmSlotAddr == 0) {
				return 0;
			}
			const std::uintptr_t gameVmAddr = *reinterpret_cast<const std::uintptr_t*>(a_gameVmSlotAddr);
			if (gameVmAddr == 0) {
				return 0;
			}
			return *reinterpret_cast<const std::uintptr_t*>(gameVmAddr + Offsets::kGameVmImplOff);
		} __except (1) {
			return 0;
		}
	}

	inline StackAuditSnapshot AuditPapyrusVM() noexcept
	{
		StackAuditSnapshot snap{};
		const auto         t0 = std::chrono::steady_clock::now();

		const std::uintptr_t vmAddr = ResolveVirtualMachineSEH(g_state.gameVmSlotAddr);
		if (vmAddr != 0) {
			ScopedTryReadLock guard(vmAddr + Offsets::kVmStackLockOff);
			if (guard.owns_lock()) {
				snap.lockAcquired = true;
				ScanRunningStacksSEH(vmAddr, &snap);
			}
		}

		const auto t1      = std::chrono::steady_clock::now();
		snap.elapsedMicros = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
		return snap;
	}

	inline std::string FormatTopActiveScripts(const std::uint32_t a_fallbackQueued0 = 0)
	{
		const std::uintptr_t vmAddr = ResolveVirtualMachineSEH(g_state.gameVmSlotAddr);
		if (vmAddr == 0) {
			return "<vm unavailable>";
		}

		auto buf = std::make_unique<ActiveScriptSampleBuf>();
		{
			ScopedTryReadLock guard(vmAddr + Offsets::kVmStackLockOff);
			if (!guard.owns_lock()) {
				return "<lock busy>";
			}
			SampleActiveScriptNamesSEH(vmAddr, buf.get());
		}

		if (buf->count == 0) {
			if (buf->sehFault) {
				return "<seh fault>";
			}
			const std::uint32_t queued0 = (buf->queuedZeroCount > 0) ? buf->queuedZeroCount : a_fallbackQueued0;
			if (queued0 > 0) {
				return std::format("queued0={} (pending event calls)", queued0);
			}
			return "<no named frames>";
		}

		std::unordered_map<std::string, std::uint32_t> counts;
		for (std::uint32_t i = 0; i < buf->count; ++i) {
			++counts[buf->names[i]];
		}

		std::vector<std::pair<std::string, std::uint32_t>> sorted(counts.begin(), counts.end());
		std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
			if (a.second != b.second) {
				return a.second > b.second;
			}
			return a.first < b.first;
		});

		std::string       result;
		const std::size_t limit = std::min<std::size_t>(sorted.size(), 5);
		for (std::size_t i = 0; i < limit; ++i) {
			if (i > 0) {
				result += ", ";
			}
			result += std::format("{}({})", sorted[i].first, sorted[i].second);
		}
		return result;
	}

	// =========================================================================
	// 7. ENGINE SINGLETON & SEH HELPERS
	// =========================================================================
	inline void* GetSaveLoadManagerSEH() noexcept
	{
		__try {
			if (g_state.saveLoadMgrSlotAddr == 0) {
				return nullptr;
			}
			return *reinterpret_cast<void* const*>(g_state.saveLoadMgrSlotAddr);
		} __except (1) {
			return nullptr;
		}
	}

	inline bool IsMainQuittingOrResettingSEH() noexcept
	{
		__try {
			if (g_state.mainSlotAddr == 0) {
				return false;
			}
			const auto mainPtr = *reinterpret_cast<const std::uintptr_t*>(g_state.mainSlotAddr);
			if (mainPtr == 0) {
				return false;
			}
			const auto quitGame  = *reinterpret_cast<const std::uint8_t*>(mainPtr + Offsets::kMainQuitGameOff);
			const auto resetGame = *reinterpret_cast<const std::uint8_t*>(mainPtr + Offsets::kMainResetGameOff);
			return (quitGame != 0) || (resetGame != 0);
		} __except (1) {
			return false;
		}
	}

	inline std::uint32_t ReadQueuedTasksSEH(const void* a_saveLoadMgr) noexcept
	{
		__try {
			if (!a_saveLoadMgr) {
				return 0;
			}
			return *reinterpret_cast<const std::uint32_t*>(
				reinterpret_cast<std::uintptr_t>(a_saveLoadMgr) + Offsets::kSaveMgrQueuedTasksOff);
		} __except (1) {
			return 0;
		}
	}

	inline void WriteQueuedTasksSEH(void* a_saveLoadMgr, const std::uint32_t a_value) noexcept
	{
		__try {
			if (!a_saveLoadMgr) {
				return;
			}
			*reinterpret_cast<std::uint32_t*>(
				reinterpret_cast<std::uintptr_t>(a_saveLoadMgr) + Offsets::kSaveMgrQueuedTasksOff) = a_value;
		} __except (1) {
		}
	}

	inline std::int32_t ReadCountdownSEH(const void* a_saveLoadMgr) noexcept
	{
		__try {
			if (!a_saveLoadMgr) {
				return 0;
			}
			return *reinterpret_cast<const std::int32_t*>(
				reinterpret_cast<std::uintptr_t>(a_saveLoadMgr) + Offsets::kSaveMgrCountdownOff);
		} __except (1) {
			return 0;
		}
	}

	inline bool CheckIsSavingAllowedSEH(void* a_saveLoadMgr) noexcept
	{
		if (!a_saveLoadMgr || !g_state.isSavingAllowedFn) {
			return true;
		}
		__try {
			return g_state.isSavingAllowedFn(a_saveLoadMgr, false);
		} __except (1) {
			return true;
		}
	}

	inline void EmitHudNotificationSEH(const char* a_message, const bool a_isWarning) noexcept
	{
		if (!g_state.config.bShowHudNotifications || !a_message || !g_state.debugNotificationFn) {
			return;
		}
		__try {
			g_state.debugNotificationFn(a_message, nullptr, true, a_isWarning);
		} __except (1) {
		}
	}

	inline void CopySaveNameSEH(const char* a_saveFileInfo, char* a_out, const std::size_t a_outSize) noexcept
	{
		if (!a_out || a_outSize == 0) {
			return;
		}
		a_out[0] = '\0';
		__try {
			if (!a_saveFileInfo) {
				return;
			}
			std::size_t i = 0;
			for (; i + 1 < a_outSize && a_saveFileInfo[i] != '\0'; ++i) {
				a_out[i] = a_saveFileInfo[i];
			}
			a_out[i] = '\0';
		} __except (1) {
			a_out[0] = '\0';
		}
	}

	inline const char* ClassifySaveKind(const std::uint32_t a_queuedTasks, const char* a_saveName) noexcept
	{
		if ((a_queuedTasks & Offsets::kTaskExitSaveDesktop) != 0) {
			return "ExitSaveDesktop";
		}
		if ((a_queuedTasks & Offsets::kTaskExitSaveMenu) != 0) {
			return "ExitSaveMenu";
		}
		if ((a_queuedTasks & (Offsets::kTaskQuickSaveStage1 | Offsets::kTaskQuickSaveStage2)) != 0) {
			return "QuickSave";
		}
		if ((a_queuedTasks & (Offsets::kTaskAutoSaveStage1 | Offsets::kTaskAutoSaveStage2)) != 0) {
			return "AutoSave";
		}
		if ((a_queuedTasks & Offsets::kTaskForceSave) != 0) {
			return "ForceSave";
		}
		if (a_saveName && a_saveName[0] != '\0') {
			if (_strnicmp(a_saveName, "Autosave", 8) == 0) {
				return "AutoSave";
			}
			if (_strnicmp(a_saveName, "Quicksave", 9) == 0) {
				return "QuickSave";
			}
			if (_strnicmp(a_saveName, "Exitsave", 8) == 0) {
				return "ExitSave";
			}
			if (_strnicmp(a_saveName, "Save", 4) == 0) {
				return "ManualSave";
			}
			return "NamedSave";
		}
		return "ManualSave";
	}

	// =========================================================================
	// 8. SAFESAVE STATE MACHINE (Idle -> WaitingForSettle -> Committing)
	// =========================================================================
	enum class GateState : std::uint8_t
	{
		Idle = 0,
		WaitingForSettle,
		Committing
	};

	enum class SaveCategory : std::uint8_t
	{
		QuickSave = 0,
		AutoSave,
		ManualSave,
		ForceSave
	};

	inline const char* CategoryToString(const SaveCategory a_cat) noexcept
	{
		switch (a_cat) {
		case SaveCategory::QuickSave:
			return "QuickSave";
		case SaveCategory::AutoSave:
			return "AutoSave";
		case SaveCategory::ManualSave:
			return "ManualSave";
		case SaveCategory::ForceSave:
			return "ForceSave";
		default:
			return "Unknown";
		}
	}

	inline bool IsCategoryGated(const SaveCategory a_cat) noexcept
	{
		const auto& cfg = g_state.config;
		if (!cfg.bEnabled) {
			return false;
		}
		switch (a_cat) {
		case SaveCategory::QuickSave:
			return cfg.bGateQuickSave;
		case SaveCategory::AutoSave:
			return cfg.bGateAutoSave;
		case SaveCategory::ManualSave:
			return cfg.bGateManualSave;
		case SaveCategory::ForceSave:
			return cfg.bGateAutoSave || cfg.bGateManualSave;
		default:
			return false;
		}
	}

	inline bool IsVmBusy(const StackAuditSnapshot& a_snap) noexcept
	{
		if (a_snap.sehFault) {
			// Fail open on unexpected memory fault so saving is never blocked
			return false;
		}
		if (!a_snap.lockAcquired) {
			// Active writer holds runningStacksLock; treat as busy until next poll (bounded by uMaxWaitMs)
			return true;
		}
		const auto& cfg = g_state.config;
		return (a_snap.ActiveCount() > cfg.uMaxActiveStacks) ||
		       (a_snap.queuedZeroFrame > cfg.uMaxQueuedCalls);
	}

	struct PendingSave
	{
		enum class Kind : std::uint8_t
		{
			QueuedTask = 0,
			DirectSaveGame,
			DirectOverwriteGen
		};

		Kind          kind{ Kind::QueuedTask };
		SaveCategory  category{ SaveCategory::ManualSave };
		std::uint32_t queuedBit{ 0 };
		bool          hasSaveName{ false };
		std::string   saveName;
		std::int32_t  deviceID{ -1 };
		std::uint32_t unk4{ 0 };

		std::chrono::steady_clock::time_point                deferStart{};
		std::chrono::steady_clock::time_point                lastPoll{};
		std::chrono::steady_clock::time_point                lastHudToast{};
		std::chrono::steady_clock::time_point                lastSampleTime{};
		std::chrono::steady_clock::time_point                lastLockAcquiredTime{};
		std::optional<std::chrono::steady_clock::time_point> calmSince;
		std::uint32_t                                        pollCount{ 0 };
		std::uint32_t                                        peakActive{ 0 };
		std::uint32_t                                        lastKnownActive{ 0 };
		std::uint32_t                                        lastSampleLoad{ 0 };
		bool                                                 hasBaselineLoad{ false };
		bool                                                 hasCompletedDrainWindow{ false };
		bool                                                 lastWindowDrained{ false };
		bool                                                 drainExtensionActive{ false };
		StackAuditSnapshot                                   initialSnap{};
	};

	class GateController
	{
	public:
		// Returns true if the direct save was deferred (or coalesced as duplicate) and caller must NOT execute it now.
		bool TryDeferDirectSave(
			const PendingSave::Kind a_kind,
			const SaveCategory      a_category,
			void*                   a_saveLoadMgr,
			const char*             a_saveName,
			const std::int32_t      a_deviceID,
			const std::uint32_t     a_unk4,
			const char*             a_sourceTag)
		{
			if (!IsCategoryGated(a_category)) {
				return false;
			}

			{
				const auto    now          = std::chrono::steady_clock::now();
				bool          wasWaiting   = false;
				bool          emitDupToast = false;
				std::uint32_t dupActive    = 0;
				SaveCategory  pendingCat   = SaveCategory::ManualSave;
				{
					std::scoped_lock lk(_mutex);
					if (_state == GateState::Committing) {
						return false;
					}
					if (_state == GateState::WaitingForSettle) {
						wasWaiting = true;
						pendingCat = _pending.category;
						const auto sinceToast =
							std::chrono::duration_cast<std::chrono::milliseconds>(now - _pending.lastHudToast).count();
						if (sinceToast >= 2000) {
							_pending.lastHudToast = now;
							emitDupToast          = true;
							dupActive             = _pending.lastKnownActive;
						}
					}
				}
				if (wasWaiting) {
					spdlog::info(
						"Duplicate {} ({}) ignored while WaitingForSettle for {}",
						CategoryToString(a_category),
						a_sourceTag,
						CategoryToString(pendingCat));
					if (emitDupToast) {
						const auto msg = std::format("SafeSave: Save already queued ({} active)...", dupActive);
						EmitHudNotificationSEH(msg.c_str(), false);
					}
					return true;
				}
			}

			// Do not defer saves that Starfield itself would disallow right now
			if (a_saveLoadMgr && !CheckIsSavingAllowedSEH(a_saveLoadMgr)) {
				if (g_state.config.bVerboseLogging) {
					spdlog::info("Direct {} ({}) passed through: IsSavingAllowed=false", CategoryToString(a_category), a_sourceTag);
				}
				return false;
			}

			const auto snap = AuditPapyrusVM();
			if (!IsVmBusy(snap)) {
				if (g_state.config.bVerboseLogging) {
					spdlog::info(
						"Pass-through {} ({}) | active={} (run={} wait={} guard={}) latent={} queued0={} ({} us)",
						CategoryToString(a_category),
						a_sourceTag,
						snap.ActiveCount(),
						snap.running,
						snap.waitingOnStack,
						snap.waitingOnGuard,
						snap.waitingOnLatent,
						snap.queuedZeroFrame,
						snap.elapsedMicros);
				}
				return false;
			}

			char       nameBuf[264]{};
			const bool hasName = (a_saveName != nullptr);
			if (hasName) {
				CopySaveNameSEH(a_saveName, nameBuf, sizeof(nameBuf));
			}

			const auto now = std::chrono::steady_clock::now();
			{
				std::scoped_lock lk(_mutex);
				if (_state != GateState::Idle) {
					return _state == GateState::WaitingForSettle;
				}
				_pending                      = PendingSave{};
				_pending.kind                 = a_kind;
				_pending.category             = a_category;
				_pending.hasSaveName          = hasName;
				_pending.saveName             = hasName ? std::string(nameBuf) : std::string{};
				_pending.deviceID             = a_deviceID;
				_pending.unk4                 = a_unk4;
				_pending.deferStart           = now;
				_pending.lastPoll             = now;
				_pending.lastHudToast         = now;
				_pending.lastSampleTime       = now;
				_pending.lastLockAcquiredTime = now;
				_pending.peakActive           = snap.lockAcquired ? snap.ActiveCount() : 0u;
				_pending.lastKnownActive      = snap.lockAcquired ? snap.ActiveCount() : 0u;
				_pending.lastSampleLoad       = snap.lockAcquired ? snap.TotalLoad() : 0u;
				_pending.hasBaselineLoad      = snap.lockAcquired;
				_pending.initialSnap          = snap;
				_state                        = GateState::WaitingForSettle;
			}

			if (g_state.config.bVerboseLogging) {
				const auto topScripts = FormatTopActiveScripts(snap.queuedZeroFrame);
				spdlog::info(
					"Deferred {} ({}) name='{}' | active={} (run={} wait={} guard={}) latent={} queued0={} lock={} ({} us) | settle={}ms maxWait={}ms maxDrainWait={}ms | top scripts: {}",
					CategoryToString(a_category),
					a_sourceTag,
					hasName ? nameBuf : "<auto>",
					snap.ActiveCount(),
					snap.running,
					snap.waitingOnStack,
					snap.waitingOnGuard,
					snap.waitingOnLatent,
					snap.queuedZeroFrame,
					snap.lockAcquired,
					snap.elapsedMicros,
					g_state.config.uSettleWindowMs,
					g_state.config.uMaxWaitMs,
					g_state.config.uMaxDrainWaitMs,
					topScripts);
			} else {
				spdlog::info(
					"Deferred {} ({}) name='{}' | active={} (run={} wait={} guard={}) latent={} queued0={} lock={} ({} us) | settle={}ms maxWait={}ms maxDrainWait={}ms",
					CategoryToString(a_category),
					a_sourceTag,
					hasName ? nameBuf : "<auto>",
					snap.ActiveCount(),
					snap.running,
					snap.waitingOnStack,
					snap.waitingOnGuard,
					snap.waitingOnLatent,
					snap.queuedZeroFrame,
					snap.lockAcquired,
					snap.elapsedMicros,
					g_state.config.uSettleWindowMs,
					g_state.config.uMaxWaitMs,
					g_state.config.uMaxDrainWaitMs);
			}

			EmitHudNotificationSEH("SafeSave: Waiting for scripts to settle...", false);
			return true;
		}

		// Main-thread per-frame tick + queued-task gate inside BGSSaveLoadManager::ProcessQueues
		void OnProcessQueues(void (*a_origProcessQueues)())
		{
			void* mgr = GetSaveLoadManagerSEH();
			if (!mgr) {
				a_origProcessQueues();
				return;
			}

			// 1. Clean shutdown / menu-reset cancellation
			if (IsMainQuittingOrResettingSEH()) {
				CancelPending("main quit/reset");
				a_origProcessQueues();
				return;
			}

			std::uint32_t      queuedTasks = ReadQueuedTasksSEH(mgr);
			const std::int32_t countdown   = ReadCountdownSEH(mgr);

			// 2. Clean load-game / revert cancellation
			if ((queuedTasks & Offsets::kTaskLoadMask) != 0) {
				CancelPending(std::format("load/revert queuedTasks=0x{:X}", queuedTasks));
				ClearStage2Bypass();
				a_origProcessQueues();
				return;
			}

			// 3. ExitSave immediate bypass (and flush/drop any pending non-exit deferred save)
			if ((queuedTasks & Offsets::kTaskExitSaveMask) != 0 && g_state.config.bBypassExitSave) {
				CancelPending(std::format("ExitSave bypass queuedTasks=0x{:X}", queuedTasks));
				ClearStage2Bypass();
				spdlog::info("ExitSave bypass | queuedTasks=0x{:X} -> immediate pass-through", queuedTasks);
				a_origProcessQueues();
				return;
			}

			// 4. Re-entrancy guard (never recursively gate during Commit)
			GateState curState{};
			{
				std::scoped_lock lk(_mutex);
				curState = _state;
			}
			if (curState == GateState::Committing) {
				a_origProcessQueues();
				return;
			}

			// 5. Active WaitingForSettle polling & commit
			if (curState == GateState::WaitingForSettle) {
				const auto now = std::chrono::steady_clock::now();

				// Coalesce any duplicate queued save bits that arrive while waiting
				const std::uint32_t dupBits = queuedTasks & Offsets::kTaskDeferrableSaveMask;
				if (dupBits != 0 && countdown == 0) {
					WriteQueuedTasksSEH(mgr, queuedTasks & ~dupBits);
					queuedTasks &= ~dupBits;
					spdlog::info("Coalesced duplicate queued save (bits=0x{:X}) while WaitingForSettle", dupBits);

					bool          emitDupToast = false;
					std::uint32_t dupActive    = 0;
					{
						std::scoped_lock lk(_mutex);
						if (_state == GateState::WaitingForSettle) {
							const auto sinceToast =
								std::chrono::duration_cast<std::chrono::milliseconds>(now - _pending.lastHudToast).count();
							if (sinceToast >= 2000) {
								_pending.lastHudToast = now;
								emitDupToast          = true;
								dupActive             = _pending.lastKnownActive;
							}
						}
					}
					if (emitDupToast) {
						const auto msg = std::format("SafeSave: Save already queued ({} active)...", dupActive);
						EmitHudNotificationSEH(msg.c_str(), false);
					}
				}

				bool shouldPoll = false;
				{
					std::scoped_lock lk(_mutex);
					if (_state == GateState::WaitingForSettle) {
						const auto sincePoll = std::chrono::duration_cast<std::chrono::milliseconds>(now - _pending.lastPoll).count();
						if (sincePoll >= static_cast<std::int64_t>(g_state.config.uPollIntervalMs)) {
							_pending.lastPoll = now;
							++_pending.pollCount;
							shouldPoll = true;
						}
					}
				}

				if (shouldPoll) {
					const auto snap = AuditPapyrusVM();
					const bool busy = IsVmBusy(snap);

					bool          commitNow           = false;
					bool          timedOut            = false;
					bool          logDrainExtension   = false;
					bool          emitProgressToast   = false;
					bool          progressInExtension = false;
					std::uint32_t progressActiveCount = 0;
					std::uint32_t extInitialLoad      = 0;
					std::uint32_t extCurrentLoad      = 0;
					const char*   timeoutReason       = "";
					PendingSave   toCommit{};
					std::int64_t  totalWaitMs         = 0;

					{
						std::scoped_lock lk(_mutex);
						if (_state == GateState::WaitingForSettle) {
							const auto& cfg = g_state.config;
							totalWaitMs     = std::chrono::duration_cast<std::chrono::milliseconds>(now - _pending.deferStart).count();

							// Update peak / latest active counts & rolling drain-progress window
							bool windowEvaluatedThisPoll = false;
							if (snap.lockAcquired && !snap.sehFault) {
								const std::uint32_t curActive = snap.ActiveCount();
								const std::uint32_t curLoad   = snap.TotalLoad();
								_pending.lastLockAcquiredTime = now;
								_pending.lastKnownActive      = curActive;
								if (curActive > _pending.peakActive) {
									_pending.peakActive = curActive;
								}

								if (!_pending.hasBaselineLoad) {
									_pending.hasBaselineLoad = true;
									_pending.lastSampleLoad  = curLoad;
									_pending.lastSampleTime  = now;
								} else {
									const auto sinceSample =
										std::chrono::duration_cast<std::chrono::milliseconds>(now - _pending.lastSampleTime).count();
									if (sinceSample >= static_cast<std::int64_t>(cfg.uDrainCheckIntervalMs)) {
										_pending.lastWindowDrained =
											HasMeaningfulDrain(_pending.lastSampleLoad, curLoad, cfg.uMinDrainDrop);
										_pending.hasCompletedDrainWindow = true;
										_pending.lastSampleLoad          = curLoad;
										_pending.lastSampleTime          = now;
										windowEvaluatedThisPoll          = true;
									}
								}
							} else if (!snap.lockAcquired) {
								const auto sinceSample =
									std::chrono::duration_cast<std::chrono::milliseconds>(now - _pending.lastSampleTime).count();
								const auto sinceLock =
									std::chrono::duration_cast<std::chrono::milliseconds>(now - _pending.lastLockAcquiredTime).count();
								if (sinceSample >= static_cast<std::int64_t>(cfg.uDrainCheckIntervalMs) &&
								    sinceLock >= static_cast<std::int64_t>(cfg.uDrainCheckIntervalMs)) {
									_pending.lastWindowDrained       = false;
									_pending.hasCompletedDrainWindow = true;
									_pending.lastSampleTime          = now;
									windowEvaluatedThisPoll          = true;
								}
							}

							if (!busy) {
								if (!_pending.calmSince.has_value()) {
									_pending.calmSince = now;
									if (cfg.bVerboseLogging) {
										spdlog::info(
											"Poll #{} ({}ms): VM calm | active={} (run={} wait={} guard={}) latent={} queued0={} -> starting {}ms settle window",
											_pending.pollCount,
											totalWaitMs,
											snap.ActiveCount(),
											snap.running,
											snap.waitingOnStack,
											snap.waitingOnGuard,
											snap.waitingOnLatent,
											snap.queuedZeroFrame,
											cfg.uSettleWindowMs);
									}
								}
								const auto calmMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - *_pending.calmSince).count();
								if (calmMs >= static_cast<std::int64_t>(cfg.uSettleWindowMs)) {
									commitNow = true;
									toCommit  = _pending;
									_state    = GateState::Committing;
								}
							} else {
								if (_pending.calmSince.has_value() && cfg.bVerboseLogging) {
									spdlog::info(
										"Poll #{} ({}ms): VM spiked during settle | active={} queued0={} -> resetting settle window",
										_pending.pollCount,
										totalWaitMs,
										snap.ActiveCount(),
										snap.queuedZeroFrame);
								}
								_pending.calmSince.reset();

								if (totalWaitMs >= static_cast<std::int64_t>(cfg.uMaxWaitMs)) {
									if (!cfg.bEnableDrainExtension || totalWaitMs >= static_cast<std::int64_t>(cfg.uMaxDrainWaitMs)) {
										commitNow     = true;
										timedOut      = true;
										timeoutReason = cfg.bEnableDrainExtension ? "maxDrainWait" : "maxWait";
										toCommit      = _pending;
										_state        = GateState::Committing;
									} else {
										bool shouldExtend = false;
										if (_pending.drainExtensionActive) {
											shouldExtend = !windowEvaluatedThisPoll || _pending.lastWindowDrained;
										} else {
											const bool droppedNow =
												snap.lockAcquired && _pending.hasBaselineLoad &&
												HasMeaningfulDrain(_pending.lastSampleLoad, snap.TotalLoad(), cfg.uMinDrainDrop);
											if (_pending.hasCompletedDrainWindow) {
												shouldExtend = _pending.lastWindowDrained || droppedNow;
											} else {
												shouldExtend = droppedNow;
											}
										}

										if (shouldExtend) {
											if (!_pending.drainExtensionActive) {
												_pending.drainExtensionActive = true;
												logDrainExtension             = true;
												extInitialLoad                = _pending.initialSnap.lockAcquired
												                                    ? _pending.initialSnap.TotalLoad()
												                                    : _pending.lastSampleLoad;
												extCurrentLoad                = snap.lockAcquired
												                                    ? snap.TotalLoad()
												                                    : _pending.lastSampleLoad;
											}
										} else {
											commitNow     = true;
											timedOut      = true;
											timeoutReason = "drainStalled";
											toCommit      = _pending;
											_state        = GateState::Committing;
										}
									}
								}

								if (!commitNow && cfg.uHudProgressIntervalMs > 0) {
									const auto sinceToast =
										std::chrono::duration_cast<std::chrono::milliseconds>(now - _pending.lastHudToast).count();
									if (totalWaitMs >= static_cast<std::int64_t>(cfg.uHudProgressIntervalMs) &&
									    sinceToast >= static_cast<std::int64_t>(cfg.uHudProgressIntervalMs)) {
										_pending.lastHudToast = now;
										emitProgressToast     = true;
										progressInExtension =
											_pending.drainExtensionActive || (totalWaitMs >= static_cast<std::int64_t>(cfg.uMaxWaitMs));
										progressActiveCount = _pending.lastKnownActive;
									}
								}
							}
						}
					}

					if (logDrainExtension) {
						if (g_state.config.bVerboseLogging) {
							const auto topScripts = FormatTopActiveScripts(snap.queuedZeroFrame);
							spdlog::info(
								"Extending wait past {}ms: VM actively draining ({} -> {}) | active={} queued0={} maxDrainWait={}ms | top scripts: {}",
								g_state.config.uMaxWaitMs,
								extInitialLoad,
								extCurrentLoad,
								snap.ActiveCount(),
								snap.queuedZeroFrame,
								g_state.config.uMaxDrainWaitMs,
								topScripts);
						} else {
							spdlog::info(
								"Extending wait past {}ms: VM actively draining ({} -> {}) | active={} queued0={} maxDrainWait={}ms",
								g_state.config.uMaxWaitMs,
								extInitialLoad,
								extCurrentLoad,
								snap.ActiveCount(),
								snap.queuedZeroFrame,
								g_state.config.uMaxDrainWaitMs);
						}
					}

					if (emitProgressToast) {
						const auto msg = progressInExtension
						                     ? std::format("SafeSave: Extending wait, still draining ({} active)...", progressActiveCount)
						                     : std::format("SafeSave: Draining scripts ({} active)...", progressActiveCount);
						EmitHudNotificationSEH(msg.c_str(), false);
					}

					if (commitNow) {
						CommitPendingSave(mgr, toCommit, snap, totalWaitMs, timedOut, timeoutReason, a_origProcessQueues);
						return;
					}
				}

				a_origProcessQueues();
				return;
			}

			// 6. Idle state: inspect queued deferrable save tasks (AutoSave / QuickSave / ForceSave)
			if (g_state.config.bEnabled && countdown == 0 && (queuedTasks & Offsets::kTaskDeferrableSaveMask) != 0) {
				const auto now = std::chrono::steady_clock::now();

				std::uint32_t targetBit = 0;
				SaveCategory  category  = SaveCategory::AutoSave;
				// Match ProcessQueues evaluation order: Stage2 commits first, then Stage1 queues, then ForceSave
				if ((queuedTasks & Offsets::kTaskAutoSaveStage2) != 0) {
					targetBit = Offsets::kTaskAutoSaveStage2;
					category  = SaveCategory::AutoSave;
				} else if ((queuedTasks & Offsets::kTaskQuickSaveStage2) != 0) {
					targetBit = Offsets::kTaskQuickSaveStage2;
					category  = SaveCategory::QuickSave;
				} else if ((queuedTasks & Offsets::kTaskAutoSaveStage1) != 0) {
					targetBit = Offsets::kTaskAutoSaveStage1;
					category  = SaveCategory::AutoSave;
				} else if ((queuedTasks & Offsets::kTaskQuickSaveStage1) != 0) {
					targetBit = Offsets::kTaskQuickSaveStage1;
					category  = SaveCategory::QuickSave;
				} else if ((queuedTasks & Offsets::kTaskForceSave) != 0) {
					targetBit = Offsets::kTaskForceSave;
					category  = SaveCategory::ForceSave;
				}

				// Consume one-shot Stage-2 bypass for a Stage-1 save we just committed
				bool bypassedStage2 = false;
				{
					std::scoped_lock lk(_mutex);
					if (_stage2BypassMask != 0 && now > _stage2BypassExpiry) {
						_stage2BypassMask = 0;
					}
					if ((targetBit & _stage2BypassMask) != 0) {
						_stage2BypassMask &= ~targetBit;
						bypassedStage2 = true;
					}
				}

				if (targetBit != 0 && !bypassedStage2 && IsCategoryGated(category)) {
					// Wait for engine to allow saving (e.g. cell load / streaming finished) before gating
					if (CheckIsSavingAllowedSEH(mgr)) {
						const auto snap = AuditPapyrusVM();
						if (IsVmBusy(snap)) {
							// Extract ONLY the deferrable save bit from queuedTasks
							WriteQueuedTasksSEH(mgr, queuedTasks & ~targetBit);

							{
								std::scoped_lock lk(_mutex);
								_pending                      = PendingSave{};
								_pending.kind                 = PendingSave::Kind::QueuedTask;
								_pending.category             = category;
								_pending.queuedBit            = targetBit;
								_pending.deferStart           = now;
								_pending.lastPoll             = now;
								_pending.lastHudToast         = now;
								_pending.lastSampleTime       = now;
								_pending.lastLockAcquiredTime = now;
								_pending.peakActive           = snap.lockAcquired ? snap.ActiveCount() : 0u;
								_pending.lastKnownActive      = snap.lockAcquired ? snap.ActiveCount() : 0u;
								_pending.lastSampleLoad       = snap.lockAcquired ? snap.TotalLoad() : 0u;
								_pending.hasBaselineLoad      = snap.lockAcquired;
								_pending.initialSnap          = snap;
								_state                        = GateState::WaitingForSettle;
							}

							if (g_state.config.bVerboseLogging) {
								const auto topScripts = FormatTopActiveScripts(snap.queuedZeroFrame);
								spdlog::info(
									"Deferred {} (queuedBit=0x{:X}) | active={} (run={} wait={} guard={}) latent={} queued0={} lock={} ({} us) | settle={}ms maxWait={}ms maxDrainWait={}ms | top scripts: {}",
									CategoryToString(category),
									targetBit,
									snap.ActiveCount(),
									snap.running,
									snap.waitingOnStack,
									snap.waitingOnGuard,
									snap.waitingOnLatent,
									snap.queuedZeroFrame,
									snap.lockAcquired,
									snap.elapsedMicros,
									g_state.config.uSettleWindowMs,
									g_state.config.uMaxWaitMs,
									g_state.config.uMaxDrainWaitMs,
									topScripts);
							} else {
								spdlog::info(
									"Deferred {} (queuedBit=0x{:X}) | active={} (run={} wait={} guard={}) latent={} queued0={} lock={} ({} us) | settle={}ms maxWait={}ms maxDrainWait={}ms",
									CategoryToString(category),
									targetBit,
									snap.ActiveCount(),
									snap.running,
									snap.waitingOnStack,
									snap.waitingOnGuard,
									snap.waitingOnLatent,
									snap.queuedZeroFrame,
									snap.lockAcquired,
									snap.elapsedMicros,
									g_state.config.uSettleWindowMs,
									g_state.config.uMaxWaitMs,
									g_state.config.uMaxDrainWaitMs);
							}

							EmitHudNotificationSEH("SafeSave: Waiting for scripts to settle...", false);
						} else if (g_state.config.bVerboseLogging) {
							spdlog::info(
								"Pass-through {} (queuedBit=0x{:X}) | active={} (run={} wait={} guard={}) latent={} queued0={} ({} us)",
								CategoryToString(category),
								targetBit,
								snap.ActiveCount(),
								snap.running,
								snap.waitingOnStack,
								snap.waitingOnGuard,
								snap.waitingOnLatent,
								snap.queuedZeroFrame,
								snap.elapsedMicros);
						}
					}
				}
			}

			a_origProcessQueues();
		}

		[[nodiscard]] bool IsCommitting() const noexcept
		{
			std::scoped_lock lk(_mutex);
			return _state == GateState::Committing;
		}

	private:
		void CancelPending(const std::string_view a_reason)
		{
			bool         hadPending = false;
			SaveCategory prevCat    = SaveCategory::ManualSave;
			{
				std::scoped_lock lk(_mutex);
				if (_state == GateState::WaitingForSettle) {
					hadPending = true;
					prevCat    = _pending.category;
					_pending   = PendingSave{};
					_state     = GateState::Idle;
				}
			}
			if (hadPending) {
				spdlog::info("Cancelled pending deferred {} ({})", CategoryToString(prevCat), a_reason);
			}
		}

		void ClearStage2Bypass() noexcept
		{
			std::scoped_lock lk(_mutex);
			_stage2BypassMask = 0;
		}

		void CommitPendingSave(
			void*                     a_mgr,
			const PendingSave&        a_save,
			const StackAuditSnapshot& a_finalSnap,
			const std::int64_t        a_totalWaitMs,
			const bool                a_timedOut,
			const char*               a_timeoutReason,
			void (*a_origProcessQueues)())
		{
			struct ScopedIdleReset
			{
				GateController* self;
				~ScopedIdleReset()
				{
					std::scoped_lock lk(self->_mutex);
					self->_pending = PendingSave{};
					self->_state   = GateState::Idle;
				}
			} resetGuard{ this };

			const std::uint32_t displayFinalActive =
				a_finalSnap.lockAcquired ? a_finalSnap.ActiveCount() : a_save.lastKnownActive;

			if (a_timedOut) {
				const auto topScripts = FormatTopActiveScripts(a_finalSnap.queuedZeroFrame);
				spdlog::warn(
					"Timeout ({}) committing {} after {}ms ({} polls) | initial active={} queued0={} | peak active={} | final active={} (run={} wait={} guard={}) latent={} queued0={} lock={} | extended={} | top scripts: {}",
					(a_timeoutReason && a_timeoutReason[0] != '\0') ? a_timeoutReason : "maxWait",
					CategoryToString(a_save.category),
					a_totalWaitMs,
					a_save.pollCount,
					a_save.initialSnap.ActiveCount(),
					a_save.initialSnap.queuedZeroFrame,
					a_save.peakActive,
					a_finalSnap.ActiveCount(),
					a_finalSnap.running,
					a_finalSnap.waitingOnStack,
					a_finalSnap.waitingOnGuard,
					a_finalSnap.waitingOnLatent,
					a_finalSnap.queuedZeroFrame,
					a_finalSnap.lockAcquired,
					a_save.drainExtensionActive,
					topScripts);
				const auto msg = std::format(
					"SafeSave: Timeout - saved with {} active scripts (check SafeSave.log)",
					displayFinalActive);
				EmitHudNotificationSEH(msg.c_str(), true);
			} else {
				spdlog::info(
					"Settled -> committing {} after {}ms ({} polls) | initial active={} queued0={} | peak active={} | final active={} (run={} wait={} guard={}) latent={} queued0={} | extended={}",
					CategoryToString(a_save.category),
					a_totalWaitMs,
					a_save.pollCount,
					a_save.initialSnap.ActiveCount(),
					a_save.initialSnap.queuedZeroFrame,
					a_save.peakActive,
					a_finalSnap.ActiveCount(),
					a_finalSnap.running,
					a_finalSnap.waitingOnStack,
					a_finalSnap.waitingOnGuard,
					a_finalSnap.waitingOnLatent,
					a_finalSnap.queuedZeroFrame,
					a_save.drainExtensionActive);
			}

			bool saveCommittedOk = true;
			if (a_save.kind == PendingSave::Kind::QueuedTask) {
				// Prevent double-gating when Stage 1 (0x0001 / 0x0008) advances 2 frames later to Stage 2 (0x0100 / 0x0200)
				if (a_save.queuedBit == Offsets::kTaskAutoSaveStage1 || a_save.queuedBit == Offsets::kTaskQuickSaveStage1) {
					std::scoped_lock lk(_mutex);
					_stage2BypassMask |= (a_save.queuedBit == Offsets::kTaskAutoSaveStage1) ? Offsets::kTaskAutoSaveStage2 : Offsets::kTaskQuickSaveStage2;
					_stage2BypassExpiry = std::chrono::steady_clock::now() + std::chrono::seconds(3);
				}

				const std::uint32_t curBits = ReadQueuedTasksSEH(a_mgr);
				WriteQueuedTasksSEH(a_mgr, curBits | a_save.queuedBit);
				a_origProcessQueues();
			} else if (a_save.kind == PendingSave::Kind::DirectSaveGame) {
				if (g_state.saveGameImplFn) {
					const char* namePtr = a_save.hasSaveName ? a_save.saveName.c_str() : nullptr;
					const bool  ok      = g_state.saveGameImplFn(a_mgr, namePtr, a_save.deviceID, a_save.unk4);
					saveCommittedOk     = ok;
					if (!ok) {
						spdlog::warn("Deferred DirectSaveGame returned false (name='{}').", namePtr ? namePtr : "<auto>");
					}
				}
			} else if (a_save.kind == PendingSave::Kind::DirectOverwriteGen) {
				if (g_state.overwriteGenSaveFn) {
					const char* oldNamePtr = a_save.saveName.empty() ? nullptr : a_save.saveName.c_str();
					g_state.overwriteGenSaveFn(nullptr, oldNamePtr, a_save.deviceID);
				}
			}

			if (!a_timedOut && saveCommittedOk) {
				const auto msg = std::format(
					"SafeSave: Saved cleanly (waited {:.1f}s)",
					static_cast<double>(a_totalWaitMs) / 1000.0);
				EmitHudNotificationSEH(msg.c_str(), false);
			}
		}

		mutable std::mutex                    _mutex;
		GateState                             _state{ GateState::Idle };
		PendingSave                           _pending{};
		std::uint32_t                         _stage2BypassMask{ 0 };
		std::chrono::steady_clock::time_point _stage2BypassExpiry{};
	};

	inline GateController g_gate;

	// =========================================================================
	// 9. TRAMPOLINE CALL-SITE HOOKS (ALL 5-BYTE write_call<5> CHAINING)
	// =========================================================================
	template <class HookT>
	bool InstallCall5Hook(const std::uintptr_t a_siteAddr, const char* a_name)
	{
		if (a_siteAddr == 0) {
			spdlog::error("Hook '{}' skipped: call site did not resolve.", a_name);
			return false;
		}
		const auto opcode = *reinterpret_cast<const std::uint8_t*>(a_siteAddr);
		if (opcode != 0xE8) {
			spdlog::error(
				"Hook '{}' aborted: expected CALL rel32 (0xE8) at 0x{:X} (+0x{:X}), found 0x{:02X}",
				a_name,
				a_siteAddr,
				a_siteAddr - g_state.addrLib.Base(),
				opcode);
			return false;
		}
		auto&      trampoline = SFSE::GetTrampoline();
		const auto prevTarget = trampoline.write_call<5>(a_siteAddr, HookT::Thunk);
		HookT::func           = prevTarget;
		spdlog::info(
			"Hook '{}' installed at +0x{:X} -> chained target 0x{:X}",
			a_name,
			a_siteAddr - g_state.addrLib.Base(),
			prevTarget);
		return true;
	}

	// Hook 1: Main::Update+0x205 -> CALL BGSSaveLoadManager::ProcessQueues (per-frame tick + queued-save gate)
	struct ProcessQueuesHook
	{
		static void Thunk()
		{
			g_gate.OnProcessQueues([]() { func(); });
		}
		static inline REL::Relocation<decltype(Thunk)> func;
	};

	// Hook 2: PauseMenu New Save (ADDRLIB_93661 + 0x2E -> CALL SaveGame_Impl)
	struct PauseNewSaveHook
	{
		static bool Thunk(void* a_mgr, const char* a_name, const std::int32_t a_deviceID, const std::uint32_t a_unk4)
		{
			if (g_gate.TryDeferDirectSave(PendingSave::Kind::DirectSaveGame, SaveCategory::ManualSave, a_mgr, a_name, a_deviceID, a_unk4, "PauseMenuNew")) {
				return true;
			}
			return func(a_mgr, a_name, a_deviceID, a_unk4);
		}
		static inline REL::Relocation<decltype(Thunk)> func;
	};

	// Hook 3: PauseMenu Overwrite Generated Save (ADDRLIB_93661 + 0xCE -> CALL OverwriteGeneratedSave)
	struct PauseOverwriteGenHook
	{
		static void Thunk(void* a_unusedRcx, const char* a_oldNameToDelete, const std::int32_t a_deviceID)
		{
			void* mgr = GetSaveLoadManagerSEH();
			if (g_gate.TryDeferDirectSave(PendingSave::Kind::DirectOverwriteGen, SaveCategory::ManualSave, mgr, a_oldNameToDelete, a_deviceID, 0u, "PauseMenuOverwriteGen")) {
				return;
			}
			func(a_unusedRcx, a_oldNameToDelete, a_deviceID);
		}
		static inline REL::Relocation<decltype(Thunk)> func;
	};

	// Hook 4: PauseMenu Overwrite Custom Save (ADDRLIB_93661 + 0xE6 -> CALL SaveGame_Impl)
	struct PauseOverwriteCustomHook
	{
		static bool Thunk(void* a_mgr, const char* a_name, const std::int32_t a_deviceID, const std::uint32_t a_unk4)
		{
			if (g_gate.TryDeferDirectSave(PendingSave::Kind::DirectSaveGame, SaveCategory::ManualSave, a_mgr, a_name, a_deviceID, a_unk4, "PauseMenuOverwriteCustom")) {
				// Return false so PauseMenu does not invoke ADDRLIB_98677 before the deferred save writes
				return false;
			}
			return func(a_mgr, a_name, a_deviceID, a_unk4);
		}
		static inline REL::Relocation<decltype(Thunk)> func;
	};

	// Hook 5: Console 'save' command (ADDRLIB_67151 + 0x27 -> CALL SaveGame_Impl)
	struct ConsoleSaveHook
	{
		static bool Thunk(void* a_mgr, const char* a_name, const std::int32_t a_deviceID, const std::uint32_t a_unk4)
		{
			if (g_gate.TryDeferDirectSave(PendingSave::Kind::DirectSaveGame, SaveCategory::ManualSave, a_mgr, a_name, a_deviceID, a_unk4, "ConsoleSave")) {
				return true;
			}
			return func(a_mgr, a_name, a_deviceID, a_unk4);
		}
		static inline REL::Relocation<decltype(Thunk)> func;
	};

	// Hook 6: Read-only telemetry observer at SaveGame_Impl+0xCD -> CALL Save_Impl (before PreSave VM freeze)
	struct SaveImplObserverHook
	{
		static bool Thunk(void* a_saveLoadMgr, const char* a_saveFileInfo, const std::int32_t a_deviceID, const std::uint32_t a_unk4)
		{
			if (g_state.config.bVerboseLogging) {
				const auto snap        = AuditPapyrusVM();
				const auto queuedTasks = ReadQueuedTasksSEH(a_saveLoadMgr);

				char saveName[264]{};
				CopySaveNameSEH(a_saveFileInfo, saveName, sizeof(saveName));
				const char* displayName = saveName[0] != '\0' ? saveName : "<empty>";
				const char* saveKind    = ClassifySaveKind(queuedTasks, saveName);

				if (snap.lockAcquired && !snap.sehFault) {
					spdlog::info(
						"Save_Impl | kind={} name='{}' queuedTasks=0x{:X} dev={} unk4=0x{:X} | stacks: total={}/{} active={} (run={} wait={} guard={}) latent={} queued0={} ({} us)",
						saveKind,
						displayName,
						queuedTasks,
						a_deviceID,
						a_unk4,
						snap.totalStacks,
						snap.expectedActive,
						snap.ActiveCount(),
						snap.running,
						snap.waitingOnStack,
						snap.waitingOnGuard,
						snap.waitingOnLatent,
						snap.queuedZeroFrame,
						snap.elapsedMicros);
				} else {
					spdlog::info(
						"Save_Impl | kind={} name='{}' queuedTasks=0x{:X} dev={} unk4=0x{:X} | audit skipped ({}, {} us)",
						saveKind,
						displayName,
						queuedTasks,
						a_deviceID,
						a_unk4,
						snap.sehFault ? "SEH fault" : "VM null or lock busy",
						snap.elapsedMicros);
				}
			}

			return func(a_saveLoadMgr, a_saveFileInfo, a_deviceID, a_unk4);
		}
		static inline REL::Relocation<decltype(Thunk)> func;
	};

	inline void InstallAllHooks()
	{
		if (g_state.hooksInstalled.exchange(true)) {
			return;
		}

		bool ok = true;
		ok &= InstallCall5Hook<ProcessQueuesHook>(g_state.processQueuesSiteAddr, "Main::Update->ProcessQueues");
		ok &= InstallCall5Hook<PauseNewSaveHook>(g_state.pauseNewSaveSiteAddr, "PauseMenuNewSave->SaveGame_Impl");
		ok &= InstallCall5Hook<PauseOverwriteGenHook>(g_state.pauseOverwriteGenSiteAddr, "PauseMenuOverwriteGen->OverwriteGenSave");
		ok &= InstallCall5Hook<PauseOverwriteCustomHook>(g_state.pauseOverwriteCustomSiteAddr, "PauseMenuOverwriteCustom->SaveGame_Impl");
		ok &= InstallCall5Hook<ConsoleSaveHook>(g_state.consoleSaveSiteAddr, "ConsoleSave->SaveGame_Impl");
		ok &= InstallCall5Hook<SaveImplObserverHook>(g_state.saveImplSiteAddr, "SaveGame_Impl->Save_Impl(Observer)");

		spdlog::info("SafeSave: hook installation complete (allOk={}).", ok);
	}

	inline void OnSFSEMessage(SFSE::MessagingInterface::Message* a_msg)
	{
		if (!a_msg) {
			return;
		}
		if (a_msg->type == SFSE::MessagingInterface::kPostLoad) {
			InstallAllHooks();
		}
	}
}

// =============================================================================
// 10. SFSE 0.2.21+ PLUGIN EXPORTS (Address Library V2 / Format 5 compatible)
// =============================================================================
SFSEPluginVersion = []() noexcept {
	SFSE::PluginVersionData data{};
	data.PluginVersion(REL::Version{ 1, 1, 0, 0 });
	data.PluginName("SafeSave");
	data.AuthorName("FearTheReaper");
	// 0x4 (1 << 2) = kAddressIndependence_AddressLibraryV2 (Format 5)
	data.addressIndependence = 0x4u;
	// 0x8 (1 << 3) = kStructureIndependence_1_14_70_Layout
	data.structureCompatibility = 0x8u;
	data.CompatibleVersions({ REL::Version{ 1, 16, 244, 0 } });
	return data;
}();

SFSEPluginLoad(const SFSE::LoadInterface* a_sfse)
{
	SafeSave::InitLogger();
	if (!a_sfse) {
		spdlog::error("SafeSave: SFSE::LoadInterface is null.");
		return false;
	}

	const auto runtimeVer = a_sfse->RuntimeVersion();
	spdlog::info(
		"SafeSave v1.1.0.0 loading (SFSE=0x{:08X}, Starfield={}.{}.{}.{})",
		a_sfse->SFSEVersion(),
		runtimeVer.major(),
		runtimeVer.minor(),
		runtimeVer.patch(),
		runtimeVer.build());

	SafeSave::g_state.config = SafeSave::LoadConfig();

	if (!SafeSave::g_state.addrLib.Load(runtimeVer)) {
		spdlog::error("SafeSave: Format-5 Address Library load failed; plugin inactive.");
		return true;
	}

	const auto& al   = SafeSave::g_state.addrLib;
	const auto  base = al.Base();
	auto        rva  = [base](const std::uintptr_t a_addr) noexcept -> std::uintptr_t {
        return a_addr ? (a_addr - base) : 0;
	};

	const auto mainUpdateAddr    = al.Resolve(SafeSave::Offsets::kProcessQueuesSiteID);
	const auto pauseSaveAddr     = al.Resolve(SafeSave::Offsets::kPauseMenuSaveID);
	const auto consoleSaveAddr   = al.Resolve(SafeSave::Offsets::kConsoleSaveID);
	const auto saveGameImplAddr  = al.Resolve(SafeSave::Offsets::kSaveGameImplID);
	const auto overwriteGenAddr  = al.Resolve(SafeSave::Offsets::kOverwriteGenSaveID);
	const auto isSavingAddr      = al.Resolve(SafeSave::Offsets::kIsSavingAllowedID);
	const auto debugNotifyAddr   = al.Resolve(SafeSave::Offsets::kDebugNotificationID);
	const auto unlockReadAddr    = al.Resolve(SafeSave::Offsets::kRwLockUnlockReadID);

	SafeSave::g_state.processQueuesSiteAddr        = mainUpdateAddr ? (mainUpdateAddr + SafeSave::Offsets::kProcessQueuesSiteOff) : 0;
	SafeSave::g_state.expectedProcessQueuesAddr    = al.Resolve(SafeSave::Offsets::kProcessQueuesID);
	SafeSave::g_state.pauseNewSaveSiteAddr         = pauseSaveAddr ? (pauseSaveAddr + SafeSave::Offsets::kPauseNewSaveSiteOff) : 0;
	SafeSave::g_state.pauseOverwriteGenSiteAddr    = pauseSaveAddr ? (pauseSaveAddr + SafeSave::Offsets::kPauseOverwriteGenSiteOff) : 0;
	SafeSave::g_state.pauseOverwriteCustomSiteAddr = pauseSaveAddr ? (pauseSaveAddr + SafeSave::Offsets::kPauseOverwriteCustomSiteOff) : 0;
	SafeSave::g_state.consoleSaveSiteAddr          = consoleSaveAddr ? (consoleSaveAddr + SafeSave::Offsets::kConsoleSaveSiteOff) : 0;
	SafeSave::g_state.saveImplSiteAddr             = saveGameImplAddr ? (saveGameImplAddr + SafeSave::Offsets::kSaveImplSiteOff) : 0;
	SafeSave::g_state.expectedSaveImplAddr         = al.Resolve(SafeSave::Offsets::kSaveImplID);

	SafeSave::g_state.gameVmSlotAddr      = al.Resolve(SafeSave::Offsets::kVmSingletonID);
	SafeSave::g_state.saveLoadMgrSlotAddr = al.Resolve(SafeSave::Offsets::kSaveLoadMgrSingletonID);
	SafeSave::g_state.mainSlotAddr        = al.Resolve(SafeSave::Offsets::kMainSingletonID);

	SafeSave::g_state.unlockReadFn        = reinterpret_cast<SafeSave::RuntimeState::UnlockReadFn>(unlockReadAddr);
	SafeSave::g_state.isSavingAllowedFn   = reinterpret_cast<SafeSave::RuntimeState::IsSavingAllowedFn>(isSavingAddr);
	SafeSave::g_state.debugNotificationFn = reinterpret_cast<SafeSave::RuntimeState::DebugNotificationFn>(debugNotifyAddr);
	SafeSave::g_state.saveGameImplFn      = reinterpret_cast<SafeSave::RuntimeState::SaveGameImplFn>(saveGameImplAddr);
	SafeSave::g_state.overwriteGenSaveFn  = reinterpret_cast<SafeSave::RuntimeState::OverwriteGenSaveFn>(overwriteGenAddr);

	spdlog::info(
		"Resolved IDs | ProcessQueuesSite=+0x{:X} (ID {}+0x{:X}) SaveLoadMgr=+0x{:X} (ID {}) Main=+0x{:X} (ID {})",
		rva(SafeSave::g_state.processQueuesSiteAddr),
		SafeSave::Offsets::kProcessQueuesSiteID,
		SafeSave::Offsets::kProcessQueuesSiteOff,
		rva(SafeSave::g_state.saveLoadMgrSlotAddr),
		SafeSave::Offsets::kSaveLoadMgrSingletonID,
		rva(SafeSave::g_state.mainSlotAddr),
		SafeSave::Offsets::kMainSingletonID);
	spdlog::info(
		"Resolved IDs | SaveGameImpl=+0x{:X} (ID {}) OverwriteGen=+0x{:X} (ID {}) IsSavingAllowed=+0x{:X} (ID {}) DebugNotification=+0x{:X} (ID {})",
		rva(saveGameImplAddr),
		SafeSave::Offsets::kSaveGameImplID,
		rva(overwriteGenAddr),
		SafeSave::Offsets::kOverwriteGenSaveID,
		rva(isSavingAddr),
		SafeSave::Offsets::kIsSavingAllowedID,
		rva(debugNotifyAddr),
		SafeSave::Offsets::kDebugNotificationID);
	spdlog::info(
		"Resolved IDs | GameVM=+0x{:X} (ID {}) UnlockRead=+0x{:X} (ID {}) PauseSites=+0x{:X}/+0x{:X}/+0x{:X} ConsoleSite=+0x{:X}",
		rva(SafeSave::g_state.gameVmSlotAddr),
		SafeSave::Offsets::kVmSingletonID,
		rva(unlockReadAddr),
		SafeSave::Offsets::kRwLockUnlockReadID,
		rva(SafeSave::g_state.pauseNewSaveSiteAddr),
		rva(SafeSave::g_state.pauseOverwriteGenSiteAddr),
		rva(SafeSave::g_state.pauseOverwriteCustomSiteAddr),
		rva(SafeSave::g_state.consoleSaveSiteAddr));

	// Allocate 256-byte trampoline (6 write_call<5> hooks * 14 bytes = 84 bytes, plenty of headroom)
	constexpr std::size_t kTrampolineBytes = 256;
	const auto            handle           = a_sfse->GetPluginHandle();
	auto&                 tramp            = SFSE::GetTrampoline();
	bool                  trampReady       = false;
	if (const auto* rawTramp = static_cast<const SFSE::detail::SFSETrampolineInterface*>(
			a_sfse->QueryInterface(SFSE::LoadInterface::kTrampoline));
	    rawTramp && rawTramp->AllocateFromBranchPool) {
		if (void* mem = rawTramp->AllocateFromBranchPool(handle, kTrampolineBytes)) {
			tramp.set_trampoline(mem, kTrampolineBytes);
			trampReady = true;
		}
	}
	if (!trampReady) {
		tramp.create(kTrampolineBytes);
	}

	// Register kPostLoad listener so hooks chain cleanly after SFSE initializes all plugins
	if (const auto* rawMsg = static_cast<const SFSE::detail::SFSEMessagingInterface*>(
			a_sfse->QueryInterface(SFSE::LoadInterface::kMessaging));
	    rawMsg && rawMsg->RegisterListener) {
		if (rawMsg->RegisterListener(handle, "SFSE", reinterpret_cast<void*>(&SafeSave::OnSFSEMessage))) {
			spdlog::info("SafeSave: registered SFSE kPostLoad listener.");
		} else {
			spdlog::error("SafeSave: failed to register SFSE messaging listener.");
		}
	} else {
		spdlog::error("SafeSave: SFSEMessagingInterface unavailable.");
	}

	return true;
}
