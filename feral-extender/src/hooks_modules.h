#pragma once

#include <string>

#include "hook_engine.h"

namespace mfmtw::feral {

// Called each polled input frame (~once per rendered frame) to keep runtime
// config flags (free camera, event cutscenes disabled) enforced even after
// saves load or scripts mutate game_options.
void RefreshCameraAndCutsceneFlags();
void TouchWatchdogHeartbeat();
void TickSoundWatch();  // hooks_sound_watch.cpp: logs changes to the game's mute setting.

// Cross-module callbacks exposed by hooks_garrison.cpp & hooks_campaign_ui.cpp.
bool ReadGameDataText(const char* relative_filename, std::string* out_text);
void* FindFactionByNameOrPlayer(const std::string& faction_name, char* err_out, size_t err_cap);
void* LookupPlayerFaction();
void SyncGarrisonCardLock(void* card);
std::string HandleGarrisonInfo(const std::string& settlement_name);
// Treasury sanity guard (hooks_limits.cpp): while > 0, the extender's own deliberate
// treasury changes (console add_money/set_money) bypass the per-transaction cap.
extern thread_local int g_treasury_guard_bypass;

// Phase 5A EDU / 64-bit database limit extender callbacks.
void OnGameMainEnter();
void OnGameMainEnterRegions();
void OnGameMainEnterFactions();
bool IsExtendedFactionsActive();
void RecordCampaignHeaderMask(uint64_t caller, uint64_t mask);
void OnParseEduEntryBegin(void* edu);
void OnParseEduEntryEnd(void* edu, uint8_t ok);
void* GetLiveEduDbPtr();
uint32_t GetLiveEduCount();
bool IsEduOwnedByFaction64(void* edu_entry, uint32_t faction_index);
int EduFactionPopcount64(void* edu_entry);
uint32_t FactionCountLive();
uint64_t AllFactionsMask64Live();
void SetLiveRegionsDbBase(uintptr_t base_addr);
uintptr_t GetLiveRegionsDbBase();
void SetFactionMask64(const uint32_t* ptr, uint64_t mask64);
uint64_t GetFactionMask64(const uint32_t* ptr);
bool HasTrackedFactionMask64(const uint32_t* ptr);
void ClearStackFactionMask64(const uint32_t* ptr);
uint64_t ConsumeBattleAllianceMask64();

// Module installers (each returns number of hooks installed & failed).
HookStats InstallCasOverflowFixHooks();
HookStats InstallUiTexturePageCapHooks();
HookStats InstallTextureRegistryCapHooks();
HookStats InstallEffectAtlasHooks();
HookStats InstallLimitExtenderHooks();
HookStats InstallExtendedRegionsHooks();
HookStats InstallExtendedFactionsHooks();
HookStats InstallCampaignHeaderChecks();
HookStats InstallBattleAllianceSafetyHooks();
// Crash guards that do not depend on M2EX Mode or on a mod exceeding the stock caps.
HookStats InstallEngineSafetyHooks();       // hooks_engine_safety.cpp
HookStats InstallSoundWatchHooks();         // hooks_sound_watch.cpp: mute log, Alt+S block
HookStats InstallCrossModLimitGuards();     // hooks_limits.cpp: construction queue, atlas vector, siege engine lookup
uint32_t RemovedQueueItemCount();           // hooks_limits.cpp: unbuildable queued buildings taken out so far
HookStats InstallTeardownGuardHook();       // hooks_garrison.cpp
HookStats InstallMovieInputHooks();
HookStats InstallInputBattleHooks();
HookStats InstallGrannyAnimFixHooks();
HookStats InstallSuspendUnfreezeHooks();
HookStats InstallCameraSpeedHooks();
HookStats InstallCampaignUiHooks();
HookStats InstallGarrisonHooks();
HookStats InstallCombatFixHooks();
HookStats InstallBattleTerrainGuardHooks();
HookStats InstallGraphicsHooks();        // hooks_graphics.cpp (Tier 1 graphics toggles)
HookStats InstallBloodPoolHooks();       // hooks_blood_pools.cpp (soldier death & 3D camera hooks)
void ResetBloodPoolsForBattleExit();     // hooks_blood_pools.cpp (clear pools on battle exit)
void InstallMetalGraphicsHooks();        // graphics_metal.mm (Metal shaders, post-FX & blood pools)
// Game thread, when a battle frame's 2D UI starts: captures that frame's blood and camera for the
// Metal encoder thread (graphics_metal.mm).
void QueueBloodForFrame();
// Factor for the battle camera's near cut-off this frame, 1 unless it is almost on the ground
// (hooks_camera_speed.cpp; applied in hooks_blood_pools.cpp HookedApplyCamera).
float BattleCameraNearScale();
HookStats InstallCharacterVoiceHooks();  // hooks_character_voice.cpp (M2EX Mode)
HookStats InstallM2exEngineHooks();
void OnM2exCampaignTurnStart(void* faction);
bool TryHandleM2exConsoleCommand(const std::string& cmdline, std::string* out_message);

int32_t LookupFactionIdxExact(const char* name);

// FeralEx caps (hooks_feralex_caps.cpp): descr_difficulty fatigue table, battle clock
// multiplier and population_on_recruit. Returns immediately unless cfg.m2ex_mode.
HookStats InstallM2exCapsHooks();

// M2EX-UX (UX-02): battle right-click drag threshold in pixels from descr_ex.txt
// min_rightclick_drag (hooks_input_battle.cpp); written as px^2 into BATTLE_MENU+0x2A4.
float M2exRightClickDragPixels();

// Step battle speed using M2EX 9-point preset table (hooks_camera_speed.cpp).
void TriggerBattleSpeedStep(bool accel, bool fine_step);
// Clears N tactical zoom state when a battle ends (hooks_camera_speed.cpp).
void ResetTacticalZoomState();

// Current battlefield ground point under the mouse cursor (hooks_input_battle.cpp).
bool GetBattleCursorGroundPos(float out_xyz[3]);
// The open BATTLE_MENU, or nullptr outside battle (hooks_input_battle.cpp).
void* ActiveBattleMenu();

// Console command tdebug (hooks_tdebug.cpp). arg: "on", "off" or "" to switch. Returns the reply.
std::string SetTdebug(const std::string& arg);
void TickTdebug();               // once per frame on the game's main thread
std::string TdebugPanelText();   // what the panel would show now

}  // namespace mfmtw::feral
