import Foundation

enum IroncrownExtra: String, CaseIterable, Codable, Identifiable, Comparable {
    case autoGarrisons
    case replenish
    case ownedTerritoryVision
    case disableAdoptionOffers
    case groupArmyCards
    case reshapeGroups
    case unitHealthBars
    case runByDefault
    case clearFormationMarkers
    case disableBattleCutscenes
    case alwaysAllowDeployment
    case tacticalZoom
    case freeBattleCamera
    case freeLook
    case fixedCameraAngle
    case hideBattleHud
    case battleAiControl
    case aiAlwaysAttacks
    case unlimitedReinforcements
    case noHeavyFog
    case unitKillCounts
    case wasdCamera
    case expandedConsole
    case skipIntroMovies
    case showFpsOverlay
    case showSessionTimer
    case fpsLimit

    var id: String { rawValue }

    static func < (lhs: IroncrownExtra, rhs: IroncrownExtra) -> Bool {
        lhs.rawValue < rhs.rawValue
    }
}

enum ResolvedLaunchMode: String, Codable, Equatable {
    case stockBaseGame
    case stockMod
    case extrasOnly
    case m2exOnly
    case m2exWithExtras
}

struct EffectiveLaunchInput: Equatable {
    var launchMode: LaunchModeOption
    var hasActiveMod: Bool
    var m2exMode: Bool
    /// Derived from `DisplayModeOption`: `nil` for Feral default, `true` for fullscreen, `false` for windowed.
    var overrideDisplayFullscreen: Bool?
    var skipFeralLauncher: Bool
    var diagnosticLogging: Bool
    var extraArgs: String
    var autoGarrisons: Bool
    var garrisonScope: GarrisonScopeOption
    var replenishEnabled: Bool
    var replenish: ReplenishOption
    var replenishScope: GarrisonScopeOption
    var ownedTerritoryVision: Bool
    var disableAdoptionOffers: Bool
    var groupArmyCards: Bool
    var reshapeGroups: Bool
    var unitHealthBars: Bool
    var runByDefault: Bool
    var dragRotateWithOption: Bool
    var clearFormationMarkers: Bool
    var disableBattleCutscenes: Bool
    var alwaysAllowDeployment: Bool
    var tacticalZoom: Bool
    var freeBattleCamera: Bool
    var freeLook: Bool
    var fixedCameraAngle: Bool
    var hideBattleHud: Bool
    var battleAiControl: Bool
    var aiAlwaysAttacks: Bool
    var unlimitedReinforcements: Bool
    var noHeavyFog: Bool
    var unitKillCounts: Bool
    var wasdCamera: Bool
    var expandedConsole: Bool
    var skipIntroMovies: Bool
    var showFpsOverlay: Bool
    var showSessionTimer: Bool
    var fpsLimit: FpsLimitOption
    var enhancedGraphics: Bool
    var bloodPools: Bool
    var modCompatibility: ModCompatibilityReport?

