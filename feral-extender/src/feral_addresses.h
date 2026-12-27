#pragma once

#include <cstdint>

namespace mfmtw::feral::addr {

// Shared ABI value type for TRACKED_POINTER<T> (32 bytes, passed by value in
// System V AMD64 stack args on CAMPAIGN_MAP_HUD methods).
struct TrackedRef32 {
  uint64_t q[4];
};
static_assert(sizeof(TrackedRef32) == 32);

struct Pos2i {
  int32_t x;
  int32_t y;
};

// ============================================================================
// Core Global Singletons (Unslid static VAs, Mach-O __TEXT base 0x100000000)
// ============================================================================
inline constexpr uint64_t kStratMapPtr = 0x103a1fd00ULL;
inline constexpr uint64_t kStratMapPtrAlias = 0x103a1fd10ULL;
inline constexpr uint64_t kCampaignPtr = 0x103a1fd20ULL;
inline constexpr uint64_t kCampaignAliasPtr = 0x103a1fd30ULL;
inline constexpr uint64_t kCampaignOptionsPtr = 0x103a1fe20ULL;
inline constexpr uint64_t kBattleClockPtr = 0x103a1fd40ULL;
inline constexpr uint64_t kCameraManagerPtr = 0x101dcfbe0ULL;
inline constexpr uint64_t kBattleStatePtr = 0x103a1fd48ULL;
inline constexpr uint64_t kPlayerFactionMgrPtr = 0x103a1fd58ULL;
inline constexpr uint64_t kStratUiPtr = 0x103a1fd78ULL;
inline constexpr uint64_t kUiManagerPtr = 0x103a1fe80ULL;   // also SelMgr*
inline constexpr uint64_t kUiWidgetMgrPtr = 0x103a1fe90ULL;
inline constexpr uint64_t kStratMapViewPtr = 0x103a9dda8ULL;

inline constexpr uint64_t kCameraManager = 0x103a85938ULL;
inline constexpr uint64_t kCamStackPtr = 0x103a85aa8ULL;          // +0x170
inline constexpr uint64_t kCamStackDepth = 0x103a85ab4ULL;        // +0x17C
inline constexpr uint64_t kLiveRestrictCam = 0x103a85b81ULL;      // +0x249
inline constexpr uint64_t kLiveRestrictCamMode = 0x103a85b84ULL;  // +0x24C
inline constexpr uint64_t kLockCamRestrict = 0x103a093b8ULL;
inline constexpr uint64_t kCameraRestrictCfg = 0x101faef6bULL;
inline constexpr uint64_t kEventCutscenesCfg = 0x101faef6cULL;
inline constexpr uint64_t kShortcutsEnabled = 0x101fb5844ULL;
inline constexpr uint64_t kActiveKeyset = 0x101faeff0ULL;

inline constexpr uint64_t kMtwVkKeyState = 0x10392c5a0ULL;
inline constexpr uint64_t kKeyState = 0x103f266e0ULL;
inline constexpr uint64_t kGhostList = 0x103a23128ULL;
inline constexpr uint64_t kSpecialMode = 0x103f2bab0ULL;
inline constexpr uint64_t kDevcon = 0x103a84650ULL;
inline constexpr uint64_t kEduDb = 0x103db9a48ULL;
inline constexpr uint64_t kBuildingDb = 0x103f29558ULL;
inline constexpr uint64_t kD3dDevicePtr = 0x103f83be0ULL;
inline constexpr uint64_t kUiDiffuseColor = 0x103f7fe58ULL;

inline constexpr uint64_t kHotseatActive = 0x103a25a74ULL;
inline constexpr uint64_t kHotseatRestrict = 0x101faef9cULL;

// ============================================================================
// Existing Read-Only Float Literals in __TEXT.__const (NEVER modify in place!)
// ============================================================================
inline constexpr uint64_t kConst0_16f = 0x101b87f1cULL;
inline constexpr uint64_t kConst0_5f = 0x101b63be0ULL;
inline constexpr uint64_t kConst1_0f = 0x101b63a0cULL;
inline constexpr uint64_t kConst1_08f = 0x101b94dacULL;
inline constexpr uint64_t kConst1_8f = 0x101b66418ULL;
inline constexpr uint64_t kConst2Deg = 0x101b87f18ULL;
inline constexpr uint64_t kConst15Deg = 0x101b641d4ULL;
inline constexpr uint64_t kConst3_0f = 0x101b642a0ULL;
inline constexpr uint64_t kConst10_0f = 0x101b63cf8ULL;
inline constexpr uint64_t kConst12_0f = 0x101b692f4ULL;
inline constexpr uint64_t kConst40_0f = 0x101b6c420ULL;
inline constexpr uint64_t kConst100_0f = 0x101b64260ULL;
inline constexpr uint64_t kConst150_0f = 0x101b6ea24ULL;
inline constexpr uint64_t kConst400_0f = 0x101b6daccULL;
inline constexpr uint64_t kConst2000_0f = 0x101b6408cULL;

// ============================================================================
// Camera Vtables
// ============================================================================
inline constexpr uint64_t kVtCamStratMap = 0x101e24988ULL;
inline constexpr uint64_t kVtBattleCams[11] = {
    0x101e382e0ULL,  // CAM_CONTROLLER_RTS
    0x101e38278ULL,  // CAM_CONTROL_TW
    0x101e5f378ULL,  // RTM_CAM
    0x101e7eaa0ULL,  // CAM_CONTROL_TRACK_UNIT
    0x101e7eb08ULL,  // CAM_CONTROL_TRACK_PROJECTILE
    0x101e7eb70ULL,  // CAM_CONTROL_TRACK_GENERAL
    0x101e7e9c8ULL,  // CAM_CONTROL_ZOOM_TO
    0x101e7ea30ULL,  // CAM_CONTROL_ZOOM_TO_UNIT
    0x101def688ULL,  // CAM_CONTROL_PREBATTLE_CAM
    0x101def760ULL,  // CAM_CONTROL_EVENT_CAM
    0x101def6f8ULL,  // CAM_CONTROL_INTELIGENT_ZOOM
};

// ============================================================================
// Input, Run-by-Default, Cmd-Drag, Clear Formation Markers
// ============================================================================
inline constexpr uint64_t kFnMovieQueuePush = 0x1003b8b10ULL;  // 16B clean
inline constexpr uint64_t kRetStartupSplashMovie = 0x1009f3183ULL;
inline constexpr uint64_t kRetStartupIntroMovie = 0x1009f31e5ULL;
inline constexpr uint64_t kFnDozeGetKeyboardState = 0x10141a2f0ULL;   // 14B clean
inline constexpr uint64_t kFnDozeGetAsyncKeyState = 0x10141a190ULL;   // 14B clean
inline constexpr uint64_t kFnCoreInputWndProc = 0x10183ab30ULL;       // 17B clean
inline constexpr uint64_t kFnDozeGetClientRect = 0x101424800ULL;      // int (hwnd, int32 rect[4])
// Right-drag with grouped units selected: the preview test at the call site and the branch in the
// order code that both fall back to moving the groups as they stand.
inline constexpr uint64_t kInsnGroupDragPreviewTest = 0x100044b9eULL;  // cmpl $1,0x3c(%r14)
inline constexpr uint64_t kRetGroupDragPreview = 0x1000453adULL;       // caller whose test must fail
inline constexpr uint64_t kInsnGroupDragOrderBranch = 0x1007c694eULL;  // jne +0xe9 -> jmp
inline constexpr uint64_t kFnKeyStateIsModDown = 0x1009d06c0ULL;

inline constexpr uint64_t kFnSelMgrSetRunning = 0x1007c54c0ULL;       // (sel_mgr, run)
inline constexpr uint64_t kFnOrderMoveGround = 0x1007c6df0ULL;        // 20B clean
inline constexpr uint64_t kFnOrderMoveDrag = 0x1007c6850ULL;          // 20B clean

inline constexpr uint64_t kVtBattleMenuDtor0Slot = 0x101dd56e8ULL;    // 0x1000441d0
inline constexpr uint64_t kFnBattleMenuDtor0Expected = 0x1000441d0ULL;
inline constexpr uint64_t kVtBattleMenuDtor1Slot = 0x101dd56f0ULL;    // 0x100044230
inline constexpr uint64_t kFnBattleMenuDtor1Expected = 0x100044230ULL;
inline constexpr uint64_t kVtBattleMenuOnLeftClickSlot = 0x101dd5a30ULL;
inline constexpr uint64_t kFnBattleMenuUpdateDrag = 0x100044d90ULL;   // 17B clean
inline constexpr uint64_t kFnBattleMenuOnLeftClick = 0x100047b60ULL;  // 14B clean

inline constexpr uint64_t kVtTempGroup = 0x101e83ef8ULL;
inline constexpr uint64_t kFnIsSpecialMode = 0x100a86480ULL;
inline constexpr uint64_t kFnSelMgrDeselect = 0x1007c0720ULL;
inline constexpr uint64_t kFnSelMgrGetCount = 0x1007c1440ULL;
inline constexpr uint64_t kFnSelMgrNextSelected = 0x1007bfdb0ULL;
inline constexpr uint64_t kFnResolveUnitHandle = 0x100899690ULL;
inline constexpr uint64_t kFnTempGroupCtor = 0x1007cd700ULL;
inline constexpr uint64_t kFnTempGroupAdd = 0x10011f650ULL;
inline constexpr uint64_t kFnTempGroupFinalize = 0x10011f660ULL;
inline constexpr uint64_t kFnTempGroupDtor = 0x100044d20ULL;
inline constexpr uint64_t kFnMultiDragInit = 0x1002d4ef0ULL;
inline constexpr uint64_t kFnGhostAddMulti = 0x1002d5920ULL;
inline constexpr uint64_t kFnGhostRemoveMulti = 0x1002d5950ULL;
inline constexpr uint64_t kFnMultiDragClear = 0x1002d4fd0ULL;
inline constexpr uint64_t kFnMultiDragUpdate = 0x1002d5540ULL;
inline constexpr uint64_t kFnDeploymentZoneCheck = 0x10013fc00ULL;
inline constexpr uint64_t kFnOrderRotateInPlace = 0x1007c72f0ULL;
inline constexpr uint64_t kFnOrderMoveKeepForm = 0x10011f910ULL;
inline constexpr uint64_t kFnSingleOrderMoveKeepFacing = 0x100899ba0ULL;
inline constexpr uint64_t kFnSingleOrderMoveWithAngle = 0x100899cb0ULL;

inline constexpr uint64_t kFnDrawDestinationGhosts = 0x1006d8750ULL;  // 14B clean
inline constexpr uint64_t kFnDrawDestinationGhostsEnd = 0x1006d9520ULL;
inline constexpr uint64_t kFnEmitMarkerQuad = 0x1006d8170ULL;         // 17B clean
inline constexpr uint64_t kFnSetRenderStateFlags = 0x101a3c060ULL;    // 16B clean

// Space destination markers. WAYPOINTS_DISPLAY (vtable 0x101e59f80) builds them once when the key
// goes down (slot +0x60) and removes them when it goes up (slot +0x68); nothing updates them between.
inline constexpr uint64_t kFnShowWaypoints = 0x100510760ULL;          // 17B clean
inline constexpr uint64_t kFnHideWaypoints = 0x100510850ULL;          // 21B clean
// The army walk kFnShowWaypoints itself does.
inline constexpr uint64_t kBattleRosterGlobal = 0x103a1fd40ULL;
inline constexpr uint64_t kFnFindPlayerArmy = 0x100507420ULL;         // (out ref, roster)
inline constexpr uint64_t kFnArmyRefValid = 0x100393560ULL;
inline constexpr uint64_t kFnArmyRefGet = 0x100393590ULL;
inline constexpr uint64_t kFnArmyGetUnit = 0x100bc7f30ULL;
inline constexpr uint64_t kHighlightCursorFlag = 0x103a92c54ULL;      // cleared by kFnShowWaypoints
inline constexpr uint64_t kVtClickMarker = 0x101e6be90ULL;            // its marker sits at +8

// ============================================================================
// Camera, Speed 12x, Cutscenes, Night Fight
// ============================================================================
inline constexpr uint64_t kFnStratMapInitCulling = 0x100b0d3d0ULL;    // 17B clean
inline constexpr uint64_t kFnStratMapComputeEyeLook = 0x100b18f90ULL; // 18B clean
inline constexpr uint64_t kFnStratMapPanWrapper = 0x10077eb30ULL;     // 21B wrapper
inline constexpr uint64_t kFnStratMapPanInner = 0x100b14850ULL;
inline constexpr uint64_t kFnStratOverlaySetZBias = 0x100780170ULL;   // 19B with RIP fixup at [7..11)
inline constexpr uint64_t kFnSetZBias = 0x10028f3e0ULL;
inline constexpr uint64_t kStratOverlayNearZBias = 0x101fb4f1cULL;    // int32 default 15
inline constexpr uint64_t kStratOverlayFarZBias = 0x103a9ddb8ULL;     // int32 default 0
inline constexpr uint64_t kD3dRendererCtxPtr = 0x101dcfbe8ULL;
inline constexpr uint64_t kFnRtsCamComputeEyeAndLook = 0x1003925e0ULL; // 15B clean

inline constexpr uint64_t kFnSetBattleSpeed = 0x100508250ULL;         // 15B clean
inline constexpr uint64_t kVtBattleSpeedAccelSlot = 0x101e28010ULL;
inline constexpr uint64_t kFnBattleSpeedAccelExpected = 0x100370870ULL;
inline constexpr uint64_t kVtBattleSpeedDecelSlot = 0x101e28460ULL;
inline constexpr uint64_t kFnBattleSpeedDecelExpected = 0x100370ab0ULL;
inline constexpr uint64_t kFnClockIsPaused = 0x100507860ULL;
inline constexpr uint64_t kFnSetBattlePaused = 0x1005082a0ULL;         // 17B clean
inline constexpr uint64_t kFnBattleSetPlayerPaused = 0x10013c6a0ULL;   // (battle, player, paused)
inline constexpr uint64_t kCallSetPlayerPaused = 0x100507fc1ULL;       // e8 da 46 c3 ff
inline constexpr uint64_t kVtPauseBtnSetToggledSlot = 0x101e27750ULL;
inline constexpr uint64_t kFnPauseBtnSetToggledExpected = 0x1004ec9f0ULL;
inline constexpr uint64_t kFnGetBattleTimeScale = 0x100508d30ULL;      // float (clock)
inline constexpr uint64_t kFnClockSpeedAllowed = 0x100508c70ULL;
inline constexpr uint64_t kFnBattleSpeedBlocked = 0x10049d1d0ULL;
inline constexpr uint64_t kFnGetEffectiveBattleSpeed = 0x100508cb0ULL;
inline constexpr uint64_t kInsnSetPlayerSpeedClamp10 = 0x10013c5daULL;

inline constexpr uint64_t kFnCanFightAtNight = 0x1008af450ULL;        // 23B leaf + 9B pad
inline constexpr uint64_t kFnBattleStartBattle = 0x100132990ULL;      // 14B clean

// Battle camera shutdown crash guard, free camera collision, tactical zoom (FOV),
// battle HUD hide, battle AI control, and pre-battle army count helpers.
inline constexpr uint64_t kFnSpatialRepGetTileHeight = 0x1009a65f0ULL; // 19B clean
inline constexpr uint64_t kSpatialRepSingletonPtr = 0x101fb07a0ULL;
inline constexpr uint64_t kSpatialRepGuardByte = 0x101fb07b0ULL;

inline constexpr uint64_t kFnCamRaySegment = 0x10093ec80ULL;           // 16B clean
inline constexpr uint64_t kFnCamRayVertical = 0x10093ebf0ULL;          // 16B clean
inline constexpr uint64_t kFnCamRtsGetWallHeightAt = 0x1003929b0ULL;   // 16B clean
inline constexpr uint64_t kFnHeightMapGetHeight = 0x100506660ULL;      // 15B clean
inline constexpr uint64_t kPatchCamPushAboveType16 = 0x1005060d9ULL;   // 9B test+je -> jmp +0x29f
inline constexpr uint64_t kFnCamMgrSetFov = 0x100503660ULL;            // void(cam_mgr, float fov_rad)
inline constexpr uint64_t kFnCamMgrUpdate = 0x100504630ULL;            // 20B clean

inline constexpr uint64_t kVtBattleHudRenderSlot = 0x101e46188ULL;
inline constexpr uint64_t kFnBattleHudRenderExpected = 0x100424a70ULL;
inline constexpr uint64_t kVtMinimalHudRenderSlot = 0x101e49c88ULL;
inline constexpr uint64_t kFnMinimalHudRenderExpected = 0x100a5bf00ULL;
inline constexpr uint64_t kFnBattleMenuGetBottomHudCrop = 0x10004abf0ULL; // 16B clean
inline constexpr uint64_t kVtUiManagerRenderSlot = 0x101e8c930ULL;
inline constexpr uint64_t kFnUiManagerRenderExpected = 0x1008137a0ULL;
// Left-drag selection box: a widget embedded in BATTLE_MENU. Its draw method returns at once unless
// a drag is running (bit 3 of +0x3b), and its position updates separately from UI_MANAGER::Render.
inline constexpr uint64_t kBattleMenuSelectionBoxOffset = 0x158ULL;
inline constexpr uint64_t kVtSelectionBox = 0x101df5ea8ULL;
inline constexpr uint64_t kFnSelectionBoxRender = 0x100a61b90ULL;       // void(box), vtable +0xd8
// 2D batch calls, in the order UI_MANAGER::Render uses them for the cinema bars.
inline constexpr uint64_t kFnUiSetSrgbWrite = 0x101a37590ULL;           // void(uint32_t)
inline constexpr uint64_t kFnUiBatchBegin = 0x1019fc2f0ULL;             // uint8_t(), 0 = not ready
inline constexpr uint64_t kFnUiBatchFlush = 0x1019fc0e0ULL;             // void()
inline constexpr uint64_t kFnUiBatchEnd = 0x1019fc290ULL;               // void()

inline constexpr uint64_t kFnGtaUpdateUnits = 0x100292c30ULL;
inline constexpr uint64_t kFnGtaUpdatePlans = 0x100293d20ULL;            // 17B clean
// BATTLE_ANALYSER::Update(gta + 0x18): +0 GTA*, +8 situation (see qol BattleSituation). Its only caller,
// 0x100293bc0, turns the situation into the plan at gta+0xc unless a script fixed the plan (gta+8).
inline constexpr uint64_t kFnBattleAnalyserUpdate = 0x1003b17e0ULL;      // 17B clean
// AI_TACTIC_ATTACK_BATTLEGROUP. Its steps are objects with vtable +0 = "which step next" (null: stay).
// ReformNext only leaves once enough soldiers are in place; there is no time limit in the game.
inline constexpr uint64_t kFnAttackTacticSetFlags = 0x100a509d0ULL;     // 16B clean, (tactic, percent)
inline constexpr uint64_t kFnAttackChangeFormationNext = 0x100a53170ULL;  // 14B clean
inline constexpr uint64_t kFnAttackReformNext = 0x100a533c0ULL;           // 15B clean
inline constexpr uint64_t kAttackTacticCurrent = 0x103a6abe0ULL;  // *: running tactic + 0x60
inline constexpr uint64_t kAttackStepMoveToTarget = 0x101fb5770ULL;
inline constexpr uint64_t kFnUnitResetAiOrderState = 0x100336950ULL;
inline constexpr uint64_t kFnUnitIsActive = 0x1002a9cd0ULL;
inline constexpr uint64_t kFnUnitIsRoutingOrWithdrawing = 0x1002a9cb0ULL;
inline constexpr uint64_t kFnArmyCountMen = 0x100bbf630ULL;
inline constexpr uint64_t kFnArmyCountMenForSide = 0x100bc68d0ULL;       // 16B clean

// ============================================================================
// Campaign UI, Health Bars, Fog, Armour, Disband, Console
// ============================================================================
inline constexpr uint64_t kFnUiUnitCardDraw = 0x100227570ULL;         // 17B clean
inline constexpr uint64_t kFnUnitRefValid = 0x100898070ULL;
inline constexpr uint64_t kFnUnitRefGet = 0x100899690ULL;
inline constexpr uint64_t kFnUnitStrength = 0x1001e9cc0ULL;            // float (unit)
inline constexpr uint64_t kFnUnitRefCtor = 0x100897fb0ULL;
inline constexpr uint64_t kFnEduGetFullSoldiers = 0x1007e6ae0ULL;
inline constexpr uint64_t kFnFlushUiQuads = 0x1019fc000ULL;
inline constexpr uint64_t kFnUiSetBlendMode = 0x1019fc240ULL;
inline constexpr uint64_t kFnUiSetTexture = 0x1019fc0f0ULL;
inline constexpr uint64_t kFnDrawUiQuad = 0x1019fd460ULL;

inline constexpr uint64_t kFnGetTileVisibilityXY = 0x1005274d0ULL;    // 18B clean
inline constexpr uint64_t kFnGetTileVisibilityCoord = 0x100516670ULL; // 16B clean

inline constexpr uint64_t kFnParseEduEntry = 0x1007e0530ULL;          // 20B clean
inline constexpr uint64_t kFnVecPushU8 = 0x1007e5f40ULL;
inline constexpr uint64_t kFnHashedStrCopy = 0x10023f110ULL;
inline constexpr uint64_t kFnHashedStrDtor = 0x10023f0f0ULL;
inline constexpr uint64_t kFnVecPushHashedStr = 0x10040a920ULL;

inline constexpr uint64_t kFnUiDisbandUnit = 0x10089a8f0ULL;          // 15B clean
inline constexpr uint64_t kFnSetPopulation = 0x100473090ULL;
inline constexpr uint64_t kFnRefreshSettlementUiRq = 0x100796470ULL;
inline constexpr uint64_t kFnRefreshSettlementUiCq = 0x1007964a0ULL;

// Settlement / Mercenary available-list scroll preservation (M2EX Mode)
inline constexpr uint64_t kFnAvailConstrPopulate = 0x10079bc10ULL;    // 17B clean
inline constexpr uint64_t kFnAvailTrainPopUnits = 0x100797bd0ULL;     // 20B clean
inline constexpr uint64_t kFnAvailTrainPopRetrain = 0x100797e80ULL;   // 15B clean
inline constexpr uint64_t kFnAvailTrainPopAgents = 0x100797e30ULL;    // 15B clean
inline constexpr uint64_t kFnAvailTrainPopMercs = 0x100798020ULL;     // 17B clean
inline constexpr uint64_t kVtOwnSettScrollCloseSlot = 0x101e129c8ULL;
inline constexpr uint64_t kFnOwnSettScrollCloseExpected = 0x1002e8560ULL;
inline constexpr uint64_t kVtOwnCharScrollCloseSlot = 0x101e24480ULL;
inline constexpr uint64_t kFnOwnCharScrollCloseExpected = 0x100340d20ULL;
inline constexpr uint64_t kFnUiSliderSetRange = 0x100b29610ULL;
inline constexpr uint64_t kFnUiVertSliderSetValue = 0x100b29fe0ULL;
inline constexpr uint64_t kFnScrollingQueueOnWidgetEvent = 0x100797aa0ULL;

inline constexpr uint64_t kFogOfWarOn = 0x101faef6aULL;      // u8, flipped by toggle_fow
inline constexpr uint64_t kPerfectSpyOn = 0x103a86258ULL;    // u8, flipped by toggle_perfect_spy
inline constexpr uint64_t kFnDevconExecuteCommand = 0x1004c2240ULL;   // 17B clean
inline constexpr uint64_t kFnLookupFactionIdx = 0x100835c10ULL;
// tdebug: class tables of what can stand on a campaign tile (tile +0 = first object, object +8 =
// next), and the engine's own text helpers used by show_cursorstat and list_characters.
inline constexpr uint64_t kVtSettlement = 0x101e6c8e8ULL;
inline constexpr uint64_t kVtCharacter = 0x101e95348ULL;
inline constexpr uint64_t kVtFort = 0x101eba670ULL;
inline constexpr uint64_t kFnUiStringToAscii = 0x100242620ULL;       // const char* (UISTRING*), static buffer
inline constexpr uint64_t kFnCharacterTypeName = 0x100835090ULL;     // const char* (u32 type 0..13)
inline constexpr uint64_t kFnBattleBuildingRefValid = 0x10070de40ULL;
inline constexpr uint64_t kFnBattleBuildingRefGet = 0x10070de30ULL;

inline constexpr uint64_t kFnGetPlayerFactionIdx = 0x100687130ULL;
inline constexpr uint64_t kFnGetPlayerFaction = 0x100687100ULL;
inline constexpr uint64_t kFnGetFactionByIdx = 0x100be74d0ULL;
inline constexpr uint64_t kFnTreasuryAddMoney = 0x1007d4550ULL;
inline constexpr uint64_t kFnLookupSettlement = 0x1004c2de0ULL;
inline constexpr uint64_t kFnRecruitmentPoolSet = 0x1006e9540ULL;
inline constexpr uint64_t kFnSettlementProcessCq = 0x1006a3250ULL;
inline constexpr uint64_t kFnSettlementProcessRq = 0x1006a32c0ULL;
inline constexpr uint64_t kFnCharacterGetMaxMp = 0x1008aa0d0ULL;
inline constexpr uint64_t kFnCharacterSetMp = 0x1008aa0b0ULL;
inline constexpr uint64_t kFnCharacterGetArmy = 0x1008adb80ULL;
inline constexpr uint64_t kFnCharacterDebitMp = 0x1008b0b60ULL;       // 17B clean

// ============================================================================
// Garrisons, Replenishment, Data Lexer, Campaign Map HUD
// ============================================================================
inline constexpr uint64_t kFnEventDispatcher = 0x100437f50ULL;        // 20B clean
inline constexpr uint64_t kVtEventFactionTurnStart = 0x101e3c510ULL;
inline constexpr uint64_t kVtEventFactionTurnEnd = 0x101e3d890ULL;

inline constexpr uint64_t kFnResolveDataPath = 0x1000fba10ULL;
inline constexpr uint64_t kFnUiStringCtorFromAscii = 0x101a05d70ULL;
inline constexpr uint64_t kFnUiStringAssign = 0x101a06750ULL;
inline constexpr uint64_t kFnUiStringDtor = 0x101a069a0ULL;
inline constexpr uint64_t kFnLexerOpen = 0x10023fc10ULL;
inline constexpr uint64_t kFnLexerClose = 0x10023fd30ULL;

inline constexpr uint64_t kFnGameOperatorNew = 0x101a4c4d9ULL;        // dyld stub for __Znwm
inline constexpr uint64_t kFnStratMapRegisterArmyRegion = 0x100549e10ULL;
inline constexpr uint64_t kFnSettlementGetRegion = 0x10069f340ULL;
inline constexpr uint64_t kFnCapabilitiesCtor = 0x100603a00ULL;
inline constexpr uint64_t kFnSettlementGetCapabilities = 0x1001ce530ULL;
inline constexpr uint64_t kFnEduDbCreateUnit = 0x1007e8fb0ULL;
inline constexpr uint64_t kFnUnitAddSoldiers = 0x1002b1750ULL;
inline constexpr uint64_t kFnArmyCtor = 0x100bbd590ULL;
inline constexpr uint64_t kFnArmySetResidence = 0x100bbe9a0ULL;
inline constexpr uint64_t kFnArmyAddUnit = 0x100bc4390ULL;
inline constexpr uint64_t kFnArmyDisband = 0x100bbda20ULL;
inline constexpr uint64_t kFnFactionRegisterArmy = 0x1001fc430ULL;
inline constexpr uint64_t kFnSettlementRetrainUnit = 0x1006ab790ULL;  // 17B clean
inline constexpr uint64_t kFnBuildingDbChainAt = 0x100a4c880ULL;
inline constexpr uint64_t kFnBuildingLevelGetName = 0x1008fe560ULL;

inline constexpr uint64_t kFnCampaignHudLayout = 0x1001affe0ULL;      // 15B clean
inline constexpr uint64_t kFnCampaignHudUpdateTabs = 0x1001b0330ULL;  // 20B clean
inline constexpr uint64_t kFnCampaignHudPerFrameSync = 0x1001b0bb0ULL;// 17B clean
inline constexpr uint64_t kFnCampaignHudBuildForChar = 0x1001b1830ULL;// 20B clean
inline constexpr uint64_t kFnCampaignHudBuildForSett = 0x1001b1ed0ULL;// 20B clean
inline constexpr uint64_t kFnCampaignHudBuildForFort = 0x1001b24a0ULL;// 20B clean
inline constexpr uint64_t kFnSettlementRefValid = 0x10025adb0ULL;
inline constexpr uint64_t kFnSettlementRefGet = 0x10025ade0ULL;
inline constexpr uint64_t kFnCharRefValid = 0x10019ad50ULL;
inline constexpr uint64_t kFnCharRefGet = 0x10019ad30ULL;
inline constexpr uint64_t kFnUnitGetDisplayedSoldiers = 0x1002b2700ULL;
inline constexpr uint64_t kFnCharacterGetFaction = 0x1008aa680ULL;
inline constexpr uint64_t kFnCharacterGetSettlement = 0x1008ac5a0ULL;
inline constexpr uint64_t kFnSettlementCreateGarrisonArmy = 0x1006a9300ULL;
inline constexpr uint64_t kFnSettlementSetArmy = 0x1006a8c90ULL;
inline constexpr uint64_t kFnResidenceDetachPrimaryArmy = 0x10070f3e0ULL; // 16B clean
inline constexpr uint64_t kFnArmyRemoveUnit = 0x100bc4980ULL;
inline constexpr uint64_t kFnArmySetRebelRegion = 0x100bc8340ULL;
inline constexpr uint64_t kFnCampaignHudClearCardList = 0x1001b11f0ULL;
inline constexpr uint64_t kFnCampaignHudOnWidgetEvent = 0x1001b1320ULL;   // 16B clean
inline constexpr uint64_t kFnCampaignHudLayoutCards = 0x1001b1d70ULL;     // 1-arg LayoutCards(hud)
inline constexpr uint64_t kFnUiMgrGetSelectedSettlement = 0x1007c9a90ULL; // void*(ui_mgr)
inline constexpr uint64_t kFnReleaseWidget = 0x100814560ULL;
inline constexpr uint64_t kFnAcquireUnitCard = 0x1007c8380ULL;
inline constexpr uint64_t kFnUiText = 0x1008ef3c0ULL;

// ============================================================================
// VFS & Mod Diagnostics
// ============================================================================
inline constexpr uint64_t kFnVfsXmlBuilderParse = 0x100f35360ULL;  // 17B clean
inline constexpr uint64_t kHasModFlag = 0x103a09361ULL;            // uint8_t
inline constexpr uint64_t kFeaturesModStr = 0x103a09368ULL;        // libc++ std::string (24B)
inline constexpr uint64_t kIoFileFirstFlag = 0x1039b0021ULL;       // uint8_t

// ============================================================================
// Garrison Battle / Army Management Hooks & Helpers
// ============================================================================
// Returning to a settlement or fort after a battle. A battle beside a city takes the city's army out
// onto the city tile (0x100bc9e80); CHARACTER::Settle puts it back if the residence admits it.
inline constexpr uint64_t kFnResidenceCanAdmit = 0x100710a70ULL;    // uint8_t(residence, character); 17B clean
inline constexpr uint64_t kFnCharacterSettle = 0x1008b0490ULL;      // void(character); 17B clean
inline constexpr uint64_t kFnStratMapResidenceAt = 0x100519c30ULL;  // residence*(unused, const Pos2i*)
inline constexpr uint64_t kFnCharacterReleaseArmy = 0x1008afd40ULL; // void(character): army and leader part
inline constexpr uint64_t kFnCharacterRetireCaptain = 0x1008b02e0ULL;  // void(character), as on entering a town
inline constexpr uint64_t kFnArmySetFaction = 0x100bc8270ULL;
inline constexpr uint64_t kFnArmyGetFaction = 0x100bbe220ULL;
// Auto battles. Resolver = battle + 0x11480; run(resolver, u8 campaign): 1 for an auto battle on the
// campaign map, 0 when a fought battle was left early. Console auto_win fills the forced winner.
inline constexpr uint64_t kFnAutoBattleRun = 0x10076a190ULL;  // 20B clean
inline constexpr uint64_t kBattlePtr = 0x103a11198ULL;
inline constexpr uint64_t kBattleAutoResolver = 0x11480ULL;
inline constexpr uint64_t kAutoBattleForced = 0x58ULL;        // u8, cleared after each battle
inline constexpr uint64_t kAutoBattleAttackerWins = 0x59ULL;  // u8
inline constexpr uint64_t kAutoBattleQuitter = 0x5AULL;       // u8, a battle left early
inline constexpr uint64_t kFnBattleAttackers = 0x100132c20ULL;  // alliance*(battle)
inline constexpr uint64_t kFnBattleDefenders = 0x100132c40ULL;
inline constexpr uint64_t kAllianceArmies = 0x88ULL;            // army* every 0x80
inline constexpr uint64_t kAllianceArmyCount = 0x2080ULL;
inline constexpr uint64_t kAllianceLateArmies = 0x20F0ULL;      // army* every 0x18
inline constexpr uint64_t kAllianceLateArmyCount = 0x21B0ULL;
inline constexpr uint64_t kFnArmyCreateCaptain = 0x100bc5c80ULL;
inline constexpr uint64_t kFnBattleRegisterArmy = 0x10012dc30ULL;  // 20B clean
inline constexpr uint64_t kFnArmyMerge = 0x100bcdd70ULL;           // 17B clean
inline constexpr uint64_t kFnArmyDoMerge = 0x100bce230ULL;         // 17B clean, void(target, source)
// Can these selected units join `target`? uint8_t(target, unit list); both variants 17B clean.
inline constexpr uint64_t kFnArmyCanTakeUnitsA = 0x100bcd780ULL;
inline constexpr uint64_t kFnArmyCanTakeUnitsB = 0x100bcda70ULL;
inline constexpr uint64_t kFnArmyMove1 = 0x100bcc9f0ULL;           // 17B clean
inline constexpr uint64_t kFnArmyMove2 = 0x100bccb80ULL;           // 17B clean
inline constexpr uint64_t kFnArmyMove3 = 0x100bcccc0ULL;           // 17B clean
inline constexpr uint64_t kFnArmyMove4 = 0x100bcce70ULL;           // 17B clean

// ── Phase 4 diagnostics & strat-map border vertex buffer cap ─────────────────
inline constexpr uint64_t kBorderVbMaxVerts = 0x101fad43cULL;       // uint32_t stock=40000
inline constexpr uint64_t kFnLogStreamDtor = 0x100010800ULL;        // 17B clean
inline constexpr uint64_t kFnIsLogLevelEnabled = 0x101805390ULL;    // 14B (has je +4; no trampoline)
inline constexpr uint64_t kFnFatalError = 0x1009ee4d0ULL;           // 14B clean
inline constexpr uint64_t kFnDozeMessageBoxA = 0x101417ef0ULL;      // 21B clean
inline constexpr uint64_t kFnTextIdToPath = 0x1000fb460ULL;           // const char* (*)(void* text_id)
inline constexpr uint64_t kFnLoadSingleTexture = 0x1001243c0ULL;      // 20B clean
inline constexpr uint64_t kFnD3dxCreateTexFromMemEx = 0x1014fa390ULL; // 20B clean
inline constexpr uint64_t kFnCreateManagedTexture = 0x101a00c80ULL;   // void* (*)(u32 w, u32 h, u32 fmt_idx, u8 mips, u32 pool_idx)
inline constexpr uint64_t kFnGetTextureFormat = 0x1019fe6c0ULL;       // u32 (*)(void* tex)
inline constexpr uint64_t kFnGetAvailableTextureMem = 0x101a37930ULL; // 15B clean
inline constexpr uint64_t kFnFormatCoreException = 0x101a3dd10ULL;    // 17B clean
inline constexpr uint64_t kFnGameMain = 0x1009ef8f0ULL;               // 19B clean
inline constexpr uint64_t kFnTeardownCleanupHelper = 0x1000ade80ULL;  // 17B clean
inline constexpr uint64_t kFnDozeFopen = 0x10138ab40ULL;                // 16B clean: void* (*)(const char* path, const char* mode)
inline constexpr uint64_t kFnDozeFclose = 0x10138b570ULL;               // int (*)(void* doze_file)
inline constexpr uint64_t kFnGfxLoadPendingTextures = 0x1018d0d10ULL;   // 15B clean: void (*)(void* gfx_dev)
inline constexpr uint64_t kMidGfxTexNullGuard = 0x1018b33d2ULL;         // 19B clean inside 0x1018b2c40
inline constexpr uint64_t kGfxDeviceGlobalPtr = 0x101dca318ULL;         // backup path to IDirect3DDevice9*
inline constexpr uint64_t kFnD3dxCreateCubeTexFromMem = 0x1014fb8c0ULL; // 22B clean
inline constexpr uint64_t kFnGfxTexGetSurfaceLevel = 0x101898da0ULL;    // 19B clean
inline constexpr uint64_t kFnLookupFactionByHashedStr = 0x100739910ULL; // 15B w/ rel32 @ +6..10
inline constexpr uint64_t kFnResolvePortraitPath = 0x10089dbe0ULL;      // 14B clean
inline constexpr uint64_t kMidHistEvPicFallback = 0x1004f2eedULL;       // 19B, ends AT branch target 0x1004f2f00 (never inside)
inline constexpr uint64_t kFnAvfMovieLoadFromUrl = 0x100ecd360ULL;      // 16B clean
inline constexpr uint64_t kMidAvfMovieIsLoadedSpin = 0x100ecd3c0ULL;    // 14B clean inside 0x100ecd360
inline constexpr uint64_t kFnMoviePlayerPlay = 0x1009d99d0ULL;          // 16B clean

// ── Always-on bounds-safe basename patches for slashless .cas texture names ──
inline constexpr uint64_t kPatchSlashScanSites[4] = {
    0x1000b26f0ULL,
    0x100aa08e0ULL,
    0x100b1ca00ULL,
    0x100bdb760ULL,
};

// ── Windowed-mode mouse confinement & warp hooks ─────────────────────────────
// Feral's mouse manager; its first byte is 1 while the pointer follows the mouse.
inline constexpr uint64_t kMouseManager = 0x103979560ULL;
inline constexpr uint64_t kFnSetMouseAssociated = 0x100e92be0ULL;      // (mouse_mgr, u8): stores and applies
inline constexpr uint64_t kFnConstrainCursorToWindow = 0x100e0c870ULL; // 18B clean
inline constexpr uint64_t kFnApplyMouseAssociated = 0x100eb6be0ULL;    // 18B clean
inline constexpr uint64_t kFnWarpCursor = 0x100eb68f0ULL;              // 20B clean

// ── Presentation viewport shrink fix (hooks_viewport.cpp) ────────────────────
// Rect Transform(this, const Rect&): insets the presentation rect (16B in xmm0:xmm1).
inline constexpr uint64_t kFnViewportTransform = 0x10155cac0ULL;
inline constexpr uint64_t kFnMetalSetViewport1 = 0x10127f3c0ULL;  // 15B clean, packet in rdx
inline constexpr uint64_t kFnMetalSetViewport2 = 0x1012fb130ULL;  // 17B clean, packet in rcx

// ── Garrison unit card drag/selection lock hooks ─────────────────────────────
inline constexpr uint64_t kVtUiUnitCard = 0x101e06888ULL;
inline constexpr uint64_t kVtUiUnitCardOnMouseEventSlot = 0x101e06a40ULL;      // vtable + 0x1b8
inline constexpr uint64_t kFnUiUnitCardOnMouseEventExpected = 0x100225450ULL;  // UI_UNIT_CARD::OnMouseEvent
inline constexpr uint64_t kFnUiUnitCardUpdate = 0x1002286f0ULL;                // 17B clean
inline constexpr uint64_t kFnUiUnitCardOnDragStart = 0x1002270e0ULL;           // 20B clean (flags preserved)

// ============================================================================
// Phase 5A — 64-bit Database Limit Extender
// ============================================================================
inline constexpr uint64_t kReligionDbPtrGot = 0x101dcaf88ULL;
inline constexpr uint64_t kPatchReligionCap = 0x1009f42b6ULL;  // 83 f8 0a -> 83 f8 40

inline constexpr uint64_t kCultureDb = 0x103a8f220ULL;         // +0x00 ptr, +0x08 cap, +0x0c count, stride 0x3600
inline constexpr uint64_t kPatchCultureCap = 0x1005e404aULL;   // 83 3d db b1 4a 03 06 -> ... 1f
inline constexpr uint64_t kFnLookupCultureIdx = 0x100835d20ULL;// 14B rewrite

inline constexpr uint64_t kFactionDb = 0x103a93810ULL;         // +0x00 ptr, +0x08 cap, +0x0c count, stride 0x170
inline constexpr uint64_t kPatchFactionCap = 0x1007381e7ULL;   // 83 3d 2e b6 35 03 1e -> ... 3f
inline constexpr uint64_t kFnSetAllFactionsMask = 0x100243560ULL; // 15B rewrite
inline constexpr uint64_t kFnStrEqCaseInsensitive = 0x100241220ULL;
inline constexpr uint64_t kFnGetFactionCulture = 0x1007397f0ULL;

inline constexpr uint64_t kPatchStandingOuterCap = 0x100a897eeULL; // 48 83 f9 1f -> ... 40
inline constexpr uint64_t kPatchStandingInnerCap = 0x100a898e2ULL; // 41 83 ff 1f -> ... 40
inline constexpr uint64_t kPatchEdbFacCheck1 = 0x100a4d0eaULL;     // 83 f8 1f -> 83 f8 40
inline constexpr uint64_t kPatchEdbFacCheck2 = 0x100a4d60cULL;     // 83 f8 1f -> 83 f8 40
inline constexpr uint64_t kPatchStratFacCheck1 = 0x100a79f98ULL;   // 83 f8 1f -> 83 f8 40
inline constexpr uint64_t kPatchStratFacCheck2 = 0x100a7b1a9ULL;   // 83 f8 1f -> 83 f8 40
inline constexpr uint64_t kRegionDescArray = 0x103eb8710ULL;       // stride 0x88
inline constexpr uint64_t kPatchRegionFacCheck = 0x10089084aULL;   // 83 f8 1f -> 83 f8 40
inline constexpr uint64_t kPatchRegionCulCheck = 0x100890863ULL;   // 83 f8 07 -> 83 f8 20
inline constexpr uint64_t kPatchAdviceFacCheck = 0x100285fc6ULL;   // 83 f8 1f -> 83 f8 40
inline constexpr uint64_t kPatchAdviceCulCheck = 0x100285fdaULL;   // 83 f8 07 -> 83 f8 20
inline constexpr uint64_t kPatchCultureDbFacCheck = 0x1005ea296ULL;// 83 f8 1f -> 83 f8 40

inline constexpr uint64_t kEduDbGot = 0x101dcffe0ULL;
inline constexpr uint64_t kVtEduDb = 0x101e842d0ULL;
inline constexpr uint64_t kFnEduEntryCtor = 0x1007dfdc0ULL;
inline constexpr uint64_t kFnEduDbDtor = 0x1007dfb90ULL;         // 17B rewrite
inline constexpr uint64_t kPatchEduCap1 = 0x1007ea227ULL;        // 3d f3 01 00 00 -> 3d ff 07 00 00
inline constexpr uint64_t kPatchEduCap2 = 0x1007ea2c7ULL;        // 3d f3 01 00 00 -> 3d ff 07 00 00
inline constexpr uint64_t kEduFalsePosVa = 0x10116dd54ULL;       // js rel32 false positive in __text scan
inline constexpr uint64_t kFnEduIsOwnedByFaction = 0x1007ea000ULL; // 16B rewrite
inline constexpr uint64_t kFnEduGetUnitEra = 0x1007ea040ULL;     // 18B clean

inline constexpr uint64_t kFnEventImageEntryRead = 0x100bb5170ULL; // 20B clean
inline constexpr uint64_t kFnEventImageGetFormat = 0x100bb60b0ULL; // 17B clean

inline constexpr uint64_t kBuildingDbGot = 0x101dcfbd0ULL;
inline constexpr uint64_t kFnBuildingDbClear = 0x100a44160ULL;       // 17B clean
inline constexpr uint64_t kFnBuildingDbLoadBuilding = 0x100a46e40ULL;// 20B clean
inline constexpr uint64_t kFnLookupHiddenResByName = 0x100a4bb50ULL; // 15B clean
inline constexpr uint64_t kFnGetHiddenResByIdx = 0x100a4e100ULL;     // 14B rewrite
inline constexpr uint64_t kFnEdbHiddenResEval1 = 0x100a31700ULL;     // 17B rewrite
inline constexpr uint64_t kFnEdbHiddenResEval2 = 0x100a31c80ULL;     // 17B rewrite
inline constexpr uint64_t kMidEdbHiddenResAdd = 0x100a45514ULL;      // 17B mid stub
inline constexpr uint64_t kMidRegionHiddenResSet = 0x100890c05ULL;   // 29B mid stub
inline constexpr uint64_t kMidEdbLevelsRead = 0x100a47330ULL;        // 16B mid stub
inline constexpr uint64_t kMidEdbLevelsCopy = 0x100a47433ULL;        // 17B mid stub

inline constexpr uint64_t kFnLoadBuildingLevelPicsNames = 0x100a49b40ULL; // 20B clean
inline constexpr uint64_t kFnBuildingLevelGetPicByFac = 0x1008fe570ULL;   // 16B rewrite
inline constexpr uint64_t kFnBuildingLevelGetDescByFac = 0x1008fe5b0ULL;  // 16B rewrite
inline constexpr uint64_t kFnBuildingLevelGetNameByFac = 0x1008fe920ULL;  // 16B rewrite
inline constexpr uint64_t kFnBuildingLevelGetName2ByFac = 0x1008fe930ULL; // 16B rewrite
inline constexpr uint64_t kFnBuildingChainGetPic1 = 0x1009001e0ULL;       // 14B rewrite
inline constexpr uint64_t kFnBuildingChainGetPic2 = 0x100900230ULL;       // 14B rewrite
inline constexpr uint64_t kFnBuildingChainGetPic3 = 0x100900280ULL;       // 14B rewrite
inline constexpr uint64_t kFnBuildingChainGetName1 = 0x100900760ULL;      // 20B rewrite
inline constexpr uint64_t kFnBuildingChainGetName2 = 0x100900780ULL;      // 20B rewrite
inline constexpr uint64_t kFnBuildingChainGetName3 = 0x1009007a0ULL;      // 20B rewrite

inline constexpr uint64_t kFnEdbParseRequiresFactions = 0x100a47ee0ULL;   // 20B clean
inline constexpr uint64_t kFnEdbFactionReqSetMasks = 0x100a31340ULL;      // 15B clean
inline constexpr uint64_t kFnEdbFactionReqEval1 = 0x100a31320ULL;         // 17B rewrite
inline constexpr uint64_t kFnEdbFactionReqEval2 = 0x100a313d0ULL;         // 17B rewrite
inline constexpr uint64_t kFnEdbFactionReqEval3 = 0x100a313f0ULL;         // 17B rewrite
inline constexpr uint64_t kFnEdbFactionReqEval4 = 0x100a31af0ULL;         // 14B rewrite
inline constexpr uint64_t kFnGetSettlementFactionId = 0x10069d300ULL;

inline constexpr uint64_t kFnHashedStrAssignCstr = 0x10023f210ULL;
inline constexpr uint64_t kFnHashedStrAssignCopy = 0x10023f6f0ULL;
inline constexpr uint64_t kFnLexerHasMoreOnLine = 0x1002400b0ULL;
inline constexpr uint64_t kFnLexerGetToken = 0x100240330ULL;
inline constexpr uint64_t kFnLexerAdvance = 0x10023fe00ULL;

inline constexpr uint64_t kCharTypes = 0x103ebf190ULL;
inline constexpr uint64_t kCultureCharTable = 0x103ec9818ULL;
inline constexpr uint64_t kCultureCharTableEnd = 0x103ecaa40ULL;
inline constexpr uint64_t kFnInitCultureCharSlot = 0x10089e040ULL;   // 20B clean
inline constexpr uint64_t kMidCharEntryAlloc = 0x10089efb9ULL;       // 14B mid stub
inline constexpr uint64_t kMidCharFactionPtrStore = 0x10089effcULL;  // 26B mid stub

inline constexpr uint64_t kDescrNamesTable = 0x103f29ab8ULL;
inline constexpr uint64_t kMidDescrNamesLookup = 0x100a68386ULL;     // 20B mid stub
inline constexpr uint64_t kFnGameOperatorNewArray = 0x101a4c4d3ULL;  // dyld stub for __Znam
inline constexpr uint64_t kFnGameOperatorDeleteArray = 0x101a4c4c1ULL;  // dyld stub for __ZdaPv
inline constexpr uint64_t kFnAtlasNodeVecPushBack = 0x100631c70ULL;     // 17B clean; VECTOR<ATLAS_NODE>::push_back
inline constexpr uint64_t kAtlasNodeVtable = 0x101e677c8ULL;            // ATLAS_NODE vtable

inline constexpr uint64_t kResourceDb = 0x103a1ff50ULL;
inline constexpr uint64_t kFnLookupResourceTypeIdx = 0x100836650ULL; // 17B rewrite
inline constexpr uint64_t kMidResourceLoadLookup = 0x100232df4ULL;   // 22B mid stub
inline constexpr uint64_t kFnResourceCreateByName = 0x100233740ULL;  // 14B rewrite
inline constexpr uint64_t kFnResourceCreateByIdx = 0x100233840ULL;   // 14B rewrite
inline constexpr uint64_t kFnResourceGetIcon = 0x1002338d0ULL;       // 14B rewrite
inline constexpr uint64_t kFnResourceHasEntry = 0x1002338f0ULL;      // 14B rewrite
inline constexpr uint64_t kFnResourceObjCtor = 0x100073b60ULL;

// Additional Phase 5A over-cap fixes (BUILDING_DB culture loop & avail_masks64,
// rebel_faction_db 64-bit slave check, CultureChar/DescrNames runtime readers, descr_strat mask)
inline constexpr uint64_t kPatchEdbCultureIconLoop = 0x100a479dbULL; // 17B clamp to min(CultureCount, 7)
inline constexpr uint64_t kSlaveFactionIdx = 0x101fb4254ULL;
inline constexpr uint64_t kMidRebelEduCheck = 0x10019fab2ULL;        // 46B mid stub -> ok 0x10019fae0 / fail 0x10019fe78

inline constexpr uint64_t kFnBuildingDbLoadLevel = 0x100a483f0ULL;   // 17B clean
inline constexpr uint64_t kFnChainIsLevelAvailAtMaxTier = 0x100900800ULL; // 14B rewrite
inline constexpr uint64_t kFnChainIsLevelAvailForFac = 0x100900870ULL;    // 15B rewrite
inline constexpr uint64_t kFnChainHasAnyLevelUpTo = 0x1009008d0ULL;       // 18B rewrite
inline constexpr uint64_t kFnChainHasAnyLevel = 0x100900980ULL;           // 16B rewrite
inline constexpr uint64_t kPatchEdbAvailLoopErr = 0x100a4d836ULL;         // 41 83 fd 1f -> 41 83 fd 40

inline constexpr uint64_t kFnCondGetMaskFaction = 0x100900e30ULL;
inline constexpr uint64_t kFnCondGetMaskUnary = 0x100a320e0ULL;
inline constexpr uint64_t kFnCondGetMaskBinary = 0x100a32200ULL;
inline constexpr uint64_t kFnCondGetMaskBldgPresent = 0x100a322f0ULL;
inline constexpr uint64_t kFnCondGetMaskBldgMinLvl = 0x100a32390ULL;
inline constexpr uint64_t kFnCondGetMaskAll = 0x100a323e0ULL;

inline constexpr uint64_t kFnReadCultureCharSlot = 0x10089e410ULL;  // 20B clean
inline constexpr uint64_t kFnDescrNamesLoad = 0x100a68140ULL;        // 17B clean
inline constexpr uint64_t kFnDescrNamesReshuffle = 0x100a67320ULL;
inline constexpr uint64_t kFnDescrNamesVecFind = 0x100a67590ULL;
inline constexpr uint64_t kFnUiWideStrEq = 0x101a081e0ULL;
inline constexpr uint64_t kFnDescrNamesLookupByStr = 0x100a68dd0ULL;   // 16B clean
inline constexpr uint64_t kFnDescrNamesGetAndConsume = 0x100a68fb0ULL; // 14B rewrite
inline constexpr uint64_t kFnDescrNamesGetLocStr = 0x100a69080ULL;     // 14B rewrite
inline constexpr uint64_t kFnDescrNamesLookupByWide = 0x100a690c0ULL;  // 19B clean
inline constexpr uint64_t kFnDescrNamesLookupByHashed = 0x100a69150ULL;// 14B rewrite
inline constexpr uint64_t kFnDescrNamesGetCount = 0x100a69200ULL;      // 15B rewrite

inline constexpr uint64_t kPatchStratMaskFacCheck = 0x100be4f78ULL;    // 83 f8 1f -> 83 f8 40
inline constexpr uint64_t kFnParseStratMask = 0x100be4f30ULL;          // 17B clean

// Phase 5A Bug-Fix Sweep
inline constexpr uint64_t kFnLoadResourceModels = 0x1002333d0ULL;      // 18B w/ rel32 @ +9..13
inline constexpr uint64_t kFnLoadCasResourceModel = 0x10084f4d0ULL;
inline constexpr uint64_t kPatchFactionResVecSites[5] = {
    0x1001f352bULL, 0x1001f6164ULL, 0x10020a0e8ULL, 0x10020a681ULL, 0x10020b315ULL};

inline constexpr uint64_t kFnClearCharTypes = 0x10089fe60ULL;          // 17B clean
inline constexpr uint64_t kFnResolveCharEntryLocs = 0x1008a0670ULL;    // 14B clean
inline constexpr uint64_t kFnResetCharEntryCounters = 0x1008a0740ULL;  // 17B (with 16B or clean)
inline constexpr uint64_t kFnResetCultureCharCounters = 0x1008a0850ULL;// 16B w/ rel32 @ +12..16
inline constexpr uint64_t kFnSaveCultureCharTable = 0x1008a2250ULL;    // 16B w/ rel32 @ +12..16
inline constexpr uint64_t kFnLoadCultureCharTable = 0x1008a22d0ULL;    // 16B w/ rel32 @ +12..16
inline constexpr uint64_t kFnSaveCultureCharSlot = 0x10089d990ULL;
inline constexpr uint64_t kFnLoadCultureCharSlot = 0x10089d800ULL;
inline constexpr uint64_t kFnCharValidActionCheck = 0x10084f8c0ULL;
inline constexpr uint64_t kFnResolveLocStrIdx = 0x10084f990ULL;
inline constexpr uint64_t kFnResolveLocStrPtr = 0x10084f970ULL;

inline constexpr uint64_t kFnDescrNamesInitCampaignPools = 0x100a67930ULL; // 17B clean
inline constexpr uint64_t kFnDescrNamesGetRandomName = 0x100a692c0ULL;     // 17B clean
inline constexpr uint64_t kFnDescrNamesLoadSaveState = 0x100a693b0ULL;     // 17B clean
inline constexpr uint64_t kFnDescrNamesSaveSaveState = 0x100a697f0ULL;     // 16B clean
inline constexpr uint64_t kFnStreamWriteBytes = 0x101a0b2f0ULL;

// Battlefield / Army Caps & QoL
inline constexpr uint64_t kUnlimitedMenOnBattlefield = 0x103a25ac0ULL; // uint8_t
inline constexpr uint64_t kMaxSoldiersOnBattlefield = 0x101faefacULL;  // uint32_t (4000)
inline constexpr uint64_t kPatchEduUnitMaxSoldiers = 0x1007e8ef5ULL;   // 11B 300 -> 512
inline constexpr uint64_t kInsnConstrainCursorSkipClamp = 0x100e0c8c0ULL; // 10B skip clamp after bounds update

// Classic Combat Bug Fixes (Pikemen, Two-Handers, Gunpowder/FBR)
inline constexpr uint64_t kFnSoldierCanUseWeapon = 0x10064dc70ULL;       // 20B clean
inline constexpr uint64_t kFnSoldierIsOnWall = 0x100159370ULL;
inline constexpr uint64_t kPatchPikeLowerRanks = 0x100b5d227ULL;         // 3B cmpl $3 -> $4
inline constexpr uint64_t kPatchPikeThrustRanks = 0x100b5d8a3ULL;        // 4B cmpl $1 -> $2

inline constexpr uint64_t kInsnMeleeBlockBypass = 0x100bd32c1ULL;        // 17B mid-jump
inline constexpr uint64_t kFnSoldierGetCombatState = 0x10064e300ULL;
inline constexpr uint64_t kInsnMeleeBlockCheckResume = 0x100bd32d2ULL;
inline constexpr uint64_t kInsnMeleeBlockBypassTarget = 0x100bd33a1ULL;
inline constexpr uint64_t kFnMeleeOnAttacked = 0x100bd1bf0ULL;           // 17B clean
inline constexpr uint64_t kFnSoldierUpdateCombatInit = 0x10064b880ULL; // 20B clean

inline constexpr uint64_t kFsmActiveTaskStatePtr = 0x103a6abe0ULL;
inline constexpr uint64_t kFnActMissileSetFireCmd = 0x1000bdf80ULL;
inline constexpr uint64_t kInsnVolleyTurnCheck2Deg = 0x100791190ULL;     // 9B disp @ +5
inline constexpr uint64_t kInsnFbrTurnCheck2Deg = 0x100794bf0ULL;        // 9B disp @ +5
inline constexpr uint64_t kInsnFbrSlotTol0 = 0x100792a62ULL;             // 8B disp @ +4
inline constexpr uint64_t kInsnFbrSlotTol1 = 0x100792e57ULL;             // 8B disp @ +4
inline constexpr uint64_t kInsnFbrSlotTol2 = 0x1007934acULL;             // 8B disp @ +4
inline constexpr uint64_t kInsnFbrSlotTol3 = 0x100794a27ULL;             // 8B disp @ +4
inline constexpr uint64_t kFnFbrReadyEnter = 0x100792cb0ULL;             // 20B clean
inline constexpr uint64_t kFnFbrFireUpdate = 0x1007941e0ULL;             // 15B clean
inline constexpr uint64_t kFnVolleyFireUpdate = 0x100791e70ULL;          // 17B clean
inline constexpr uint64_t kVtFbrReadyCheckTransSlot = 0x101e7f350ULL;
inline constexpr uint64_t kFnFbrReadyCheckTransExpected = 0x1007959a0ULL;
inline constexpr uint64_t kVtFbrFireCheckTransSlot = 0x101e7f388ULL;
inline constexpr uint64_t kFnFbrFireCheckTransExpected = 0x100795a70ULL;
inline constexpr uint64_t kVtFbrReshuffleCheckTransSlot = 0x101e7f3c0ULL;
inline constexpr uint64_t kFnFbrReshuffleCheckTransExpected = 0x100795bc0ULL;

// Extended-Culture Building Pics/Names & Battle Alliance 64-bit Mask Helpers
inline constexpr uint64_t kFnGetCultureName = 0x100835e10ULL;
inline constexpr uint64_t kFnGetFactionName = 0x100835d00ULL;
inline constexpr uint64_t kFnBuildingDbLookupFallback = 0x100a447c0ULL;
inline constexpr uint64_t kFnVfsResolvePath = 0x1000fba10ULL;
inline constexpr uint64_t kFnVfsFileExists = 0x100242a30ULL;
inline constexpr uint64_t kFnUiGenericIconLookup = 0x1001a9da0ULL;
inline constexpr uint64_t kFnFeralStdStringCtorCstr = 0x101a05d70ULL;
inline constexpr uint64_t kFnFeralStdStringDtor = 0x101a069a0ULL;
inline constexpr uint64_t kFnBattleAllianceContainsOrHasRoom = 0x1001340c0ULL; // 15B rewrite

// Campaign Faction Carousel & Symbol Icon Helpers (64-faction support)
inline constexpr uint64_t kFnCarouselOnButton = 0x1001e4150ULL;
inline constexpr uint64_t kFnCarouselSetMask = 0x1001e42d0ULL;
inline constexpr uint64_t kMidCarouselPopulateNeighbors = 0x1001e43dfULL;
inline constexpr uint64_t kFnGetFactionSymbolIcon = 0x100630bd0ULL;
inline constexpr uint64_t kFnGetFactionSymbolIcon2 = 0x100630c20ULL;
inline constexpr uint64_t kFnUiIconAtlasAssign = 0x100633020ULL;
inline constexpr uint64_t kUiIconAtlasGlobal = 0x103a8f450ULL;
inline constexpr uint64_t kFnUiPlayClickSound = 0x1003c8310ULL;
inline constexpr uint64_t kFnGetFactionDbRecord = 0x1007396f0ULL;
inline constexpr uint64_t kFnCampaignGetFaction = 0x100bfadf0ULL;

// Extended-Faction EDU Ownership, Building Chain Culture Mask, Historic Events, & Agent Info Card
inline constexpr uint64_t kMidSettCollectUnitsEduOwn = 0x1006a1756ULL;    // 33B mid stub
inline constexpr uint64_t kMidOwnedUnitListEduOwn = 0x10020f0d6ULL;       // 32B mid stub
inline constexpr uint64_t kMidArmyDisbandNonOwned = 0x100202b1fULL;       // 35B mid stub
inline constexpr uint64_t kMidAiUnitScoreEduOwn = 0x1002d88daULL;         // 31B mid stub
inline constexpr uint64_t kMidUnitOwnCheck = 0x10030ad60ULL;              // 32B mid stub
inline constexpr uint64_t kMidArmyCountOwned = 0x10048416bULL;            // 18B mid stub
inline constexpr uint64_t kPatchLoop64EduOwnCap = 0x1003f60b8ULL;         // 4B 0x1f -> 0x40
inline constexpr uint64_t kMidLoop64EduOwn = 0x1003f60beULL;              // 20B mid stub
inline constexpr uint64_t kPatchCollectAgentsRebelCreator = 0x1006a5804ULL; // 6B cmovll -> cmovnel
inline constexpr uint64_t kFnAgentInfoCardPath = 0x1004124c0ULL;          // 19B clean
inline constexpr uint64_t kMidHistoricEventMask64 = 0x1004f2e1fULL;       // 33B mid stub
inline constexpr uint64_t kMidEdbChainCultureMask64 = 0x100a47952ULL;     // 90B mid stub

// Battle terrain / geography guard (hooks_battle_terrain.cpp).
inline constexpr uint64_t kFnGeoLoad = 0x100820e10ULL;             // 16B clean: u8 (*)(GEOGRAPHY*, u32)
inline constexpr uint64_t kFnGeoCellIndices = 0x10081f440ULL;      // 15B clean: 6x6 grid -> 4 column idx
inline constexpr uint64_t kFnGeoCellBlend = 0x10081f560ULL;        // 14B clean
inline constexpr uint64_t kFnCellIllumination = 0x100171690ULL;    // 14B clean: void (*)(cell28*)
inline constexpr uint64_t kFnClimateBilinear = 0x1008170f0ULL;     // 15B, RIP movss at +4
inline constexpr uint64_t kMidBattleClimateStore = 0x100887b1dULL; // 17B mid stub
inline constexpr uint64_t kInsnBattleClimateResume = 0x100887b2eULL;
inline constexpr uint64_t kFnUniStringCStr = 0x101a06ae0ULL;       // 14B clean (16B fn): const u16* (*)(UNISTRING**)
// UNISTRING primitives that dereference a source handle with no NULL check (missing localized text).
inline constexpr uint64_t kFnUniStringLength = 0x101a06740ULL;     // 14B clean (16B fn): u16 (*)(UNISTRING**)
inline constexpr uint64_t kFnUniStringAssign = 0x101a06750ULL;     // 16B clean: void (*)(UNISTRING**, UNISTRING**)
inline constexpr uint64_t kFnUniStringCopyCtor = 0x101a06790ULL;   // 18B, call rel32 at +13
inline constexpr uint64_t kFnUniStringToAscii = 0x101a07f00ULL;    // 17B clean: (std::string*, UNISTRING**)
inline constexpr uint64_t kFnUniStringAppend = 0x101a07b10ULL;     // 15B clean: UNISTRING** (*)(UNISTRING**, UNISTRING**)
inline constexpr uint64_t kFnUniStringConcat = 0x101a07bd0ULL;     // 17B clean: (UNISTRING** out, UNISTRING**, UNISTRING**)
inline constexpr uint64_t kFnUniStringEndsWith = 0x101a06c60ULL;   // 14B clean: bool (*)(UNISTRING**, UNISTRING**)
inline constexpr uint64_t kFnUniStringEndsWithNoCase = 0x101a06cc0ULL;  // 14B clean: same signature
inline constexpr uint64_t kFnFactionLocalizedName = 0x1007399b0ULL; // 16B, RIP movq at +9: UNISTRING** (*)(u32 fid)
inline constexpr uint64_t kGlobFactionDbEntries = 0x103a93810ULL;   // FACTION_DB*: entries (stride 0x170, name char* @+8), count @+0xc
// Building chain level-index guards (hooks_battle_terrain.cpp). Chain: levels @+0xE8 (stride 0x4C8), count @+0xF8.
inline constexpr uint64_t kFnChainLevelAvailable = 0x100900a60ULL;  // 16B clean: bool (*)(CHAIN*, ctx*, u32 lvl)
inline constexpr uint64_t kFnChainLevelField480 = 0x1009007c0ULL;   // 20B clean (30B fn): u16 (*)(CHAIN*, u32 lvl)
inline constexpr uint64_t kFnChainLevelField482 = 0x1009007e0ULL;   // 20B clean (30B fn): u8 (*)(CHAIN*, u32 lvl)
// Queued-item level reads (hooks_battle_terrain.cpp mid stubs): level @item+0x20 indexes chain levels.
inline constexpr uint64_t kMidQLvl1 = 0x1001cbc25ULL;  // 19B mid stub
inline constexpr uint64_t kMidQLvl1Resume = 0x1001cbc38ULL;
inline constexpr uint64_t kMidQLvl2 = 0x1001cbd85ULL;  // 19B mid stub
inline constexpr uint64_t kMidQLvl2Resume = 0x1001cbd98ULL;
inline constexpr uint64_t kMidQLvl3 = 0x1001ccee6ULL;  // 18B mid stub
inline constexpr uint64_t kMidQLvl3Resume = 0x1001ccef8ULL;
inline constexpr uint64_t kMidQLvl4 = 0x100613516ULL;  // 17B mid stub
inline constexpr uint64_t kMidQLvl4Resume = 0x100613527ULL;
inline constexpr uint64_t kMidQLvl5 = 0x100613818ULL;  // 17B mid stub
inline constexpr uint64_t kMidQLvl5Resume = 0x100613829ULL;
inline constexpr uint64_t kMidQLvl6 = 0x100b9063bULL;  // 17B mid stub
inline constexpr uint64_t kMidQLvl6Resume = 0x100b9064cULL;
inline constexpr uint64_t kMidQLvl7 = 0x100b906b6ULL;  // 17B mid stub
inline constexpr uint64_t kMidQLvl7Resume = 0x100b906c7ULL;
inline constexpr uint64_t kMidQLvl8 = 0x100b907a1ULL;  // 17B mid stub
inline constexpr uint64_t kMidQLvl8Resume = 0x100b907b2ULL;
inline constexpr uint64_t kMidLevelText1 = 0x100194cfbULL;           // 17B mid stub: level @+0x24, chain rbx
inline constexpr uint64_t kMidLevelText1Resume = 0x100194d0cULL;
inline constexpr uint64_t kMidLevelText2 = 0x100194f53ULL;           // 17B mid stub: level @+0x24, chain r13
inline constexpr uint64_t kMidLevelText2Resume = 0x100194f64ULL;

// ── M2EX-UX (UX-02): console helpers, battle camera height, RMB drag threshold ──
// Strat camera snap: void (int32 x, int32 y); no-op without STRAT_MAP_VIEW (0x103a9dda8).
// Used by script snap_strat_camera exec 0x1005930b0 (bounds-checked against the camera box).
inline constexpr uint64_t kFnSnapStratCamera = 0x10077ead0ULL;
// FACTION::find_character_by_name: CHARACTER* (FACTION*, const char*), chars @+0x1E8 / count @+0x1F4.
// Used by DEVCON kill_character exec 0x1004cff70.
inline constexpr uint64_t kFnFactionFindCharacter = 0x1001fb660ULL;
// FACTION::set_faction_heir: void (FACTION*, CHARACTER_RECORD* choice, u8 announce), vtable +0x58.
// Demotes the current heir, installs `choice` (or picks one when null) and raises the heir events.
// Its setter 0x10020b9c0 refuses a record outside the family (bit 0x20 at +0x309).
inline constexpr uint64_t kFnFactionSetHeir = 0x10020c080ULL;
// CHARACTER kill pair used by kill_character and ARMY::disband: set death type (rec+0x2c8),
// then set_alive(ch, 1) flips rec+0x308 bit0 and runs the death path.
inline constexpr uint64_t kFnCharacterSetDeathType = 0x1008aae80ULL;
inline constexpr uint64_t kFnCharacterSetDead = 0x1008aaea0ULL;
// Campaign "kill must be deferred" check: bool (CAMPAIGN*); kill_character defers when true.
inline constexpr uint64_t kFnCampaignDeferKills = 0x100bfae00ULL;
// SETTLEMENT post-transfer refresh used by DEVCON capture_settlement (0x1004d0fd7): void (SETT*, u8).
// Ownership transfer itself is SETTLEMENT vtable +0x140: (SETT*, CHARACTER* = 0, FACTION*, int reason = 5).
inline constexpr uint64_t kFnSettlementAfterCapture = 0x10070f6f0ULL;
// What a settlement can build and recruit right now, as its own scrolls and the AI ask for it.
// Build: void(sett, BuildOptions*, u32 upgrades, u32 leave out what is queued, u32 0). Item 0x50 bytes:
// +0 kind (0 upgrade, 1 new, 2 repair, 4 conversion), +8 chain, +0x20 level.
inline constexpr uint64_t kFnSettlementBuildOptions = 0x1006a4df0ULL;
inline constexpr uint64_t kFnBuildOptionsCount = 0x100c009d0ULL;    // u32(BuildOptions*)
inline constexpr uint64_t kFnBuildOptionsAt = 0x100c009a0ULL;       // item*(BuildOptions*, u32)
inline constexpr uint64_t kFnBuildOptionsFree = 0x1006ae3d0ULL;     // void(BuildOptions*), not the struct
inline constexpr uint64_t kFnSettlementQueueBuilding = 0x1006ab350ULL;   // u8(sett, item*)
inline constexpr uint64_t kFnSettlementCancelBuilding = 0x1006ab690ULL;  // void(sett, u32), with refund
// Recruit: void(sett, std::vector<item>*), units and agents. Item 0x28 bytes, see kFnSettlementQueueRecruit.
inline constexpr uint64_t kFnSettlementRecruitOptions = 0x1006a5690ULL;

// Putting a general into a settlement, as console move_character (0x1004c3be1) and script
// faction_emerge (0x10011475a) do it: off the tile, onto the other tile, then admit or merge.
inline constexpr uint64_t kFnCharacterLeaveTile = 0x1008b71d0ULL;   // void(character)
inline constexpr uint64_t kFnCharacterPlaceAt = 0x1008b77d0ULL;     // void(character, Pos2i by value)
inline constexpr uint64_t kFnCharacterArriveOnTile = 0x1008b70c0ULL;  // void(character)
inline constexpr uint64_t kFnCharacterCurrentAction = 0x100844d60ULL;  // action*(character + 0x348), or null
inline constexpr uint64_t kFnCharacterSetMoveState = 0x1001eaaf0ULL;  // void(character, u32)
// set_event_counter (exec 0x10010d760): void(&registry, HashedString16*, int32 value), makes the counter.
inline constexpr uint64_t kFnSetEventCounter = 0x10027bc10ULL;
inline constexpr uint64_t kEventCounterRegistry = 0x103a22558ULL;
inline constexpr uint64_t kFnHashedStringAssign = 0x10023f210ULL;   // void(HashedString16*, const char*)
inline constexpr uint64_t kFnHashedStringFree = 0x10023f0f0ULL;     // void(HashedString16*)

// Script counter table (set_counter exec 0x1002c5430 -> 0x1002be610): **(ptr) = hash table
// {u32 bucket_count @+0, entries @+8 (stride 0x18: char* key @+0, u32 hash @+8, int32 value @+0x10)}.
inline constexpr uint64_t kScriptCounterTablePtrPtr = 0x1038cd7a8ULL;
// Battle camera height global (float) written by CAM_CONTROLLER_RTS at 0x100392324/0x100392339.
inline constexpr uint64_t kBattleCamHeight = 0x101faf29cULL;
inline constexpr uint64_t kBattleRtsTargetXyz = 0x103a69d68ULL;      // float[3] RTS camera focus target
inline constexpr uint64_t kBattleRtsYaw = 0x103a69d74ULL;            // uint16 heading, 0 = +z, grows to +x
// The Escape menu: END_BATTLE_DIALOG, END_STRAT_DIALOG and the two editor variants. While open it is the
// UI manager's modal widget (+0x88).
inline constexpr uint64_t kVtEscapeMenus[4] = {0x101e8abc8ULL, 0x101e8a720ULL, 0x101ead838ULL, 0x101e619f0ULL};
// CAM_CONTROLLER vtable +0x28, HandleInput(cam, int32 cmd, float amount): keys, wheel and screen edges.
inline constexpr uint64_t kVtTwCamHandleInputSlot = 0x101e382a0ULL;
inline constexpr uint64_t kFnTwCamHandleInputExpected = 0x1003912f0ULL;
inline constexpr uint64_t kVtRtmCamHandleInputSlot = 0x101e5f3a0ULL;
inline constexpr uint64_t kFnRtmCamHandleInputExpected = 0x1005ba6c0ULL;
inline constexpr uint64_t kVtTrackUnitCamHandleInputSlot = 0x101e7eac8ULL;
inline constexpr uint64_t kVtTrackGeneralCamHandleInputSlot = 0x101e7eb98ULL;
inline constexpr uint64_t kFnTrackCamHandleInputExpected = 0x10078def0ULL;  // both of the above
inline constexpr uint64_t kVtTrackProjectileCamHandleInputSlot = 0x101e7eb30ULL;
inline constexpr uint64_t kFnTrackProjectileCamHandleInputExpected = 0x10078e820ULL;
inline constexpr uint64_t kVtStratCamHandleInputSlot = 0x101e249b0ULL;
inline constexpr uint64_t kFnStratCamHandleInputExpected = 0x100357060ULL;
inline constexpr uint64_t kVtRtsCamHandleInputSlot = 0x101e38308ULL; // CAM_CONTROLLER_RTS vtable +0x28
inline constexpr uint64_t kFnRtsCamHandleInputExpected = 0x100391f50ULL; // void (cam, int32 cmd, float amount)
inline constexpr uint64_t kFnCamMgrSetEyeLook = 0x100505110ULL;      // void (cam_mgr, eye[3], look[3], u8 smooth)
inline constexpr uint64_t kFnBattleClampMapXz = 0x1009a7f90ULL;      // void (float xz[2])
inline constexpr uint64_t kFnBattleGetGroundHeight = 0x1009edf20ULL; // float (u32 include_buildings, float x, float z)
inline constexpr uint64_t kInsnRtsStoreMaxHeight = 0x100392339ULL;   // 10B movl $40.0f, height(%rip)

// Battle weather & Base Game faction unlock
inline constexpr uint64_t kFnWeatherSelectPattern = 0x100260e50ULL;          // 17B clean: WEATHER_PATTERN* (WEATHER_DB*, u32 season, u32 climate, void* rng)
inline constexpr uint64_t kFnFeralPrefsGetBool = 0x1016725c0ULL;             // 17B clean: u8 (FeralPrefs*, NString* key)
inline constexpr uint64_t kRetWorldInfoUnlockAllFactions = 0x1005c952fULL;   // return site in WorldInfoReadPlayable
inline constexpr uint64_t kRetCampaignPreviewUnlockAllFactions = 0x100bed82dULL;  // return site in CampaignPreview
inline constexpr uint64_t kPatchCampaignLoaderUnlockMask = 0x100bef7feULL;   // 6B movl -0x90(%rbp), %edx -> -0x118(%rbp)

// ── M2EX-CAPS (CAPS-02): caps/difficulty/clock/population/replenish-cost sites ──
// Battle fatigue difficulty scale: leaq table(%rip),%rcx (7B, disp@3) -> float[4] @0x101b83b80
// [0.75,0.90,1.00,1.30], indexed by ARMY+0x1d0 (battle difficulty 0..3) inside the soldier
// fatigue update 0x10064def0 (only for units with UNIT+0x50 == 0).
inline constexpr uint64_t kInsnBattleFatigueTableLea = 0x10064dfebULL;
inline constexpr uint64_t kBattleFatigueTable = 0x101b83b80ULL;
// BATTLE_STATE tick 0x100137d20: +0x5c elapsed ms (+=100 per tick), +0x60 = ms * 0.001f
// (float @0x101b63d3c). Mid stub replaces 0x100137d51..0x100137d6e, resumes at 0x100137d7b.
inline constexpr uint64_t kMidBattleClockAdvance = 0x100137d51ULL;     // 29B mid stub
inline constexpr uint64_t kMidBattleClockResume = 0x100137d7bULL;
inline constexpr uint64_t kBattleClockMsToSec = 0x101b63d3cULL;       // float 0.001f
// SETTLEMENT recruitment queue (+0x2d0, count +0x460). Item: +0 EDU* (type 0) or UNIT*
// (retrain, type 3/4), +0x11 type, +0x21 paid. QueueRecruit: bool (SETT*, ITEM*);
// RemoveQueueItem: (SETT*, u32 idx, u8, u8 refund); QueueAt: ITEM* (QUEUE*, u32 idx).
inline constexpr uint64_t kFnSettlementQueueRecruit = 0x1006aa900ULL;  // 17B clean
inline constexpr uint64_t kFnSettlementRemoveQueueItem = 0x1006a35f0ULL; // 14B clean
inline constexpr uint64_t kFnRecruitQueueAt = 0x1001c9530ULL;
// FACTION::GetStance(FACTION*, u32 other_idx): 0 = allied, 100 suspicious, 200 neutral,
// 400 hostile, 600 at war (string table 0x10083d0b0).
inline constexpr uint64_t kFnFactionGetStance = 0x10020d540ULL;
// TREASURY (FACTION+0xC60) spend(amount, category); money int32 @+0x08; category 4 = recruitment.
inline constexpr uint64_t kFnTreasurySpend = 0x1007d45d0ULL;
// ARMY::GetStrength(ARMY*): used by AI faction stats loop 0x1001759cf/0x100175b59/0x100175ba7.
inline constexpr uint64_t kFnArmyGetStrength = 0x100bc03f0ULL;

// ── PARITY-02: Battle input, speed preservation, audio, morale & AI decision lists ──
// Battle input & modifier routing
inline constexpr uint64_t kFnBattleMenuOnRightClick = 0x100047650ULL;
inline constexpr uint64_t kFnBattleMenuOnRightClickEnd = 0x100047980ULL;

// Battle speed preservation across camera movement & replays
// CAMERA_MANAGER::Update (0x100504630): je 0x10050471e (6B) skips 1.0x camera-move throttle.
inline constexpr uint64_t kPatchCamMgrSpeedThrottle = 0x100504655ULL;

// 3D Audio (descr_sounds.txt parser & Miles rolloff/doppler globals)
inline constexpr uint64_t kFnParseDescrSounds = 0x1003c29d0ULL;        // 20B prologue
inline constexpr uint64_t kAudioRolloffFactor = 0x101faf34cULL;        // float
inline constexpr uint64_t kAudioStratRolloffFactor = 0x101faf350ULL;   // float
inline constexpr uint64_t kAudioDopplerFactor = 0x101faf354ULL;        // float
inline constexpr uint64_t kAudioManagerPtr = 0x103db9630ULL;           // void**
inline constexpr uint64_t kSoundEnabled = 0x101faef79ULL;              // uint8_t, 0 = "Mute" ticked
inline constexpr uint64_t kSoundSystemDisabled = 0x103a0935dULL;       // uint8_t, 1 = no sound system
inline constexpr uint64_t kFnSetSoundEnabled = 0x10031c040ULL;         // 17B clean, void(uint32_t on)
inline constexpr uint64_t kFnPreferencesShortcut = 0x1009d2440ULL;      // 14B, RIP fixup; Alt+S toggle_sound
inline constexpr uint64_t kFnAudioApplyRolloff = 0x1007b5330ULL;       // void (void* mgr)
inline constexpr uint64_t kFnAudioApplyDoppler = 0x1007b5370ULL;       // void (void* mgr)

// Battle difficulty morale bonus (UNIT_MORALE::Update, 0x100b735aa..0x100b735c2, 24B)
inline constexpr uint64_t kPatchUnitMoraleDiffBonus = 0x100b735aaULL;

// Campaign AI decision list & num_busy_enemies
inline constexpr uint64_t kFnEvaluateDecisionList2 = 0x1000adbe0ULL;   // 20B prologue (vec +0x28)
inline constexpr uint64_t kFnDecisionEntryLeq = 0x1000ad700ULL;        // u8 (const void*, DecisionState104)
inline constexpr uint64_t kFnDecisionActionApply = 0x1000ad8e0ULL;     // u8 (const void*, void*)
inline constexpr uint64_t kPatchDecisionListPushHook = 0x1000af2e1ULL; // 15B 3x movups before testb -0x60(%rbp)
inline constexpr uint64_t kFnFactionIsAlive = 0x100bfadc0ULL;          // u8 (void* camp, u32 fid)

// ── FIX-05: Option+Click MMB emulation hijack, CursorMgr double-scale, StratMap 16-bit IB ──
// Feral Doze MouseModifierMiddle/Right left-click translator (0x10141e390): hijacks
// Option+LMB -> WM_MBUTTONDOWN/UP and Control+LMB -> WM_RBUTTONDOWN/UP.
inline constexpr uint64_t kFnDozeTranslateModifiedLeftClick = 0x10141e390ULL;
// CURSOR_MANAGER::OnMouseMove (0x100a86fd0): double-scales already-1024x768 old_x/old_y
// in MMB+Ctrl camera look mode (0x13), causing automatic rightward pan on >1024px windows.
inline constexpr uint64_t kPatchCursorMgrMmbDoubleScale = 0x100a86ffdULL;
// STRAT_MAP_VIEW::render_terrain (0x100b10119..0x100b10141, 40B): pass BaseVertexIndex=first_vert,
// MinVertexIndex=0, StartIndex=0 so 16-bit IB never wraps when visible grid exceeds 7,281 tiles.
inline constexpr uint64_t kPatchStratTerrainBaseVert = 0x100b10119ULL;

// Legacy 32-bit Granny 2.6.0.9 .anim -> 64-bit Granny 2.9 GR2 converter (hooks_granny_anim.cpp).
constexpr uint64_t kGfxAnimRebaseCallSite = 0x101880F9FULL;
constexpr uint64_t kGrannyReadEntireFileFromMemory = 0x1018011E0ULL;
constexpr uint64_t kGrannyFreeFile = 0x1018011F0ULL;
constexpr uint64_t kGrannyGetFileInfo = 0x101801200ULL;

// Unfreeze / suppress macOS suspend pause (hooks_campaign_safety.cpp).
constexpr uint64_t kFnPauseIfSuspended = 0x100E0AD20ULL;
// CAVFMovie::GetFrameCount (0x100ecd6b0): subtracts 1.0 from duration*fps, returning 0
// for 1-frame placeholder .bik/.mov videos and causing an infinite loop in BinkMovie::Update.
constexpr uint64_t kFnAvfMovieGetFrameCount = 0x100ECD6B0ULL;

}  // namespace mfmtw::feral::addr
