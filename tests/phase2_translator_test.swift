import CoreGraphics
import Foundation
import ImageIO

private func fail(_ message: String, file: StaticString = #file, line: UInt = #line) -> Never {
    fputs("FAIL [\(file):\(line)]: \(message)\n", stderr)
    exit(1)
}

private func expect(_ condition: @autoclosure () -> Bool, _ message: String, file: StaticString = #file, line: UInt = #line) {
    if !condition() {
        fail(message, file: file, line: line)
    }
}

private func findValueNode(named name: String, in doc: XMLDocument, keyPath: [String] = FeralPreferencesStore.setupKeyPath) -> XMLElement? {
    var cur = doc.rootElement()
    for segment in keyPath {
        cur = cur?.elements(forName: "key").first(where: { $0.attribute(forName: "name")?.stringValue == segment })
    }
    return cur?.elements(forName: "value").first(where: { $0.attribute(forName: "name")?.stringValue == name })
}

@main
struct Phase2TranslatorTests {
    static func main() throws {
        let fm = FileManager.default
        let tmp = fm.temporaryDirectory.appendingPathComponent("ironcrown-feral-phase2-tests-\(UUID().uuidString)", isDirectory: true)
        try fm.createDirectory(at: tmp, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: tmp) }

        try testPreferencesStore(in: tmp)
        try testSavedDisplayMode(in: tmp)
        testLaunchArgumentsBuilder()
        try testVFSConfigOverride(in: tmp)
        testCfgTranslator()
        try testModStager(in: tmp)
        try testAssetAndM2exSanitizers(in: tmp)
        try testPackReaderAndKeysCleanup(in: tmp)
        testSweepRepairs()
        testTsardomsRomeMonitors()
        testCompatibilityAnalyzer(in: tmp)
        try testPostStageDataIntegritySanitization(in: tmp)
        try testMapRwmPreservationAndAIContentDigest(in: tmp)
        try testCompatibleMapRwmAndOverlayFactionTgaDimensions(in: tmp)
        try testModAIOverrideMergeAndMoviesXml(in: tmp)
        try testConfigDiscoveryTraceClampAndGeographyDbIsolation(in: tmp)

        print("phase2_translator_test: all assertions passed")