    init(
        launchMode: LaunchModeOption = .vanilla,
        hasActiveMod: Bool = false,
        m2exMode: Bool = false,
        overrideDisplayFullscreen: Bool? = nil,
        skipFeralLauncher: Bool = true,
        diagnosticLogging: Bool = false,
        extraArgs: String = "",
        autoGarrisons: Bool = false,
        garrisonScope: GarrisonScopeOption = .player,
        replenishEnabled: Bool = false,
        replenish: ReplenishOption = .normal,
        replenishScope: GarrisonScopeOption = .player,
        ownedTerritoryVision: Bool = false,
        disableAdoptionOffers: Bool = false,
        groupArmyCards: Bool = false,
        reshapeGroups: Bool = false,
        unitHealthBars: Bool = false,
        runByDefault: Bool = false,
        dragRotateWithOption: Bool = false,
        clearFormationMarkers: Bool = false,
        disableBattleCutscenes: Bool = false,
        alwaysAllowDeployment: Bool = false,
        tacticalZoom: Bool = false,
        freeBattleCamera: Bool = false,
        freeLook: Bool = false,
        fixedCameraAngle: Bool = false,
        hideBattleHud: Bool = false,
        battleAiControl: Bool = false,
        aiAlwaysAttacks: Bool = false,
        unlimitedReinforcements: Bool = false,
        noHeavyFog: Bool = false,
        unitKillCounts: Bool = false,
        wasdCamera: Bool = false,
        expandedConsole: Bool = false,
        skipIntroMovies: Bool = false,
        showFpsOverlay: Bool = false,
        showSessionTimer: Bool = false,
        fpsLimit: FpsLimitOption = .off,
        enhancedGraphics: Bool = false,
        bloodPools: Bool = false,
        modCompatibility: ModCompatibilityReport? = nil
    ) {
        self.launchMode = launchMode
        self.hasActiveMod = hasActiveMod
        self.m2exMode = m2exMode
        self.overrideDisplayFullscreen = overrideDisplayFullscreen
        self.skipFeralLauncher = skipFeralLauncher
        self.diagnosticLogging = diagnosticLogging
        self.extraArgs = extraArgs
        self.autoGarrisons = autoGarrisons
        self.garrisonScope = garrisonScope
        self.replenishEnabled = replenishEnabled
        self.replenish = replenish
        self.replenishScope = replenishScope
        self.ownedTerritoryVision = ownedTerritoryVision
        self.disableAdoptionOffers = disableAdoptionOffers
        self.groupArmyCards = groupArmyCards
        self.reshapeGroups = reshapeGroups
        self.unitHealthBars = unitHealthBars
        self.runByDefault = runByDefault
        self.dragRotateWithOption = dragRotateWithOption
        self.clearFormationMarkers = clearFormationMarkers
        self.disableBattleCutscenes = disableBattleCutscenes
        self.alwaysAllowDeployment = alwaysAllowDeployment
        self.tacticalZoom = tacticalZoom
        self.freeBattleCamera = freeBattleCamera
        self.freeLook = freeLook
        self.fixedCameraAngle = fixedCameraAngle
        self.hideBattleHud = hideBattleHud
        self.battleAiControl = battleAiControl
        self.aiAlwaysAttacks = aiAlwaysAttacks
        self.unlimitedReinforcements = unlimitedReinforcements
        self.noHeavyFog = noHeavyFog
        self.unitKillCounts = unitKillCounts
        self.wasdCamera = wasdCamera
        self.expandedConsole = expandedConsole
        self.skipIntroMovies = skipIntroMovies
        self.showFpsOverlay = showFpsOverlay
        self.showSessionTimer = showSessionTimer
        self.fpsLimit = fpsLimit
        self.enhancedGraphics = enhancedGraphics
        self.bloodPools = bloodPools
        self.modCompatibility = modCompatibility
    }
}

struct EffectiveLaunchPlan: Equatable {
    let resolvedMode: ResolvedLaunchMode
    let m2exMode: Bool
    let activeExtras: [IroncrownExtra]
    /// The full extender (hooks, input, crash handler) is needed. The library itself is always
    /// loaded: without this it runs in viewport-only mode, with just the picture-size fix and
    /// the engine crash guards.
    let needsExtender: Bool
    let shouldApplyFeralPreferences: Bool
    let shouldClearStaleVFSOverride: Bool
    let shouldStageAIOverrides: Bool
    let shouldPassUnlimitedMenArg: Bool
    let overrideDisplayFullscreen: Bool?
    let enableConsoleShell: Bool?
    let resetKeysetToClassic: Bool
    let enableEventMovies: Bool
    let extendedLimits: Bool
    let extendedRegions: Bool
    let extendedFactions: Bool
    let extenderEnvironment: [String: String]
    let warnings: [String]

    var isStockBaseGame: Bool {
        resolvedMode == .stockBaseGame && !needsExtender
    }

