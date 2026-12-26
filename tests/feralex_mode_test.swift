import Foundation

private func fail(_ message: String, file: StaticString = #file, line: UInt = #line) -> Never {
    fputs("FAIL [\(file):\(line)]: \(message)\n", stderr)
    exit(1)
}

private func expect(_ condition: @autoclosure () -> Bool, _ message: String, file: StaticString = #file, line: UInt = #line) {
    if !condition() {
        fail(message, file: file, line: line)
    }
}

@main
struct M2exModeTests {
    static func main() throws {
        testFreshDefaults()
        testFourStateMatrix()
        testModCompatibilityWarningWithoutSilentActivation()
        testLegacyMigrationAndIdempotence()
        testLegacyDisabledExtenderZerosDormantExtras()
        testRemovedOverlapsCannotVetoM2ex()
        testExtraToggleRoundTrip()
        try testStaleVFSOverrideCleanup()
        testRestoredFeatures()
        testSkipStartupOptionsTurnedOnOnce()
        testSavedWindowMode()
        testViewportFixInEveryMode()
        try testViewportFixReport()
        testBetaVersionOrdering()
        try testNoGhostUIReferences()

        print("feralex_mode_test: all assertions passed")
    }

    private static func testFreshDefaults() {
        let s = LauncherSettings()
        expect(s.settingsSchemaVersion == 3, "fresh schema version must be 3")
        expect(s.skipFeralLauncher, "fresh skipFeralLauncher must default to true")
        expect(s.m2exMode == false, "fresh m2exMode must default to false")
        expect(s.displayMode == .feralDefault, "fresh displayMode must default to .feralDefault")
        expect(s.skipIntroMovies == false, "fresh skipIntroMovies must default to false")
        expect(s.unitHealthBars == false, "fresh unitHealthBars must default to false")
        expect(s.noHeavyFog == false, "fresh noHeavyFog must default to false")
        expect(s.unitKillCounts == false, "fresh unitKillCounts must default to false")
        expect(s.enhancedGraphics == false, "fresh enhancedGraphics must default to false")
        expect(s.bloodPools == false, "fresh bloodPools must default to false")
        expect(s.showFpsOverlay == false, "fresh showFpsOverlay must default to false")
        expect(s.fpsLimit == .off, "fresh fpsLimit must default to .off")
        expect(s.hasSeenFeralMigrationNotice == false, "fresh hasSeenFeralMigrationNotice must default to false")
        expect(s.enableBetaUpdates == false, "fresh enableBetaUpdates must default to false")
        if let encoded = try? JSONEncoder().encode(s),
           let decoded = try? JSONDecoder().decode(LauncherSettings.self, from: encoded) {
            expect(decoded.hasSeenFeralMigrationNotice == false, "hasSeenFeralMigrationNotice must round-trip as false")
            expect(decoded.enableBetaUpdates == false, "enableBetaUpdates must round-trip as false")
        } else {
            fail("LauncherSettings round-trip JSON coding failed")
        }
        var windowedSettings = LauncherSettings()
        windowedSettings.displayMode = .windowed
        let windowedPlan = EffectiveLaunchPlan.resolve(windowedSettings.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
        expect(windowedPlan.needsExtender, "windowed mode must load extender so free mouse exit hooks activate")
        expect(windowedPlan.extenderEnvironment["MFMTW_WINDOWED"] == "1", "windowed mode must set MFMTW_WINDOWED=1")
        let plan = EffectiveLaunchPlan.resolve(s.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
        expect(plan.isStockBaseGame, "fresh settings must resolve to stock base game")
        expect(!plan.needsExtender, "fresh stock base game must not need extender")
        expect(plan.extenderEnvironment == ["MFMTW_VIEWPORT_ONLY": "1", "MFMTW_ENHANCED_GRAPHICS": "0", "MFMTW_BLOOD_POOLS": "0"],
               "fresh stock base game must request the viewport fix with enhanced graphics and blood pools off")
        var gfxOnSettings = s
        gfxOnSettings.enhancedGraphics = true
        gfxOnSettings.bloodPools = true
        let gfxOnPlan = EffectiveLaunchPlan.resolve(gfxOnSettings.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
        expect(gfxOnPlan.extenderEnvironment == ["MFMTW_VIEWPORT_ONLY": "1", "MFMTW_ENHANCED_GRAPHICS": "1", "MFMTW_BLOOD_POOLS": "1"],
               "turning enhancedGraphics and bloodPools on must emit =1")
        if let encodedOn = try? JSONEncoder().encode(gfxOnSettings),
           let decodedOn = try? JSONDecoder().decode(LauncherSettings.self, from: encodedOn) {
            expect(decodedOn.enhancedGraphics == true, "enhancedGraphics=true must round-trip")
            expect(decodedOn.bloodPools == true, "bloodPools=true must round-trip")
        } else {
            fail("enhancedGraphics/bloodPools=true JSON coding failed")
        }
        if let older = try? JSONDecoder().decode(LauncherSettings.self, from: Data(#"{"settingsSchemaVersion": 3}"#.utf8)) {
            expect(!older.enhancedGraphics && !older.bloodPools, "settings saved before these options existed must get them off")
        } else {
            fail("settings without graphics options must decode")
        }
        expect(!plan.shouldStageAIOverrides, "fresh stock base game must not stage AI overrides")
        expect(!plan.shouldApplyFeralPreferences, "fresh stock base game must not mutate Feral Preferences Data")
        expect(plan.shouldClearStaleVFSOverride, "fresh stock base game must clear stale Ironcrown VFS override")
    }

    private static func testFourStateMatrix() {
        // 1. M2EX off + Extras off (base game)
        var s = LauncherSettings()
        let p1 = EffectiveLaunchPlan.resolve(s.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
        expect(p1.resolvedMode == .stockBaseGame, "state 1 must be stockBaseGame")
        expect(!p1.needsExtender && p1.extenderEnvironment == ["MFMTW_VIEWPORT_ONLY": "1", "MFMTW_ENHANCED_GRAPHICS": "0", "MFMTW_BLOOD_POOLS": "0"], "state 1 must load the library in viewport-only mode with enhanced graphics and blood pools off")

        // 2. M2EX off + Extras on
        s.autoGarrisons = true
        s.ownedTerritoryVision = true
        s.dragRotateWithOption = true
        let p2 = EffectiveLaunchPlan.resolve(s.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
        expect(p2.resolvedMode == .extrasOnly, "state 2 must be extrasOnly")
        expect(p2.needsExtender, "state 2 must load extender for active extras")
        expect(p2.extenderEnvironment["MFMTW_M2EX_MODE"] == "0", "state 2 must keep MFMTW_M2EX_MODE=0")
        expect(p2.extenderEnvironment["MFMTW_COMPAT_MODE"] == "standard", "state 2 must keep compat standard")
        expect(p2.extenderEnvironment["MFMTW_GARRISONS"] == "1", "state 2 must enable garrisons")
        expect(p2.extenderEnvironment["MFMTW_OWNED_TERRITORY_VISION"] == "1", "state 2 must enable owned vision")
        for m2exKey in [
            "MFMTW_EXTENDED_LIMITS", "MFMTW_EXTENDED_REGIONS", "MFMTW_EXTENDED_FACTIONS",
            "MFMTW_FIX_PIKEMEN", "MFMTW_FIX_TWO_HANDERS", "MFMTW_FIX_GUNPOWDER",
            "MFMTW_IMPROVED_CAMERA", "MFMTW_NO_CAMERA_TILT", "MFMTW_UNLOCK_ALL_FACTIONS",
            "MFMTW_CAMPAIGN_ROTATE_CAMERA",
            "MFMTW_IMPROVED_CAMPAIGN_AI", "MFMTW_IMPROVED_BATTLE_AI",
            "MFMTW_UNIVERSAL_ARMOUR", "MFMTW_POP_ON_DISBAND", "MFMTW_EASY_NIGHTFIGHT",
            "MFMTW_BATTLE_SPEED_12X", "MFMTW_CMD_DRAG", "MFMTW_DRAG_ROTATE_OPTION"
        ] {
            expect(p2.extenderEnvironment[m2exKey] == "0", "state 2 allowlist leak: \(m2exKey) must be 0")
        }
        expect(!p2.shouldStageAIOverrides, "state 2 must not stage M2EX AI overrides")
        expect(p2.extenderEnvironment["MFMTW_FREE_LOOK"] == "0", "free look must stay off until switched on")

        var look = LauncherSettings()
        look.freeLook = true
        let pLook = EffectiveLaunchPlan.resolve(look.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
        expect(pLook.resolvedMode == .extrasOnly && pLook.activeExtras.contains(.freeLook), "free look must work without M2EX Mode")
        expect(pLook.extenderEnvironment["MFMTW_FREE_LOOK"] == "1", "free look must reach the game")
        expect(p2.extenderEnvironment["MFMTW_AI_ALWAYS_ATTACKS"] == "0", "AI always attacks must stay off until switched on")
        for m2ex in [false, true] {
            var bold = LauncherSettings()
            bold.m2exMode = m2ex
            bold.aiAlwaysAttacks = true
            let pBold = EffectiveLaunchPlan.resolve(bold.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
            expect(pBold.activeExtras.contains(.aiAlwaysAttacks) && pBold.extenderEnvironment["MFMTW_AI_ALWAYS_ATTACKS"] == "1",
                   "AI always attacks must reach the game with and without M2EX Mode")
            let kept = (try? JSONEncoder().encode(bold)).flatMap { try? JSONDecoder().decode(LauncherSettings.self, from: $0) }
            expect(kept?.aiAlwaysAttacks == true, "AI always attacks must survive saving the settings")
        }
        for m2ex in [false, true] {
            var angle = LauncherSettings()
            angle.m2exMode = m2ex
            angle.fixedCameraAngle = true
            let pAngle = EffectiveLaunchPlan.resolve(angle.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
            expect(pAngle.extenderEnvironment["MFMTW_NO_CAMERA_TILT"] == "1", "the fixed camera angle must follow its own switch")
            let saved = (try? JSONEncoder().encode(angle)).flatMap { try? JSONDecoder().decode(LauncherSettings.self, from: $0) }
            expect(saved?.fixedCameraAngle == true, "the fixed camera angle must survive saving the settings")
        }
        let restored = (try? JSONEncoder().encode(look)).flatMap { try? JSONDecoder().decode(LauncherSettings.self, from: $0) }
        expect(restored?.freeLook == true, "free look must survive saving the settings")

        // 3. M2EX on + Extras off
        var s3 = LauncherSettings()
        s3.m2exMode = true
        s3.dragRotateWithOption = true
        let p3 = EffectiveLaunchPlan.resolve(s3.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
        expect(p3.resolvedMode == .m2exOnly, "state 3 must be m2exOnly")
        expect(p3.needsExtender && p3.m2exMode && p3.activeExtras.isEmpty, "state 3 must be M2EX only")
        expect(p3.extenderEnvironment["MFMTW_M2EX_MODE"] == "1", "state 3 must set MFMTW_M2EX_MODE=1")
        expect(p3.extenderEnvironment["MFMTW_COMPAT_MODE"] == "extended", "state 3 must set extended compat")
        expect(p3.extenderEnvironment["MFMTW_FIX_PIKEMEN"] == "1", "state 3 must enable pike fix")
        expect(p3.extenderEnvironment["MFMTW_NO_CAMERA_TILT"] == "0", "M2EX Mode alone must leave the battle camera angle to the game")
        expect(p3.extenderEnvironment["MFMTW_UNLOCK_ALL_FACTIONS"] == "1", "state 3 must unlock factions for base game under M2EX Mode")
        let p3Mod = EffectiveLaunchPlan.resolve(s3.makeLaunchInput(hasActiveMod: true, modCompatibility: nil))
        expect(p3Mod.extenderEnvironment["MFMTW_UNLOCK_ALL_FACTIONS"] == "0", "state 3 must NOT unlock factions when launching a mod")
        expect(p3Mod.extenderEnvironment["MFMTW_NO_CAMERA_TILT"] == "0", "M2EX Mode with a mod must leave the battle camera angle to the game")
        expect(p3.extenderEnvironment["MFMTW_POP_ON_DISBAND"] == "0", "state 3 must default MFMTW_POP_ON_DISBAND to 0 for Windows M2EX parity")
        expect(p3.extenderEnvironment["MFMTW_EASY_NIGHTFIGHT"] == "0", "state 3 must default MFMTW_EASY_NIGHTFIGHT to 0 for Windows M2EX parity")
        expect(p3.extenderEnvironment["MFMTW_BATTLE_SPEED_12X"] == "1", "state 3 must absorb 12x speed into M2EX Mode")
        expect(p3.extenderEnvironment["MFMTW_CMD_DRAG"] == "1", "state 3 must absorb formation drag into M2EX Mode")
        expect(p3.extenderEnvironment["MFMTW_DRAG_ROTATE_OPTION"] == "1", "state 3 must honor dragRotateWithOption under M2EX Mode")
        expect(p3.extenderEnvironment["MFMTW_GARRISONS"] == "0", "state 3 must keep garrisons off")
        expect(p3.shouldStageAIOverrides, "state 3 must stage M2EX AI overrides")

        // 4. M2EX on + Extras on
        s3.autoGarrisons = true
        s3.replenishEnabled = true
        s3.replenish = .fast
        let p4 = EffectiveLaunchPlan.resolve(s3.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
        expect(p4.resolvedMode == .m2exWithExtras, "state 4 must be m2exWithExtras")
        expect(p4.extenderEnvironment["MFMTW_M2EX_MODE"] == "1", "state 4 must keep M2EX on")
        expect(p4.extenderEnvironment["MFMTW_GARRISONS"] == "1", "state 4 must enable garrisons")
        expect(p4.extenderEnvironment["MFMTW_REPLENISH"] == "3", "state 4 must pass custom fast replenish")
    }

    private static func testModCompatibilityWarningWithoutSilentActivation() {
        let compat = ModCompatibilityReport(
            modDir: "/tmp/fake-mod",
            factionsCount: 38,
            culturesCount: 10,
            religionsCount: 14,
            unitsCount: 572,
            regionsCount: 224,
            geographyDbVersion: 0x22,
            detectedEopArtifacts: [],
            reasons: [],
            tier: .exceedsStockLimits
        )
        var s = LauncherSettings()
        s.launchMode = .mod
        s.m2exMode = false
        let planOff = EffectiveLaunchPlan.resolve(s.makeLaunchInput(hasActiveMod: true, modCompatibility: compat))
        expect(planOff.resolvedMode == .stockMod, "mod with M2EX off must resolve to stockMod")
        expect(!planOff.m2exMode && !planOff.needsExtender, "must NOT silently activate M2EX for extended mod")
        expect(!planOff.extendedLimits && !planOff.extendedRegions && !planOff.extendedFactions, "extended caps must stay off when M2EX off")
        expect(planOff.warnings.count == 1, "show one M2EX Mode warning when both compatibility checks apply")

        s.m2exMode = true
        let planOn = EffectiveLaunchPlan.resolve(s.makeLaunchInput(hasActiveMod: true, modCompatibility: compat))
        expect(planOn.extendedLimits && planOn.extendedRegions && planOn.extendedFactions, "M2EX on must enable needed cap extenders")
        expect(planOn.warnings.isEmpty, "no missing-M2EX warning when M2EX is on")
    }

    private static func testLegacyMigrationAndIdempotence() {
        let legacyJSON = """
        {
          "enableExtender": true,
          "autoGarrisons": true,
          "garrisonScope": "all",
          "replenishEnabled": true,
          "replenish": 3,
          "fixPikemen": false,
          "fixTwoHanders": false,
          "fixGunpowder": false,
          "improvedCampaignAI": false,
          "improvedBattleAI": false,
          "universalArmourUpgrades": false,
          "displayMode": "windowed"
        }
        """.data(using: .utf8)!
        let decoded = try! JSONDecoder().decode(LauncherSettings.self, from: legacyJSON)
        expect(decoded.settingsSchemaVersion == 3, "migration must bump schema to 3")
        expect(decoded.m2exMode == false, "migration must never infer m2exMode consent from enableExtender")
        expect(decoded.autoGarrisons == true && decoded.garrisonScope == .all, "unique extra must be preserved")
        expect(decoded.replenishEnabled == true && decoded.replenish == .fast, "replenish rate must be preserved")
        expect(decoded.displayMode == .windowed, "legacy explicit displayMode must be preserved")

        let reencoded = try! JSONEncoder().encode(decoded)
        let redecoded = try! JSONDecoder().decode(LauncherSettings.self, from: reencoded)
        expect(redecoded == decoded, "migration round-trip must be idempotent")
    }

    private static func testLegacyDisabledExtenderZerosDormantExtras() {
        let legacyJSON = """
        {
          "enableExtender": false,
          "autoGarrisons": true,
          "replenishEnabled": true,
          "ownedTerritoryVision": true,
          "unitHealthBars": true,
          "runByDefault": true,
          "battleSpeed12x": true,
          "cmdDragFormation": true,
          "dragRotateWithOption": true,
          "clearFormationMarkers": true,
          "disableBattleCutscenes": true,
          "unlimitedReinforcements": true,
          "wasdCamera": true,
          "expandedConsole": true,
          "fpsLimit": 60,
          "showFpsOverlay": true,
          "skipIntroMovies": true
        }
        """.data(using: .utf8)!
        let decoded = try! JSONDecoder().decode(LauncherSettings.self, from: legacyJSON)
        expect(decoded.m2exMode == false, "disabled legacy extender must migrate with m2exMode=false")
        let plan = EffectiveLaunchPlan.resolve(decoded.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
        expect(plan.isStockBaseGame, "dormant extras from disabled legacy extender must stay inactive")
        expect(plan.activeExtras.isEmpty, "zero dormant extras may activate")
    }

    private static func testRemovedOverlapsCannotVetoM2ex() {
        let legacyJSON = """
        {
          "enableExtender": true,
          "fixPikemen": false,
          "fixTwoHanders": false,
          "fixGunpowder": false,
          "improvedCampaignAI": false,
          "improvedBattleAI": false,
          "universalArmourUpgrades": false,
          "populationOnDisband": false,
          "easyNightFight": false,
          "improvedCamera": false,
          "campaignRotateCamera": false
        }
        """.data(using: .utf8)!
        var s = try! JSONDecoder().decode(LauncherSettings.self, from: legacyJSON)
        s.m2exMode = true
        let plan = EffectiveLaunchPlan.resolve(s.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
        for key in [
            "MFMTW_FIX_PIKEMEN", "MFMTW_FIX_TWO_HANDERS", "MFMTW_FIX_GUNPOWDER",
            "MFMTW_IMPROVED_CAMERA", "MFMTW_UNLOCK_ALL_FACTIONS",
            "MFMTW_CAMPAIGN_ROTATE_CAMERA",
            "MFMTW_IMPROVED_CAMPAIGN_AI", "MFMTW_IMPROVED_BATTLE_AI",
            "MFMTW_BATTLE_SPEED_12X", "MFMTW_CMD_DRAG"
        ] {
            expect(plan.extenderEnvironment[key] == "1", "stale legacy false must not veto \(key)")
        }
        expect(plan.extenderEnvironment["MFMTW_POP_ON_DISBAND"] == "0", "MFMTW_POP_ON_DISBAND must default to 0 in M2EX mode")
        expect(plan.extenderEnvironment["MFMTW_EASY_NIGHTFIGHT"] == "0", "MFMTW_EASY_NIGHTFIGHT must default to 0 in M2EX mode")
    }

    private static func testExtraToggleRoundTrip() {
        var s = LauncherSettings()
        s.m2exMode = true
        let baseline = EffectiveLaunchPlan.resolve(s.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
        s.autoGarrisons = true
        s.wasdCamera = true
        let withExtras = EffectiveLaunchPlan.resolve(s.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
        expect(withExtras.resolvedMode == .m2exWithExtras, "must switch to m2exWithExtras")
        s.autoGarrisons = false
        s.wasdCamera = false
        let restored = EffectiveLaunchPlan.resolve(s.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
        expect(restored == baseline, "turning extras back off must restore exact M2EX baseline")
    }

    private static func testRestoredFeatures() {
        expect(!LauncherSettings().groupArmyCards && !LauncherSettings().reshapeGroups
            && !LauncherSettings().disableAdoptionOffers && !LauncherSettings().showSessionTimer
            && !LauncherSettings().noHeavyFog && !LauncherSettings().unitKillCounts,
            "all must default to off")
        let cases: [(WritableKeyPath<LauncherSettings, Bool>, IroncrownExtra, String, String)] = [
            (\.groupArmyCards, .groupArmyCards, "groupArmyCards", "MFMTW_GROUP_ARMY_CARDS"),
            (\.reshapeGroups, .reshapeGroups, "reshapeGroups", "MFMTW_RESHAPE_GROUPS"),
            (\.disableAdoptionOffers, .disableAdoptionOffers, "disableAdoptionOffers", "MFMTW_NO_ADOPTION_OFFERS"),
            (\.showSessionTimer, .showSessionTimer, "showSessionTimer", "MFMTW_SESSION_TIMER"),
            (\.noHeavyFog, .noHeavyFog, "noHeavyFog", "MFMTW_NO_HEAVY_FOG"),
            (\.unitKillCounts, .unitKillCounts, "unitKillCounts", "MFMTW_UNIT_KILL_COUNTS"),
        ]
        for (path, extra, key, env) in cases {
            // Settings file written by the 0.4.1 app.
            var s = try! JSONDecoder().decode(
                LauncherSettings.self, from: Data("{\"settingsSchemaVersion\": 2, \"\(key)\": true}".utf8))
            expect(s[keyPath: path], "\(key) saved by 0.4.1 must be kept")
            let encoded = try! JSONEncoder().encode(s)
            expect(try! JSONDecoder().decode(LauncherSettings.self, from: encoded)[keyPath: path], "\(key) must round-trip")
            for m2ex in [false, true] {
                s.m2exMode = m2ex
                let plan = EffectiveLaunchPlan.resolve(s.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
                expect(plan.needsExtender && plan.activeExtras == [extra], "\(key) is an extra")
                for (_, _, _, other) in cases {
                    expect(plan.extenderEnvironment[other] == (other == env ? "1" : "0"), "\(key) must only set \(env)")
                }
            }
            let legacy = try! JSONDecoder().decode(
                LauncherSettings.self, from: Data("{\"enableExtender\": false, \"\(key)\": true}".utf8))
            expect(!legacy[keyPath: path], "\(key) must be off after migrating a disabled extender")
        }
    }

    private static func testSkipStartupOptionsTurnedOnOnce() {
        for json in [#"{"skipFeralLauncher": false}"#,
                     #"{"settingsSchemaVersion": 2, "skipFeralLauncher": false}"#,
                     #"{"settingsSchemaVersion": 2}"#] {
            let upgraded = try! JSONDecoder().decode(LauncherSettings.self, from: Data(json.utf8))
            expect(upgraded.skipFeralLauncher, "older settings must get skipFeralLauncher turned on: \(json)")
        }
        // Turned off after the upgrade: the choice must survive a restart.
        var s = LauncherSettings()
        s.skipFeralLauncher = false
        let reloaded = try! JSONDecoder().decode(LauncherSettings.self, from: try! JSONEncoder().encode(s))
        expect(!reloaded.skipFeralLauncher, "turning skipFeralLauncher off after the upgrade must be kept")
    }

    private static func testSavedWindowMode() {
        for mode in DisplayModeOption.allCases {
            for saved in [nil, false, true] as [Bool?] {
                var s = LauncherSettings()
                s.displayMode = mode
                s.unitHealthBars = true
                let plan = EffectiveLaunchPlan.resolve(
                    s.makeLaunchInput(hasActiveMod: false, modCompatibility: nil), savedFullscreen: saved)
                let windowed = mode == .windowed || (mode == .feralDefault && saved == false)
                expect(plan.extenderEnvironment["MFMTW_WINDOWED"] == (windowed ? "1" : "0"),
                       "cursor hooks: \(mode.rawValue) saved=\(String(describing: saved))")
            }
        }
        let plain = EffectiveLaunchPlan.resolve(
            LauncherSettings().makeLaunchInput(hasActiveMod: false, modCompatibility: nil), savedFullscreen: false)
        expect(!plain.needsExtender, "a saved windowed mode must not pull in the full extender")
    }

    private static func testViewportFixInEveryMode() {
        // The off switch was removed in 0.4.7: a saved "off" from an older version must be ignored.
        let saved = try! JSONDecoder().decode(
            LauncherSettings.self, from: Data(#"{"settingsSchemaVersion": 2, "viewportFix": false}"#.utf8))
        let savedPlan = EffectiveLaunchPlan.resolve(saved.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
        expect(savedPlan.extenderEnvironment == ["MFMTW_VIEWPORT_ONLY": "1", "MFMTW_ENHANCED_GRAPHICS": "0", "MFMTW_BLOOD_POOLS": "0"], "a saved off must not disable the viewport fix")
        var savedFull = saved
        savedFull.m2exMode = true
        let savedFullPlan = EffectiveLaunchPlan.resolve(savedFull.makeLaunchInput(hasActiveMod: false, modCompatibility: nil))
        expect(savedFullPlan.extenderEnvironment["MFMTW_VIEWPORT_FIX"] == "1", "a saved off must not disable the fix in M2EX Mode")

        for mode in DisplayModeOption.allCases {
            for hasMod in [false, true] {
                for m2ex in [false, true] {
                    for extra in [false, true] {
                        var s = LauncherSettings()
                        s.launchMode = hasMod ? .mod : .vanilla
                        s.displayMode = mode
                        s.m2exMode = m2ex
                        s.unitHealthBars = extra
                        let label = "\(mode.rawValue) mod=\(hasMod) m2ex=\(m2ex) extra=\(extra)"
                        let on = EffectiveLaunchPlan.resolve(s.makeLaunchInput(hasActiveMod: hasMod, modCompatibility: nil))
                        let full = m2ex || extra || mode == .windowed
                        expect(on.needsExtender == full, "the fix alone must not pull in the full extender: \(label)")
                        if full {
                            expect(on.extenderEnvironment["MFMTW_VIEWPORT_FIX"] == "1", "full extender must apply the fix: \(label)")
                            expect(on.extenderEnvironment["MFMTW_VIEWPORT_ONLY"] == nil, "full extender must not be viewport-only: \(label)")
                        } else {
                            expect(on.extenderEnvironment == ["MFMTW_VIEWPORT_ONLY": "1", "MFMTW_ENHANCED_GRAPHICS": "0", "MFMTW_BLOOD_POOLS": "0"], "must be viewport-only: \(label)")
                        }
                    }
                }
            }
        }
    }

    private static func testViewportFixReport() throws {
        let header = "=== Ironcrown Launch ===\n\(ViewportFixReport.requestedHeader)\n====\n"
        let status = { (s: String) in "noise [ironcrown-feral][viewport-fix] status=\(s) root=x guard=0/2\n" }
        expect(ViewportFixReport.parse(log: "") == .notRequested, "empty log")
        expect(ViewportFixReport.parse(log: "Viewport Fix: off\n" + status("off")) == .notRequested, "fix switched off")
        expect(ViewportFixReport.parse(log: header) == .notLoaded, "requested but silent")
        expect(ViewportFixReport.parse(log: header + status("ok")) == .applied, "applied")
        expect(ViewportFixReport.parse(log: header + status("partial")) == .backupOnly, "backup only")
        expect(ViewportFixReport.parse(log: header + status("failed")) == .failed, "failed")
        expect(ViewportFixReport.parse(log: header + status("unsupported")) == .failed, "unsupported build")
        expect(ViewportFixReport.parse(log: header + status("ok") + status("unsupported")) == .applied, "helper process must not mask success")
        expect(ViewportFixReport.applied.warning == nil && ViewportFixReport.notRequested.warning == nil, "no warning when all is well")
        for bad in [ViewportFixReport.backupOnly, .failed, .notLoaded] {
            expect(bad.warning != nil, "must warn: \(bad)")
        }

        let source = URL(fileURLWithPath: FileManager.default.currentDirectoryPath)
            .appendingPathComponent("feral-extender/src/hooks_viewport.cpp")
        let extenderSource = try String(contentsOf: source, encoding: .utf8)
        expect(extenderSource.contains(ViewportFixReport.statusPrefix),
               "extender and launcher must agree on the status line")

        let log = FileManager.default.temporaryDirectory.appendingPathComponent("ironcrown-viewport-\(UUID().uuidString).log")
        defer { try? FileManager.default.removeItem(at: log) }
        expect(ViewportFixReport.load(from: log) == .notRequested, "missing log")
        try header.write(to: log, atomically: true, encoding: .utf8)
        expect(ViewportFixReport.load(from: log) == .notRequested, "a game that is still starting must not warn")
        expect(ViewportFixReport.load(from: log, now: Date().addingTimeInterval(60)) == .notLoaded, "silent launch must warn")
    }

    private static func testBetaVersionOrdering() {
        let ordered = ["0.4.1", "0.4.2-beta.1", "0.4.2-beta.2", "0.4.2-beta.10", "0.4.2"].map { SemVer($0)! }
        for (older, newer) in zip(ordered, ordered.dropFirst()) {
            expect(older < newer && !(newer < older), "\(older) must sort before \(newer)")
        }
    }

    private static func testStaleVFSOverrideCleanup() throws {
        let tmp = FileManager.default.temporaryDirectory.appendingPathComponent("ironcrown-vfs-clean-\(UUID().uuidString)")
        try FileManager.default.createDirectory(at: tmp, withIntermediateDirectories: true)
        defer { try? FileManager.default.removeItem(at: tmp) }

        let prefsURL = tmp.appendingPathComponent("Preferences Data")
        let xml = """
        <?xml version="1.0" encoding="UTF-8"?>
        <registry>
            <key name="HKEY_CURRENT_USER">
                <key name="Software">
                    <key name="Original Developer">
                        <key name="Medieval II Total War">
                            <key name="Setup">
                                <value name="FullScreen" type="integer">1</value>
                                <value name="VFSConfigPrefsOverride" type="string">\(AppConstants.feralVFSOverrideFileName)</value>
                            </key>
                        </key>
                    </key>
                </key>
            </key>
        </registry>
        """
        try xml.write(to: prefsURL, atomically: true, encoding: .utf8)
        FeralPreferencesStore.clearStaleIroncrownVFSOverrideIfPresent(at: prefsURL)
        let after = try String(contentsOf: prefsURL, encoding: .utf8)
        expect(!after.contains("VFSConfigPrefsOverride"), "stale Ironcrown VFS override must be removed")
        expect(after.contains("FullScreen"), "unrelated native Feral preference must be preserved")
    }

    private static func testNoGhostUIReferences() throws {
        let viewURL = URL(fileURLWithPath: FileManager.default.currentDirectoryPath)
            .appendingPathComponent("app/IroncrownView.swift")
        guard FileManager.default.fileExists(atPath: viewURL.path) else { return }
        let src = try String(contentsOf: viewURL, encoding: .utf8)
        for forbidden in [
            "enableExtender", "extenderOffNotice", "M2EXModePreview",
            "fixPikemen", "fixTwoHanders", "fixGunpowder",
            "improvedCampaignAI", "improvedBattleAI",
            "universalArmourUpgrades", "populationOnDisband",
            "easyNightFight", "improvedCamera", "campaignRotateCamera",
            "battleSpeed12x", "cmdDragFormation",
            "Combat Fixes"
        ] {
            expect(!src.contains(forbidden), "ghost UI reference found in IroncrownView.swift: \(forbidden)")
        }
    }
}