        let args = CommandLine.arguments
        if let idx = args.firstIndex(of: "--check-real-mods"), idx + 1 < args.count {
            let modsRoot = URL(fileURLWithPath: args[idx + 1], isDirectory: true)
            try checkRealModsDryRun(modsRoot: modsRoot, scratchRoot: tmp)
            print("phase2_translator_test: real mods dry-run passed")
        }
    }

    private static func testTsardomsRomeMonitors() {
        let regions = """
        Rome_Province
        Rome
            papal_states
            Roman_Rebels
            219 217 227
            core_papal
            5
            4
            religions { catholic 100 }
        Smyrna_Region
            Smyrna
            aydin
            Greek_Rebels
            223 223 223
            coastal
            5
            1
            religions { orthodox 100 }
        """
        let settlements = FeralModStager.tsardomsSettlementNames(inRegions: regions)
        expect(settlements == ["rome", "smyrna"], "Tsardoms regions can have unindented settlement names")
        let script = """
        monitor_event CityRiots SettlementName Rome
            and not I_SettlementUnderSiege Rome
            historic_event papal_states_reemerge
        end_monitor
        """
        expect(FeralModStager.repairCampaignScriptText(script, settlements: settlements, factions: [], units: []) == script,
               "the Rome reemergence monitor must stay active")
    }

    private static func testPreferencesStore(in tmp: URL) throws {
        let prefsURL = tmp.appendingPathComponent("Preferences Data", isDirectory: false)
        try FeralPreferencesStore.applyLaunchPreferences(
            FeralLaunchPreferences(
                skipFeralLauncher: true,
                fullscreen: false,
                skipMovies: true,
                enableConsoleShell: true,
                vfsConfigOverrideFilename: "ironcrown-vfs-config.xml",
                gameSelected: 1
            ),
            at: prefsURL
        )

        let freshDoc = try XMLDocument(contentsOf: prefsURL, options: [])
        expect(freshDoc.rootElement()?.name == "registry", "root must be <registry>")
        expect(findValueNode(named: "GameOptionsDialogShown", in: freshDoc)?.stringValue == "1", "GameOptionsDialogShown=1")
        expect(findValueNode(named: "GameOptionsDialogShouldShow", in: freshDoc)?.stringValue == "0", "ShouldShow=0")
        expect(findValueNode(named: "GameOptionsDialogShouldShowBigPicture", in: freshDoc)?.stringValue == "0", "ShouldShowBigPicture=0")
        expect(findValueNode(named: "GameOptionsDialogForceDialog", in: freshDoc)?.stringValue == "0", "ForceDialog=0")
        let feralNetWarn = findValueNode(named: "DontShowFeralNetWarningAgain", in: freshDoc)
        expect(feralNetWarn?.stringValue == "1", "DontShowFeralNetWarningAgain=1 when skipFeralLauncher=true")
        expect(feralNetWarn?.attribute(forName: "type")?.stringValue == "integer", "DontShowFeralNetWarningAgain must have type=integer")
        expect(findValueNode(named: "FullScreen", in: freshDoc)?.stringValue == "0", "FullScreen=0")
        expect(findValueNode(named: "NoMovies", in: freshDoc)?.stringValue == "0", "NoMovies=0 so historic_event popup movies remain enabled")
        expect(findValueNode(named: "EnableConsoleShell", in: freshDoc)?.stringValue == "1", "EnableConsoleShell=1")
        expect(findValueNode(named: "DisableMouseGrab", in: freshDoc, keyPath: FeralPreferencesStore.macDozeConfigKeyPath)?.stringValue == "1", "DisableMouseGrab must be 1 in windowed mode")
        expect(findValueNode(named: "GameSelected", in: freshDoc)?.stringValue == "1", "GameSelected=1")
        let vfsNode = findValueNode(named: "VFSConfigPrefsOverride", in: freshDoc, keyPath: FeralPreferencesStore.setupKeyPath)
        expect(vfsNode?.stringValue == "ironcrown-vfs-config.xml", "VFSConfigPrefsOverride value mismatch under Setup")
        expect(vfsNode?.attribute(forName: "type")?.stringValue == "string", "VFSConfigPrefsOverride must have type=string")
        expect(findValueNode(named: "VFSConfigPrefsOverride", in: freshDoc, keyPath: FeralPreferencesStore.feralAppKeyPath) == nil, "VFSConfigPrefsOverride must NOT be created under Software\\Feral Interactive\\App")

        // Pre-seed unrelated key and update twice to verify preservation & one-time backup.
        let existingURL = tmp.appendingPathComponent("Existing Prefs", isDirectory: false)
        let existingXML = """
        <?xml version="1.0" encoding="UTF-8"?>
        <registry>
            <key name="HKEY_CURRENT_USER">
                <key name="Software">
                    <key name="MacDoze">
                        <key name="Config">
                            <value name="KeepMe" type="integer">42</value>
                        </key>
                    </key>
                    <key name="Feral Interactive">
                        <key name="App">
                            <value name="VFSConfigPrefsOverride" type="string">stale-vfs.xml</value>
                        </key>
                    </key>
                    <key name="Original Developer">
                        <key name="Medieval II Total War">
                            <key name="Setup">
                                <value name="VFSConfigPrefsOverride" type="string">stale-setup-vfs.xml</value>
                                <key name="VideoSettings">
                                    <value name="ShaderVersion" type="integer">2</value>
                                </key>
                            </key>
                        </key>
                    </key>
                </key>
            </key>
        </registry>
        """
        try existingXML.write(to: existingURL, atomically: true, encoding: .utf8)

        try FeralPreferencesStore.applyLaunchPreferences(
            FeralLaunchPreferences(
                skipFeralLauncher: false,
                fullscreen: true,
                skipMovies: false,
                enableConsoleShell: false,
                vfsConfigOverrideFilename: "ironcrown-vfs-config.xml",
                gameSelected: 1
            ),
            at: existingURL
        )
        let backupURL = existingURL.appendingPathExtension("ironcrown.bak")
        expect(!FileManager.default.fileExists(atPath: backupURL.path), "must NOT create .ironcrown.bak (no new backups rule)")
        let firstUpdateDoc = try XMLDocument(contentsOf: existingURL, options: [])
        expect(findValueNode(named: "DisableMouseGrab", in: firstUpdateDoc, keyPath: FeralPreferencesStore.macDozeConfigKeyPath)?.stringValue == "0", "DisableMouseGrab must be 0 in fullscreen mode")
        expect(findValueNode(named: "DontShowFeralNetWarningAgain", in: firstUpdateDoc) == nil, "DontShowFeralNetWarningAgain must remain unset when skipFeralLauncher=false")
        expect(findValueNode(named: "VFSConfigPrefsOverride", in: firstUpdateDoc, keyPath: FeralPreferencesStore.setupKeyPath)?.stringValue == "ironcrown-vfs-config.xml", "VFSConfigPrefsOverride must be updated under Setup")
        expect(findValueNode(named: "VFSConfigPrefsOverride", in: firstUpdateDoc, keyPath: FeralPreferencesStore.feralAppKeyPath) == nil, "stale VFSConfigPrefsOverride under Software\\Feral Interactive\\App must be removed")

        try FeralPreferencesStore.applyLaunchPreferences(
            FeralLaunchPreferences(
                skipFeralLauncher: true,
                fullscreen: true,
                skipMovies: false,
                enableConsoleShell: false,
                vfsConfigOverrideFilename: nil,
                gameSelected: 1
            ),
            at: existingURL
        )
        expect(!FileManager.default.fileExists(atPath: backupURL.path), ".ironcrown.bak must not be created")

        let updatedDoc = try XMLDocument(contentsOf: existingURL, options: [])
        let updatedText = try String(contentsOf: existingURL, encoding: .utf8)
        expect(updatedText.contains("KeepMe") && updatedText.contains("42"), "unrelated Software\\MacDoze\\Config key lost")
        expect(updatedText.contains("ShaderVersion"), "nested VideoSettings\\ShaderVersion key lost")
        expect(findValueNode(named: "FullScreen", in: updatedDoc)?.stringValue == "1", "FullScreen=1")
        expect(findValueNode(named: "DontShowFeralNetWarningAgain", in: updatedDoc)?.stringValue == "1", "DontShowFeralNetWarningAgain=1 after skipFeralLauncher=true")
        expect(findValueNode(named: "VFSConfigPrefsOverride", in: updatedDoc, keyPath: FeralPreferencesStore.setupKeyPath) == nil, "VFSConfigPrefsOverride under Setup must be removed when nil")
        expect(findValueNode(named: "VFSConfigPrefsOverride", in: updatedDoc, keyPath: FeralPreferencesStore.feralAppKeyPath) == nil, "VFSConfigPrefsOverride under Software\\Feral Interactive\\App must remain removed")

        // Verify preference cfg normalization restores event_movies=1, movies=1, and keyset=0 even when wasdCamera=true.
        let vfsLocal = tmp.appendingPathComponent("VFSLocalNorm", isDirectory: true)
        let modPrefDir = vfsLocal.appendingPathComponent("mods/The_Elder_Scrolls/preferences", isDirectory: true)
        try FileManager.default.createDirectory(at: modPrefDir, withIntermediateDirectories: true)
        let prefCfgURL = modPrefDir.appendingPathComponent("medieval2.preference.Test.cfg", isDirectory: false)
        try "[video]\nmovies = 0\nevent_movies = 0\n[controls]\nkeyset = 1\n".write(to: prefCfgURL, atomically: true, encoding: .utf8)
        let normPrefsURL = tmp.appendingPathComponent("PreferencesNormData", isDirectory: false)
        try FeralPreferencesStore.applyLaunchPreferences(
            FeralLaunchPreferences(
                skipFeralLauncher: true,
                fullscreen: false,
                skipMovies: true,
                enableConsoleShell: true,
                vfsConfigOverrideFilename: nil,
                gameSelected: 1,
                resetKeysetToClassic: true,
                enableEventMovies: true
            ),
            at: normPrefsURL,
            vfsLocalURL: vfsLocal
        )
        let rewrittenPref = try String(contentsOf: prefCfgURL, encoding: .utf8)
        expect(rewrittenPref.contains("movies = 1"), "movies=0 must be restored to 1")
        expect(rewrittenPref.contains("event_movies = 1"), "event_movies=0 must be restored to 1")
        expect(rewrittenPref.contains("keyset = 0"), "keyset=1 must be reset to 0 even with wasdCamera=true")
    }

    private static func testSavedDisplayMode(in tmp: URL) throws {
        let url = tmp.appendingPathComponent("Display Prefs", isDirectory: false)
        func write(_ setup: String) throws {
            try """
            <?xml version="1.0" encoding="UTF-8"?>
            <registry><key name="HKEY_CURRENT_USER"><key name="Software"><key name="Original Developer">
            <key name="Medieval II Total War"><key name="Setup">\(setup)</key></key></key></key></key></registry>
            """.write(to: url, atomically: true, encoding: .utf8)
        }
        func card(_ name: String, _ fullscreen: String) -> String {
            "<key name=\"\(name)\"><value name=\"FullScreen\" type=\"integer\"> \(fullscreen) </value></key>"
        }
        func saved() -> Bool? { FeralPreferencesStore.savedFullscreen(at: url) }
        let root = "<value name=\"FullScreen\" type=\"integer\">1</value>"
        func renderer(_ name: String) -> String { "<value name=\"CardRenderer\" type=\"string\">\(name)</value>" }

        expect(saved() == nil, "no file: unknown")
        try "<other/>".write(to: url, atomically: true, encoding: .utf8)
        expect(saved() == nil, "not a registry: unknown")
        try write("")
        expect(saved() == nil, "nothing stored: unknown")
        try write(root)
        expect(saved() == true, "stored under Setup")
        try write(root + card("Apple M2", "0"))
        expect(saved() == false, "the only graphics card wins over Setup")
        try write(root + card("Apple M2", "0") + card("Apple M4", "0"))
        expect(saved() == true, "several cards and none named: use Setup")
        try write(root + renderer("Apple M2 Max (Metal)") + card("Apple M2", "1") + card("Apple M2 Max", "0"))
        expect(saved() == false, "the longest matching card name wins")
        try write(root + renderer("Apple M22") + card("Apple M2", "0"))
        expect(saved() == true, "a card name must match whole words")
        try write(root + "<key name=\"VideoSettings\"><value name=\"ShaderVersion\" type=\"integer\">2</value></key>")
        expect(saved() == true, "other subkeys are not graphics cards")

        // Choosing a window mode has to reach the card's own setting, or the game ignores it.
        try write(root + renderer("Apple M2") + card("Apple M2", "1") + card("Apple M4", "1"))
        try FeralPreferencesStore.applyLaunchPreferences(
            FeralLaunchPreferences(skipFeralLauncher: true, fullscreen: false), at: url)
        let doc = try XMLDocument(contentsOf: url, options: [])
        let setup = FeralPreferencesStore.setupKeyPath
        func stored(_ path: [String]) -> String? {
            findValueNode(named: "FullScreen", in: doc, keyPath: path)?
                .stringValue?.trimmingCharacters(in: .whitespacesAndNewlines)
        }
        expect(stored(setup) == "0", "Setup must be updated")
        expect(stored(setup + ["Apple M2"]) == "0", "the card in use must be updated")
        expect(stored(setup + ["Apple M4"]) == "1", "other cards must be left alone")
        expect(saved() == false, "the choice must read back")
    }

    private static func testLaunchArgumentsBuilder() {
        let vanillaSkip = FeralPreferencesStore.buildLaunchArguments(
            .init(
                skipFeralLauncher: true,
                vfsModName: nil,
                translatedCfgRelativeVFSPath: nil,
                hasVanillaAIOverrides: false,
                skipIntroMovies: true,
                unlimitedReinforcements: false,
                extraArgs: ""
            )
        )
        expect(
            vanillaSkip == ["no-feral-options"],
            "vanilla skip args mismatch (intro movies now skipped selectively in dylib): \(vanillaSkip)"
        )
        expect(vanillaSkip.first?.hasPrefix("-") == false, "no-feral-options must have no leading dash")

        let vanillaCustom = FeralPreferencesStore.buildLaunchArguments(
            .init(
                skipFeralLauncher: false,
                vfsModName: nil,
                translatedCfgRelativeVFSPath: nil,
                hasVanillaAIOverrides: true,
                skipIntroMovies: false,
                unlimitedReinforcements: true,
                extraArgs: "  --custom 1  "
            )
        )
        expect(
            vanillaCustom == ["--io.file_first", "--game.unlimited_men_on_battlefield", "1", "--custom", "1"],
            "vanilla custom args mismatch: \(vanillaCustom)"
        )
        expect(!vanillaCustom.contains("--io.file_first=1"), "must not emit invalid --io.file_first=1")
        expect(!vanillaCustom.contains("no-feral-options"), "must not emit no-feral-options when skipFeralLauncher=false")

        let modArgs = FeralPreferencesStore.buildLaunchArguments(
            .init(
                skipFeralLauncher: true,
                vfsModName: "DaC_v5",
                translatedCfgRelativeVFSPath: "mods/DaC_v5/ironcrown-feral.cfg",
                hasVanillaAIOverrides: false,
                skipIntroMovies: true,
                unlimitedReinforcements: true,
                extraArgs: ""
            )
        )
        expect(
            modArgs == [
                "no-feral-options",
                "--features.mod=mods/DaC_v5",
                "--io.file_first",
                "@mods/DaC_v5/ironcrown-feral.cfg"
            ],
            "mod args mismatch (intro movies now skipped selectively in dylib): \(modArgs)"
        )

        let dedupArgs = FeralPreferencesStore.buildLaunchArguments(
            .init(
                skipFeralLauncher: true,
                vfsModName: nil,
                translatedCfgRelativeVFSPath: nil,
                hasVanillaAIOverrides: false,
                skipIntroMovies: false,
                unlimitedReinforcements: false,
                extraArgs: "no-feral-options"
            )
        )
        expect(dedupArgs == ["no-feral-options"], "must deduplicate bare no-feral-options: \(dedupArgs)")
    }

    private static func testVFSConfigOverride(in tmp: URL) throws {
        let baseURL = tmp.appendingPathComponent("stock-vfs-config.xml")
        let stock = """
        <?xml version="1.0" encoding="UTF-8"?>
        <vfs version="1.0">
            <group>
                <file src="${DozeAppInstall}\\override_data" dst="${AppResources}/override_data"/>
            </group>
            <group>
                <extension src=".bik" dst=".mov" platform="osx,ios"/>
            </group>
        </vfs>
        """
        try stock.write(to: baseURL, atomically: true, encoding: .utf8)

        let outURL = tmp.appendingPathComponent("ironcrown-vfs-config.xml")
        try FeralPreferencesStore.writeVFSConfigOverride(
            baseVFSConfigURL: baseURL,
            mappings: [
                .init(
                    srcWindowsPath: "${DozeAppInstall}\\mods\\The_Elder_Scrolls",
                    dstPosixPath: "/tmp/path with spaces & chars"
                )
            ],
            to: outURL
        )

        let parsed = try XMLDocument(contentsOf: outURL, options: [])
        let root = parsed.rootElement()
        expect(root?.name == "vfs", "VFS root must be <vfs>")
        let groups = root?.elements(forName: "group") ?? []
        expect(groups.count == 3, "expected 2 stock groups + 1 Ironcrown group")
        let addedFile = groups.last?.elements(forName: "file").first
        expect(addedFile?.attribute(forName: "src")?.stringValue == "${DozeAppInstall}\\mods\\The_Elder_Scrolls", "VFS src mismatch")
        expect(addedFile?.attribute(forName: "dst")?.stringValue == "/tmp/path with spaces & chars", "VFS dst XML round-trip mismatch")
    }

    private static func testCfgTranslator() {
        let cp1252Text = "; comment line\r\n[features]\r\nmod = mods\\The_Elder_Scrolls # comment\r\neditor = 1\r\n[log]\r\nto = mods\\Wrong_Mod\\log\\old.log.txt\r\nlevel = * error\r\n[audio]\r\nprovider = Miles Fast 2D Positional Audio\r\nmusic_vol = 0\r\n[io]\r\nfile_first = true\r\ndisable_file_cache = 1\r\nfiltered = paths\\foo\r\n[video]\r\nwindowed = 1\r\nborderless=windowed 1\r\nmovies = 0\r\nno_background_fmv = 0\r\nwidescreen = 1\r\n[multiplayer]\r\nplayable = 1\r\nfactions = 1\r\n[game]\r\nunlimited_men_on_battlefield = 0\r\nauto_management = 1\r\nunit_size = huge\r\n[misc]\r\nbypass_to_strategy_save = saves\\test.sav\r\n[misc]\r\nshow_hud_date = 1\r\nunit_size = large\r\n"

        let vfsName = FeralCfgTranslator.extractVFSModName(
            fromCfgText: cp1252Text,
            fallbackFolderName: "The_Elder_Scrolls (UP)"
        )
        expect(vfsName == "The_Elder_Scrolls", "expected extracted mod name The_Elder_Scrolls, got \(vfsName)")

        let badTraversal = FeralCfgTranslator.extractVFSModName(
            fromCfgText: "[features]\nmod = mods/../evil\n",
            fallbackFolderName: "Safe_Mod"
        )
        expect(badTraversal == "Safe_Mod", "path traversal should fall back to Safe_Mod")

        let resOn = FeralCfgTranslator.translate(
            cfgText: cp1252Text,
            options: .init(vfsModName: vfsName, skipIntroMovies: true, unlimitedReinforcements: true),
            detectedEncoding: "Windows-1252"
        )
        expect(!resOn.translatedText.contains("\r"), "must strip CR")
        expect(resOn.rewroteLogPath, "log path must be marked rewritten")
        expect(resOn.translatedText.contains("to = mods/The_Elder_Scrolls/logs/The_Elder_Scrolls.system.log.txt"), "normalized log path missing")
        expect(!resOn.translatedText.contains("mod = "), "features.mod should be stripped")
        expect(!resOn.translatedText.contains("file_first"), "io.file_first should be stripped")
        expect(!resOn.translatedText.contains("disable_file_cache"), "io.disable_file_cache should be stripped")
        expect(resOn.strippedKeys.contains("io.disable_file_cache"), "strippedKeys must include io.disable_file_cache")
        expect(resOn.translatedText.contains("filtered = paths/foo"), "backslash path must become forward slash")
        expect(!resOn.translatedText.contains("Miles Fast"), "audio.provider should be stripped")
        expect(!resOn.translatedText.contains("music_vol"), "audio.music_vol should be stripped")
        expect(resOn.strippedKeys.contains("audio.music_vol"), "strippedKeys must include audio.music_vol")
        expect(!resOn.translatedText.contains("borderless"), "borderless=windowed 1 should be stripped")
        expect(!resOn.translatedText.contains("windowed ="), "video.windowed should be stripped")
        expect(!resOn.translatedText.contains("\nmovies ="), "video.movies should be stripped")
        expect(!resOn.translatedText.contains("playable ="), "multiplayer.playable should be stripped")
        expect(!resOn.translatedText.contains("factions ="), "multiplayer.factions should be stripped")
        expect(!resOn.translatedText.contains("auto_management"), "game.auto_management should be stripped")
        expect(resOn.strippedKeys.contains("multiplayer.playable"), "strippedKeys must include multiplayer.playable")
        expect(resOn.strippedKeys.contains("multiplayer.factions"), "strippedKeys must include multiplayer.factions")
        expect(resOn.strippedKeys.contains("game.auto_management"), "strippedKeys must include game.auto_management")
        expect(!resOn.translatedText.contains("bypass_to_strategy_save"), "misc.bypass_to_strategy_save should be stripped")
        expect(resOn.strippedKeys.contains("misc.bypass_to_strategy_save"), "strippedKeys must include misc.bypass_to_strategy_save")
        expect(resOn.translatedText.contains("no_background_fmv = 1"), "no_background_fmv=1 must be set when skipIntroMovies=true")
        expect(resOn.translatedText.contains("unlimited_men_on_battlefield = 1"), "unlimited_men_on_battlefield=1 must be set")

        // Verify duplicate key & duplicate [misc] deduplication + forcing unlimited_men = 0 when OFF
        let cfgWithUnlimitedOn = cp1252Text.replacingOccurrences(
            of: "unlimited_men_on_battlefield = 0",
            with: "unlimited_men_on_battlefield = 1"
        )
        let resOff = FeralCfgTranslator.translate(
            cfgText: cfgWithUnlimitedOn,
            options: .init(vfsModName: vfsName, skipIntroMovies: false, unlimitedReinforcements: false),
            detectedEncoding: "Windows-1252"
        )
        expect(resOff.translatedText.contains("unlimited_men_on_battlefield = 1"), "must preserve mod's unlimited_men_on_battlefield=1 when toggle OFF")
        let miscHeaders = resOff.translatedText.components(separatedBy: "[misc]").count - 1
        expect(miscHeaders == 1, "duplicate [misc] sections should coalesce into one, got \(miscHeaders)")

        // Test CP-1252 decoding explicitly with byte 0x96 (en-dash) and 0xE9 (é)
        let bytes = Data([0x23, 0x20, 0x96, 0xE9, 0x0D, 0x0A, 0x5B, 0x67, 0x61, 0x6D, 0x65, 0x5D, 0x0D, 0x0A])
        let decoded = FeralCfgTranslator.decodeTextLossy(bytes)
        expect(decoded.encodingName == "Windows-1252", "expected Windows-1252 fallback, got \(decoded.encodingName)")
    }

    private static func testModStager(in tmp: URL) throws {
        let fm = FileManager.default
        let modDir = tmp.appendingPathComponent("TestMod", isDirectory: true)
        let updDir = tmp.appendingPathComponent("TestUpdate", isDirectory: true)
        let stagedRoot = tmp.appendingPathComponent("staged-mods", isDirectory: true)
        let savesRoot = tmp.appendingPathComponent("saves", isDirectory: true)
        let aiSrcDir = tmp.appendingPathComponent("ai-src", isDirectory: true)

        try fm.createDirectory(at: modDir.appendingPathComponent("data/text"), withIntermediateDirectories: true)
        try fm.createDirectory(at: modDir.appendingPathComponent("data/world/maps/base"), withIntermediateDirectories: true)
        try fm.createDirectory(at: modDir.appendingPathComponent("data/fmv/event"), withIntermediateDirectories: true)
        try fm.createDirectory(at: modDir.appendingPathComponent("data/models_unit"), withIntermediateDirectories: true)
        try fm.createDirectory(at: modDir.appendingPathComponent("saves"), withIntermediateDirectories: true)
        try fm.createDirectory(at: modDir.appendingPathComponent("preferences"), withIntermediateDirectories: true)
        try fm.createDirectory(at: updDir.appendingPathComponent("data/text"), withIntermediateDirectories: true)
        try fm.createDirectory(at: aiSrcDir, withIntermediateDirectories: true)

        try "[features]\nmod = mods/CanonicalMod\n[io]\nfile_first = 1\n".write(
            to: modDir.appendingPathComponent("TestMod.cfg"),
            atomically: true,
            encoding: .utf8
        )
        try "orig txt".write(to: modDir.appendingPathComponent("data/text/export_VnVs.txt"), atomically: true, encoding: .utf8)
        try "upd txt".write(to: updDir.appendingPathComponent("data/text/export_VnVs.txt"), atomically: true, encoding: .utf8)
        try Data([1, 2, 3]).write(to: modDir.appendingPathComponent("data/text/export_VnVs.txt.strings.bin"))
        try Data([4, 5, 6]).write(to: modDir.appendingPathComponent("data/text/building_battle.txt.strings.bin"))
        try Data([7, 8, 9]).write(to: modDir.appendingPathComponent("data/world/maps/base/map.rwm"))
        try Data([0]).write(to: modDir.appendingPathComponent("data/fmv/event/intro.bik"))
        try Data([0]).write(to: modDir.appendingPathComponent("data/models_unit/knight.mesh"))
        try "SAVE1".write(to: modDir.appendingPathComponent("saves/Turn1.sav"), atomically: true, encoding: .utf8)
        try "KEYS1".write(to: modDir.appendingPathComponent("preferences/keys.dat"), atomically: true, encoding: .utf8)

        let aiCamp = aiSrcDir.appendingPathComponent("descr_campaign_ai_db_improved.xml")
        let aiForm = aiSrcDir.appendingPathComponent("descr_formations_ai_improved.txt")
        let aiPath = aiSrcDir.appendingPathComponent("descr_pathfinding_improved.txt")
        try "<ai/>".write(to: aiCamp, atomically: true, encoding: .utf8)
        try "form".write(to: aiForm, atomically: true, encoding: .utf8)
        try "path".write(to: aiPath, atomically: true, encoding: .utf8)

        // Vanilla AI override test
        let vanillaAIDir = tmp.appendingPathComponent("staged-ai", isDirectory: true)
        let vanillaMappings = try FeralModStager.stageVanillaAIOverrides(
            campaignAIXML: aiCamp,
            formationsAITxt: aiForm,
            pathfindingTxt: aiPath,
            destDir: vanillaAIDir
        )
        expect(vanillaMappings.count == 3, "expected 3 vanilla AI VFS mappings")
        expect(vanillaMappings[0].srcWindowsPath == "${DozeAppInstall}\\data\\descr_campaign_ai_db.xml", "unexpected vanilla AI src")

        let fmvCacheDir = tmp.appendingPathComponent("fmv-cache", isDirectory: true)
        try fm.createDirectory(at: modDir.appendingPathComponent("data/menu"), withIntermediateDirectories: true)
        try "<texture>textures\\gigversion.tga\r\n".write(
            to: modDir.appendingPathComponent("data/menu/mtw2.lnt"),
            atomically: true,
            encoding: .utf8
        )

        let res1 = try FeralModStager.stageMod(
            modDir: modDir,
            cfgFileName: "TestMod.cfg",
            updateDir: updDir,
            stageKey: "TestMod_Stage",
            saveSlotKey: "TestMod_Saves",
            skipIntroMovies: true,
            unlimitedReinforcements: true,
            campaignAIXML: aiCamp,
            formationsAITxt: aiForm,
            pathfindingTxt: aiPath,
            stagedModsRoot: stagedRoot,
            savesRoot: savesRoot,
            fmvCacheDir: fmvCacheDir
        )
        expect(res1.rebuiltCaches, "initial stage must rebuild caches")
        expect(res1.vfsModName == "CanonicalMod", "expected CanonicalMod, got \(res1.vfsModName)")
        expect(res1.omittedStringsBinCount == 1, "paired .strings.bin should be omitted")
        expect(res1.preservedOrphanStringsBinCount == 1, "orphan .strings.bin must be preserved")
        expect(res1.omittedMapRwmCount == 1, "source map.rwm should be omitted")
        expect(res1.bikWithoutMovCount == 1, "should count 1 .bik without .mov")
        let stagedLnt = try String(contentsOf: res1.stageDir.appendingPathComponent("data/menu/mtw2.lnt"), encoding: .utf8)
        expect(stagedLnt.contains("textures/gigversion.tga") && !stagedLnt.contains("\\"), "mtw2.lnt backslashes must be normalized to forward slashes")
        expect(res1.appliedCampaignAI && res1.appliedBattleAI, "AI overrides must be marked applied")

        let pairedBin = res1.stageDir.appendingPathComponent("data/text/export_VnVs.txt.strings.bin")
        let orphanBin = res1.stageDir.appendingPathComponent("data/text/building_battle.txt.strings.bin")
        let txtLink = res1.stageDir.appendingPathComponent("data/text/export_VnVs.txt")
        let rwmPath = res1.stageDir.appendingPathComponent("data/world/maps/base/map.rwm")
        let resolvedTxt = try String(contentsOf: txtLink, encoding: .utf8)
        expect(!fm.fileExists(atPath: pairedBin.path), "paired .strings.bin must not exist in fresh stage")
        expect(fm.fileExists(atPath: orphanBin.path), "orphan .strings.bin must exist in stage")
        expect(resolvedTxt == "upd txt", "update overlay should win for export_VnVs.txt")
        expect(!fm.fileExists(atPath: rwmPath.path), "source map.rwm must not exist in fresh stage")
        expect(fm.fileExists(atPath: res1.stageDir.appendingPathComponent("data/descr_campaign_ai_db.xml").path), "campaign AI override missing")
        expect(fm.fileExists(atPath: res1.savesDir.appendingPathComponent("Turn1.sav").path), "Turn1.sav should be seeded into isolated saves")
        expect(!fm.fileExists(atPath: res1.stageDir.appendingPathComponent("preferences/keys.dat").path), "mod-bundled preferences/keys.dat must be omitted from stage")

        // Simulate the game generating map.rwm & custom prefs & save inside stage, then re-stage with unchanged fingerprint.
        try Data([9, 9]).write(to: rwmPath)
        try "USER_PREF".write(to: res1.stageDir.appendingPathComponent("preferences/user.cfg"), atomically: true, encoding: .utf8)
        let res2 = try FeralModStager.stageMod(
            modDir: modDir,
            cfgFileName: "TestMod.cfg",
            updateDir: updDir,
            stageKey: "TestMod_Stage",
            saveSlotKey: "TestMod_Saves",
            skipIntroMovies: false,
            unlimitedReinforcements: true,
            campaignAIXML: aiCamp,
            formationsAITxt: aiForm,
            pathfindingTxt: aiPath,
            stagedModsRoot: stagedRoot,
            savesRoot: savesRoot
        )
        expect(!res2.rebuiltCaches, "second stage with same fingerprint must NOT rebuild caches")
        expect(fm.fileExists(atPath: rwmPath.path), "game-generated map.rwm must be preserved on unchanged launch")
        expect(fm.fileExists(atPath: modDir.appendingPathComponent("preferences/user.cfg").path) == false, "modDir must remain untouched")

        // Force cache rebuild -> game-generated map.rwm cleared, saves & user preferences preserved!
        _ = FeralModStager.clearModStageCache(stageKey: "TestMod_Stage", stagedModsRoot: stagedRoot)
        let res3 = try FeralModStager.stageMod(
            modDir: modDir,
            cfgFileName: "TestMod.cfg",
            updateDir: updDir,
            stageKey: "TestMod_Stage",
            saveSlotKey: "TestMod_Saves",
            skipIntroMovies: false,
            unlimitedReinforcements: true,
            campaignAIXML: aiCamp,
            formationsAITxt: aiForm,
            pathfindingTxt: aiPath,
            stagedModsRoot: stagedRoot,
            savesRoot: savesRoot
        )
        expect(res3.rebuiltCaches, "after clearModStageCache, stageMod must rebuild caches")
        expect(!fm.fileExists(atPath: rwmPath.path), "stale map.rwm must be cleared on rebuild")
        expect(fm.fileExists(atPath: res3.savesDir.appendingPathComponent("Turn1.sav").path), "saves must survive cache rebuild")
        expect(fm.fileExists(atPath: res3.stageDir.appendingPathComponent("preferences/user.cfg").path), "user preferences in stage must survive rebuild")
    }

    private static func readLeUInt32(_ data: Data, offset: Int) -> UInt32 {
        return UInt32(data[offset])
            | (UInt32(data[offset + 1]) << 8)
            | (UInt32(data[offset + 2]) << 16)
            | (UInt32(data[offset + 3]) << 24)
    }

    private static func hasActiveLine(_ text: String, matching predicate: (String) -> Bool) -> Bool {
        for line in text.replacingOccurrences(of: "\r\n", with: "\n").components(separatedBy: "\n") {
            let code = line.split(separator: ";", maxSplits: 1, omittingEmptySubsequences: false).first.map(String.init) ?? line
            let trimmed = code.trimmingCharacters(in: .whitespaces).lowercased()
            if !trimmed.isEmpty && predicate(trimmed) {
                return true
            }
        }
        return false
    }

    private static func testAssetAndM2exSanitizers(in tmp: URL) throws {
        let fm = FileManager.default
        let modDir = tmp.appendingPathComponent("SanitizeMod", isDirectory: true)
        let stagedRoot = tmp.appendingPathComponent("sanitize-staged", isDirectory: true)
        let savesRoot = tmp.appendingPathComponent("sanitize-saves", isDirectory: true)

        try fm.createDirectory(at: modDir.appendingPathComponent("data/models_strat/textures"), withIntermediateDirectories: true)
        try fm.createDirectory(at: modDir.appendingPathComponent("data/models_strat/resources/textures"), withIntermediateDirectories: true)
        try fm.createDirectory(at: modDir.appendingPathComponent("data/world/maps/base"), withIntermediateDirectories: true)
        try fm.createDirectory(at: modDir.appendingPathComponent("data/world/maps/campaign/imperial_campaign"), withIntermediateDirectories: true)
        try fm.createDirectory(at: modDir.appendingPathComponent("data/unit_models"), withIntermediateDirectories: true)
        try fm.createDirectory(at: modDir.appendingPathComponent("data/sounds"), withIntermediateDirectories: true)

        try "[features]\nmod = mods/SanitizeMod\n[io]\nfile_first = 1\ndisable_file_cache = 1\n".write(
            to: modDir.appendingPathComponent("SanitizeMod.cfg"),
            atomically: true,
            encoding: .utf8
        )

        // 1. 0-byte .dds
        try Data().write(to: modDir.appendingPathComponent("data/models_strat/textures/empty.tga.dds"))

        // 2. DDS with dwSize = 24 and missing DDSD flags (0x80000), plus normal M2TW DDS (dwSize=124, dwFlags=0x81006)
        var badDds = Data(repeating: 0, count: 136)
        badDds[0] = 0x44; badDds[1] = 0x44; badDds[2] = 0x53; badDds[3] = 0x20
        badDds[4] = 24
        badDds[10] = 0x08 // 0x00080000 (DDSD_LINEARSIZE only)
        let srcBadDds = modDir.appendingPathComponent("data/models_strat/textures/badsize.tga.dds")
        try badDds.write(to: srcBadDds)

        var badFlagsOnlyDds = Data(repeating: 0, count: 136)
        badFlagsOnlyDds[0] = 0x44; badFlagsOnlyDds[1] = 0x44; badFlagsOnlyDds[2] = 0x53; badFlagsOnlyDds[3] = 0x20
        badFlagsOnlyDds[4] = 124
        badFlagsOnlyDds[10] = 0x08 // dwFlags = 0x80000 only
        try badFlagsOnlyDds.write(to: modDir.appendingPathComponent("data/models_strat/textures/badflags.tga.dds"))

        var validDds = Data(repeating: 0, count: 136)
        validDds[0] = 0x44; validDds[1] = 0x44; validDds[2] = 0x53; validDds[3] = 0x20
        validDds[4] = 124
        validDds[8] = 0x06; validDds[9] = 0x10; validDds[10] = 0x08 // 0x81006
        try validDds.write(to: modDir.appendingPathComponent("data/models_strat/textures/valid.tga.dds"))

        // 3. Valid uncompressed 2x2 24-bit TGA misnamed .tga.dds (standalone, valid sibling, and corrupted 0B sibling fallback)
        var rawTga = Data(repeating: 0, count: 18 + 12)
        rawTga[2] = 2; rawTga[12] = 2; rawTga[14] = 2; rawTga[16] = 24
        try rawTga.write(to: modDir.appendingPathComponent("data/models_strat/resources/textures/rawtga.tga.dds"))
        try rawTga.write(to: modDir.appendingPathComponent("data/models_strat/resources/textures/with_valid_sib.tga"))
        try rawTga.write(to: modDir.appendingPathComponent("data/models_strat/resources/textures/with_valid_sib.tga.dds"))
        try Data().write(to: modDir.appendingPathComponent("data/models_strat/resources/textures/with_bad_sib.tga"))
        try rawTga.write(to: modDir.appendingPathComponent("data/models_strat/resources/textures/with_bad_sib.tga.dds"))

        // 3b. 0-byte .cas, orphan vs paired .idx/.dat in data/sounds/, and battle_models.modeldb count mismatch
        try Data().write(to: modDir.appendingPathComponent("data/models_strat/empty_model.cas"))
        try Data([0x01, 0x02]).write(to: modDir.appendingPathComponent("data/models_strat/valid_model.cas"))
        try Data([0xAA]).write(to: modDir.appendingPathComponent("data/sounds/orphan_sfx.idx"))
        try Data([0xBB]).write(to: modDir.appendingPathComponent("data/sounds/Voice1.idx"))
        try Data([0xCC]).write(to: modDir.appendingPathComponent("data/sounds/Voice1.dat"))
        let modelDbText = """
        22 serialization::archive 4 0 8 0 0 99 0
        5 blank 0 0 0 1
        10 test_alpha
        1.0 4
        11 unit_models/alpha.mesh
        12 unit_models/alpha.texture
        9 test_beta
        1.0 4
        20 unit_models/beta.mesh
        \r
        """
        try modelDbText.write(to: modDir.appendingPathComponent("data/unit_models/battle_models.modeldb"), atomically: true, encoding: .utf8)

        // 4. 32-bit RLE 2x2 TGA -> uncompressed 24-bit TGA (all 8 base map data TGAs, while water_surface.tga keeps 32-bit)
        var rleTga = Data(repeating: 0, count: 18)
        rleTga[2] = 10; rleTga[12] = 2; rleTga[14] = 2; rleTga[16] = 32; rleTga[17] = 0x28
        rleTga.append(contentsOf: [0x81, 10, 20, 30, 255, 0x01, 40, 50, 60, 0, 70, 80, 90, 128])
        for name in ["map_regions.tga", "map_climates.tga", "map_trade_routes.tga", "map_roughness.tga", "map_fog.tga", "water_surface.tga"] {
            try rleTga.write(to: modDir.appendingPathComponent("data/world/maps/base/\(name)"))
        }

        // 4b. 0-byte .tga, 8BPS PSD misnamed .tga, and real 2x1 PNG misnamed .tga
        try Data().write(to: modDir.appendingPathComponent("data/models_strat/textures/empty_tex.tga"))
        var fakePsd = Data("8BPS".utf8)
        fakePsd.append(Data(repeating: 0, count: 32))
        try fakePsd.write(to: modDir.appendingPathComponent("data/models_strat/textures/fake_psd.tga"))

        // Build a 2x1 RGBA PNG: pixel (0,0) red opaque (255,0,0,255), pixel (1,0) green semi-alpha
        let pngPixels: [UInt8] = [255, 0, 0, 255, 0, 255, 0, 255]
        let pngData: Data = {
            let cs = CGColorSpaceCreateDeviceRGB()
            var mutableData: Data? = nil
            pngPixels.withUnsafeBytes { raw in
                if let ctx = CGContext(
                    data: UnsafeMutableRawPointer(mutating: raw.baseAddress),
                    width: 2,
                    height: 1,
                    bitsPerComponent: 8,
                    bytesPerRow: 8,
                    space: cs,
                    bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue | CGBitmapInfo.byteOrder32Big.rawValue
                ),
                   let img = ctx.makeImage(),
                   let cfOut = CFDataCreateMutable(nil, 0),
                   let dst = CGImageDestinationCreateWithData(cfOut, "public.png" as CFString, 1, nil) {
                    CGImageDestinationAddImage(dst, img, nil)
                    if CGImageDestinationFinalize(dst) {
                        mutableData = cfOut as Data
                    }
                }
            }
            return mutableData ?? Data()
        }()
        expect(pngData.starts(with: [0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A]), "synthetic test PNG generation failed")
        try pngData.write(to: modDir.appendingPathComponent("data/models_strat/textures/png_as_tga.tga"))

        // 5. Data-root M2EX/typo files + campaign_ai_db_ex fallback + descr_strat
        try "cultivated_low a_highland_fertility_low_winter.tga.tga\n".write(
            to: modDir.appendingPathComponent("data/descr_aerial_map_ground_types.txt"),
            atomically: true,
            encoding: .utf8
        )
        try "font tnr times.ttf 20 kerned\nfont customfoo myfont.ttf 14\n".write(
            to: modDir.appendingPathComponent("data/descr_font_db.txt"),
            atomically: true,
            encoding: .utf8
        )
        try "<ai_ex/>\n".write(
            to: modDir.appendingPathComponent("data/descr_campaign_ai_db_ex.xml"),
            atomically: true,
            encoding: .utf8
        )
        try "faction testf\ncan_homeless yes ; keep\n".write(
            to: modDir.appendingPathComponent("data/descr_sm_factions.txt"),
            atomically: true,
            encoding: .utf8
        )
        try "building testb\n{\n  no_destroy\n}\n".write(
            to: modDir.appendingPathComponent("data/export_descr_buildings.txt"),
            atomically: true,
            encoding: .utf8
        )
        try "infantry\n{\n  min_width 1.0\n  max_width 3.0\n}\n".write(
            to: modDir.appendingPathComponent("data/descr_pathfinding.txt"),
            atomically: true,
            encoding: .utf8
        )
        try "type Unit A\nattributes       sea_faring_unit, berserkers, incendiary, command\narmour_ug_models  padded leather_jerkin mail\ntype Unit B\nattributes       berserkers\n".write(
            to: modDir.appendingPathComponent("data/export_descr_unit.txt"),
            atomically: true,
            encoding: .utf8
        )
        try "campaign imperial_campaign\nturns_per_year 12\nseasons summer summer winter\n".write(
            to: modDir.appendingPathComponent("data/world/maps/campaign/imperial_campaign/descr_strat.txt"),
            atomically: true,
            encoding: .utf8
        )

        let res = try FeralModStager.stageMod(
            modDir: modDir,
            cfgFileName: "SanitizeMod.cfg",
            updateDir: nil,
            stageKey: "SanitizeMod",
            saveSlotKey: "SanitizeMod",
            skipIntroMovies: true,
            unlimitedReinforcements: true,
            campaignAIXML: nil,
            formationsAITxt: nil,
            pathfindingTxt: nil,
            stagedModsRoot: stagedRoot,
            savesRoot: savesRoot
        )

        expect(!fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/models_strat/textures/empty.tga.dds").path), "0-byte dds must be omitted")

        let stagedBadDds = try Data(contentsOf: res.stageDir.appendingPathComponent("data/models_strat/textures/badsize.tga.dds"))
        expect(readLeUInt32(stagedBadDds, offset: 4) == 124, "staged badsize.tga.dds must have dwSize=124")
        expect((readLeUInt32(stagedBadDds, offset: 8) & 0x1007) == 0x1007, "staged badsize.tga.dds must repair dwFlags")
        let origBadDds = try Data(contentsOf: srcBadDds)
        expect(readLeUInt32(origBadDds, offset: 4) == 24, "original source badsize.tga.dds must remain untouched")
        let stagedBadFlags = try Data(contentsOf: res.stageDir.appendingPathComponent("data/models_strat/textures/badflags.tga.dds"))
        expect((readLeUInt32(stagedBadFlags, offset: 8) & 0x1007) == 0x1007, "staged badflags.tga.dds must repair dwFlags=0x80000")
        let validDest = res.stageDir.appendingPathComponent("data/models_strat/textures/valid.tga.dds")
        expect((try? fm.destinationOfSymbolicLink(atPath: validDest.path)) != nil, "valid 0x81006 DDS must remain symlinked")

        expect(fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/models_strat/resources/textures/rawtga.tga").path), "raw TGA misnamed .tga.dds must be exposed as .tga")
        expect(!fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/models_strat/resources/textures/rawtga.tga.dds").path), "broken rawtga.tga.dds must be omitted")
        expect((try? fm.destinationOfSymbolicLink(atPath: res.stageDir.appendingPathComponent("data/models_strat/resources/textures/with_valid_sib.tga").path))?.hasSuffix("with_valid_sib.tga") == true, "valid sibling .tga must take precedence over .tga.dds")
        expect(fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/models_strat/resources/textures/with_bad_sib.tga").path), "corrupt 0B sibling .tga must be replaced by unwrapped .tga.dds")
        expect(!fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/models_strat/resources/textures/with_bad_sib.tga.dds").path), "broken with_bad_sib.tga.dds must be omitted")

        expect(!fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/models_strat/empty_model.cas").path), "0-byte .cas must be omitted")
        expect(fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/models_strat/valid_model.cas").path), "non-empty .cas must be staged")
        expect(!fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/sounds/orphan_sfx.idx").path), "orphan .idx without .dat must be omitted")
        expect(fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/sounds/Voice1.idx").path), "paired .idx with matching .dat must be kept")
        expect(fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/sounds/Voice1.dat").path), "paired .dat must be kept")
        let stagedModelDb = try String(contentsOf: res.stageDir.appendingPathComponent("data/unit_models/battle_models.modeldb"), encoding: .utf8)
        let modelDbHdrToks = stagedModelDb.components(separatedBy: .newlines).first?.split(whereSeparator: { $0.isWhitespace }) ?? []
        expect(modelDbHdrToks.count >= 8 && modelDbHdrToks[7] == "99", "battle_models.modeldb must be staged untouched (declared count stays 99), got \(modelDbHdrToks)")
        let sourceModelDb = try Data(contentsOf: modDir.appendingPathComponent("data/unit_models/battle_models.modeldb"))
        let stagedModelDbData = try Data(contentsOf: res.stageDir.appendingPathComponent("data/unit_models/battle_models.modeldb"))
        expect(sourceModelDb == stagedModelDbData, "battle_models.modeldb must be byte-identical to the mod's file")

        let expectedBgr: [UInt8] = [10, 20, 30, 10, 20, 30, 40, 50, 60, 70, 80, 90]
        for name in ["map_regions.tga", "map_climates.tga", "map_trade_routes.tga", "map_roughness.tga", "map_fog.tga"] {
            let stagedMap = try Data(contentsOf: res.stageDir.appendingPathComponent("data/world/maps/base/\(name)"))
            expect(stagedMap.count == 30 && stagedMap[2] == 2 && stagedMap[16] == 24 && stagedMap[17] == 0x20, "converted \(name) header mismatch")
            expect(Array(stagedMap[18..<30]) == expectedBgr, "converted \(name) BGR pixels mismatch")
        }
        let stagedWater = res.stageDir.appendingPathComponent("data/world/maps/base/water_surface.tga")
        expect((try? fm.destinationOfSymbolicLink(atPath: stagedWater.path)) != nil, "water_surface.tga must stay symlinked (preserve alpha)")

        expect(!fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/models_strat/textures/empty_tex.tga").path), "0-byte .tga must be omitted")
        expect(!fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/models_strat/textures/fake_psd.tga").path), "8BPS PSD misnamed .tga must be omitted")
        let stagedPngTga = try Data(contentsOf: res.stageDir.appendingPathComponent("data/models_strat/textures/png_as_tga.tga"))
        expect(stagedPngTga.count == 18 + 8 && stagedPngTga[2] == 2 && stagedPngTga[12] == 2 && stagedPngTga[14] == 1 && stagedPngTga[16] == 32 && stagedPngTga[17] == 0x28, "PNG-as-TGA converted header mismatch")
        expect(Array(stagedPngTga[18..<26]) == [0, 0, 255, 255, 0, 255, 0, 255], "PNG-as-TGA BGRA pixel mismatch")

        let stagedGround = try String(contentsOf: res.stageDir.appendingPathComponent("data/descr_aerial_map_ground_types.txt"), encoding: .utf8)
        expect(!stagedGround.contains(".tga.tga") && stagedGround.contains("a_highland_fertility_low_winter.tga"), ".tga.tga typo must be fixed")
        expect(stagedGround.contains("\r\n") && !stagedGround.replacingOccurrences(of: "\r\n", with: "").contains("\n"), "staged descr_aerial_map_ground_types.txt must use CRLF line endings")

        // Verify LF-only descr_aerial_map_ground_types.txt without .tga.tga also gets converted to CRLF
        let lfOnlyDir = tmp.appendingPathComponent("LfOnlyMod", isDirectory: true)
        try fm.createDirectory(at: lfOnlyDir.appendingPathComponent("data"), withIntermediateDirectories: true)
        try "[features]\nmod = mods/LfOnlyMod\n".write(to: lfOnlyDir.appendingPathComponent("LfOnly.cfg"), atomically: true, encoding: .utf8)
        try "climate default\n{\n  rock a.tga\n}\n".write(to: lfOnlyDir.appendingPathComponent("data/descr_aerial_map_ground_types.txt"), atomically: true, encoding: .utf8)
        let lfRes = try FeralModStager.stageMod(
            modDir: lfOnlyDir,
            cfgFileName: "LfOnly.cfg",
            updateDir: nil,
            stageKey: "LfOnlyMod",
            saveSlotKey: "LfOnlyMod",
            skipIntroMovies: true,
            unlimitedReinforcements: true,
            campaignAIXML: nil,
            formationsAITxt: nil,
            pathfindingTxt: nil,
            stagedModsRoot: stagedRoot,
            savesRoot: savesRoot
        )
        let lfStagedGround = try String(contentsOf: lfRes.stageDir.appendingPathComponent("data/descr_aerial_map_ground_types.txt"), encoding: .utf8)
        expect(lfStagedGround.contains("\r\n") && !lfStagedGround.replacingOccurrences(of: "\r\n", with: "").contains("\n"), "LF-only descr_aerial_map_ground_types.txt must be rewritten as CRLF")

        let stagedFonts = try String(contentsOf: res.stageDir.appendingPathComponent("data/descr_font_db.txt"), encoding: .utf8)
        expect(!stagedFonts.contains(".ttf") && stagedFonts.contains("font\ttnr\tfont_18.cuf") && stagedFonts.contains("font\tcustomfoo\tfont_14.cuf"), "TTF fonts must remap to stock .cuf")

        let stagedAI = try String(contentsOf: res.stageDir.appendingPathComponent("data/descr_campaign_ai_db.xml"), encoding: .utf8)
        expect(stagedAI.contains("<ai_ex/>"), "descr_campaign_ai_db_ex.xml must be exposed as descr_campaign_ai_db.xml")

        let stagedFactions = try String(contentsOf: res.stageDir.appendingPathComponent("data/descr_sm_factions.txt"), encoding: .utf8)
        expect(!hasActiveLine(stagedFactions) { $0.hasPrefix("can_homeless") }, "can_homeless must be commented out")

        let stagedBldgs = try String(contentsOf: res.stageDir.appendingPathComponent("data/export_descr_buildings.txt"), encoding: .utf8)
        expect(!hasActiveLine(stagedBldgs) { $0 == "no_destroy" }, "no_destroy must be commented out")

        let stagedPath = try String(contentsOf: res.stageDir.appendingPathComponent("data/descr_pathfinding.txt"), encoding: .utf8)
        expect(!hasActiveLine(stagedPath) { $0.hasPrefix("max_width") }, "max_width must be commented out")

        let stagedEdu = try String(contentsOf: res.stageDir.appendingPathComponent("data/export_descr_unit.txt"), encoding: .utf8)
        expect(!hasActiveLine(stagedEdu) { $0.contains("berserkers") || $0.contains("incendiary") }, "berserkers/incendiary must be stripped from EDU")
        expect(stagedEdu.contains("attributes      sea_faring_unit, command"), "kept EDU attributes must stay intact")
        expect(stagedEdu.contains("armour_ug_models\t\tpadded, leather_jerkin, mail"), "EDU armour_ug_models missing commas must be repaired, got: \(stagedEdu)")

        let stagedStrat = try String(contentsOf: res.stageDir.appendingPathComponent("data/world/maps/campaign/imperial_campaign/descr_strat.txt"), encoding: .utf8)
        expect(stagedStrat.contains("timescale\t0.083333"), "turns_per_year 12 must become timescale 0.083333")
        expect(!hasActiveLine(stagedStrat) { $0.hasPrefix("turns_per_year") || $0.hasPrefix("seasons") }, "turns_per_year and seasons must not remain active")
    }

    private static func checkRealModsDryRun(modsRoot: URL, scratchRoot: URL) throws {
        let fm = FileManager.default
        let stagedRoot = scratchRoot.appendingPathComponent("real-staged-mods", isDirectory: true)
        let savesRoot = scratchRoot.appendingPathComponent("real-saves", isDirectory: true)

        let cases: [(folder: String, cfg: String, expectedVFS: String, minOmittedBin: Int, minOrphanBin: Int, expectNoBorderless: Bool)] = [
            ("TESTWUP_Enhanced", "TESTWUP_Enhanced.cfg", "TESTWUP_Enhanced", 1, 0, true),
            ("The_Elder_Scrolls", "The_Elder_Scrolls.cfg", "The_Elder_Scrolls", 1, 0, false),
            ("The_Elder_Scrolls (UP)", "The_Elder_Scrolls.cfg", "The_Elder_Scrolls", 1, 0, false),
            ("Tsardoms-3.0", "Tsardoms-3.0.cfg", "Tsardoms-3.0", 1, 1, false),
            ("WTW", "Configuration.cfg", "WTW", 1, 0, false)
        ]

        for c in cases {
            let modDir = modsRoot.appendingPathComponent(c.folder, isDirectory: true)
            guard fm.fileExists(atPath: modDir.path) else {
                fail("Missing expected real mod folder: \(modDir.path)")
            }
            let res = try FeralModStager.stageMod(
                modDir: modDir,
                cfgFileName: c.cfg,
                updateDir: nil,
                stageKey: c.folder,
                saveSlotKey: c.folder,
                skipIntroMovies: true,
                unlimitedReinforcements: true,
                campaignAIXML: nil,
                formationsAITxt: nil,
                pathfindingTxt: nil,
                stagedModsRoot: stagedRoot,
                savesRoot: savesRoot
            )
            expect(res.vfsModName == c.expectedVFS, "\(c.folder): expected vfsModName \(c.expectedVFS), got \(res.vfsModName)")
            expect(res.omittedStringsBinCount >= c.minOmittedBin, "\(c.folder): expected omittedStringsBinCount >= \(c.minOmittedBin)")
            expect(res.preservedOrphanStringsBinCount >= c.minOrphanBin, "\(c.folder): expected preservedOrphanStringsBinCount >= \(c.minOrphanBin), got \(res.preservedOrphanStringsBinCount)")
            let cfgOut = try String(contentsOf: res.translatedCfgURL, encoding: .utf8)
            expect(!cfgOut.contains("\r"), "\(c.folder): translated cfg has CR")
            expect(cfgOut.contains("to = mods/\(c.expectedVFS)/logs/\(c.expectedVFS).system.log.txt"), "\(c.folder): missing rewritten log path")
            expect(!cfgOut.contains("file_first"), "\(c.folder): file_first leaked into cfg")
            expect(!cfgOut.contains("disable_file_cache"), "\(c.folder): disable_file_cache leaked into cfg")
            expect(!cfgOut.contains("mod ="), "\(c.folder): features.mod leaked into cfg")
            if c.expectNoBorderless {
                expect(!cfgOut.contains("borderless"), "\(c.folder): malformed borderless line leaked into cfg")
            }
            if c.folder == "TESTWUP_Enhanced" {
                let dds = try Data(contentsOf: res.stageDir.appendingPathComponent("data/terrain/aerial_map/tree_models/textures/desert_rocks.tga.dds"))
                expect(readLeUInt32(dds, offset: 4) == 124, "TESTWUP_Enhanced desert_rocks.tga.dds must have dwSize=124")
                expect((readLeUInt32(dds, offset: 8) & 0x1006) == 0x1006, "TESTWUP_Enhanced desert_rocks.tga.dds must have valid dwFlags")
                let geoDb = try Data(contentsOf: res.stageDir.appendingPathComponent("data/descr_geography_new.db"))
                expect(readLeUInt32(geoDb, offset: 0) == 0x1e, "TESTWUP_Enhanced descr_geography_new.db must be converted to v0x1E")
                let ground = try String(contentsOf: res.stageDir.appendingPathComponent("data/descr_aerial_map_ground_types.txt"), encoding: .windowsCP1252)
                expect(!ground.contains(".tga.tga"), "TESTWUP_Enhanced descr_aerial_map_ground_types.txt still has .tga.tga")
                expect(ground.contains("\r\n") && !ground.replacingOccurrences(of: "\r\n", with: "").contains("\n"), "TESTWUP_Enhanced descr_aerial_map_ground_types.txt must use CRLF")
                let fonts = try String(contentsOf: res.stageDir.appendingPathComponent("data/descr_font_db.txt"), encoding: .utf8)
                expect(!fonts.contains(".ttf") && fonts.contains("font_18.cuf"), "TESTWUP_Enhanced descr_font_db.txt must remap .ttf to .cuf")
                expect(fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/descr_campaign_ai_db.xml").path), "TESTWUP_Enhanced descr_campaign_ai_db.xml fallback missing")
                let mapReg = try Data(contentsOf: res.stageDir.appendingPathComponent("data/world/maps/base/map_regions.tga"))
                expect(mapReg.count >= 18 && mapReg[2] == 2 && mapReg[16] == 24, "TESTWUP_Enhanced map_regions.tga must be 24-bit uncompressed")
                let strat = try String(contentsOf: res.stageDir.appendingPathComponent("data/world/maps/campaign/imperial_campaign/descr_strat.txt"), encoding: .windowsCP1252)
                expect(strat.contains("timescale\t0.083333") && !hasActiveLine(strat) { $0.hasPrefix("turns_per_year") || $0.hasPrefix("seasons") }, "TESTWUP_Enhanced descr_strat.txt timescale/seasons sanitize failed")
                let factions = try String(contentsOf: res.stageDir.appendingPathComponent("data/descr_sm_factions.txt"), encoding: .windowsCP1252)
                expect(!hasActiveLine(factions) { $0.hasPrefix("can_homeless") }, "TESTWUP_Enhanced descr_sm_factions.txt still has active can_homeless")
                let buildings = try String(contentsOf: res.stageDir.appendingPathComponent("data/export_descr_buildings.txt"), encoding: .windowsCP1252)
                expect(!hasActiveLine(buildings) { $0 == "no_destroy" }, "TESTWUP_Enhanced export_descr_buildings.txt still has active no_destroy")
                let compat = ModCompatibilityAnalyzer.analyze(modDir: modDir.path)
                expect(
                    compat.tier == .exceedsStockLimits
                        && compat.exceedsStockCaps
                        && compat.religionsCount == 14
                        && [82, 83].contains(compat.hiddenResourcesCount ?? 0)  // 83 with optional Tel Fyr mod
                        && compat.maxBuildingLevels == 49
                        && [38, 39].contains(compat.factionsCount ?? 0)  // 39 with the optional Dawnguard faction
                        && compat.culturesCount == 10
                        && [572, 575, 579, 583].contains(compat.unitsCount ?? 0)
                        && compat.regionsCount == 224,
                    "TESTWUP_Enhanced compatibility report must flag exact stock-exceeding caps (got f=\(compat.factionsCount ?? -1), c=\(compat.culturesCount ?? -1), u=\(compat.unitsCount ?? -1), r=\(compat.regionsCount ?? -1))"
                )
            }
            if c.folder == "The_Elder_Scrolls" {
                let dds = try Data(contentsOf: res.stageDir.appendingPathComponent("data/terrain/aerial_map/tree_models/textures/desert_rocks.tga.dds"))
                expect(readLeUInt32(dds, offset: 4) == 124, "The_Elder_Scrolls desert_rocks.tga.dds must have dwSize=124")
                expect((readLeUInt32(dds, offset: 8) & 0x1006) == 0x1006, "The_Elder_Scrolls desert_rocks.tga.dds must have valid dwFlags")
                let ground = try String(contentsOf: res.stageDir.appendingPathComponent("data/descr_aerial_map_ground_types.txt"), encoding: .windowsCP1252)
                expect(!ground.contains(".tga.tga"), "The_Elder_Scrolls descr_aerial_map_ground_types.txt still has .tga.tga")
                expect(ground.contains("\r\n") && !ground.replacingOccurrences(of: "\r\n", with: "").contains("\n"), "The_Elder_Scrolls descr_aerial_map_ground_types.txt must use CRLF")
                expect(!fm.fileExists(atPath: res.stageDir.appendingPathComponent("preferences/keys.dat").path), "The_Elder_Scrolls Russian keys.dat must not be staged")
                let compat = ModCompatibilityAnalyzer.analyze(modDir: modDir.path)
                expect(compat.tier == .standard && !compat.exceedsStockCaps, "The_Elder_Scrolls should analyze as .standard with exceedsStockCaps=false")
            }
            if c.folder == "Tsardoms-3.0" {
                let orphanPath = res.stageDir.appendingPathComponent("data/text/building_battle.txt.strings.bin")
                expect(fm.fileExists(atPath: orphanPath.path), "Tsardoms-3.0 orphan building_battle.txt.strings.bin must be preserved")
                expect(fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/models_strat/resources/textures/resource_monastery.tga").path), "Tsardoms-3.0 resource_monastery.tga missing")
                expect(!fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/models_strat/resources/textures/resource_monastery.tga.dds").path), "Tsardoms-3.0 broken resource_monastery.tga.dds should be omitted")
                expect(!fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/models_strat/textures/resource_honey.tga").path), "Tsardoms-3.0 0-byte resource_honey.tga must be omitted")
                let clim = try Data(contentsOf: res.stageDir.appendingPathComponent("data/world/maps/base/map_climates.tga"))
                expect(clim.count >= 18 && clim[2] == 2 && clim[16] == 24, "Tsardoms-3.0 map_climates.tga must be 24-bit uncompressed")
            }
            if c.folder == "WTW" {
                expect(!fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/models_strat/textures/resource_arrow.tga.dds").path), "WTW 0-byte resource_arrow.tga.dds should be omitted")
                expect(!fm.fileExists(atPath: res.stageDir.appendingPathComponent("data/models_strat/textures/Dornish_General.tga").path), "WTW 8BPS PSD Dornish_General.tga must be omitted")
                let uiTga = try Data(contentsOf: res.stageDir.appendingPathComponent("data/ui/southern_european/buildings/construction/#southern_european_summer_isles.tga"))
                expect(uiTga.count >= 18 && uiTga[2] == 2 && uiTga[16] == 32, "WTW PNG-as-TGA #southern_european_summer_isles.tga must convert to 32-bit uncompressed TGA")
            }
            print("  verified real mod dry-run: \(c.folder) -> mods/\(res.vfsModName) (omitted .strings.bin=\(res.omittedStringsBinCount), orphans=\(res.preservedOrphanStringsBinCount), omitted map.rwm=\(res.omittedMapRwmCount), bikNoMov=\(res.bikWithoutMovCount))")
        }

        // Overlay test: The_Elder_Scrolls base + The_Elder_Scrolls (UP) update overlay
        let estwBase = modsRoot.appendingPathComponent("The_Elder_Scrolls", isDirectory: true)
        let estwUp = modsRoot.appendingPathComponent("The_Elder_Scrolls (UP)", isDirectory: true)
        let estwOverlayRes = try FeralModStager.stageMod(
            modDir: estwBase,
            cfgFileName: "The_Elder_Scrolls.cfg",
            updateDir: estwUp,
            stageKey: "The_Elder_Scrolls__UP_overlay",
            saveSlotKey: "The_Elder_Scrolls__UP_overlay",
            skipIntroMovies: true,
            unlimitedReinforcements: true,
            campaignAIXML: nil,
            formationsAITxt: nil,
            pathfindingTxt: nil,
            stagedModsRoot: stagedRoot,
            savesRoot: savesRoot,
            fmvCacheDir: scratchRoot.appendingPathComponent("fmv-cache", isDirectory: true)
        )
        expect(estwOverlayRes.bikWithoutMovCount == 0, "ESTW+UP overlay should transcode all .bik files into .mov (remaining=\(estwOverlayRes.bikWithoutMovCount))")
        expect(fm.fileExists(atPath: estwOverlayRes.stageDir.appendingPathComponent("data/fmv/event/Dragonborn.mov").path), "ESTW+UP Dragonborn.mov must exist in staged overlay")
        let dragonbornBikAttrs = try fm.attributesOfItem(atPath: estwOverlayRes.stageDir.appendingPathComponent("data/fmv/event/Dragonborn.bik").path)
        expect(dragonbornBikAttrs[.type] as? FileAttributeType == .typeSymbolicLink, "Dragonborn.bik must stay a symlink so original mod is untouched")
        let stagedEstwLnt = try String(contentsOf: estwOverlayRes.stageDir.appendingPathComponent("data/menu/mtw2.lnt"), encoding: .windowsCP1252)
        expect(!stagedEstwLnt.contains("\\"), "ESTW+UP mtw2.lnt must have no Windows backslashes")
        let dragonbornMov1 = estwOverlayRes.stageDir.appendingPathComponent("data/fmv/event/Dragonborn.mov")
        let dragonbornTarget1 = dragonbornMov1.resolvingSymlinksInPath()
        let dragonbornMtime1 = (try? dragonbornTarget1.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate)
        let reuseStart = Date()
        let estwOverlayReuse = try FeralModStager.stageMod(
            modDir: estwBase,
            cfgFileName: "The_Elder_Scrolls.cfg",
            updateDir: estwUp,
            stageKey: "The_Elder_Scrolls__UP_overlay_reuse",
            saveSlotKey: "The_Elder_Scrolls__UP_overlay",
            skipIntroMovies: true,
            unlimitedReinforcements: true,
            campaignAIXML: nil,
            formationsAITxt: nil,
            pathfindingTxt: nil,
            stagedModsRoot: stagedRoot,
            savesRoot: savesRoot,
            fmvCacheDir: scratchRoot.appendingPathComponent("fmv-cache", isDirectory: true)
        )
        let reuseElapsed = Date().timeIntervalSince(reuseStart)
        expect(estwOverlayReuse.bikWithoutMovCount == 0, "fresh stage reusing fmv-cache must have 0 missing .mov files")
        let dragonbornMov2 = estwOverlayReuse.stageDir.appendingPathComponent("data/fmv/event/Dragonborn.mov")
        expect(fm.fileExists(atPath: dragonbornMov2.path), "cached Dragonborn.mov symlink missing")
        let dragonbornTarget2 = dragonbornMov2.resolvingSymlinksInPath()
        let dragonbornMtime2 = (try? dragonbornTarget2.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate)
        expect(dragonbornTarget1 == dragonbornTarget2 && dragonbornMtime1 == dragonbornMtime2, "fmv-cache must reuse existing transcoded Dragonborn.mov without re-encoding")
        print(String(format: "  verified fmv-cache reuse on fresh stage in %.2fs", reuseElapsed))
        expect(estwOverlayRes.vfsModName == "The_Elder_Scrolls", "ESTW+UP overlay vfsModName must be The_Elder_Scrolls, got \(estwOverlayRes.vfsModName)")
        let estwOverlayCfg = try String(contentsOf: estwOverlayRes.translatedCfgURL, encoding: .utf8)
        expect(!estwOverlayCfg.contains("\r") && !estwOverlayCfg.contains("mod ="), "ESTW+UP overlay cfg must be sanitized")
        let estwOverlayGround = try String(contentsOf: estwOverlayRes.stageDir.appendingPathComponent("data/descr_aerial_map_ground_types.txt"), encoding: .windowsCP1252)
        expect(!estwOverlayGround.contains(".tga.tga") && estwOverlayGround.contains("\r\n"), "ESTW+UP overlay descr_aerial_map_ground_types.txt must be CRLF without .tga.tga")
        let estwOverlayCompat = ModCompatibilityAnalyzer.analyze(modDir: estwBase.path, overlayDir: estwUp.path)
        expect(
            estwOverlayCompat.exceedsStockCaps
                && estwOverlayCompat.tier == .experimentalEop
                && !estwOverlayCompat.detectedEopArtifacts.isEmpty
                && estwOverlayCompat.religionsCount == 14
                && estwOverlayCompat.unitsCount == 500
                && estwOverlayCompat.factionsCount == 31
                && estwOverlayCompat.regionsCount == 199,
            "ESTW+UP overlay compat mismatch (tier=\(estwOverlayCompat.tier), religions=\(estwOverlayCompat.religionsCount ?? -1), units=\(estwOverlayCompat.unitsCount ?? -1), factions=\(estwOverlayCompat.factionsCount ?? -1), regions=\(estwOverlayCompat.regionsCount ?? -1))"
        )
        print("  verified real mod dry-run: The_Elder_Scrolls + The_Elder_Scrolls (UP) overlay -> mods/\(estwOverlayRes.vfsModName)")
    }

    private static func testSweepRepairs() {
        let script = [
            "script",
            "\tdeclare_counter Kragenmoor_Siege",
            "\tinc_counter Kragenmoor_Siege -1",
            "\tif I_SettlementUnderSiege Narzulbur",
            "\t\tand I_SettlementOwner Narzulbur = denmark",
            "\t\tif I_IsFactionAIControlled denmark",
            "\t\t\tconsole_command create_unit Narzulbur \"Orc Archers\" 2 0 0 0",
            "\t\tend_if",
            "\tend_if",
            "\tif I_SettlementUnderSiege Markarth",
            "\t\tand I_CompareCounter Markarth_Siege < 1",
            "\t\tconsole_command create_unit Markarth \"Markarth Guards\" 2 0 0 0",
            "\t\tconsole_command create_unit Riften \"Riften Archers\" 2 0 0 0",
            "\t\tconsole_command create_unit Markarth \"No Such Thing\" 2 0 0 0",
            "\t\tset_counter Markarth_Siege 10",
            "\tend_if",
            "\tif I_NumberOfSettlements sicily > 0",
            "\t\tset_faction_standing ashlanders sicily -1.0",
            "\tend_if",
            "end_script"
        ].joined(separator: "\n")
        let out = FeralModStager.repairCampaignScriptText(script, settlements: ["markarth", "riften"],
            factions: ["ashlanders", "denmark"], units: ["markarth guard", "windhelm archers"])
        let lines = out.components(separatedBy: "\n")
        expect(lines.filter { $0.contains("Narzulbur") }.allSatisfy { $0.hasPrefix(";") }, "missing-settlement block must be commented")
        expect(lines.contains { $0.trimmingCharacters(in: .whitespaces) == "end_if" }, "other blocks stay")
        expect(lines.filter { $0.contains("sicily") }.allSatisfy { $0.hasPrefix(";") }, "missing-faction block must be commented")
        expect(out.contains("\"Markarth Guard\""), "plural unit name repaired")
        expect(out.contains("Riften \"Windhelm Archers\""), "unknown city unit mapped to Windhelm")
        expect(lines.contains { $0.hasPrefix(";") && $0.contains("No Such Thing") }, "unknown unit line commented")
        expect(lines.contains { $0.trimmingCharacters(in: .whitespaces) == "declare_counter Markarth_Siege" }, "counter declared")
        expect(lines.contains { $0.trimmingCharacters(in: .whitespaces) == "inc_counter Markarth_Siege -1" }, "siege counter decremented")


        let ms = "type tullius\ntexture england, models_strat/textures/tullius.tga\nmodel_flexi_m models_strat/tullius.CAS, max\n"
        let ch = "type named character\nfaction skyrim\nstrat_model tullius\nfaction england\nstrat_model tullius\n"
        let msOut = FeralModStager.addMissingStratTextures(modelStrat: ms, character: ch)
        expect(msOut.contains("skyrim, models_strat/textures/tullius.tga") && !msOut.contains("\tengland,"), "strat texture added only where missing")

        let txt = "{EMT_VICTORY_SAXONS}Undead are Victorious\r\n{x_body_northern_european}Hi\r\n"
        let txtOut = FeralModStager.addMissingTextKeys(txt, file: "expanded.txt")
        expect(txtOut.contains("{EMT_VICTORY_TIMURIDS}House Dres is Victorious\r\n"), "victory key added")
        let ev = FeralModStager.addMissingTextKeys(txt, file: "event_strings.txt")
        expect(ev.contains("{x_body_orcs}Hi") && ev.contains("{x_body_heretic_culture}Hi"), "culture event bodies added")
        expect(FeralModStager.addMissingTextKeys(ev, file: "event_strings.txt") == ev, "text additions are idempotent")
    }

    private static func testPackReaderAndKeysCleanup(in tmp: URL) throws {
        let fm = FileManager.default
        let packURL = tmp.appendingPathComponent("test_kingdoms.pack", isDirectory: false)

        func appendU32(_ d: inout Data, _ v: UInt32) {
            d.append(UInt8(v & 0xff))
            d.append(UInt8((v >> 8) & 0xff))
            d.append(UInt8((v >> 16) & 0xff))
            d.append(UInt8((v >> 24) & 0xff))
        }

        let name0 = "mods/teutonic/data/descr_boiling_oil.txt"
        let name1 = "data/sounds/effect_evt/boiling_oil.evt"
        let payload0 = Data("oil_cfg_ok".utf8)
        let payload1Expected = Data("ABCDEFGHABCDEFGH".utf8)
        // LZO1X-1: 0x19 = 8-byte literal run ("ABCDEFGH"), 0xFC 0x00 = 8-byte match @ dist 8, 0x11 0x00 0x00 = EOF
        let payload1Compressed = Data([0x19] + Array("ABCDEFGH".utf8) + [0xFC, 0x00, 0x11, 0x00, 0x00])

        // Real Feral PACK v3 layout: per entry 16 bytes of metadata (dataOffset, 0, usize, csize)
        // followed by the NUL-terminated name (padded to 4). The offset table points at the metadata;
        // the header's string-table size excludes the first entry's 16 metadata bytes.
        let payload2Expected = payload1Expected + payload1Expected
        let payload2Compressed = payload1Compressed + payload1Compressed  // two LZO streams back to back
        let name2 = "mods\\teutonic\\data\\big.texture"
        var region = Data()
        var entryRelOffs: [UInt32] = []
        var metaPatchOffsets: [(metaOff: Int, payload: Data, uncompressedSize: Int)] = []
        for (name, payload, usz) in [
            (name0, payload0, payload0.count),
            (name1, payload1Compressed, payload1Expected.count),
            (name2, payload2Compressed, payload2Expected.count)
        ] {
            entryRelOffs.append(UInt32(region.count))
            metaPatchOffsets.append((region.count, payload, usz))
            appendU32(&region, 0) // dataOffset placeholder
            appendU32(&region, 0)
            appendU32(&region, UInt32(usz))
            appendU32(&region, UInt32(payload.count))
            region.append(contentsOf: name.utf8)
            region.append(0)
            while region.count % 4 != 0 { region.append(0) }
        }

        let headerSize = 20 + 3 * 4
        let dataStart = UInt32(headerSize + region.count)
        var cursor = dataStart
        var dataBlob = Data()
        for meta in metaPatchOffsets {
            let offVal = cursor
            region[meta.metaOff + 0] = UInt8(offVal & 0xff)
            region[meta.metaOff + 1] = UInt8((offVal >> 8) & 0xff)
            region[meta.metaOff + 2] = UInt8((offVal >> 16) & 0xff)
            region[meta.metaOff + 3] = UInt8((offVal >> 24) & 0xff)
            dataBlob.append(meta.payload)
            cursor += UInt32(meta.payload.count)
        }

        var pack = Data("PACK".utf8)
        appendU32(&pack, 3)                  // version
        appendU32(&pack, 3)                  // count
        appendU32(&pack, UInt32(region.count - 16))
        appendU32(&pack, 0)                  // hashCount
        for eo in entryRelOffs {
            appendU32(&pack, eo)
        }
        pack.append(region)
        pack.append(dataBlob)
        try pack.write(to: packURL)

        let entries = FeralPackReader.parsePackEntries(at: packURL)
        expect(entries.count == 3, "PACK v3 must parse 3 entries, got \(entries.count)")
        expect(entries[0].canonicalRelPath == "data/descr_boiling_oil.txt", "PACK canonical path must strip mods/<campaign>/ prefix")
        expect(FeralPackReader.extractData(for: entries[0]) == payload0, "PACK uncompressed payload mismatch")
        expect(FeralPackReader.extractData(for: entries[1]) == payload1Expected, "PACK LZO1X-1 compressed payload mismatch")
        expect(FeralPackReader.extractData(for: entries[2]) == payload2Expected, "PACK multi-stream LZO payload mismatch")

        let modelAssets = FeralPackReader.extractModelDbAssetPaths(
            from: "22 serialization::archive 4 0 8 0 0 1 0\n37 unit_models/Final mordor_diff.texture\n22 unit_models/alpha.mesh\n"
        )
        expect(modelAssets == ["unit_models/Final mordor_diff.texture", "unit_models/alpha.mesh"], "extractModelDbAssetPaths failed on spaced texture path: \(modelAssets)")

        // cleanModKeysDatIfPolluted test
        let fakeResources = tmp.appendingPathComponent("FakeFeralResources", isDirectory: true)
        let stockKeysURL = fakeResources.appendingPathComponent("override_data/preferences/keys.dat", isDirectory: false)
        try fm.createDirectory(at: stockKeysURL.deletingLastPathComponent(), withIntermediateDirectories: true)
        let stockKeys = Data(repeating: 0x12, count: 2048)
        try stockKeys.write(to: stockKeysURL)

        let modSrc = tmp.appendingPathComponent("KeysMod", isDirectory: true)
        try fm.createDirectory(at: modSrc.appendingPathComponent("preferences", isDirectory: true), withIntermediateDirectories: true)
        let modBadKeys = Data(repeating: 0x7A, count: 2048)
        try modBadKeys.write(to: modSrc.appendingPathComponent("preferences/keys.dat"))

        let vfsLocal = tmp.appendingPathComponent("VFS/Local", isDirectory: true)
        let localKeys = vfsLocal.appendingPathComponent("mods/KeysMod/preferences/keys.dat", isDirectory: false)
        try fm.createDirectory(at: localKeys.deletingLastPathComponent(), withIntermediateDirectories: true)
        try modBadKeys.write(to: localKeys)

        FeralPreferencesStore.cleanModKeysDatIfPolluted(
            vfsModName: "KeysMod",
            gameAppResourcesURL: fakeResources,
            modDir: modSrc,
            updateDir: nil,
            vfsLocalURL: vfsLocal
        )
        expect(!fm.fileExists(atPath: localKeys.path), "Polluted keys.dat matching mod payload must be removed")

        // Clean stock-sized keys.dat NOT matching mod payload must be preserved
        try stockKeys.write(to: localKeys)
        FeralPreferencesStore.cleanModKeysDatIfPolluted(
            vfsModName: "KeysMod",
            gameAppResourcesURL: fakeResources,
            modDir: modSrc,
            updateDir: nil,
            vfsLocalURL: vfsLocal
        )
        expect(fm.fileExists(atPath: localKeys.path), "Valid stock keys.dat must be preserved")
    }

    private static func testCompatibilityAnalyzer(in tmp: URL) {
        let fm = FileManager.default
        let modDir = tmp.appendingPathComponent("OverCapMod", isDirectory: true)
        let dataDir = modDir.appendingPathComponent("data", isDirectory: true)
        try? fm.createDirectory(at: dataDir, withIntermediateDirectories: true)

        let religionsText = "religions\n{\n" + (1...12).map { "  rel_\($0)" }.joined(separator: "\n") + "\n}\n"
        try? religionsText.write(to: dataDir.appendingPathComponent("descr_religions.txt"), atomically: true, encoding: .utf8)

        let hidden = (1...70).map { "hr_\($0)" }.joined(separator: " ")
        let lvls = (1...12).map { "lvl_\($0)" }.joined(separator: " ")
        let edbText = "hidden_resources \(hidden)\nbuilding test\n{\n  levels \(lvls)\n}\n"
        try? edbText.write(to: dataDir.appendingPathComponent("export_descr_buildings.txt"), atomically: true, encoding: .utf8)

        let resText = (1...29).map { "type res_\($0)" }.joined(separator: "\n") + "\n"
        try? resText.write(to: dataDir.appendingPathComponent("descr_sm_resources.txt"), atomically: true, encoding: .utf8)

        let baseMaps = dataDir.appendingPathComponent("world/maps/base", isDirectory: true)
        let nestedMaps = dataDir.appendingPathComponent("world/maps/campaign/custom_subcamp", isDirectory: true)
        try? fm.createDirectory(at: baseMaps, withIntermediateDirectories: true)
        try? fm.createDirectory(at: nestedMaps, withIntermediateDirectories: true)
        let baseRegions = (1...10).map { "RegB_\($0)\n\t1 2 \($0)\n" }.joined()
        let nestedRegions = (1...205).map { "RegN_\($0)\n\t3 4 \($0)\n" }.joined()
        try? baseRegions.write(to: baseMaps.appendingPathComponent("descr_regions.txt"), atomically: true, encoding: .utf8)
        try? nestedRegions.write(to: nestedMaps.appendingPathComponent("descr_regions.txt"), atomically: true, encoding: .utf8)

        // Synthetic v0x22 descr_geography_new.db converter test
        var v22 = Data([0x22, 0x00, 0x00, 0x00, 0x00])
        v22.append(Data(repeating: 0x11, count: 0x3bd))
        v22.append(contentsOf: [0x0c, 0x00, 0x00, 0x00]) // 12 climates
        func appendEmptySeason(to d: inout Data) {
            d.append(contentsOf: [0x0f, 0x00, 0x00, 0x00]) // count=15
            d.append(Data(repeating: 0x00, count: 15))     // 15 empty entries (flag=0)
            d.append(contentsOf: [0x00, 0x00, 0x00, 0x00]) // 0 overlays
            d.append(Data(repeating: 0x22, count: 0x4c))
        }
        for _ in 0..<12 {
            v22.append(contentsOf: [0x02, 0x00, 0x00, 0x00]) // ver=2
            appendEmptySeason(to: &v22)
            appendEmptySeason(to: &v22)
            v22.append(Data(repeating: 0xaa, count: 48)) // extra 48B v0x22 block
            v22.append(Data(repeating: 0x33, count: 0x7c8))
            v22.append(contentsOf: [0x01, 0x00, 0x00, 0x00, 0x07, 0x00, 0x00, 0x00]) // n_ints=1
        }
        v22.append(0x00) // tail empty entry
        try? v22.write(to: dataDir.appendingPathComponent("descr_geography_new.db"))

        let converted = FeralModStager.convertGeographyDbV22ToV1E(v22)
        expect(converted != nil, "synthetic v0x22 geography db must convert cleanly")
        if let converted {
            expect(readLeUInt32(converted, offset: 0) == 0x1e, "converted geography db header must be 0x1E")
            expect(converted.count == v22.count - 12 * 48, "converted size must strip exact 12*48 bytes")
        }

        let report = ModCompatibilityAnalyzer.analyze(modDir: modDir.path)
        expect(report.tier == .exceedsStockLimits, "religions/hidden_resources/levels/stratResources > cap must yield .exceedsStockLimits")
        expect(report.exceedsStockCaps, "expected exceedsStockCaps == true for OverCapMod")
        expect(report.religionsCount == 12, "expected 12 religions")
        expect(report.hiddenResourcesCount == 70, "expected 70 hidden_resources")
        expect(report.maxBuildingLevels == 12, "expected 12 maxBuildingLevels")
        expect(report.stratResourcesCount == 29, "expected 29 stratResources")
        expect(report.geographyDbVersion == 0x22, "expected 0x22 geographyDbVersion")
        expect(report.regionsCount == 205, "recursive countRegions must pick max nested campaign count 205, got \(report.regionsCount ?? -1)")

        let stdDir = tmp.appendingPathComponent("StandardMod", isDirectory: true)
        try? fm.createDirectory(at: stdDir.appendingPathComponent("data", isDirectory: true), withIntermediateDirectories: true)
        let stdReport = ModCompatibilityAnalyzer.analyze(modDir: stdDir.path)
        expect(!stdReport.exceedsStockCaps, "expected exceedsStockCaps == false for StandardMod")

        // More than 128 building types overflow stock tables even when nothing else exceeds a cap.
        for (count, exceeds) in [(128, false), (129, true)] {
            let dir = tmp.appendingPathComponent("Chains\(count)", isDirectory: true)
            let data = dir.appendingPathComponent("data", isDirectory: true)
            try? fm.createDirectory(at: data, withIntermediateDirectories: true)
            let edb = (1...count).map { "building b_\($0)\n{\n  levels one two\n}\n" }.joined()
            try? edb.write(to: data.appendingPathComponent("export_descr_buildings.txt"), atomically: true, encoding: .utf8)
            let report = ModCompatibilityAnalyzer.analyze(modDir: dir.path)
            expect(report.buildingChainsCount == count, "expected \(count) building types, got \(report.buildingChainsCount ?? -1)")
            expect(report.exceedsStockCaps == exceeds, "exceedsStockCaps must be \(exceeds) for \(count) building types")
        }
    }

    static func testPostStageDataIntegritySanitization(in rootTmp: URL) throws {
        let fm = FileManager.default
        let tmp = rootTmp.appendingPathComponent("sanitize-test-\(UUID().uuidString)", isDirectory: true)
        try fm.createDirectory(at: tmp, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: tmp) }

        let modDir = tmp.appendingPathComponent("SanitizeMod", isDirectory: true)
        let dataDir = modDir.appendingPathComponent("data", isDirectory: true)
        let campDir = dataDir.appendingPathComponent("world/maps/campaign/custom/TestCamp", isDirectory: true)
        let stagedRoot = tmp.appendingPathComponent("staged", isDirectory: true)
        let savesRoot = tmp.appendingPathComponent("saves", isDirectory: true)
        try fm.createDirectory(at: campDir, withIntermediateDirectories: true)
        try fm.createDirectory(at: stagedRoot, withIntermediateDirectories: true)
        try fm.createDirectory(at: savesRoot, withIntermediateDirectories: true)

        try "[features]\nmod = mods/SanitizeMod\n".write(
            to: modDir.appendingPathComponent("SanitizeMod.cfg"),
            atomically: true,
            encoding: .utf8
        )
        let origEdu = """
        type             Legion Knights
        armour_ug_models knight_a, knight_b
        type             Imperfect
        armour_ug_models imperfect, imperfect, imperfect imperfect
        """
        let origEdb = """
        hidden_resources skyrim roads
        building temple_maormer
        {
            religion maormer_rel
            levels maormer_port, maormer_bchain1, maormer_bchain2
            {
            }
        }
        """
        let origSmRes = "type gold\n"
        let origReg = """
        Valid_Province
            legion: Test
        \tValid_Settlement
        \tskyrim
        \tNord_Rebels
        \t195 162 49
        \tskyrim, gold, old_fort
        \t5
        \t0
        """
        let origStrat = """
        unit\t\tLegion Knights\t\t\texp 0 armour 1 weapon_lvl 0
        unit\t\tElite Knights\t\t\texp 4 armour 1 weapon_lvl 1
        """
        let origMerc = """
        pool TestPool
        \tregions Valid_Province Bogus_Province
        """

        let scriptURL = campDir.appendingPathComponent("testcamp_script.txt")
        let bad = "monitor_event FactionTurnStart saxons\r\n\tand I_SettlementOwner Imperial_City saxons\r\n\tnot I_EventCounter renegades_undead == 1\r\n"
        let good = "monitor_event FactionTurnStart FactionType saxons\r\n\tand I_SettlementOwner Imperial_City = saxons\r\n\tand not I_EventCounter renegades_undead = 1\r\n"
        try (bad + good).write(to: scriptURL, atomically: true, encoding: .utf8)
        let model = """
        16 camlorn_crushers
        1 3
        1 a 1
        1 b 2
        1 c 3
        2
        5 slave
        1 a
        1 b
        1 c
        7 camlorn
        1 d
        1 e
        1 f
        2
        5 slave
        1 a
        1 b 0
        7 camlorn
        1 d
        1 e 0
        1 4 None
        """
        let sprite = "unit_sprites/UPadds/example.spr"
        let raw = "\(sprite.utf8.count) \(sprite) 0 1\r\n"
        let keep = try FeralModStager.repairSpritePaths(raw) { $0 == sprite }
        let skip = try FeralModStager.repairSpritePaths(raw) { _ in false }
        expect(keep == raw && skip == "0  0 1\r\n", "keep archive fields after optional sprites")
        let fixed = FeralModStager.repairBattleSkins(model)
        expect(fixed.contains("\n6\n6 venice\n1 d\n1 e\n1 f\n"), "body uses this model's art")
        expect(fixed.contains("\n6\n6 venice\n1 d\n1 e 0\n"), "attachment uses this model's art")
        expect(FeralModStager.repairBattleSkins(fixed) == fixed, "do not duplicate skins")
        let broken = model.replacingOccurrences(of: "1 e 0", with: "9 e 0")
        expect(FeralModStager.repairBattleSkins(broken) == broken, "no partial edits to unexpected archive")

        try origEdu.write(to: dataDir.appendingPathComponent("export_descr_unit.txt"), atomically: true, encoding: .utf8)
        try origEdb.write(to: dataDir.appendingPathComponent("export_descr_buildings.txt"), atomically: true, encoding: .utf8)
        try origSmRes.write(to: dataDir.appendingPathComponent("descr_sm_resources.txt"), atomically: true, encoding: .utf8)
        try origReg.write(to: campDir.appendingPathComponent("descr_regions.txt"), atomically: true, encoding: .utf8)
        try origStrat.write(to: campDir.appendingPathComponent("descr_strat.txt"), atomically: true, encoding: .utf8)
        try origMerc.write(to: campDir.appendingPathComponent("descr_mercenaries.txt"), atomically: true, encoding: .utf8)

        // UTF-16LE with FF FE BOM text file containing `{key}\r\nText` (white square box glyph bug).
        let textDir = dataDir.appendingPathComponent("text", isDirectory: true)
        try fm.createDirectory(at: textDir, withIntermediateDirectories: true)
        let origBldgText = "{wooden_pallisade_desc}\r\nA wooden palisade.\r\n{empty_key}\r\n{next_key}Hello\r\n{info_ic_desc_short} \r\n¬--------------\r\n{hash_comment_key} \r\n  # separator\r\n"
        var origBldgTextData = Data([0xFF, 0xFE])
        origBldgTextData.append(origBldgText.data(using: .utf16LittleEndian)!)
        let origBldgTextURL = textDir.appendingPathComponent("export_buildings.txt")
        try origBldgTextData.write(to: origBldgTextURL)

        // Base-only stale custom campaign vs overlay custom campaign.
        let staleCustomDir = dataDir.appendingPathComponent("world/maps/campaign/custom/fourth_era", isDirectory: true)
        try fm.createDirectory(at: staleCustomDir, withIntermediateDirectories: true)
        try "stale".write(to: staleCustomDir.appendingPathComponent("descr_strat.txt"), atomically: true, encoding: .utf8)

        let updDir = tmp.appendingPathComponent("SanitizeUpdate", isDirectory: true)
        let updCustomDir = updDir.appendingPathComponent("data/world/maps/campaign/custom/stormcloak", isDirectory: true)
        try fm.createDirectory(at: updCustomDir, withIntermediateDirectories: true)
        try "overlay".write(to: updCustomDir.appendingPathComponent("descr_strat.txt"), atomically: true, encoding: .utf8)

        let res = try FeralModStager.stageMod(
            modDir: modDir,
            cfgFileName: "SanitizeMod.cfg",
            updateDir: updDir,
            stageKey: "SanitizeMod",
            saveSlotKey: "SanitizeMod",
            skipIntroMovies: true,
            unlimitedReinforcements: true,
            campaignAIXML: nil,
            formationsAITxt: nil,
            pathfindingTxt: nil,
            stagedModsRoot: stagedRoot,
            savesRoot: savesRoot
        )

        let sData = res.stageDir.appendingPathComponent("data", isDirectory: true)
        let sCamp = sData.appendingPathComponent("world/maps/campaign/custom/stormcloak", isDirectory: true)
        let sStaleCamp = sData.appendingPathComponent("world/maps/campaign/custom/fourth_era", isDirectory: true)
        expect(fm.fileExists(atPath: sCamp.appendingPathComponent("descr_strat.txt").path), "overlay custom campaign stormcloak must be staged")
        expect(!fm.fileExists(atPath: sStaleCamp.path), "stale base-only custom campaign fourth_era must be omitted when overlay supplies custom campaigns")

        let stagedBldgTextData = try Data(contentsOf: sData.appendingPathComponent("text/export_buildings.txt"))
        expect(stagedBldgTextData.starts(with: [0xFF, 0xFE]), "staged export_buildings.txt must preserve UTF-16LE BOM")
        let stagedBldgText = String(data: stagedBldgTextData.dropFirst(2), encoding: .utf16LittleEndian) ?? ""
        expect(stagedBldgText.contains("{wooden_pallisade_desc}A wooden palisade."), "expected leading CRLF after {key} stripped, got:\n\(stagedBldgText)")
        expect(stagedBldgText.contains("{empty_key}\r\n{next_key}Hello"), "expected {empty_key}\\r\\n{next_key} preserved, got:\n\(stagedBldgText)")
        expect(stagedBldgText.contains("{info_ic_desc_short} \r\n¬--------------"), "expected {info_ic_desc_short} followed by ¬ comment preserved, got:\n\(stagedBldgText)")
        expect(stagedBldgText.contains("{hash_comment_key} \r\n  # separator"), "expected {hash_comment_key} followed by # comment preserved, got:\n\(stagedBldgText)")
        let afterBldgTextData = try Data(contentsOf: origBldgTextURL)
        expect(afterBldgTextData == origBldgTextData, "original export_buildings.txt must stay untouched")

        let stagedEdu = try String(contentsOf: sData.appendingPathComponent("export_descr_unit.txt"), encoding: .utf8)
        expect(stagedEdu.contains("imperfect, imperfect, imperfect, imperfect"), "expected armour_ug_models comma fix, got:\n\(stagedEdu)")

        let stagedEdb = try String(contentsOf: sData.appendingPathComponent("export_descr_buildings.txt"), encoding: .utf8)
        expect(stagedEdb.contains("levels maormer_port maormer_bchain1 maormer_bchain2"), "expected EDB levels comma fix, got:\n\(stagedEdb)")

        // Verify base-campaign sanitization (separate stage without custom overlay replacing TestCamp).
        let resBase = try FeralModStager.stageMod(
            modDir: modDir,
            cfgFileName: "SanitizeMod.cfg",
            updateDir: nil,
            stageKey: "SanitizeModBase",
            saveSlotKey: "SanitizeModBase",
            skipIntroMovies: true,
            unlimitedReinforcements: true,
            campaignAIXML: nil,
            formationsAITxt: nil,
            pathfindingTxt: nil,
            stagedModsRoot: stagedRoot,
            savesRoot: savesRoot
        )
        let sBaseCamp = resBase.stageDir.appendingPathComponent("data/world/maps/campaign/custom/TestCamp", isDirectory: true)
        let stagedScript = try String(contentsOf: sBaseCamp.appendingPathComponent("testcamp_script.txt"), encoding: .utf8)
        let originalScript = try String(contentsOf: scriptURL, encoding: .utf8)
        expect(stagedScript == good + good && originalScript == bad + good, "repair only malformed staged monitor")
        let stagedReg = try String(contentsOf: sBaseCamp.appendingPathComponent("descr_regions.txt"), encoding: .utf8)
        expect(stagedReg.contains("skyrim, gold") && !stagedReg.contains("old_fort"), "expected unknown hidden resource stripped, got:\n\(stagedReg)")

        let stagedStrat = try String(contentsOf: sBaseCamp.appendingPathComponent("descr_strat.txt"), encoding: .utf8)
        expect(stagedStrat.contains("unit\t\tLegion Knights") && stagedStrat.contains("; [ironcrown-feral sanitized: unknown EDU unit] unit\t\tElite Knights"), "expected unknown EDU unit commented out, got:\n\(stagedStrat)")

        let stagedMerc = try String(contentsOf: sBaseCamp.appendingPathComponent("descr_mercenaries.txt"), encoding: .utf8)
        expect(stagedMerc.contains("regions Valid_Province") && !stagedMerc.contains("Bogus_Province"), "expected invalid merc region dropped, got:\n\(stagedMerc)")

        // Verify originals are untouched.
        let afterEdu = try String(contentsOf: dataDir.appendingPathComponent("export_descr_unit.txt"), encoding: .utf8)
        let afterEdb = try String(contentsOf: dataDir.appendingPathComponent("export_descr_buildings.txt"), encoding: .utf8)
        let afterReg = try String(contentsOf: campDir.appendingPathComponent("descr_regions.txt"), encoding: .utf8)
        let afterStrat = try String(contentsOf: campDir.appendingPathComponent("descr_strat.txt"), encoding: .utf8)
        let afterMerc = try String(contentsOf: campDir.appendingPathComponent("descr_mercenaries.txt"), encoding: .utf8)
        expect(afterEdu == origEdu, "original EDU must stay untouched")
        expect(afterEdb == origEdb, "original EDB must stay untouched")
        expect(afterReg == origReg, "original descr_regions must stay untouched")
        expect(afterStrat == origStrat, "original descr_strat must stay untouched")
        expect(afterMerc == origMerc, "original descr_mercenaries must stay untouched")
    }

    private static func testMapRwmPreservationAndAIContentDigest(in tmp: URL) throws {
        let fm = FileManager.default
        let root = tmp.appendingPathComponent("map-rwm-preserve", isDirectory: true)
        let modDir = root.appendingPathComponent("TestMod", isDirectory: true)
        let mapDir = modDir.appendingPathComponent("data/world/maps/campaign/custom/TestCamp", isDirectory: true)
        let aiDir = root.appendingPathComponent("ai", isDirectory: true)
        let stagedRoot = root.appendingPathComponent("staged", isDirectory: true)
        let savesRoot = root.appendingPathComponent("saves", isDirectory: true)
        try fm.createDirectory(at: mapDir, withIntermediateDirectories: true)
        try fm.createDirectory(at: aiDir, withIntermediateDirectories: true)

        try "[features]\nmod = mods/TestMod\n".write(to: modDir.appendingPathComponent("TestMod.cfg"), atomically: true, encoding: .utf8)
        try "region A\n".write(to: mapDir.appendingPathComponent("descr_regions.txt"), atomically: true, encoding: .utf8)
        // Ship a stale source map.rwm so TestCamp is materialized in the stage (like real mods).
        try Data(repeating: 0x01, count: 16).write(to: mapDir.appendingPathComponent("map.rwm"))
        let aiFile = aiDir.appendingPathComponent("descr_campaign_ai_db.xml")
        try "<ai v=\"1\"/>\n".write(to: aiFile, atomically: true, encoding: .utf8)

        let first = try FeralModStager.stageMod(
            modDir: modDir, cfgFileName: "TestMod.cfg", updateDir: nil,
            stageKey: "TestMod", saveSlotKey: "TestMod",
            skipIntroMovies: true, unlimitedReinforcements: false,
            campaignAIXML: aiFile, formationsAITxt: nil, pathfindingTxt: nil,
            stagedModsRoot: stagedRoot, savesRoot: savesRoot
        )
        expect(first.rebuiltCaches, "first stage must rebuild")

        // Simulate a transcoded base/map_regions.tga inside the stage (newer than an old map.rwm).
        let baseDir = first.stageDir.appendingPathComponent("data/world/maps/base", isDirectory: true)
        try fm.createDirectory(at: baseDir, withIntermediateDirectories: true)
        let stagedRegionsTga = baseDir.appendingPathComponent("map_regions.tga")
        try Data(repeating: 0x22, count: 64).write(to: stagedRegionsTga)
        let futureTgaDate = Date(timeIntervalSinceNow: 60)
        try fm.setAttributes([.modificationDate: futureTgaDate], ofItemAtPath: stagedRegionsTga.path)

        // Simulate Feral generating an older map.rwm inside the stage.
        let stagedRwm = first.stageDir.appendingPathComponent("data/world/maps/campaign/custom/TestCamp/map.rwm")
        let rwmData = Data(repeating: 0xAB, count: 128)
        try rwmData.write(to: stagedRwm)
        let olderRwmDate = Date(timeIntervalSinceNow: -3600)
        try fm.setAttributes([.modificationDate: olderRwmDate], ofItemAtPath: stagedRwm.path)

        // Touch AI file mtime without changing contents: fingerprint must NOT rebuild,
        // and ensurePreservedMapRwmFresh must bump map.rwm >= base/map_regions.tga.
        try fm.setAttributes([.modificationDate: Date(timeIntervalSinceNow: 120)], ofItemAtPath: aiFile.path)
        let second = try FeralModStager.stageMod(
            modDir: modDir, cfgFileName: "TestMod.cfg", updateDir: nil,
            stageKey: "TestMod", saveSlotKey: "TestMod",
            skipIntroMovies: true, unlimitedReinforcements: false,
            campaignAIXML: aiFile, formationsAITxt: nil, pathfindingTxt: nil,
            stagedModsRoot: stagedRoot, savesRoot: savesRoot
        )
        expect(!second.rebuiltCaches, "touching AI file mtime with identical contents must NOT trigger stage rebuild")
        expect(fm.fileExists(atPath: stagedRwm.path), "game-generated map.rwm must remain after no-op launch")
        if let rwmMt = try? stagedRwm.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate,
           let tgaMt = try? stagedRegionsTga.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate {
            expect(rwmMt >= tgaMt, "fast-path launch must ensure preserved map.rwm mtime >= base/map_regions.tga mtime")
        } else {
            expect(false, "could not read mtime for map.rwm / map_regions.tga")
        }

        // Change AI file content (non-map change): stage rebuilds, but map.rwm MUST be preserved
        // and have mtime >= any staged base/map_regions.tga.
        let srcBaseDir = modDir.appendingPathComponent("data/world/maps/base", isDirectory: true)
        try fm.createDirectory(at: srcBaseDir, withIntermediateDirectories: true)
        // Minimal 1x1 32-bit uncompressed TGA so stageBaseMapTgaIfNeeded transcodes it.
        var tga32 = Data(repeating: 0, count: 18 + 4)
        tga32[2] = 2; tga32[12] = 1; tga32[14] = 1; tga32[16] = 32
        let srcRegionsTga = srcBaseDir.appendingPathComponent("map_regions.tga")
        try tga32.write(to: srcRegionsTga)
        let oldSrcDate = Date(timeIntervalSinceNow: -7200)
        try fm.setAttributes([.modificationDate: oldSrcDate], ofItemAtPath: srcRegionsTga.path)
        // Prime manifest for this new source file with a first rebuild.
        let prime = try FeralModStager.stageMod(
            modDir: modDir, cfgFileName: "TestMod.cfg", updateDir: nil,
            stageKey: "TestMod", saveSlotKey: "TestMod",
            skipIntroMovies: true, unlimitedReinforcements: false,
            campaignAIXML: aiFile, formationsAITxt: nil, pathfindingTxt: nil,
            stagedModsRoot: stagedRoot, savesRoot: savesRoot
        )
        expect(prime.rebuiltCaches, "adding base/map_regions.tga must rebuild stage")
        try rwmData.write(to: stagedRwm)
        try fm.setAttributes([.modificationDate: olderRwmDate], ofItemAtPath: stagedRwm.path)

        try "<ai v=\"2\"/>\n".write(to: aiFile, atomically: true, encoding: .utf8)
        let third = try FeralModStager.stageMod(
            modDir: modDir, cfgFileName: "TestMod.cfg", updateDir: nil,
            stageKey: "TestMod", saveSlotKey: "TestMod",
            skipIntroMovies: true, unlimitedReinforcements: false,
            campaignAIXML: aiFile, formationsAITxt: nil, pathfindingTxt: nil,
            stagedModsRoot: stagedRoot, savesRoot: savesRoot
        )
        expect(third.rebuiltCaches, "changing AI file content must rebuild stage")
        expect(fm.fileExists(atPath: stagedRwm.path), "map.rwm must be preserved across non-map AI stage rebuild")
        if let rwmMt = try? stagedRwm.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate,
           let tgaMt = try? stagedRegionsTga.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate {
            expect(rwmMt >= tgaMt, "preserved map.rwm mtime must be >= transcoded base/map_regions.tga mtime after non-map rebuild")
        } else {
            expect(false, "could not read mtime after non-map rebuild")
        }

        // forceCacheRebuild must cleanly discard map.rwm.
        let fourth = try FeralModStager.stageMod(
            modDir: modDir, cfgFileName: "TestMod.cfg", updateDir: nil,
            stageKey: "TestMod", saveSlotKey: "TestMod",
            skipIntroMovies: true, unlimitedReinforcements: false,
            campaignAIXML: aiFile, formationsAITxt: nil, pathfindingTxt: nil,
            stagedModsRoot: stagedRoot, savesRoot: savesRoot,
            forceCacheRebuild: true
        )
        expect(fourth.rebuiltCaches, "forceCacheRebuild must rebuild")
        expect(!fm.fileExists(atPath: stagedRwm.path), "forceCacheRebuild must discard cached map.rwm")
    }

    private static func makeMinimalTgaHeader(width: Int, height: Int) -> Data {
        var data = Data(repeating: 0, count: 18)
        data[2] = 2
        data[12] = UInt8(width & 0xff)
        data[13] = UInt8((width >> 8) & 0xff)
        data[14] = UInt8(height & 0xff)
        data[15] = UInt8((height >> 8) & 0xff)
        data[16] = 24
        return data
    }

    private static func testCompatibleMapRwmAndOverlayFactionTgaDimensions(in tmp: URL) throws {
        let fm = FileManager.default
        let root = tmp.appendingPathComponent("rwm-v7c-and-fe-tga", isDirectory: true)
        let modDir = root.appendingPathComponent("BaseMod", isDirectory: true)
        let updateDir = root.appendingPathComponent("OverlayMod", isDirectory: true)
        let stagedRoot = root.appendingPathComponent("staged", isDirectory: true)
        let savesRoot = root.appendingPathComponent("saves", isDirectory: true)

        let baseCampA = modDir.appendingPathComponent("data/world/maps/campaign/imperial_campaign", isDirectory: true)
        let baseCampB = modDir.appendingPathComponent("data/world/maps/campaign/custom/OtherCamp", isDirectory: true)
        let updateCampA = updateDir.appendingPathComponent("data/world/maps/campaign/imperial_campaign", isDirectory: true)
        try fm.createDirectory(at: baseCampA, withIntermediateDirectories: true)
        try fm.createDirectory(at: baseCampB, withIntermediateDirectories: true)
        try fm.createDirectory(at: updateCampA, withIntermediateDirectories: true)

        try "[features]\nmod = mods/BaseMod\n".write(to: modDir.appendingPathComponent("BaseMod.cfg"), atomically: true, encoding: .utf8)

        // 1. Valid v0x7c source map.rwm (64 bytes starting with 0x7c) vs incompatible M2EX v0x7f (64 bytes).
        var validRwm = Data(repeating: 0x11, count: 64)
        validRwm[0] = 0x7c
        try validRwm.write(to: baseCampA.appendingPathComponent("map.rwm"))

        var m2exRwm = Data(repeating: 0x22, count: 64)
        m2exRwm[0] = 0x7f
        try m2exRwm.write(to: baseCampB.appendingPathComponent("map.rwm"))

        // 2. Overlay supplies 768x768 map_FE.tga; base has stale 384x275 map_england.tga,
        //    matching 768x768 map_spain.tga, and 431x300 terrain map_regions.tga.
        try makeMinimalTgaHeader(width: 768, height: 768).write(to: updateCampA.appendingPathComponent("map_FE.tga"))
        try makeMinimalTgaHeader(width: 384, height: 275).write(to: baseCampA.appendingPathComponent("map_england.tga"))
        try makeMinimalTgaHeader(width: 768, height: 768).write(to: baseCampA.appendingPathComponent("map_spain.tga"))
        try makeMinimalTgaHeader(width: 431, height: 300).write(to: baseCampA.appendingPathComponent("map_regions.tga"))

        let res = try FeralModStager.stageMod(
            modDir: modDir,
            cfgFileName: "BaseMod.cfg",
            updateDir: updateDir,
            stageKey: "BaseMod",
            saveSlotKey: "BaseMod",
            skipIntroMovies: true,
            unlimitedReinforcements: false,
            campaignAIXML: nil,
            formationsAITxt: nil,
            pathfindingTxt: nil,
            stagedModsRoot: stagedRoot,
            savesRoot: savesRoot
        )

        expect(res.omittedMapRwmCount == 1, "only the incompatible v0x7f map.rwm should be omitted, got \(res.omittedMapRwmCount)")

        let stagedValidRwm = res.stageDir.appendingPathComponent("data/world/maps/campaign/imperial_campaign/map.rwm")
        expect(fm.fileExists(atPath: stagedValidRwm.path), "valid v0x7c source map.rwm must be staged")
        let validAttrs = try fm.attributesOfItem(atPath: stagedValidRwm.path)
        expect(validAttrs[.type] as? FileAttributeType == .typeRegular, "valid v0x7c source map.rwm must be a regular file copy, not a symlink")
        let stagedValidRwmData = try Data(contentsOf: stagedValidRwm)
        expect(stagedValidRwmData == validRwm, "staged v0x7c map.rwm contents must match source")

        let stagedM2exRwm = res.stageDir.appendingPathComponent("data/world/maps/campaign/custom/OtherCamp/map.rwm")
        expect(!fm.fileExists(atPath: stagedM2exRwm.path), "M2EX v0x7f map.rwm must be omitted")

        let stagedCampA = res.stageDir.appendingPathComponent("data/world/maps/campaign/imperial_campaign", isDirectory: true)
        expect(fm.fileExists(atPath: stagedCampA.appendingPathComponent("map_FE.tga").path), "overlay map_FE.tga must be staged")
        expect(!fm.fileExists(atPath: stagedCampA.appendingPathComponent("map_england.tga").path), "stale 384x275 base-only map_england.tga must be dropped")
        expect(fm.fileExists(atPath: stagedCampA.appendingPathComponent("map_spain.tga").path), "matching 768x768 base-only map_spain.tga must be preserved")
        expect(fm.fileExists(atPath: stagedCampA.appendingPathComponent("map_regions.tga").path), "431x300 terrain map_regions.tga must be preserved")
    }

    private static func testModAIOverrideMergeAndMoviesXml(in tmp: URL) throws {
        let fm = FileManager.default
        let root = tmp.appendingPathComponent("ai-override-merge", isDirectory: true)
        let modDir = root.appendingPathComponent("CustomAIMod", isDirectory: true)
        let aiDir = root.appendingPathComponent("ai-src", isDirectory: true)
        let stagedRoot = root.appendingPathComponent("staged", isDirectory: true)
        let savesRoot = root.appendingPathComponent("saves", isDirectory: true)
        try fm.createDirectory(at: modDir.appendingPathComponent("data"), withIntermediateDirectories: true)
        try fm.createDirectory(at: aiDir, withIntermediateDirectories: true)

        try "[features]\nmod = mods/CustomAIMod\n".write(
            to: modDir.appendingPathComponent("CustomAIMod.cfg"), atomically: true, encoding: .utf8
        )

        let overrideFormText = """
        begin_formation ai_triple_missiles_in_front
            attack
            ai_priority 1.2
        end_formation
        """
        let modFormText = """
        ; begin_formation commented_out_ignored
        begin_formation ai_triple_missiles_in_front
            attack
            ai_priority 1.0
        end_formation

        begin_formation ai_infantry_on_flanks
            attack
            defend
            ai_priority 1.0
        end_formation
        """
        let overrideCampXML = """
        <?xml version="1.0"?>
        <root>
        <!-- <faction_ai_label name="islam">doc comment must be ignored</faction_ai_label> -->
            <faction_ai_label name="default">
                <invasion_decisions/>
            </faction_ai_label>
        </root>
        """
        let modCampXML = """
        <?xml version="1.0"?>
        <root>
            <faction_ai_label name="default">
                <invasion_decisions><mod_default/></invasion_decisions>
            </faction_ai_label>
            <faction_ai_label name="islam">
                <invasion_decisions><islam_rules/></invasion_decisions>
            </faction_ai_label>
            <faction_ai_label name="mongols">
                <invasion_decisions><mongol_rules/></invasion_decisions>
            </faction_ai_label>
        </root>
        """
        let brokenMoviesXML = """
        <?xml version="1.0"?>
        <root>
            <movie name="event/test.bik"/>
        """

        let overrideFormURL = aiDir.appendingPathComponent("descr_formations_ai_improved.txt")
        let overrideCampURL = aiDir.appendingPathComponent("descr_campaign_ai_db_ex.xml")
        try overrideFormText.write(to: overrideFormURL, atomically: true, encoding: .utf8)
        try overrideCampXML.write(to: overrideCampURL, atomically: true, encoding: .utf8)
        try modFormText.write(to: modDir.appendingPathComponent("data/descr_formations_ai.txt"), atomically: true, encoding: .utf8)
        try modCampXML.write(to: modDir.appendingPathComponent("data/descr_campaign_ai_db.xml"), atomically: true, encoding: .utf8)
        try brokenMoviesXML.write(to: modDir.appendingPathComponent("data/descr_movies_tracks.xml"), atomically: true, encoding: .utf8)

        let res = try FeralModStager.stageMod(
            modDir: modDir,
            cfgFileName: "CustomAIMod.cfg",
            updateDir: nil,
            stageKey: "CustomAIMod",
            saveSlotKey: "CustomAIMod",
            skipIntroMovies: true,
            unlimitedReinforcements: false,
            campaignAIXML: overrideCampURL,
            formationsAITxt: overrideFormURL,
            pathfindingTxt: nil,
            stagedModsRoot: stagedRoot,
            savesRoot: savesRoot
        )

        expect(res.appliedCampaignAI && res.appliedBattleAI, "AI overrides must still report applied")

        let stagedForm = try String(contentsOf: res.stageDir.appendingPathComponent("data/descr_formations_ai.txt"), encoding: .utf8)
        expect(stagedForm.contains("ai_priority 1.2"), "override's ai_triple_missiles_in_front must win")
        expect(!stagedForm.contains("commented_out_ignored"), "commented formation header must not be merged")
        expect(stagedForm.contains("begin_formation ai_infantry_on_flanks"), "mod-unique formation ai_infantry_on_flanks must be preserved")

        let stagedCamp = try String(contentsOf: res.stageDir.appendingPathComponent("data/descr_campaign_ai_db.xml"), encoding: .utf8)
        expect(!stagedCamp.contains("<mod_default/>"), "override's default faction_ai_label must win")
        expect(stagedCamp.contains("<islam_rules/>"), "mod-unique faction_ai_label islam must be preserved")
        expect(stagedCamp.contains("<mongol_rules/>"), "mod-unique faction_ai_label mongols must be preserved")
        let islamIdx = stagedCamp.range(of: "<islam_rules/>")!.lowerBound
        let rootCloseIdx = stagedCamp.range(of: "</root>")!.lowerBound
        expect(islamIdx < rootCloseIdx, "merged faction_ai_label blocks must appear before </root>")

        let stagedMovies = try String(contentsOf: res.stageDir.appendingPathComponent("data/descr_movies_tracks.xml"), encoding: .utf8)
        expect(stagedMovies.contains("</root>"), "missing </root> in descr_movies_tracks.xml must be repaired")

        // Verify data/descr_pathfinding.db is never symlinked into the source mod:
        // copied locally when no pathfinding override is supplied, and omitted when overridden.
        let pfDbSrc = modDir.appendingPathComponent("data/descr_pathfinding.db")
        try Data([0x28, 0x00, 0x00, 0x00]).write(to: pfDbSrc, options: .atomic)
        let pfOverrideURL = aiDir.appendingPathComponent("descr_pathfinding_improved.txt")
        try "version_info { 35 }\n".write(to: pfOverrideURL, atomically: true, encoding: .utf8)

        let resNoPfOverride = try FeralModStager.stageMod(
            modDir: modDir,
            cfgFileName: "CustomAIMod.cfg",
            updateDir: nil,
            stageKey: "CustomAIMod_pf_copy",
            saveSlotKey: "CustomAIMod_pf_copy",
            skipIntroMovies: true,
            unlimitedReinforcements: false,
            campaignAIXML: nil,
            formationsAITxt: nil,
            pathfindingTxt: nil,
            stagedModsRoot: stagedRoot,
            savesRoot: savesRoot
        )
        let stagedPfDbCopy = resNoPfOverride.stageDir.appendingPathComponent("data/descr_pathfinding.db")
        expect(fm.fileExists(atPath: stagedPfDbCopy.path), "descr_pathfinding.db must exist when not overridden")
        let pfAttrs = try fm.attributesOfItem(atPath: stagedPfDbCopy.path)
        expect((pfAttrs[.type] as? FileAttributeType) != .typeSymbolicLink, "descr_pathfinding.db must be a regular copy, never a symlink")

        let resWithPfOverride = try FeralModStager.stageMod(
            modDir: modDir,
            cfgFileName: "CustomAIMod.cfg",
            updateDir: nil,
            stageKey: "CustomAIMod_pf_omit",
            saveSlotKey: "CustomAIMod_pf_omit",
            skipIntroMovies: true,
            unlimitedReinforcements: false,
            campaignAIXML: nil,
            formationsAITxt: nil,
            pathfindingTxt: pfOverrideURL,
            stagedModsRoot: stagedRoot,
            savesRoot: savesRoot
        )
        let stagedPfDbOmit = resWithPfOverride.stageDir.appendingPathComponent("data/descr_pathfinding.db")
        expect(!fm.fileExists(atPath: stagedPfDbOmit.path), "stale descr_pathfinding.db must be omitted when descr_pathfinding.txt is overridden")
    }

    private static func testConfigDiscoveryTraceClampAndGeographyDbIsolation(in tmp: URL) throws {
        let fm = FileManager.default
        let modDir = tmp.appendingPathComponent("FireAndBloodTest", isDirectory: true)
        let dataDir = modDir.appendingPathComponent("data", isDirectory: true)
        let stagedRoot = tmp.appendingPathComponent("staged_fab", isDirectory: true)
        let savesRoot = tmp.appendingPathComponent("saves_fab", isDirectory: true)
        try fm.createDirectory(at: dataDir, withIntermediateDirectories: true)

        let cfgBody = """
        [features]
        mod = mods/FireAndBloodTest
        [log]
        level = * trace
        """
        try cfgBody.write(to: modDir.appendingPathComponent("Configuration.cfg"), atomically: true, encoding: .utf8)
        try cfgBody.write(to: modDir.appendingPathComponent("Configuration - Copy.cfg"), atomically: true, encoding: .utf8)

        // Even without eopData/config/uiCfg.json, clean Configuration.cfg must beat Configuration - Copy.cfg.
        let discovered = ModDiscovery.discoverConfigs(in: modDir.path)
        expect(discovered.first == "Configuration.cfg",
               "Configuration.cfg must rank ahead of Configuration - Copy.cfg, got \(discovered)")

        // With eopData/config/uiCfg.json declaring a specific cfg, that cfg gets top rank.
        try cfgBody.write(to: modDir.appendingPathComponent("LaunchMe.cfg"), atomically: true, encoding: .utf8)
        let eopCfgDir = modDir.appendingPathComponent("eopData/config", isDirectory: true)
        try fm.createDirectory(at: eopCfgDir, withIntermediateDirectories: true)
        try "{\"modCfgFile\": \"LaunchMe.cfg\"}\n".write(
            to: eopCfgDir.appendingPathComponent("uiCfg.json"), atomically: true, encoding: .utf8)
        expect(ModDiscovery.discoverConfigs(in: modDir.path).first == "LaunchMe.cfg",
               "eopData/config/uiCfg.json modCfgFile must take top priority")

        // Wildcard trace logging must be clamped to `* error`; non-trace levels must stay intact.
        let cfgOpts = FeralCfgTranslationOptions(
            vfsModName: "FireAndBloodTest",
            skipIntroMovies: true,
            unlimitedReinforcements: false
        )
        let traceTranslated = FeralCfgTranslator.translate(cfgText: cfgBody, options: cfgOpts)
        expect(traceTranslated.translatedText.contains("level = * error"),
               "level = * trace must be clamped to * error")
        expect(!traceTranslated.translatedText.contains("level = * trace"),
               "level = * trace must not remain in translated cfg")

        let warnCfg = "[features]\nmod = mods/FireAndBloodTest\n[log]\nlevel = * warning\n"
        let warnTranslated = FeralCfgTranslator.translate(cfgText: warnCfg, options: cfgOpts)
        expect(warnTranslated.translatedText.contains("level = * warning"),
               "explicit * warning log level should be preserved")

        // v0x1E descr_geography_new.db and descr_geography.db must be copied locally, never symlinked.
        let geoNewSrc = dataDir.appendingPathComponent("descr_geography_new.db")
        let geoOldSrc = dataDir.appendingPathComponent("descr_geography.db")
        try Data([0x1e, 0x00, 0x00, 0x00, 0x01, 0x02, 0x03, 0x04]).write(to: geoNewSrc, options: .atomic)
        try Data([0x1e, 0x00, 0x00, 0x00, 0x05, 0x06, 0x07, 0x08]).write(to: geoOldSrc, options: .atomic)

        let res = try FeralModStager.stageMod(
            modDir: modDir,
            cfgFileName: "Configuration.cfg",
            updateDir: nil,
            stageKey: "FireAndBloodTest",
            saveSlotKey: "FireAndBloodTest",
            skipIntroMovies: true,
            unlimitedReinforcements: false,
            campaignAIXML: nil,
            formationsAITxt: nil,
            pathfindingTxt: nil,
            stagedModsRoot: stagedRoot,
            savesRoot: savesRoot
        )
        for name in ["descr_geography_new.db", "descr_geography.db"] {
            let staged = res.stageDir.appendingPathComponent("data/\(name)")
            expect(fm.fileExists(atPath: staged.path), "\(name) must exist in stage")
            let attrs = try fm.attributesOfItem(atPath: staged.path)
            expect((attrs[.type] as? FileAttributeType) != .typeSymbolicLink,
                   "\(name) must be copied locally, never symlinked to source mod")
        }
    }
}