    /// `savedFullscreen` is the window mode the game itself has stored. It only matters while the
    /// launcher leaves the window mode alone, so the cursor hooks still match what the game will use.
    static func resolve(_ input: EffectiveLaunchInput, savedFullscreen: Bool? = nil) -> EffectiveLaunchPlan {
        var extras: [IroncrownExtra] = []
        if input.autoGarrisons { extras.append(.autoGarrisons) }
        if input.replenishEnabled { extras.append(.replenish) }
        if input.ownedTerritoryVision { extras.append(.ownedTerritoryVision) }
        if input.disableAdoptionOffers { extras.append(.disableAdoptionOffers) }
        if input.groupArmyCards { extras.append(.groupArmyCards) }
        if input.reshapeGroups { extras.append(.reshapeGroups) }
        if input.unitHealthBars { extras.append(.unitHealthBars) }
        if input.runByDefault { extras.append(.runByDefault) }
        if input.clearFormationMarkers { extras.append(.clearFormationMarkers) }
        if input.disableBattleCutscenes { extras.append(.disableBattleCutscenes) }
        if input.alwaysAllowDeployment { extras.append(.alwaysAllowDeployment) }
        if input.tacticalZoom { extras.append(.tacticalZoom) }
        if input.freeBattleCamera { extras.append(.freeBattleCamera) }
        if input.freeLook { extras.append(.freeLook) }
        if input.fixedCameraAngle { extras.append(.fixedCameraAngle) }
        if input.hideBattleHud { extras.append(.hideBattleHud) }
        if input.battleAiControl { extras.append(.battleAiControl) }
        if input.aiAlwaysAttacks { extras.append(.aiAlwaysAttacks) }
        if input.unlimitedReinforcements { extras.append(.unlimitedReinforcements) }
        if input.noHeavyFog { extras.append(.noHeavyFog) }
        if input.unitKillCounts { extras.append(.unitKillCounts) }
        if input.wasdCamera { extras.append(.wasdCamera) }
        if input.expandedConsole { extras.append(.expandedConsole) }
        if input.skipIntroMovies { extras.append(.skipIntroMovies) }
        if input.showFpsOverlay { extras.append(.showFpsOverlay) }
        if input.showSessionTimer { extras.append(.showSessionTimer) }
        if input.fpsLimit != .off { extras.append(.fpsLimit) }
        extras.sort()

        let resolvedMode: ResolvedLaunchMode
        if input.m2exMode {
            resolvedMode = extras.isEmpty ? .m2exOnly : .m2exWithExtras
        } else if !extras.isEmpty {
            resolvedMode = .extrasOnly
        } else if input.hasActiveMod {
            resolvedMode = .stockMod
        } else {
            resolvedMode = .stockBaseGame
        }

        let needsExtender = input.m2exMode || !extras.isEmpty || input.diagnosticLogging || input.overrideDisplayFullscreen == false
        let enableConsoleShell: Bool? = (input.expandedConsole || input.m2exMode) ? true : nil
        let resetKeysetToClassic = input.wasdCamera
        let enableEventMovies = input.m2exMode

        // In stock mode, `skipFeralLauncher` uses the CLI argument `no-feral-options` only,
        // without mutating Feral's `Preferences Data`.
        let shouldApplyFeralPreferences: Bool
        if resolvedMode == .stockBaseGame {
            shouldApplyFeralPreferences = input.overrideDisplayFullscreen != nil || input.expandedConsole
        } else {
            shouldApplyFeralPreferences = input.overrideDisplayFullscreen != nil
                || enableConsoleShell == true
                || resetKeysetToClassic
                || enableEventMovies
        }

        let shouldClearStaleVFSOverride = !input.hasActiveMod
            || (!input.m2exMode && input.modCompatibility?.overlayDir == nil)
        let shouldStageAIOverrides = input.m2exMode
        let shouldPassUnlimitedMenArg = input.unlimitedReinforcements && !input.hasActiveMod

        let extendedLimits = input.m2exMode && (input.modCompatibility?.exceedsStockCaps == true)
        let extendedRegions = input.m2exMode && ((input.modCompatibility?.regionsCount ?? 0) > 199)
        let extendedFactions = input.m2exMode && ((input.modCompatibility?.factionsCount ?? 0) > 31)

        var env: [String: String] = [:]
        if needsExtender {
            let m2exFlag = input.m2exMode ? "1" : "0"
            env["MFMTW_M2EX_MODE"] = m2exFlag
            env["MFMTW_COMPAT_MODE"] = input.m2exMode ? "extended" : "standard"
            env["MFMTW_EXTENDED_LIMITS"] = extendedLimits ? "1" : "0"
            env["MFMTW_EXTENDED_REGIONS"] = extendedRegions ? "1" : "0"
            env["MFMTW_EXTENDED_FACTIONS"] = extendedFactions ? "1" : "0"

            // M2EX-bundled behavioral toggles: explicitly zeroed in non-M2EX modes to prevent leakage.
            env["MFMTW_FIX_PIKEMEN"] = m2exFlag
            env["MFMTW_FIX_TWO_HANDERS"] = m2exFlag
            env["MFMTW_FIX_GUNPOWDER"] = m2exFlag
            env["MFMTW_IMPROVED_CAMERA"] = m2exFlag
            env["MFMTW_UNLOCK_ALL_FACTIONS"] = (input.m2exMode && !input.hasActiveMod) ? "1" : "0"
            env["MFMTW_CAMPAIGN_ROTATE_CAMERA"] = m2exFlag
            env["MFMTW_IMPROVED_CAMPAIGN_AI"] = m2exFlag
            env["MFMTW_IMPROVED_BATTLE_AI"] = m2exFlag
            env["MFMTW_UNIVERSAL_ARMOUR"] = m2exFlag
            // Windows M2EX defaults both to false unless a mod's descr_caps_ex.txt / descr_ex.txt enables them.
            env["MFMTW_POP_ON_DISBAND"] = "0"
            env["MFMTW_EASY_NIGHTFIGHT"] = "0"
            env["MFMTW_BATTLE_SPEED_12X"] = m2exFlag
            env["MFMTW_CMD_DRAG"] = m2exFlag
            env["MFMTW_DRAG_ROTATE_OPTION"] = (input.m2exMode && input.dragRotateWithOption) ? "1" : "0"

            // Surviving Ironcrown Extras.
            env["MFMTW_GARRISONS"] = input.autoGarrisons ? "1" : "0"
            env["MFMTW_GARRISON_SCOPE"] = input.garrisonScope.rawValue
            env["MFMTW_REPLENISH"] = input.replenishEnabled ? String(input.replenish.rawValue) : "0"
            env["MFMTW_REPLENISH_SCOPE"] = input.replenishScope.rawValue
            env["MFMTW_OWNED_TERRITORY_VISION"] = input.ownedTerritoryVision ? "1" : "0"
            env["MFMTW_NO_ADOPTION_OFFERS"] = input.disableAdoptionOffers ? "1" : "0"
            env["MFMTW_GROUP_ARMY_CARDS"] = input.groupArmyCards ? "1" : "0"
            env["MFMTW_RESHAPE_GROUPS"] = input.reshapeGroups ? "1" : "0"
            env["MFMTW_HEALTH_BARS"] = input.unitHealthBars ? "1" : "0"
            env["MFMTW_RUN_DEFAULT"] = input.runByDefault ? "1" : "0"
            env["MFMTW_CLEAR_FORMATION_MARKERS"] = input.clearFormationMarkers ? "1" : "0"
            env["MFMTW_NO_EVENT_CUTSCENES"] = input.disableBattleCutscenes ? "1" : "0"
            env["MFMTW_ALWAYS_ALLOW_DEPLOYMENT"] = input.alwaysAllowDeployment ? "1" : "0"
            env["MFMTW_TACTICAL_ZOOM"] = input.tacticalZoom ? "1" : "0"
            env["MFMTW_FREE_BATTLE_CAMERA"] = input.freeBattleCamera ? "1" : "0"
            env["MFMTW_FREE_LOOK"] = input.freeLook ? "1" : "0"
            env["MFMTW_NO_CAMERA_TILT"] = input.fixedCameraAngle ? "1" : "0"
            env["MFMTW_HIDE_BATTLE_HUD"] = input.hideBattleHud ? "1" : "0"
            env["MFMTW_BATTLE_AI_CONTROL"] = input.battleAiControl ? "1" : "0"
            env["MFMTW_AI_ALWAYS_ATTACKS"] = input.aiAlwaysAttacks ? "1" : "0"
            env["MFMTW_UNLIMITED_MEN"] = input.unlimitedReinforcements ? "1" : "0"
            env["MFMTW_NO_HEAVY_FOG"] = input.noHeavyFog ? "1" : "0"
            env["MFMTW_UNIT_KILL_COUNTS"] = input.unitKillCounts ? "1" : "0"
            env["MFMTW_WASD"] = input.wasdCamera ? "1" : "0"
            env["MFMTW_EXPANDED_CONSOLE"] = input.expandedConsole ? "1" : "0"
            env["MFMTW_SKIP_INTRO_MOVIES"] = input.skipIntroMovies ? "1" : "0"
            env["MFMTW_FPS_OVERLAY"] = input.showFpsOverlay ? "1" : "0"
            env["MFMTW_SESSION_TIMER"] = input.showSessionTimer ? "1" : "0"
            env["MFMTW_FPS_LIMIT"] = String(input.fpsLimit.rawValue)
            env["MFMTW_ENHANCED_GRAPHICS"] = input.enhancedGraphics ? "1" : "0"
            env["MFMTW_BLOOD_POOLS"] = input.bloodPools ? "1" : "0"

            env["MFMTW_VIEWPORT_FIX"] = "1"
            env["MFMTW_WINDOWED"] = (input.overrideDisplayFullscreen ?? savedFullscreen) == false ? "1" : "0"

            if input.diagnosticLogging {
                env["MFMTW_DIAGNOSTIC_LOG"] = "1"
                env["IRONCROWN_FERAL_LOG"] = "1"
            }
        } else {
            env["MFMTW_VIEWPORT_ONLY"] = "1"
            env["MFMTW_ENHANCED_GRAPHICS"] = input.enhancedGraphics ? "1" : "0"
            env["MFMTW_BLOOD_POOLS"] = input.bloodPools ? "1" : "0"
        }

        var warnings: [String] = []
        if input.hasActiveMod && !input.m2exMode, let compat = input.modCompatibility,
           compat.exceedsStockCaps || compat.geographyDbVersion == 0x22 {
            warnings.append("This mod needs M2EX Mode. Turn it on in Advanced.")
        }

        return EffectiveLaunchPlan(
            resolvedMode: resolvedMode,
            m2exMode: input.m2exMode,
            activeExtras: extras,
            needsExtender: needsExtender,
            shouldApplyFeralPreferences: shouldApplyFeralPreferences,
            shouldClearStaleVFSOverride: shouldClearStaleVFSOverride,
            shouldStageAIOverrides: shouldStageAIOverrides,
            shouldPassUnlimitedMenArg: shouldPassUnlimitedMenArg,
            overrideDisplayFullscreen: input.overrideDisplayFullscreen,
            enableConsoleShell: enableConsoleShell,
            resetKeysetToClassic: resetKeysetToClassic,
            enableEventMovies: enableEventMovies,
            extendedLimits: extendedLimits,
            extendedRegions: extendedRegions,
            extendedFactions: extendedFactions,
            extenderEnvironment: env,
            warnings: warnings
        )
    }
}
