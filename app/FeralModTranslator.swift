import CoreGraphics
import CryptoKit
import Darwin
import Foundation
import ImageIO

struct FeralCfgTranslationOptions: Equatable {
    var vfsModName: String
    var skipIntroMovies: Bool
    var unlimitedReinforcements: Bool
}

struct FeralCfgTranslationResult: Equatable {
    var vfsModName: String
    var translatedText: String
    var strippedKeys: [String]
    var rewroteLogPath: Bool
    var detectedEncoding: String
}

enum FeralCfgTranslator {
    private static let droppedKeys: Set<String> = [
        "features.mod",
        "io.file_first",
        "io.disable_file_cache",
        "video.windowed",
        "video.borderless",
        "video.borderless_window",
        "video.movies",
        "video.event_movies",
        "audio.provider",
        "audio.music_vol",
        "misc.bypass_to_strategy_save",
        "multiplayer.playable",
        "multiplayer.factions",
        "game.auto_management"
    ]

    private static let pathValuedKeys: Set<String> = [
        "log.to",
        "features.mod",
        "misc.bypass_to_strategy_save",
        "io.packs_root",
        "io.filtered"
    ]

    static func readTextLossy(at url: URL) throws -> (text: String, encodingName: String) {
        let data = try Data(contentsOf: url)
        return decodeTextLossy(data)
    }

    static func decodeTextLossy(_ data: Data) -> (text: String, encodingName: String) {
        var payload = data
        if payload.starts(with: [0xEF, 0xBB, 0xBF]) {
            payload = Data(payload.dropFirst(3))
        }
        if var utf8 = String(data: payload, encoding: .utf8) {
            if utf8.hasPrefix("\u{FEFF}") {
                utf8.removeFirst()
            }
            return (utf8, "UTF-8")
        }
        if let cp1252 = String(data: payload, encoding: .windowsCP1252) {
            return (cp1252, "Windows-1252")
        }
        return (String(data: payload, encoding: .isoLatin1) ?? "", "ISO-8859-1")
    }

    static func sanitizeModSegment(_ raw: String) -> String {
        let trimmed = raw
            .precomposedStringWithCanonicalMapping
            .replacingOccurrences(of: "\\", with: "/")
            .split(separator: "/")
            .last
            .map(String.init)?
            .trimmingCharacters(in: .whitespacesAndNewlines) ?? ""

        if trimmed.isEmpty || trimmed == "." || trimmed == ".." || trimmed.contains("..") {
            return "mod"
        }
        let filtered = trimmed.filter { ch in
            ch != "/" && ch != "\\" && ch != "\0" && ch != "\r" && ch != "\n"
        }
        return filtered.isEmpty ? "mod" : filtered
    }

    static func extractVFSModName(fromCfgText text: String, fallbackFolderName: String) -> String {
        let normalized = text
            .replacingOccurrences(of: "\r\n", with: "\n")
            .replacingOccurrences(of: "\r", with: "\n")

        var currentSection = ""
        for rawLine in normalized.components(separatedBy: "\n") {
            let clean = stripCommentsOutsideQuotes(rawLine).trimmingCharacters(in: .whitespacesAndNewlines)
            guard !clean.isEmpty else { continue }

            if clean.hasPrefix("[") && clean.hasSuffix("]") {
                currentSection = String(clean.dropFirst().dropLast())
                    .trimmingCharacters(in: .whitespacesAndNewlines)
                    .lowercased()
                continue
            }

            guard currentSection == "features", let eq = clean.firstIndex(of: "=") else { continue }
            let key = clean[..<eq].trimmingCharacters(in: .whitespacesAndNewlines).lowercased()
            guard key == "mod" else { continue }

            var value = clean[clean.index(after: eq)...].trimmingCharacters(in: .whitespacesAndNewlines)
            value = stripEnclosingQuotes(value)
            value = value.replacingOccurrences(of: "\\", with: "/")
            while value.hasPrefix("/") { value.removeFirst() }
            while value.hasSuffix("/") { value.removeLast() }

            if value.lowercased().hasPrefix("mods/") {
                let remainder = String(value.dropFirst(5))
                if !remainder.isEmpty,
                   !remainder.contains("/"),
                   !remainder.contains("\\"),
                   remainder != ".",
                   remainder != "..",
                   !remainder.contains("..") {
                    return remainder
                }
            }
        }

        return sanitizeModSegment(fallbackFolderName)
    }

    static func translate(
        cfgText: String,
        options: FeralCfgTranslationOptions,
        detectedEncoding: String = "UTF-8"
    ) -> FeralCfgTranslationResult {
        let vfsModName = sanitizeModSegment(options.vfsModName)
        let targetLogPath = "mods/\(vfsModName)/logs/\(vfsModName).system.log.txt"

        let normalized = cfgText
            .replacingOccurrences(of: "\r\n", with: "\n")
            .replacingOccurrences(of: "\r", with: "\n")

        var sectionOrder: [String] = []
        var sectionEntries: [String: [(key: String, value: String)]] = [:]
        var sectionKeyIndices: [String: [String: Int]] = [:]
        var strippedKeys: [String] = []
        var strippedSeen = Set<String>()
        var originalLogTo: String? = nil

        func ensureSection(_ section: String) {
            if sectionEntries[section] == nil {
                sectionOrder.append(section)
                sectionEntries[section] = []
                sectionKeyIndices[section] = [:]
            }
        }

        func setEntry(section: String, key: String, value: String) {
            ensureSection(section)
            if let existingIdx = sectionKeyIndices[section]?[key] {
                sectionEntries[section]?[existingIdx] = (key, value)
            } else {
                let idx = sectionEntries[section]?.count ?? 0
                sectionEntries[section]?.append((key, value))
                sectionKeyIndices[section]?[key] = idx
            }
        }

        func recordStripped(_ fullKey: String) {
            if strippedSeen.insert(fullKey).inserted {
                strippedKeys.append(fullKey)
            }
        }

        var currentSection = ""
        for rawLine in normalized.components(separatedBy: "\n") {
            let clean = stripCommentsOutsideQuotes(rawLine).trimmingCharacters(in: .whitespacesAndNewlines)
            guard !clean.isEmpty else { continue }

            if clean.hasPrefix("[") && clean.hasSuffix("]") {
                let sec = String(clean.dropFirst().dropLast())
                    .trimmingCharacters(in: .whitespacesAndNewlines)
                    .lowercased()
                if isValidIdentifier(sec) {
                    currentSection = sec
                    ensureSection(sec)
                }
                continue
            }

            guard !currentSection.isEmpty, let eq = clean.firstIndex(of: "=") else { continue }
            let rawKey = clean[..<eq].trimmingCharacters(in: .whitespacesAndNewlines).lowercased()
            let rawValue = clean[clean.index(after: eq)...].trimmingCharacters(in: .whitespacesAndNewlines)

            guard isValidIdentifier(rawKey), !rawValue.isEmpty else {
                if !rawKey.isEmpty {
                    recordStripped("\(currentSection).\(rawKey)")
                }
                continue
            }

            let fullKey = "\(currentSection).\(rawKey)"

            if fullKey == "video.borderless" || currentSection == "multiplayer" {
                recordStripped(fullKey)
                continue
            }

            if droppedKeys.contains(fullKey) {
                recordStripped(fullKey)
                continue
            }

            if fullKey == "video.no_background_fmv" && options.skipIntroMovies {
                recordStripped(fullKey)
                continue
            }

            var finalValue = rawValue
            if pathValuedKeys.contains(fullKey) || currentSection == "io" {
                finalValue = finalValue.replacingOccurrences(of: "\\", with: "/")
            }

            if fullKey == "log.to" {
                originalLogTo = finalValue
                continue
            }

            setEntry(section: currentSection, key: rawKey, value: finalValue)
        }

        let rewroteLogPath = (originalLogTo?.caseInsensitiveCompare(targetLogPath) != .orderedSame)
        setEntry(section: "log", key: "to", value: targetLogPath)
        if let idx = sectionKeyIndices["log"]?["level"],
           let existing = sectionEntries["log"]?[idx].value {
            // Modder debug configs often leave `level = * trace` enabled, which floods logs with
            // every file open/pack read and stalls startup/gameplay. Clamp wildcard trace to `* error`.
            let normalized = existing
                .split(whereSeparator: { $0.isWhitespace })
                .map { $0.lowercased() }
                .joined(separator: " ")
            if normalized == "* trace" || normalized == "trace" {
                setEntry(section: "log", key: "level", value: "* error")
            }
        } else {
            setEntry(section: "log", key: "level", value: "* error")
        }

        if options.skipIntroMovies {
            setEntry(section: "video", key: "no_background_fmv", value: "1")
        }
        if options.unlimitedReinforcements {
            setEntry(section: "game", key: "unlimited_men_on_battlefield", value: "1")
        }

        var lines: [String] = [
            "# Generated by Ironcrown",
            "# Source encoding: \(detectedEncoding)"
        ]
        for section in sectionOrder {
            guard let entries = sectionEntries[section], !entries.isEmpty else { continue }
            lines.append("")
            lines.append("[\(section)]")
            for (key, value) in entries {
                lines.append("\(key) = \(value)")
            }
        }
        let text = lines.joined(separator: "\n") + "\n"

        return FeralCfgTranslationResult(
            vfsModName: vfsModName,
            translatedText: text,
            strippedKeys: strippedKeys,
            rewroteLogPath: rewroteLogPath,
            detectedEncoding: detectedEncoding
        )
    }

    private static func stripCommentsOutsideQuotes(_ line: String) -> String {
        var out = ""
        out.reserveCapacity(line.count)
        var inDoubleQuotes = false
        for ch in line {
            if ch == "\"" {
                inDoubleQuotes.toggle()
                out.append(ch)
            } else if !inDoubleQuotes && (ch == "#" || ch == ";") {
                break
            } else {
                out.append(ch)
            }
        }
        return out
    }

    private static func stripEnclosingQuotes(_ value: String) -> String {
        if value.count >= 2 &&
            ((value.hasPrefix("\"") && value.hasSuffix("\"")) ||
             (value.hasPrefix("'") && value.hasSuffix("'"))) {
            return String(value.dropFirst().dropLast()).trimmingCharacters(in: .whitespacesAndNewlines)
        }
        return value
    }

    private static func isValidIdentifier(_ s: String) -> Bool {
        guard !s.isEmpty else { return false }
        return s.allSatisfy { ch in
            ch.isASCII && (ch.isLetter || ch.isNumber || ch == "_" || ch == "-" || ch == ".")
        }
    }
}

struct StagedModResult {
    let stageDir: URL
    let vfsModName: String
    let translatedCfgURL: URL
    let translatedCfgRelativeVFSPath: String
    let savesDir: URL
    let logsDir: URL
    let rebuiltCaches: Bool
    let omittedStringsBinCount: Int
    let preservedOrphanStringsBinCount: Int
    let omittedMapRwmCount: Int
    let bikWithoutMovCount: Int
    var kingdomsAssetsExtractedCount: Int = 0
    let appliedCampaignAI: Bool
    let appliedBattleAI: Bool
    let cfgSummary: FeralCfgTranslationResult
}

enum FeralModStagerError: LocalizedError {
    case unmanagedStageDirectory(URL)
    case missingModDirectory(URL)

    var errorDescription: String? {
        switch self {
        case .unmanagedStageDirectory(let url):
            return "Refusing to overwrite unmanaged directory at \(url.path) (missing \(ModOverlay.markerFileName) marker)."
        case .missingModDirectory(let url):
            return "Mod directory does not exist: \(url.path)"
        }
    }
}

enum FeralModStager {
    static let fingerprintFileName = ".ironcrown-stage-fingerprint.json"
    static let translatedCfgFileName = "ironcrown_feral.cfg"
    // 7: stop rewriting battle_models.modeldb (the v6 "count fix" corrupted it -> bad_alloc at startup).
    // 8: drop unused descr_engines.txt entries whose reference_points file exists nowhere (WTW).
    // 9: normalize Windows backslashes in data/menu/*.lnt and materialize+transcode .bik -> .mov into fmv-cache.
    // 10: also extract Kingdoms-campaign-only files referenced from the mod's data/*.txt|*.xml
    //     (e.g. sounds/Effect_EVT/barrel_fly.evt -> Tsardoms FatalError 361 on battle load).
    // 11: Kingdoms-only reference scan also covers data/world/maps/** and unit_models/*.modeldb;
    //     evt_file references that exist nowhere get an empty placeholder .evt.
    // 12: post-stage mod data integrity sanitization (EDU armour_ug_models commas, descr_strat
    //     unknown EDU units, EDB levels commas, descr_regions unknown hidden resources,
    //     descr_mercenaries unknown regions).
    // 13: UTF-16-safe data/text/*.txt leading-newline stripping after {key} (fixes white square
    //     box glyph in .cuf fonts) and overlay custom-campaign replacement (drops stale base-only
    //     custom campaigns like fourth_era when an overhaul overlay supplies custom campaigns).
    // 14–15: extended roster art, campaign monitors, legion lines, city cards and optional sprites.
    // 19: preserve ¬/# comment lines after {key} in data/text/*.txt so single-space *_desc_short keys are not dropped.
    // 20: stage compatible v0x7c source map.rwm as regular copies; drop dimension-mismatched base map_<faction>.tga when overlay supplies map_FE.tga.
    // 21: merge mod-unique formations into descr_formations_ai.txt override, mod-unique <faction_ai_label> blocks into descr_campaign_ai_db.xml override, and repair missing </root> in descr_movies_tracks.xml.
    // 22: never symlink data/descr_pathfinding.db into the source mod (omit when descr_pathfinding.txt is overridden; copy locally otherwise) so Feral cannot write back into original mods.
    // 23: copy data/descr_geography.db and data/descr_geography_new.db locally into stage (never symlink into source mods) and clamp wildcard '* trace' cfg log levels.
    private static let schemaVersion = 23
    private static let tsardomsStageSchemaVersion = 23

    private struct StageFingerprint: Codable, Equatable {
        let schemaVersion: Int
        let modDirPath: String
        let updateDirPath: String?
        let gameDataDirPath: String?
        let vfsModName: String
        let campaignAIPath: String?
        let campaignAIMTime: TimeInterval?
        let formationsAIPath: String?
        let formationsAIMTime: TimeInterval?
        let pathfindingPath: String?
        let pathfindingMTime: TimeInterval?
        let modDataTextMTime: TimeInterval?
        let updateDataTextMTime: TimeInterval?
        let modMapsMTime: TimeInterval?
        let updateMapsMTime: TimeInterval?
        let extraMTimes: [String: TimeInterval]
    }

    private struct StageManifest: Codable {
        let fingerprint: StageFingerprint
        let omittedStringsBinCount: Int
        let preservedOrphanStringsBinCount: Int
        let omittedMapRwmCount: Int
        let bikWithoutMovCount: Int
        let kingdomsAssetsExtractedCount: Int?
        let appliedCampaignAI: Bool
        let appliedBattleAI: Bool
    }

    private struct StageBuildCounts {
        var omittedStringsBinCount = 0
        var preservedOrphanStringsBinCount = 0
        var omittedMapRwmCount = 0
        var appliedCampaignAI = false
        var appliedBattleAI = false
    }

    static func stageVanillaAIOverrides(
        campaignAIXML: URL?,
        formationsAITxt: URL?,
        pathfindingTxt: URL?,
        destDir: URL = AppConstants.stagedAIDir
    ) throws -> [FeralPreferencesStore.VFSFileMapping] {
        let fm = FileManager.default
        if fm.fileExists(atPath: destDir.path) {
            try fm.removeItem(at: destDir)
        }
        var mappings: [FeralPreferencesStore.VFSFileMapping] = []

        func stageOne(_ src: URL?, targetName: String) throws {
            guard let src, fm.fileExists(atPath: src.path) else { return }
            try fm.createDirectory(at: destDir, withIntermediateDirectories: true)
            let dst = destDir.appendingPathComponent(targetName, isDirectory: false)
            try copyOrCloneFile(from: src, to: dst)
            mappings.append(
                FeralPreferencesStore.VFSFileMapping(
                    srcWindowsPath: "${DozeAppInstall}\\data\\\(targetName)",
                    dstPosixPath: dst.path
                )
            )
        }

        try stageOne(campaignAIXML, targetName: "descr_campaign_ai_db.xml")
        try stageOne(formationsAITxt, targetName: "descr_formations_ai.txt")
        try stageOne(pathfindingTxt, targetName: "descr_pathfinding.txt")
        return mappings
    }

    @discardableResult
    static func clearModStageCache(
        stageKey: String,
        stagedModsRoot: URL = AppConstants.stagedModsDir
    ) -> Bool {
        let safeKey = sanitizeStageKey(stageKey)
        let fp = stagedModsRoot
            .appendingPathComponent(safeKey, isDirectory: true)
            .appendingPathComponent(fingerprintFileName, isDirectory: false)
        guard FileManager.default.fileExists(atPath: fp.path) else { return false }
        try? FileManager.default.removeItem(at: fp)
        return true
    }

    @discardableResult
    static func clearAllStagedModCaches(
        stagedModsRoot: URL = AppConstants.stagedModsDir
    ) -> Int {
        let fm = FileManager.default
        guard let children = try? fm.contentsOfDirectory(
            at: stagedModsRoot,
            includingPropertiesForKeys: [.isDirectoryKey],
            options: [.skipsHiddenFiles]
        ) else {
            return 0
        }
        var count = 0
        for child in children {
            let fp = child.appendingPathComponent(fingerprintFileName, isDirectory: false)
            if fm.fileExists(atPath: fp.path) {
                try? fm.removeItem(at: fp)
                count += 1
            }
        }
        return count
    }

    static func stageMod(
        modDir: URL,
        cfgFileName: String?,
        updateDir: URL?,
        stageKey: String,
        saveSlotKey: String,
        skipIntroMovies: Bool,
        unlimitedReinforcements: Bool,
        campaignAIXML: URL?,
        formationsAITxt: URL?,
        pathfindingTxt: URL?,
        stagedModsRoot: URL = AppConstants.stagedModsDir,
        savesRoot: URL = AppConstants.savesDir,
        gameDataDir: URL? = nil,
        fmvCacheDir: URL? = AppConstants.fmvCacheDir,
        forceCacheRebuild: Bool = false,
        m2exMode: Bool = false
    ) throws -> StagedModResult {
        let fm = FileManager.default
        var modIsDir: ObjCBool = false
        guard fm.fileExists(atPath: modDir.path, isDirectory: &modIsDir), modIsDir.boolValue else {
            throw FeralModStagerError.missingModDirectory(modDir)
        }

        let safeStageKey = sanitizeStageKey(stageKey)
        let safeSaveKey = sanitizeStageKey(saveSlotKey)
        let stageDir = stagedModsRoot.appendingPathComponent(safeStageKey, isDirectory: true)
        let savesDir = savesRoot.appendingPathComponent(safeSaveKey, isDirectory: true)
        try fm.createDirectory(at: stagedModsRoot, withIntermediateDirectories: true)
        try seedSavesIfNeeded(from: modDir, into: savesDir)

        let sourceCfg = try readEffectiveCfg(modDir: modDir, updateDir: updateDir, cfgFileName: cfgFileName)
        let resolvedVFSModName = FeralCfgTranslator.extractVFSModName(
            fromCfgText: sourceCfg.text,
            fallbackFolderName: modDir.lastPathComponent
        )

        let cfgResult = FeralCfgTranslator.translate(
            cfgText: sourceCfg.text,
            options: FeralCfgTranslationOptions(
                vfsModName: resolvedVFSModName,
                skipIntroMovies: skipIntroMovies,
                unlimitedReinforcements: unlimitedReinforcements
            ),
            detectedEncoding: sourceCfg.encodingName
        )

        let isTsardoms = cfgResult.vfsModName.caseInsensitiveCompare("Tsardoms-3.0") == .orderedSame
        let fingerprint = buildFingerprint(
            modDir: modDir,
            updateDir: updateDir,
            gameDataDir: gameDataDir,
            vfsModName: cfgResult.vfsModName,
            isTsardoms: isTsardoms,
            campaignAIXML: campaignAIXML,
            formationsAITxt: formationsAITxt,
            pathfindingTxt: pathfindingTxt
        )

        let manifestURL = stageDir.appendingPathComponent(fingerprintFileName, isDirectory: false)
        let existingManifest = readManifest(at: manifestURL)
        let hasMarker = fm.fileExists(atPath: stageDir.appendingPathComponent(ModOverlay.markerFileName).path)

        let needsRebuild = forceCacheRebuild
            || !hasMarker
            || existingManifest == nil
            || existingManifest?.fingerprint != fingerprint

        let cfgDestURL = stageDir.appendingPathComponent(translatedCfgFileName, isDirectory: false)
        let logsDir = stageDir.appendingPathComponent("logs", isDirectory: true)
        let relativeCfgVFSPath = "mods/\(cfgResult.vfsModName)/\(translatedCfgFileName)"

        if !needsRebuild, let existingManifest {
            try ensureRuntimeDirectories(stageDir: stageDir, savesDir: savesDir, modDir: modDir, updateDir: updateDir)
            discardGameGeneratedEventBank(stageDir: stageDir, modDir: modDir, updateDir: updateDir)
            ensurePreservedMapRwmFresh(inStageDir: stageDir)
            try cfgResult.translatedText.write(to: cfgDestURL, atomically: true, encoding: .utf8)
            var currentBikWithoutMov = existingManifest.bikWithoutMovCount
            if currentBikWithoutMov > 0, let fmvCacheDir {
                transcodeMissingFmvMovs(inStageDir: stageDir, fmvCacheDir: fmvCacheDir)
                currentBikWithoutMov = countBikWithoutMovInStage(stageDir: stageDir)
            }
            return StagedModResult(
                stageDir: stageDir,
                vfsModName: cfgResult.vfsModName,
                translatedCfgURL: cfgDestURL,
                translatedCfgRelativeVFSPath: relativeCfgVFSPath,
                savesDir: savesDir,
                logsDir: logsDir,
                rebuiltCaches: false,
                omittedStringsBinCount: existingManifest.omittedStringsBinCount,
                preservedOrphanStringsBinCount: existingManifest.preservedOrphanStringsBinCount,
                omittedMapRwmCount: existingManifest.omittedMapRwmCount,
                bikWithoutMovCount: currentBikWithoutMov,
                kingdomsAssetsExtractedCount: existingManifest.kingdomsAssetsExtractedCount ?? 0,
                appliedCampaignAI: existingManifest.appliedCampaignAI,
                appliedBattleAI: existingManifest.appliedBattleAI,
                cfgSummary: cfgResult
            )
        }

        try verifyExistingStageDirSafeToReplace(stageDir)

        let tempStageDir = stagedModsRoot.appendingPathComponent(
            ".ironcrown-staging-\(safeStageKey)-\(UUID().uuidString)",
            isDirectory: true
        )
        try fm.createDirectory(at: tempStageDir, withIntermediateDirectories: true)
        fm.createFile(atPath: tempStageDir.appendingPathComponent(ModOverlay.markerFileName).path, contents: Data())

        var counts = StageBuildCounts()
        do {
            let materializedDirs = try collectMaterializedDirs(
                modDir: modDir,
                updateDir: updateDir,
                hasAIOverrides: (campaignAIXML != nil || formationsAITxt != nil || pathfindingTxt != nil)
            )

            try populateStageTree(
                relPath: "",
                modSubdir: modDir,
                updateSubdir: updateDir,
                destDir: tempStageDir,
                materializedDirs: materializedDirs,
                campaignAIXML: campaignAIXML,
                formationsAITxt: formationsAITxt,
                pathfindingTxt: pathfindingTxt,
                gameDataDir: gameDataDir,
                tsardomsTextures: isTsardoms,
                counts: &counts
            )

            try sanitizeStagedModDataIntegrity(inStageDir: tempStageDir, game: gameDataDir, isTsardoms: isTsardoms)
            if isTsardoms {
                try repairTsardomsStage(tempStageDir, game: gameDataDir)
            }

            // Preserve user's existing staged preferences if rebuilding an already-staged mod,
            // while removing any mod-bundled keys.dat that could clobber user keybindings.
            let existingPrefs = stageDir.appendingPathComponent("preferences", isDirectory: true)
            let tempPrefs = tempStageDir.appendingPathComponent("preferences", isDirectory: true)
            var existingPrefsIsDir: ObjCBool = false
            if fm.fileExists(atPath: existingPrefs.path, isDirectory: &existingPrefsIsDir),
               existingPrefsIsDir.boolValue,
               (try? fm.contentsOfDirectory(atPath: existingPrefs.path))?.isEmpty == false {
                try fm.moveItem(at: existingPrefs, to: tempPrefs)
                if let staleKeys = findChildCaseInsensitive(in: tempPrefs, named: "keys.dat"),
                   (findSubdirCaseInsensitive(in: modDir, components: ["preferences"]).flatMap { findChildCaseInsensitive(in: $0, named: "keys.dat") } != nil
                    || updateDir.flatMap({ findSubdirCaseInsensitive(in: $0, components: ["preferences"]).flatMap { findChildCaseInsensitive(in: $0, named: "keys.dat") } }) != nil) {
                    try? fm.removeItem(at: staleKeys)
                }
            }

            if !forceCacheRebuild,
               let oldFp = existingManifest?.fingerprint,
               mapSourcesUnchanged(old: oldFp, new: fingerprint) {
                preserveGameGeneratedMapRwm(from: stageDir, to: tempStageDir)
            }

            try ensureRuntimeDirectories(stageDir: tempStageDir, savesDir: savesDir, modDir: modDir, updateDir: updateDir)

            let tempCfgURL = tempStageDir.appendingPathComponent(translatedCfgFileName, isDirectory: false)
            try cfgResult.translatedText.write(to: tempCfgURL, atomically: true, encoding: .utf8)

            let kingdomsCount = FeralPackReader.extractMissingKingdomsAssets(
                into: tempStageDir,
                gameDataDir: gameDataDir
            )
            FeralPackReader.stubMissingEventFiles(stageDir: tempStageDir, gameDataDir: gameDataDir)

            if let fmvCacheDir {
                transcodeMissingFmvMovs(inStageDir: tempStageDir, fmvCacheDir: fmvCacheDir)
            }
            let bikCount = countBikWithoutMovInStage(stageDir: tempStageDir)
            let newManifest = StageManifest(
                fingerprint: fingerprint,
                omittedStringsBinCount: counts.omittedStringsBinCount,
                preservedOrphanStringsBinCount: counts.preservedOrphanStringsBinCount,
                omittedMapRwmCount: counts.omittedMapRwmCount,
                bikWithoutMovCount: bikCount,
                kingdomsAssetsExtractedCount: kingdomsCount,
                appliedCampaignAI: counts.appliedCampaignAI,
                appliedBattleAI: counts.appliedBattleAI
            )
            try writeManifest(newManifest, to: tempStageDir.appendingPathComponent(fingerprintFileName, isDirectory: false))

            if (try? fm.destinationOfSymbolicLink(atPath: stageDir.path)) != nil || fm.fileExists(atPath: stageDir.path) {
                try fm.removeItem(at: stageDir)
            }
            try fm.moveItem(at: tempStageDir, to: stageDir)

            return StagedModResult(
                stageDir: stageDir,
                vfsModName: cfgResult.vfsModName,
                translatedCfgURL: cfgDestURL,
                translatedCfgRelativeVFSPath: relativeCfgVFSPath,
                savesDir: savesDir,
                logsDir: logsDir,
                rebuiltCaches: true,
                omittedStringsBinCount: counts.omittedStringsBinCount,
                preservedOrphanStringsBinCount: counts.preservedOrphanStringsBinCount,
                omittedMapRwmCount: counts.omittedMapRwmCount,
                bikWithoutMovCount: bikCount,
                kingdomsAssetsExtractedCount: kingdomsCount,
                appliedCampaignAI: counts.appliedCampaignAI,
                appliedBattleAI: counts.appliedBattleAI,
                cfgSummary: cfgResult
            )
        } catch {
            try? fm.removeItem(at: tempStageDir)
            throw error
        }
    }

    // MARK: - Staging Helpers

    private static let skippedTopLevelNames: Set<String> = [
        "log",
        "logs",
        "replays",
        "saves",
        "script_save_tmp",
        "preferences",
        ".ds_store",
        ModOverlay.markerFileName,
        fingerprintFileName,
        translatedCfgFileName
    ]

    /// Mods that ship data/sounds/*.idx without the matching .dat (TESTWUP Enhanced) make Feral pack
    /// the sound banks from loose files on first launch, writing events.dat/events.idx into the stage.
    /// Feral's own event parser then runs off the end of that game-written events bank on the NEXT
    /// launch (SIGSEGV in strlen, 0x100243e36 <- sound events loader 0x1003cec8f). Discard only the
    /// game-generated events bank (regular files, ~8 MB) before each launch so it is rebuilt in memory
    /// the way the working first launch does; Music/SFX/Voice banks are kept.
    static func discardGameGeneratedEventBank(stageDir: URL, modDir: URL, updateDir: URL?) {
        let fm = FileManager.default
        func shipsEventsDat(_ root: URL?) -> Bool {
            guard let root,
                  let sounds = findSubdirCaseInsensitive(in: root, components: ["data", "sounds"]) else {
                return false
            }
            return findChildCaseInsensitive(in: sounds, named: "events.dat") != nil
        }
        guard !shipsEventsDat(modDir), !shipsEventsDat(updateDir),
              let stagedSounds = findSubdirCaseInsensitive(in: stageDir, components: ["data", "sounds"]) else {
            return
        }
        for name in ["events.dat", "events.idx"] {
            guard let url = findChildCaseInsensitive(in: stagedSounds, named: name),
                  let vals = try? url.resourceValues(forKeys: [.isSymbolicLinkKey, .isRegularFileKey]),
                  vals.isSymbolicLink != true, vals.isRegularFile == true else {
                continue
            }
            try? fm.removeItem(at: url)
        }
    }

    private static func sanitizeStageKey(_ raw: String) -> String {
        let trimmed = raw
            .precomposedStringWithCanonicalMapping
            .trimmingCharacters(in: .whitespacesAndNewlines)
        let cleaned = trimmed.map { ch -> Character in
            if ch == "/" || ch == "\\" || ch == "\0" { return "_" }
            return ch
        }
        let s = String(cleaned)
        if s.isEmpty || s == "." || s == ".." { return "mod" }
        return s
    }

    private static func normalizedName(_ url: URL) -> String {
        normalizedString(url.lastPathComponent)
    }

    private static func normalizedString(_ s: String) -> String {
        s.precomposedStringWithCanonicalMapping.lowercased()
    }

    private static func nfcFileName(_ url: URL) -> String {
        url.lastPathComponent.precomposedStringWithCanonicalMapping
    }

    private static func readEffectiveCfg(
        modDir: URL,
        updateDir: URL?,
        cfgFileName: String?
    ) throws -> (text: String, encodingName: String) {
        let resolvedCfgName: String?
        if let cfgFileName, !cfgFileName.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty {
            resolvedCfgName = cfgFileName.trimmingCharacters(in: .whitespacesAndNewlines)
        } else {
            resolvedCfgName = ModDiscovery.discoverConfigs(in: modDir.path).first
        }

        if let resolvedCfgName {
            if let updateDir,
               let updateCfg = findChildCaseInsensitive(in: updateDir, named: resolvedCfgName) {
                return try FeralCfgTranslator.readTextLossy(at: updateCfg)
            }
            if let modCfg = findChildCaseInsensitive(in: modDir, named: resolvedCfgName) {
                return try FeralCfgTranslator.readTextLossy(at: modCfg)
            }
        }
        return ("", "UTF-8")
    }

    private static func findChildCaseInsensitive(in dir: URL, named target: String) -> URL? {
        let targetNorm = normalizedString(target)
        let listDir = dir.resolvingSymlinksInPath()
        guard let items = try? FileManager.default.contentsOfDirectory(at: listDir, includingPropertiesForKeys: nil) else {
            return nil
        }
        guard let match = items.first(where: { normalizedName($0) == targetNorm }) else {
            return nil
        }
        return dir.appendingPathComponent(match.lastPathComponent)
    }

    private static func findSubdirCaseInsensitive(in dir: URL, components: [String]) -> URL? {
        var cur = dir
        for comp in components {
            guard let next = findChildCaseInsensitive(in: cur, named: comp) else {
                return nil
            }
            var isDir: ObjCBool = false
            guard FileManager.default.fileExists(atPath: next.path, isDirectory: &isDir), isDir.boolValue else {
                return nil
            }
            cur = next
        }
        return cur
    }

    private static func mtimeSeconds(_ url: URL?) -> TimeInterval? {
        guard let url else { return nil }
        return (try? url.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate)?
            .timeIntervalSince1970
    }

    /// Deterministic 53-bit content digest (FNV-1a masked to IEEE-754 Double exact integer range)
    /// so bundled AI files whose mtime changes on app rebuild do not invalidate staged mod caches.
    private static func contentDigestExactDouble(_ url: URL?) -> TimeInterval? {
        guard let url, let data = try? Data(contentsOf: url) else { return nil }
        var hash: UInt64 = 0xcbf2_9ce4_8422_2325
        for byte in data {
            hash ^= UInt64(byte)
            hash = hash &* 0x0100_0000_01b3
        }
        return TimeInterval(hash & 0x001f_ffff_ffff_ffff)
    }

    private static func mapSourcesUnchanged(old: StageFingerprint, new: StageFingerprint) -> Bool {
        guard old.modDirPath == new.modDirPath,
              old.updateDirPath == new.updateDirPath,
              old.modMapsMTime == new.modMapsMTime,
              old.updateMapsMTime == new.updateMapsMTime else {
            return false
        }
        func mapEntries(_ dict: [String: TimeInterval]) -> [String: TimeInterval] {
            dict.filter { key, _ in
                key.contains(":maps") || key.contains(":camp:") || key.contains(":custom:")
            }
        }
        return mapEntries(old.extraMTimes) == mapEntries(new.extraMTimes)
    }

    /// Copies game-generated regular `map.rwm` files from the previous stage when only non-map
    /// inputs (e.g. AI overrides or launcher rebuild) changed, avoiding a ~25-45s regeneration freeze.
    private static func preserveGameGeneratedMapRwm(from oldStageDir: URL, to newStageDir: URL) {
        let fm = FileManager.default
        guard let oldMapsRoot = findSubdirCaseInsensitive(in: oldStageDir, components: ["data", "world", "maps"]),
              let enumerator = fm.enumerator(
                at: oldMapsRoot,
                includingPropertiesForKeys: [.isSymbolicLinkKey, .isRegularFileKey, .fileSizeKey],
                options: [.skipsHiddenFiles]
              ) else {
            return
        }
        let baseComponents = oldStageDir.standardizedFileURL.pathComponents
        for case let item as URL in enumerator {
            guard item.lastPathComponent.lowercased() == "map.rwm",
                  let vals = try? item.resourceValues(forKeys: [.isSymbolicLinkKey, .isRegularFileKey, .fileSizeKey]),
                  vals.isSymbolicLink != true,
                  vals.isRegularFile == true,
                  (vals.fileSize ?? 0) > 0 else {
                continue
            }
            let itemComponents = item.standardizedFileURL.pathComponents
            guard itemComponents.count > baseComponents.count,
                  Array(itemComponents.prefix(baseComponents.count)) == baseComponents else {
                continue
            }
            let relComponents = itemComponents.dropFirst(baseComponents.count)
            var dest = newStageDir
            for comp in relComponents {
                dest.appendPathComponent(comp)
            }
            let parent = dest.deletingLastPathComponent()
            guard let parentVals = try? parent.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey]),
                  parentVals.isDirectory == true,
                  parentVals.isSymbolicLink != true,
                  !fm.fileExists(atPath: dest.path) else {
                continue
            }
            try? fm.copyItem(at: item, to: dest)
            // Keep preserved map.rwm strictly newer than staged map inputs so Feral skips recompilation.
            try? fm.setAttributes([.modificationDate: Date()], ofItemAtPath: dest.path)
        }
    }

    /// On a fast `!needsRebuild` launch (map sources already proven unchanged by the fingerprint),
    /// ensure any preserved game-generated regular `map.rwm` is not older than staged base map TGAs
    /// (such as transcoded `data/world/maps/base/map_regions.tga`). This heals existing stages so
    /// Feral does not block for ~20-40s recompiling `map.rwm` on campaign start.
    private static func ensurePreservedMapRwmFresh(inStageDir stageDir: URL) {
        let fm = FileManager.default
        guard let mapsRoot = findSubdirCaseInsensitive(in: stageDir, components: ["data", "world", "maps"]),
              let baseDir = findSubdirCaseInsensitive(in: mapsRoot, components: ["base"]) else {
            return
        }
        var newestBaseMtime: Date?
        if let baseItems = try? fm.contentsOfDirectory(
            at: baseDir,
            includingPropertiesForKeys: [.isSymbolicLinkKey, .isRegularFileKey, .contentModificationDateKey],
            options: [.skipsHiddenFiles]
        ) {
            for item in baseItems {
                let name = item.lastPathComponent.lowercased()
                guard baseMapTgaNames.contains(name),
                      let vals = try? item.resourceValues(forKeys: [.isSymbolicLinkKey, .isRegularFileKey, .contentModificationDateKey]),
                      vals.isSymbolicLink != true,
                      vals.isRegularFile == true,
                      let mt = vals.contentModificationDate else {
                    continue
                }
                if newestBaseMtime == nil || mt > newestBaseMtime! {
                    newestBaseMtime = mt
                }
            }
        }
        guard let threshold = newestBaseMtime,
              let enumerator = fm.enumerator(
                at: mapsRoot,
                includingPropertiesForKeys: [.isSymbolicLinkKey, .isRegularFileKey, .fileSizeKey, .contentModificationDateKey],
                options: [.skipsHiddenFiles]
              ) else {
            return
        }
        let bumpDate = Date() > threshold ? Date() : threshold.addingTimeInterval(1)
        for case let item as URL in enumerator {
            guard item.lastPathComponent.lowercased() == "map.rwm",
                  let vals = try? item.resourceValues(forKeys: [.isSymbolicLinkKey, .isRegularFileKey, .fileSizeKey, .contentModificationDateKey]),
                  vals.isSymbolicLink != true,
                  vals.isRegularFile == true,
                  (vals.fileSize ?? 0) > 0,
                  let rwmMtime = vals.contentModificationDate,
                  rwmMtime < threshold else {
                continue
            }
            try? fm.setAttributes([.modificationDate: bumpDate], ofItemAtPath: item.path)
        }
    }

    private static func buildFingerprint(
        modDir: URL,
        updateDir: URL?,
        gameDataDir: URL?,
        vfsModName: String,
        isTsardoms: Bool,
        campaignAIXML: URL?,
        formationsAITxt: URL?,
        pathfindingTxt: URL?
    ) -> StageFingerprint {
        let modDataText = findSubdirCaseInsensitive(in: modDir, components: ["data", "text"])
        let updateDataText = updateDir.flatMap { findSubdirCaseInsensitive(in: $0, components: ["data", "text"]) }
        let modMaps = findSubdirCaseInsensitive(in: modDir, components: ["data", "world", "maps"])
        let updateMaps = updateDir.flatMap { findSubdirCaseInsensitive(in: $0, components: ["data", "world", "maps"]) }

        var extraMTimes: [String: TimeInterval] = [:]
        for (prefix, root) in [("mod", modDir), ("upd", updateDir)].compactMap({ $0.1 == nil ? nil : ($0.0, $0.1!) }) {
            let watched: [(String, [String])] = [
                ("edu", ["data", "export_descr_unit.txt"]),
                ("edb", ["data", "export_descr_buildings.txt"]),
                ("factions", ["data", "descr_sm_factions.txt"]),
                ("cultures", ["data", "descr_cultures.txt"]),
                ("resources", ["data", "descr_sm_resources.txt"]),
                ("unitText", ["data", "text", "export_units.txt"]),
                ("sprites", ["data", "unit_sprites"]),
                ("extraSprites", ["data", "unit_sprites", "UPadds"]),
                ("geodb_old", ["data", "descr_geography.db"]),
                ("geodb", ["data", "descr_geography_new.db"]),
                ("pfdb", ["data", "descr_pathfinding.db"]),
                ("pftxt", ["data", "descr_pathfinding.txt"]),
                ("formations_ai", ["data", "descr_formations_ai.txt"]),
                ("campaign_ai", ["data", "descr_campaign_ai_db.xml"]),
                ("movies_tracks", ["data", "descr_movies_tracks.xml"]),
                ("modeldb", ["data", "unit_models", "battle_models.modeldb"]),
                ("maps_base", ["data", "world", "maps", "base"]),
                ("maps_campaign", ["data", "world", "maps", "campaign"]),
                ("sounds", ["data", "sounds"])
            ]
            for (tag, comps) in watched {
                var cur: URL? = root
                for comp in comps {
                    guard let c = cur else { break }
                    cur = findChildCaseInsensitive(in: c, named: comp)
                }
                if let resolved = cur, let mt = mtimeSeconds(resolved) {
                    extraMTimes["\(prefix):\(tag)"] = mt
                }
            }
            if let campDir = findSubdirCaseInsensitive(in: root, components: ["data", "world", "maps", "campaign"]),
               let subs = try? FileManager.default.contentsOfDirectory(at: campDir, includingPropertiesForKeys: nil, options: [.skipsHiddenFiles]) {
                for sub in subs {
                    if let mt = mtimeSeconds(sub) {
                        extraMTimes["\(prefix):camp:\(sub.lastPathComponent.lowercased())"] = mt
                    }
                    if let customSubs = try? FileManager.default.contentsOfDirectory(at: sub, includingPropertiesForKeys: nil, options: [.skipsHiddenFiles]) {
                        for csub in customSubs {
                            if sub.lastPathComponent.lowercased() == "custom" {
                                for name in ["descr_strat.txt", "descr_regions.txt", "descr_mercenaries.txt",
                                             "\(csub.lastPathComponent.lowercased())_script.txt"] {
                                    if let child = findChildCaseInsensitive(in: csub, named: name), let mt = mtimeSeconds(child) {
                                        extraMTimes["\(prefix):custom:\(csub.lastPathComponent):\(name)"] = mt
                                    }
                                }
                            }
                            if let cmt = mtimeSeconds(csub) {
                                extraMTimes["\(prefix):camp:\(sub.lastPathComponent.lowercased()):\(csub.lastPathComponent.lowercased())"] = cmt
                            }
                        }
                    }
                }
            }
        }

        return StageFingerprint(
            schemaVersion: isTsardoms ? tsardomsStageSchemaVersion : schemaVersion,
            modDirPath: modDir.standardizedFileURL.path,
            updateDirPath: updateDir?.standardizedFileURL.path,
            gameDataDirPath: gameDataDir?.standardizedFileURL.path,
            vfsModName: vfsModName,
            campaignAIPath: campaignAIXML?.lastPathComponent,
            campaignAIMTime: contentDigestExactDouble(campaignAIXML),
            formationsAIPath: formationsAITxt?.lastPathComponent,
            formationsAIMTime: contentDigestExactDouble(formationsAITxt),
            pathfindingPath: pathfindingTxt?.lastPathComponent,
            pathfindingMTime: contentDigestExactDouble(pathfindingTxt),
            modDataTextMTime: mtimeSeconds(modDataText),
            updateDataTextMTime: mtimeSeconds(updateDataText),
            modMapsMTime: mtimeSeconds(modMaps),
            updateMapsMTime: mtimeSeconds(updateMaps),
            extraMTimes: extraMTimes
        )
    }

    private static func readManifest(at url: URL) -> StageManifest? {
        guard let data = try? Data(contentsOf: url) else { return nil }
        return try? JSONDecoder().decode(StageManifest.self, from: data)
    }

    private static func writeManifest(_ manifest: StageManifest, to url: URL) throws {
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
        let data = try encoder.encode(manifest)
        try data.write(to: url, options: .atomic)
    }

    private static func verifyExistingStageDirSafeToReplace(_ stageDir: URL) throws {
        let fm = FileManager.default
        if (try? fm.destinationOfSymbolicLink(atPath: stageDir.path)) != nil {
            return
        }
        guard fm.fileExists(atPath: stageDir.path) else {
            return
        }
        let markerURL = stageDir.appendingPathComponent(ModOverlay.markerFileName)
        if fm.fileExists(atPath: markerURL.path) {
            return
        }
        let entries = (try? fm.contentsOfDirectory(atPath: stageDir.path)) ?? []
        let disposableOnly = entries.allSatisfy { name in
            let lower = name.lowercased()
            return lower == ".ds_store" || lower == "log" || lower == "logs" || lower == "script_save_tmp"
        }
        guard disposableOnly else {
            throw FeralModStagerError.unmanagedStageDirectory(stageDir)
        }
    }

    private static func markAncestors(_ relPath: String, in dirs: inout Set<String>) {
        var cur = relPath
        while !cur.isEmpty {
            if !dirs.insert(cur).inserted { break }
            if let slash = cur.lastIndex(of: "/") {
                cur = String(cur[..<slash])
            } else {
                cur = ""
            }
        }
    }

    private static func collectMaterializedDirs(
        modDir: URL,
        updateDir: URL?,
        hasAIOverrides: Bool
    ) throws -> Set<String> {
        let fm = FileManager.default
        var dirs: Set<String> = [""]
        _ = hasAIOverrides
        markAncestors("data", in: &dirs)

        if let updateDir {
            try walkMaterializedUpdateTree(dir: updateDir, rel: "", dirs: &dirs, fm: fm)
        }

        for root in [modDir, updateDir].compactMap({ $0 }) {
            if let dataDir = findSubdirCaseInsensitive(in: root, components: ["data"]) {
                try walkDataForSanitizableAssets(dir: dataDir, rel: "data", dirs: &dirs, fm: fm)
            }
            if let textDir = findSubdirCaseInsensitive(in: root, components: ["data", "text"]) {
                try walkTextDirsForStringsBin(dir: textDir, rel: "data/text", dirs: &dirs, fm: fm)
            }
            if let mapsDir = findSubdirCaseInsensitive(in: root, components: ["data", "world", "maps"]) {
                try walkMapDirsForRwm(dir: mapsDir, rel: "data/world/maps", dirs: &dirs, fm: fm)
            }
        }

        return dirs
    }

    private static func walkMaterializedUpdateTree(
        dir: URL,
        rel: String,
        dirs: inout Set<String>,
        fm: FileManager
    ) throws {
        let entries = try fm.contentsOfDirectory(at: dir, includingPropertiesForKeys: [.isDirectoryKey], options: [])
        for item in entries {
            let key = normalizedName(item)
            if rel.isEmpty && skippedTopLevelNames.contains(key) { continue }
            if item.lastPathComponent == ".DS_Store" { continue }
            let vals = try item.resourceValues(forKeys: [.isDirectoryKey])
            let childRel = rel.isEmpty ? key : "\(rel)/\(key)"
            if vals.isDirectory == true {
                try walkMaterializedUpdateTree(dir: item, rel: childRel, dirs: &dirs, fm: fm)
            } else if !rel.isEmpty {
                markAncestors(rel, in: &dirs)
            }
        }
    }

    private static func walkTextDirsForStringsBin(
        dir: URL,
        rel: String,
        dirs: inout Set<String>,
        fm: FileManager
    ) throws {
        let entries = try fm.contentsOfDirectory(at: dir, includingPropertiesForKeys: [.isDirectoryKey], options: [])
        var hasStringsBinHere = false
        for item in entries {
            let key = normalizedName(item)
            let vals = try item.resourceValues(forKeys: [.isDirectoryKey])
            if vals.isDirectory == true {
                try walkTextDirsForStringsBin(dir: item, rel: "\(rel)/\(key)", dirs: &dirs, fm: fm)
            } else if key.hasSuffix(".strings.bin") {
                hasStringsBinHere = true
            }
        }
        if hasStringsBinHere {
            markAncestors(rel, in: &dirs)
        }
    }

    private static func walkMapDirsForRwm(
        dir: URL,
        rel: String,
        dirs: inout Set<String>,
        fm: FileManager
    ) throws {
        let entries = try fm.contentsOfDirectory(at: dir, includingPropertiesForKeys: [.isDirectoryKey], options: [])
        var hasRwmHere = false
        for item in entries {
            let key = normalizedName(item)
            let vals = try item.resourceValues(forKeys: [.isDirectoryKey])
            if vals.isDirectory == true {
                try walkMapDirsForRwm(dir: item, rel: "\(rel)/\(key)", dirs: &dirs, fm: fm)
            } else if key == "map.rwm" {
                hasRwmHere = true
            }
        }
        if hasRwmHere {
            markAncestors(rel, in: &dirs)
        }
    }

    private static func populateStageTree(
        relPath: String,
        modSubdir: URL?,
        updateSubdir: URL?,
        destDir: URL,
        materializedDirs: Set<String>,
        campaignAIXML: URL?,
        formationsAITxt: URL?,
        pathfindingTxt: URL?,
        gameDataDir: URL? = nil,
        tsardomsTextures: Bool,
        counts: inout StageBuildCounts
    ) throws {
        let fm = FileManager.default
        let keys: [URLResourceKey] = [.isDirectoryKey]

        var modEntries: [String: URL] = [:]
        if let modSubdir, fm.fileExists(atPath: modSubdir.path) {
            for item in try fm.contentsOfDirectory(at: modSubdir, includingPropertiesForKeys: keys, options: []) {
                let key = normalizedName(item)
                if item.lastPathComponent == ".DS_Store" { continue }
                if relPath.isEmpty && skippedTopLevelNames.contains(key) { continue }
                modEntries[key] = item
            }
        }

        var updateEntries: [String: URL] = [:]
        if let updateSubdir, fm.fileExists(atPath: updateSubdir.path) {
            for item in try fm.contentsOfDirectory(at: updateSubdir, includingPropertiesForKeys: keys, options: []) {
                let key = normalizedName(item)
                if item.lastPathComponent == ".DS_Store" { continue }
                if relPath.isEmpty && skippedTopLevelNames.contains(key) { continue }
                updateEntries[key] = item
            }
        }

        // Combined entries with updateSubdir winning on case-insensitive + NFC collisions.
        var merged = modEntries
        for (k, v) in updateEntries {
            merged[k] = v
        }

        // When an overhaul overlay (e.g. ESTW Unofficial Patch) supplies its own custom
        // campaigns under data/world/maps/campaign/custom, omit stale base-only custom
        // campaign dirs (e.g. fourth_era) whose religions/units conflict with the overlay.
        if relPath == "data/world/maps/campaign/custom" && !updateEntries.isEmpty {
            let updateHasCampaignDir = updateEntries.values.contains {
                (try? $0.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) == true
            }
            if updateHasCampaignDir {
                merged = updateEntries
            }
        }

        // When an overlay supplies map_FE.tga in a campaign folder, drop base-only
        // map_<faction>.tga overlays whose dimensions disagree with it.
        if relPath.hasPrefix("data/world/maps/campaign/"),
           let updateFe = updateEntries["map_fe.tga"],
           let updateDim = readTgaDimensions(updateFe) {
            for (key, baseURL) in modEntries where updateEntries[key] == nil {
                guard key.hasPrefix("map_"), key.hasSuffix(".tga"), !baseMapTgaNames.contains(key) else {
                    continue
                }
                if let baseDim = readTgaDimensions(baseURL), baseDim != updateDim {
                    merged.removeValue(forKey: key)
                }
            }
        }

        let inTextDir = (relPath == "data/text" || relPath.hasPrefix("data/text/"))
        let inMapsDir = (relPath == "data/world/maps" || relPath.hasPrefix("data/world/maps/"))
        let inSoundsDir = (relPath == "data/sounds")
        let inMapTgaDir = (relPath == "data/world/maps/base" || relPath.hasPrefix("data/world/maps/campaign/"))
        let hasModTtfFonts = (relPath == "data") && (
            directoryContainsTtf(modEntries["fonts"]) || directoryContainsTtf(updateEntries["fonts"])
        )

        var mergedTxtFiles: Set<String> = []
        var mergedDatStems: Set<String> = []
        if inTextDir || inSoundsDir {
            for (key, item) in merged {
                let isDir = (try? item.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) == true
                if !isDir && inTextDir && key.hasSuffix(".txt") {
                    mergedTxtFiles.insert(key)
                }
                if !isDir && inSoundsDir && key.hasSuffix(".dat") {
                    let stem = String(key.dropLast(".dat".count))
                    if let sz = try? item.resourceValues(forKeys: [.fileSizeKey]).fileSize, sz > 0 {
                        mergedDatStems.insert(stem)
                    }
                }
            }
        }

        let aiOverrideNames: [String: URL] = (relPath == "data") ? buildAIOverrideMap(
            campaignAIXML: campaignAIXML,
            formationsAITxt: formationsAITxt,
            pathfindingTxt: pathfindingTxt
        ) : [:]

        for key in merged.keys.sorted() {
            guard let winner = merged[key] else { continue }
            let isDir = (try? winner.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) == true
            let childRel = relPath.isEmpty ? key : "\(relPath)/\(key)"

            if !isDir && aiOverrideNames[key] != nil {
                // Will be written directly as a copied/cloned AI override below.
                continue
            }

            if !isDir && inMapsDir && key == "map.rwm" {
                if isCompatibleSourceMapRwm(winner) {
                    let resolved = winner.resolvingSymlinksInPath()
                    let dest = destDir.appendingPathComponent(winner.lastPathComponent)
                    try? fm.removeItem(at: dest)
                    try fm.copyItem(at: resolved, to: dest)
                } else {
                    counts.omittedMapRwmCount += 1
                }
                continue
            }

            if !isDir && key.hasSuffix(".cas") {
                if let sz = try? winner.resourceValues(forKeys: [.fileSizeKey]).fileSize, sz == 0 {
                    continue
                }
            }

            if !isDir && inSoundsDir && key.hasSuffix(".idx") {
                let stem = String(key.dropLast(".idx".count))
                if !mergedDatStems.contains(stem) {
                    continue
                }
            }

            if !isDir && inTextDir && key.hasSuffix(".strings.bin") {
                let stripped = String(key.dropLast(".strings.bin".count))
                let hasSiblingTxt = mergedTxtFiles.contains(stripped) ||
                    (!stripped.hasSuffix(".txt") && mergedTxtFiles.contains(stripped + ".txt"))
                if hasSiblingTxt {
                    counts.omittedStringsBinCount += 1
                    continue
                } else {
                    counts.preservedOrphanStringsBinCount += 1
                }
            }

            let destItem = destDir.appendingPathComponent(nfcFileName(winner))
            if isDir && materializedDirs.contains(childRel) {
                let modChildDir = modEntries[key].flatMap { url -> URL? in
                    ((try? url.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) == true) ? url : nil
                }
                let updateChildDir = updateEntries[key].flatMap { url -> URL? in
                    ((try? url.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) == true) ? url : nil
                }
                try fm.createDirectory(at: destItem, withIntermediateDirectories: true)
                try populateStageTree(
                    relPath: childRel,
                    modSubdir: modChildDir,
                    updateSubdir: updateChildDir,
                    destDir: destItem,
                    materializedDirs: materializedDirs,
                    campaignAIXML: campaignAIXML,
                    formationsAITxt: formationsAITxt,
                    pathfindingTxt: pathfindingTxt,
                    gameDataDir: gameDataDir,
                    tsardomsTextures: tsardomsTextures,
                    counts: &counts
                )
            } else if !isDir && key.hasSuffix(".dds") {
                switch classifyDdsFile(at: winner, lowerName: key, knownSize: nil) {
                case .keep:
                    try fm.createSymbolicLink(atPath: destItem.path, withDestinationPath: winner.path)
                case .omitZeroByte:
                    continue
                case .repairDdsHeader:
                    var ddsData = try Data(contentsOf: winner)
                    if ddsData.count >= 128 {
                        ddsData[4] = 0x7c
                        ddsData[5] = 0
                        ddsData[6] = 0
                        ddsData[7] = 0
                        let origFlags = UInt32(ddsData[8])
                            | (UInt32(ddsData[9]) << 8)
                            | (UInt32(ddsData[10]) << 16)
                            | (UInt32(ddsData[11]) << 24)
                        let fixedFlags = origFlags | 0x1007
                        ddsData[8] = UInt8(fixedFlags & 0xff)
                        ddsData[9] = UInt8((fixedFlags >> 8) & 0xff)
                        ddsData[10] = UInt8((fixedFlags >> 16) & 0xff)
                        ddsData[11] = UInt8((fixedFlags >> 24) & 0xff)
                    }
                    try ddsData.write(to: destItem, options: .atomic)
                case .unwrapTgaPayload:
                    let tgaKey = String(key.dropLast(4))
                    let siblingValid = merged[tgaKey].map {
                        classifyTgaFile(at: $0, knownSize: nil) != .omitInvalid
                    } ?? false
                    if !siblingValid {
                        let tgaDest = destDir.appendingPathComponent(String(nfcFileName(winner).dropLast(4)))
                        try fm.createSymbolicLink(atPath: tgaDest.path, withDestinationPath: winner.path)
                    }
                    continue
                }
            } else if !isDir && relPath == "data" && (key == "descr_geography_new.db" || key == "descr_geography.db"),
                      try stageGeographyDbIfNeeded(sourceURL: winner, destURL: destItem) {
                continue
            } else if !isDir && relPath == "data" && key == "descr_pathfinding.db" {
                // Feral recompiles and writes back into descr_pathfinding.db when descr_pathfinding.txt
                // changes. Never symlink it into the source mod: omit it when Ironcrown supplies an
                // overriding descr_pathfinding.txt, or copy it locally otherwise (ignoring broken links).
                if aiOverrideNames["descr_pathfinding.txt"] == nil {
                    let resolved = winner.resolvingSymlinksInPath()
                    if (try? resolved.resourceValues(forKeys: [.isRegularFileKey]).isRegularFile) == true {
                        try copyOrCloneFile(from: resolved, to: destItem)
                    }
                }
                continue
            } else if !isDir && inMapTgaDir && baseMapTgaNames.contains(key),
                      try stageBaseMapTgaIfNeeded(sourceURL: winner, destURL: destItem) {
                continue
            } else if !isDir && key.hasSuffix(".tga") {
                switch classifyTgaFile(at: winner, knownSize: nil) {
                case .keep:
                    try fm.createSymbolicLink(atPath: destItem.path, withDestinationPath: winner.path)
                case .omitInvalid:
                    if childRel.hasPrefix("data/"), tsardomsTextures,
                       let sibling = merged[key + ".dds"],
                       let bytes = try? Data(contentsOf: sibling), bytes.starts(with: [0x44, 0x44, 0x53, 0x20]),
                       let converted = convertImageToUncompressed32BitTga(bytes) {
                        try converted.write(to: destItem, options: .atomic)
                    }
                    continue
                case .convertPngToTga:
                    if let pngData = try? Data(contentsOf: winner),
                       let converted = convertImageToUncompressed32BitTga(pngData) {
                        try converted.write(to: destItem, options: .atomic)
                    }
                    continue
                }
            } else if !isDir && relPath == "data" && key == "descr_engines.txt",
                      try sanitizeDescrEnginesIfNeeded(
                          sourceURL: winner,
                          destURL: destItem,
                          modDataDir: modSubdir,
                          updateDataDir: updateSubdir,
                          gameDataDir: gameDataDir
                      ) {
                continue
            } else if !isDir && relPath == "data",
                      try sanitizeDataRootTextIfNeeded(
                          key: key,
                          sourceURL: winner,
                          destURL: destItem,
                          hasModTtfFonts: hasModTtfFonts
                      ) {
                continue
            } else if !isDir && relPath == "data/menu" && key.hasSuffix(".lnt"),
                      try sanitizeMenuLntIfNeeded(sourceURL: winner, destURL: destItem) {
                continue
            } else if !isDir && relPath.hasPrefix("data/world/maps/campaign/") && key == "descr_strat.txt",
                      try sanitizeDescrStratIfNeeded(sourceURL: winner, destURL: destItem) {
                continue
            } else {
                try fm.createSymbolicLink(atPath: destItem.path, withDestinationPath: winner.path)
            }
        }

        if relPath == "data" {
            for (name, srcURL) in aiOverrideNames.sorted(by: { $0.key < $1.key }) {
                let dstURL = destDir.appendingPathComponent(name, isDirectory: false)
                var wroteMerged = false
                if name == "descr_formations_ai.txt",
                   let modFormURL = merged[name],
                   (try? modFormURL.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) != true,
                   let overrideDecoded = try? readModText(at: srcURL),
                   let modDecoded = try? readModText(at: modFormURL) {
                    let mergeRes = mergeMissingFormations(
                        overrideText: overrideDecoded.text,
                        modText: modDecoded.text
                    )
                    if !mergeRes.addedNames.isEmpty {
                        try writeModText(mergeRes.text, encodingName: overrideDecoded.encodingName, to: dstURL)
                        wroteMerged = true
                    }
                } else if name == "descr_campaign_ai_db.xml",
                          let modAiURL = merged[name],
                          (try? modAiURL.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) != true,
                          let overrideDecoded = try? readModText(at: srcURL),
                          let modDecoded = try? readModText(at: modAiURL) {
                    let mergeRes = mergeMissingCampaignAILabels(
                        overrideText: overrideDecoded.text,
                        modText: modDecoded.text
                    )
                    if !mergeRes.addedLabels.isEmpty {
                        try writeModText(mergeRes.text, encodingName: overrideDecoded.encodingName, to: dstURL)
                        wroteMerged = true
                    }
                }
                if !wroteMerged {
                    try copyOrCloneFile(from: srcURL, to: dstURL)
                }
                if name == "descr_campaign_ai_db.xml" {
                    counts.appliedCampaignAI = true
                } else {
                    counts.appliedBattleAI = true
                }
            }
            if aiOverrideNames["descr_campaign_ai_db.xml"] == nil,
               merged["descr_campaign_ai_db.xml"] == nil,
               let exAI = merged["descr_campaign_ai_db_ex.xml"],
               (try? exAI.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) != true {
                let dstURL = destDir.appendingPathComponent("descr_campaign_ai_db.xml", isDirectory: false)
                try fm.createSymbolicLink(atPath: dstURL.path, withDestinationPath: exAI.path)
            }
        }
    }

    private enum DdsSanitizeAction {
        case keep
        case omitZeroByte
        case repairDdsHeader
        case unwrapTgaPayload
    }

    private enum TgaSanitizeAction {
        case keep
        case omitInvalid
        case convertPngToTga
    }

    private static let baseMapTgaNames: Set<String> = [
        "map_regions.tga",
        "map_heights.tga",
        "map_ground_types.tga",
        "map_features.tga",
        "map_climates.tga",
        "map_trade_routes.tga",
        "map_roughness.tga",
        "map_fog.tga"
    ]

    private static let dataTextSanitizerNames: Set<String> = [
        "descr_aerial_map_ground_types.txt",
        "descr_font_db.txt",
        "descr_sm_factions.txt",
        "export_descr_buildings.txt",
        "descr_pathfinding.txt",
        "export_descr_unit.txt",
        "descr_movies_tracks.xml"
    ]

    private static func readFileHeader(_ url: URL, maxBytes: Int) -> Data {
        guard let fh = try? FileHandle(forReadingFrom: url) else { return Data() }
        defer { try? fh.close() }
        return (try? fh.read(upToCount: maxBytes)) ?? Data()
    }

    private static func isCompatibleSourceMapRwm(_ url: URL) -> Bool {
        let resolved = url.resolvingSymlinksInPath()
        guard let values = try? resolved.resourceValues(forKeys: [.isRegularFileKey, .fileSizeKey]),
              values.isRegularFile == true,
              let size = values.fileSize,
              size > 45 else {
            return false
        }
        let hdr = readFileHeader(resolved, maxBytes: 1)
        return hdr.first == 0x7c
    }

    private static func readTgaDimensions(_ url: URL) -> (Int, Int)? {
        let resolved = url.resolvingSymlinksInPath()
        let hdr = readFileHeader(resolved, maxBytes: 16)
        guard hdr.count >= 16 else { return nil }
        let w = Int(hdr[12]) | (Int(hdr[13]) << 8)
        let h = Int(hdr[14]) | (Int(hdr[15]) << 8)
        return (w > 0 && h > 0) ? (w, h) : nil
    }

    private static func isValidTgaHeader(_ hdr: Data) -> Bool {
        guard hdr.count == 18 else { return false }
        let colorMapType = hdr[1]
        let imageType = hdr[2]
        let width = UInt16(hdr[12]) | (UInt16(hdr[13]) << 8)
        let height = UInt16(hdr[14]) | (UInt16(hdr[15]) << 8)
        let bpp = hdr[16]
        guard colorMapType <= 1, width > 0, height > 0 else { return false }
        guard imageType == 1 || imageType == 2 || imageType == 3 || imageType == 9 || imageType == 10 || imageType == 11 else {
            return false
        }
        return bpp == 8 || bpp == 16 || bpp == 24 || bpp == 32
    }

    private static func classifyDdsFile(at url: URL, lowerName: String, knownSize: Int?) -> DdsSanitizeAction {
        let size: Int
        if let knownSize {
            size = knownSize
        } else if let s = try? url.resourceValues(forKeys: [.fileSizeKey]).fileSize {
            size = s
        } else {
            return .keep
        }
        if size == 0 {
            return .omitZeroByte
        }
        let hdr = readFileHeader(url, maxBytes: 18)
        let isDdsMagic = hdr.count >= 4 && hdr[0] == 0x44 && hdr[1] == 0x44 && hdr[2] == 0x53 && hdr[3] == 0x20
        if isDdsMagic {
            if size >= 128 && hdr.count >= 12 {
                let dwSize = UInt32(hdr[4])
                    | (UInt32(hdr[5]) << 8)
                    | (UInt32(hdr[6]) << 16)
                    | (UInt32(hdr[7]) << 24)
                let dwFlags = UInt32(hdr[8])
                    | (UInt32(hdr[9]) << 8)
                    | (UInt32(hdr[10]) << 16)
                    | (UInt32(hdr[11]) << 24)
                if dwSize != 124 || (dwFlags & 0x1006) != 0x1006 {
                    return .repairDdsHeader
                }
            }
            return .keep
        }
        if lowerName.hasSuffix(".tga.dds") && isValidTgaHeader(hdr) {
            return .unwrapTgaPayload
        }
        return .keep
    }

    private static func classifyTgaFile(at url: URL, knownSize: Int?) -> TgaSanitizeAction {
        let size: Int
        if let knownSize {
            size = knownSize
        } else if let s = try? url.resourceValues(forKeys: [.fileSizeKey]).fileSize {
            size = s
        } else {
            return .keep
        }
        if size < 18 {
            return .omitInvalid
        }
        let hdr = readFileHeader(url, maxBytes: 18)
        guard hdr.count >= 18 else {
            return .omitInvalid
        }
        if hdr.starts(with: [0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A]) {
            return .convertPngToTga
        }
        if hdr.starts(with: [0x38, 0x42, 0x50, 0x53]) {
            return .omitInvalid
        }
        return .keep
    }

    private static func walkDataForSanitizableAssets(
        dir: URL,
        rel: String,
        dirs: inout Set<String>,
        fm: FileManager
    ) throws {
        let keys: [URLResourceKey] = [.isDirectoryKey, .fileSizeKey]
        let entries = try fm.contentsOfDirectory(at: dir, includingPropertiesForKeys: keys, options: [])
        let inMapTgaDir = (rel == "data/world/maps/base" || rel.hasPrefix("data/world/maps/campaign/"))
        let inSoundsDir = (rel == "data/sounds")
        for item in entries {
            if item.lastPathComponent == ".DS_Store" { continue }
            let key = normalizedName(item)
            let vals = try item.resourceValues(forKeys: Set(keys))
            if vals.isDirectory == true {
                try walkDataForSanitizableAssets(dir: item, rel: "\(rel)/\(key)", dirs: &dirs, fm: fm)
                continue
            }
            if key.hasSuffix(".dds") {
                if classifyDdsFile(at: item, lowerName: key, knownSize: vals.fileSize) != .keep {
                    markAncestors(rel, in: &dirs)
                }
            } else if key.hasSuffix(".cas") {
                if (vals.fileSize ?? 1) == 0 {
                    markAncestors(rel, in: &dirs)
                }
            } else if inSoundsDir && key.hasSuffix(".idx") {
                markAncestors(rel, in: &dirs)
            } else if inMapTgaDir && baseMapTgaNames.contains(key) {
                let hdr = readFileHeader(item, maxBytes: 18)
                if hdr.count < 18 || hdr[2] == 10 || hdr[16] == 32 || classifyTgaFile(at: item, knownSize: vals.fileSize) != .keep {
                    markAncestors(rel, in: &dirs)
                }
            } else if key.hasSuffix(".tga") {
                if classifyTgaFile(at: item, knownSize: vals.fileSize) != .keep {
                    markAncestors(rel, in: &dirs)
                }
            } else if (rel == "data/fmv" || rel.hasPrefix("data/fmv/")) && key.hasSuffix(".bik") {
                markAncestors(rel, in: &dirs)
            } else if rel == "data/menu" && key.hasSuffix(".lnt") {
                if let raw = try? Data(contentsOf: item, options: .mappedIfSafe), raw.contains(0x5C) {
                    markAncestors(rel, in: &dirs)
                }
            } else if rel.hasPrefix("data/world/maps/campaign/") && key == "descr_strat.txt" {
                let decoded = try readModText(at: item)
                if stratTextNeedsSanitization(decoded.text) {
                    markAncestors(rel, in: &dirs)
                }
            }
        }
    }

    private static func directoryContainsTtf(_ dirURL: URL?) -> Bool {
        guard let dirURL else { return false }
        var isDir: ObjCBool = false
        let fm = FileManager.default
        guard fm.fileExists(atPath: dirURL.path, isDirectory: &isDir), isDir.boolValue else { return false }
        guard let entries = try? fm.contentsOfDirectory(at: dirURL, includingPropertiesForKeys: nil) else { return false }
        return entries.contains { $0.lastPathComponent.lowercased().hasSuffix(".ttf") }
    }

    private static func readModText(at url: URL) throws -> (text: String, encodingName: String) {
        let data = try Data(contentsOf: url)
        return FeralCfgTranslator.decodeTextLossy(data)
    }

    private static func writeModText(_ text: String, encodingName: String, to url: URL) throws {
        // Feral's STRUCTURED_TEXT_FILE::read_line_tokens overwrites each token delimiter
        // in-place with NUL and treats NUL as whitespace; Windows CRLF keeps \n intact as
        // the line terminator after \r is clobbered.
        let crlf = text
            .replacingOccurrences(of: "\r\n", with: "\n")
            .replacingOccurrences(of: "\r", with: "\n")
            .replacingOccurrences(of: "\n", with: "\r\n")
        let data: Data
        if encodingName == "Windows-1252", let cp1252 = crlf.data(using: .windowsCP1252) {
            data = cp1252
        } else if encodingName == "ISO-8859-1", let latin1 = crlf.data(using: .isoLatin1) {
            data = latin1
        } else {
            data = Data(crlf.utf8)
        }
        try data.write(to: url, options: .atomic)
    }

    private static func stageGeographyDbIfNeeded(sourceURL: URL, destURL: URL) throws -> Bool {
        let resolved = sourceURL.resolvingSymlinksInPath()
        guard (try? resolved.resourceValues(forKeys: [.isRegularFileKey]).isRegularFile) == true else {
            return true
        }
        let hdr = readFileHeader(resolved, maxBytes: 4)
        if hdr.count == 4 {
            let ver = UInt32(hdr[0]) | (UInt32(hdr[1]) << 8) | (UInt32(hdr[2]) << 16) | (UInt32(hdr[3]) << 24)
            if ver == 0x22,
               let raw = try? Data(contentsOf: resolved),
               let converted = convertGeographyDbV22ToV1E(raw) {
                try converted.write(to: destURL, options: .atomic)
                if let srcMtime = try? resolved.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate {
                    try? FileManager.default.setAttributes([.modificationDate: srcMtime], ofItemAtPath: destURL.path)
                }
                return true
            }
        }
        // Always copy geography caches locally into the stage (never symlink back to the source mod).
        try copyOrCloneFile(from: resolved, to: destURL)
        if let srcMtime = try? resolved.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate {
            try? FileManager.default.setAttributes([.modificationDate: srcMtime], ofItemAtPath: destURL.path)
        }
        return true
    }

    /// Converts an M2EX v0x22 `descr_geography_new.db` to stock Feral v0x1E format
    /// by updating the version header and stripping the 48-byte extra block per climate.
    static func convertGeographyDbV22ToV1E(_ data: Data) -> Data? {
        func readU16(_ off: Int) -> UInt16? {
            guard off >= 0, off + 2 <= data.count else { return nil }
            return UInt16(data[off]) | (UInt16(data[off + 1]) << 8)
        }
        func readU32(_ off: Int) -> UInt32? {
            guard off >= 0, off + 4 <= data.count else { return nil }
            return UInt32(data[off])
                | (UInt32(data[off + 1]) << 8)
                | (UInt32(data[off + 2]) << 16)
                | (UInt32(data[off + 3]) << 24)
        }
        func skipEntry(_ off: inout Int) -> Bool {
            guard off < data.count else { return false }
            let flag = data[off]
            off += 1
            if flag == 0 { return true }
            for _ in 0..<9 {
                off += 4
                guard let slen = readU16(off) else { return false }
                off += 2 + Int(slen)
                guard off <= data.count else { return false }
            }
            guard off + 3 <= data.count else { return false }
            off += 3
            return true
        }
        func skipSeason(_ off: inout Int) -> Bool {
            guard let count = readU32(off), count == 15 else { return false }
            off += 4
            for _ in 0..<15 {
                guard skipEntry(&off) else { return false }
            }
            guard let overlayCount = readU32(off), overlayCount <= 256 else { return false }
            off += 4
            for _ in 0..<overlayCount {
                guard let zeroIdx = data[off...].firstIndex(of: 0), zeroIdx + 1 + 8 <= data.count else {
                    return false
                }
                off = zeroIdx + 1 + 8
            }
            guard off + 0x4c <= data.count else { return false }
            off += 0x4c
            return true
        }

        let globalParamsLen = 0x3bd
        guard readU32(0) == 0x22, data.count > 5 + globalParamsLen + 4 else { return nil }
        var off = 4
        let hasTimestamp = data[off]
        off += 1
        if hasTimestamp == 1 {
            off += 4
        }
        guard off + globalParamsLen + 4 <= data.count else { return nil }

        var out = Data()
        out.reserveCapacity(data.count)
        out.append(contentsOf: [0x1e, 0x00, 0x00, 0x00, 0x00])
        out.append(data[off..<(off + globalParamsLen)])
        off += globalParamsLen

        guard let numClimates = readU32(off), numClimates == 12 else { return nil }
        out.append(data[off..<(off + 4)])
        off += 4

        let fixedClimateBlockLen = 0x7c8
        let v22ExtraPerClimateLen = 48
        for _ in 0..<12 {
            let climateStart = off
            guard let climateVer = readU32(off), climateVer == 2 else { return nil }
            off += 4
            guard skipSeason(&off), skipSeason(&off) else { return nil }
            out.append(data[climateStart..<off])

            guard off + v22ExtraPerClimateLen + fixedClimateBlockLen + 4 <= data.count else { return nil }
            off += v22ExtraPerClimateLen

            let fixedEnd = off + fixedClimateBlockLen
            guard let nInts = readU32(fixedEnd), nInts <= 1024 else { return nil }
            let climateEnd = fixedEnd + 4 + Int(nInts) * 4
            guard climateEnd <= data.count else { return nil }
            out.append(data[off..<climateEnd])
            off = climateEnd
        }

        let tailStart = off
        guard skipEntry(&off), off == data.count else { return nil }
        out.append(data[tailStart..<off])
        return out
    }

    private static func stageBaseMapTgaIfNeeded(sourceURL: URL, destURL: URL) throws -> Bool {
        let hdr = readFileHeader(sourceURL, maxBytes: 18)
        guard hdr.count == 18 && (hdr[2] == 10 || hdr[16] == 32) else {
            return false
        }
        let rawData = try Data(contentsOf: sourceURL)
        guard let converted = convertTgaToUncompressed24Bit(data: rawData) else {
            return false
        }
        try converted.write(to: destURL, options: .atomic)
        // Preserve source modification date so transcoded base map TGAs never appear newer than preserved map.rwm.
        if let srcMtime = try? sourceURL.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate {
            try? FileManager.default.setAttributes([.modificationDate: srcMtime], ofItemAtPath: destURL.path)
        }
        return true
    }

    static func convertTgaToUncompressed24Bit(data: Data) -> Data? {
        guard data.count >= 18 else { return nil }
        let idLen = Int(data[0])
        let colorMapType = data[1]
        let imageType = data[2]
        guard colorMapType == 0, imageType == 2 || imageType == 10 else { return nil }
        let width = Int(UInt16(data[12]) | (UInt16(data[13]) << 8))
        let height = Int(UInt16(data[14]) | (UInt16(data[15]) << 8))
        let bpp = Int(data[16])
        guard width > 0, height > 0, bpp == 24 || bpp == 32 else { return nil }
        let bytesPerPixel = bpp / 8
        let pixelOffset = 18 + idLen
        guard pixelOffset <= data.count else { return nil }

        let totalPixels = width * height
        var outBytes = [UInt8]()
        outBytes.reserveCapacity(18 + totalPixels * 3)
        outBytes.append(0)
        outBytes.append(0)
        outBytes.append(2)
        for _ in 3..<12 { outBytes.append(0) }
        outBytes.append(data[12])
        outBytes.append(data[13])
        outBytes.append(data[14])
        outBytes.append(data[15])
        outBytes.append(24)
        outBytes.append(data[17] & 0x30)

        let decodedOK: Bool = data.withUnsafeBytes { rawBuf in
            guard let base = rawBuf.bindMemory(to: UInt8.self).baseAddress else { return false }
            var idx = pixelOffset
            let count = data.count
            if imageType == 2 {
                guard idx + totalPixels * bytesPerPixel <= count else { return false }
                for _ in 0..<totalPixels {
                    outBytes.append(base[idx])
                    outBytes.append(base[idx + 1])
                    outBytes.append(base[idx + 2])
                    idx += bytesPerPixel
                }
                return true
            }
            var written = 0
            while written < totalPixels {
                guard idx < count else { return false }
                let packet = base[idx]
                idx += 1
                let runCount = min(Int(packet & 0x7f) + 1, totalPixels - written)
                if (packet & 0x80) != 0 {
                    guard idx + bytesPerPixel <= count else { return false }
                    let b = base[idx]
                    let g = base[idx + 1]
                    let r = base[idx + 2]
                    idx += bytesPerPixel
                    for _ in 0..<runCount {
                        outBytes.append(b)
                        outBytes.append(g)
                        outBytes.append(r)
                    }
                    written += runCount
                } else {
                    guard idx + runCount * bytesPerPixel <= count else { return false }
                    for _ in 0..<runCount {
                        outBytes.append(base[idx])
                        outBytes.append(base[idx + 1])
                        outBytes.append(base[idx + 2])
                        idx += bytesPerPixel
                    }
                    written += runCount
                }
            }
            return true
        }
        guard decodedOK else { return nil }
        return Data(outBytes)
    }

    static func convertImageToUncompressed32BitTga(_ data: Data) -> Data? {
        guard let source = CGImageSourceCreateWithData(data as CFData, nil),
              let cgImage = CGImageSourceCreateImageAtIndex(source, 0, nil) else {
            return nil
        }
        let width = cgImage.width
        let height = cgImage.height
        guard width > 0, height > 0, width <= 16384, height <= 16384 else {
            return nil
        }
        let pixelCount = width * height
        var rgba = [UInt8](repeating: 0, count: pixelCount * 4)
        let colorSpace = CGColorSpaceCreateDeviceRGB()
        let bitmapInfo = CGImageAlphaInfo.premultipliedLast.rawValue | CGBitmapInfo.byteOrder32Big.rawValue
        let drawn: Bool = rgba.withUnsafeMutableBytes { buf in
            guard let ptr = buf.baseAddress,
                  let ctx = CGContext(
                      data: ptr,
                      width: width,
                      height: height,
                      bitsPerComponent: 8,
                      bytesPerRow: width * 4,
                      space: colorSpace,
                      bitmapInfo: bitmapInfo
                  ) else {
                return false
            }
            ctx.draw(cgImage, in: CGRect(x: 0, y: 0, width: width, height: height))
            return true
        }
        guard drawn else { return nil }

        var out = [UInt8]()
        out.reserveCapacity(18 + pixelCount * 4)
        out.append(0)
        out.append(0)
        out.append(2) // uncompressed true-color TGA
        for _ in 3..<12 { out.append(0) }
        out.append(UInt8(width & 0xff))
        out.append(UInt8((width >> 8) & 0xff))
        out.append(UInt8(height & 0xff))
        out.append(UInt8((height >> 8) & 0xff))
        out.append(32)
        out.append(0x28) // top-left origin + 8 alpha bits

        for i in 0..<pixelCount {
            let base = i * 4
            let r = rgba[base]
            let g = rgba[base + 1]
            let b = rgba[base + 2]
            let a = rgba[base + 3]
            if a == 0 {
                out.append(0)
                out.append(0)
                out.append(0)
                out.append(0)
            } else if a == 255 {
                out.append(b)
                out.append(g)
                out.append(r)
                out.append(255)
            } else {
                let half = Int(a) / 2
                let ur = UInt8(min(255, (Int(r) * 255 + half) / Int(a)))
                let ug = UInt8(min(255, (Int(g) * 255 + half) / Int(a)))
                let ub = UInt8(min(255, (Int(b) * 255 + half) / Int(a)))
                out.append(ub)
                out.append(ug)
                out.append(ur)
                out.append(a)
            }
        }
        return Data(out)
    }

    private static func splitCodeAndComment(_ line: String) -> (code: String, comment: String) {
        if let semi = line.firstIndex(of: ";") {
            return (String(line[..<semi]), String(line[semi...]))
        }
        return (line, "")
    }

    private static func commentOutLines(
        in text: String,
        shouldComment: (_ trimmedCodeLower: String, _ firstTokenLower: String) -> Bool
    ) -> (text: String, changed: Bool) {
        var changed = false
        var outLines: [String] = []
        let lines = text.components(separatedBy: "\n")
        outLines.reserveCapacity(lines.count)
        for line in lines {
            let code = splitCodeAndComment(line).code
            let trimmedLower = code.trimmingCharacters(in: .whitespaces).lowercased()
            let firstTok = code.split(maxSplits: 1, omittingEmptySubsequences: true, whereSeparator: { $0.isWhitespace })
                .first?
                .lowercased() ?? ""
            if shouldComment(trimmedLower, firstTok) {
                outLines.append("; [ironcrown-feral] \(line)")
                changed = true
            } else {
                outLines.append(line)
            }
        }
        return (outLines.joined(separator: "\n"), changed)
    }

    private static func mapTtfFontToCuf(_ fontKeyLower: String) -> String {
        switch fontKeyLower {
        case "tnr": return "font_18.cuf"
        case "tnr_med": return "font_14.cuf"
        case "tnr_sml": return "font_10.cuf"
        case "verdana_sml": return "sml_font_10.cuf"
        case "verdana": return "KP_18.CUF"
        case "verdana_med": return "KP_14.CUF"
        case "kpl_60": return "KPL_60.CUF"
        default: return "font_14.cuf"
        }
    }

    private static func sanitizeDataRootTextIfNeeded(
        key: String,
        sourceURL: URL,
        destURL: URL,
        hasModTtfFonts: Bool
    ) throws -> Bool {
        guard dataTextSanitizerNames.contains(key) else { return false }
        let decoded = try readModText(at: sourceURL)
        let normalized = decoded.text
            .replacingOccurrences(of: "\r\n", with: "\n")
            .replacingOccurrences(of: "\r", with: "\n")

        var resultText = normalized
        var changed = false

        switch key {
        case "descr_aerial_map_ground_types.txt":
            if normalized.range(of: ".tga.tga", options: .caseInsensitive) != nil {
                resultText = normalized.replacingOccurrences(of: ".tga.tga", with: ".tga", options: .caseInsensitive)
                changed = (resultText != normalized)
            }
            let strippedCrlf = decoded.text.replacingOccurrences(of: "\r\n", with: "")
            if strippedCrlf.contains("\n") || strippedCrlf.contains("\r") {
                changed = true
            }
        case "descr_font_db.txt":
            if !hasModTtfFonts && normalized.range(of: ".ttf", options: .caseInsensitive) != nil {
                var outLines: [String] = []
                for line in normalized.components(separatedBy: "\n") {
                    let parts = splitCodeAndComment(line)
                    let toks = parts.code.split(omittingEmptySubsequences: true, whereSeparator: { $0.isWhitespace })
                    if toks.count >= 3 && toks[0].lowercased() == "font" && toks[2].lowercased().hasSuffix(".ttf") {
                        let fontKey = String(toks[1])
                        let cuf = mapTtfFontToCuf(fontKey.lowercased())
                        let rebuilt = "font\t\(fontKey)\t\(cuf)" + (parts.comment.isEmpty ? "" : "\t\(parts.comment)")
                        outLines.append(rebuilt)
                        changed = true
                    } else {
                        outLines.append(line)
                    }
                }
                if changed {
                    resultText = outLines.joined(separator: "\n")
                }
            }
        case "descr_sm_factions.txt":
            if normalized.range(of: "can_homeless", options: .caseInsensitive) != nil {
                let res = commentOutLines(in: normalized) { _, firstTok in firstTok == "can_homeless" }
                resultText = res.text
                changed = res.changed
            }
        case "export_descr_buildings.txt":
            if normalized.range(of: "no_destroy", options: .caseInsensitive) != nil {
                let res = commentOutLines(in: normalized) { trimmedLower, _ in trimmedLower == "no_destroy" }
                resultText = res.text
                changed = res.changed
            }
        case "descr_pathfinding.txt":
            if normalized.range(of: "max_width", options: .caseInsensitive) != nil {
                let res = commentOutLines(in: normalized) { _, firstTok in firstTok == "max_width" }
                resultText = res.text
                changed = res.changed
            }
        case "export_descr_unit.txt":
            let hasLegacyAttr = normalized.range(of: "berserkers", options: .caseInsensitive) != nil
                || normalized.range(of: "incendiary", options: .caseInsensitive) != nil
            let hasArmourUg = normalized.range(of: "armour_ug_models", options: .caseInsensitive) != nil
            if hasLegacyAttr || hasArmourUg {
                var outLines: [String] = []
                let lines = normalized.components(separatedBy: "\n")
                outLines.reserveCapacity(lines.count)
                for line in lines {
                    let parts = splitCodeAndComment(line)
                    let trimmed = parts.code.trimmingCharacters(in: .whitespaces)
                    let lowerTrimmed = trimmed.lowercased()
                    if hasLegacyAttr && lowerTrimmed.hasPrefix("attributes"),
                       trimmed.count == 10 || trimmed[trimmed.index(trimmed.startIndex, offsetBy: 10)].isWhitespace {
                        let leadingIndent = String(parts.code.prefix(while: { $0.isWhitespace }))
                        let rawAttrBody = trimmed.dropFirst("attributes".count)
                        let rawItems = rawAttrBody.split(separator: ",", omittingEmptySubsequences: false)
                        var kept: [String] = []
                        var droppedAny = false
                        for item in rawItems {
                            let cleanItem = item.trimmingCharacters(in: .whitespaces)
                            let lowItem = cleanItem.lowercased()
                            if lowItem == "berserkers" || lowItem == "incendiary" {
                                droppedAny = true
                            } else if !cleanItem.isEmpty {
                                kept.append(cleanItem)
                            }
                        }
                        if droppedAny {
                            changed = true
                            if kept.isEmpty {
                                outLines.append("; [ironcrown-feral] \(line)")
                            } else {
                                let commentSuffix = parts.comment.isEmpty ? "" : " \(parts.comment)"
                                outLines.append("\(leadingIndent)attributes      \(kept.joined(separator: ", "))\(commentSuffix)")
                            }
                            continue
                        }
                    } else if hasArmourUg && lowerTrimmed.hasPrefix("armour_ug_models"),
                              trimmed.count > 16,
                              trimmed[trimmed.index(trimmed.startIndex, offsetBy: 16)].isWhitespace {
                        let leadingIndent = String(parts.code.prefix(while: { $0.isWhitespace }))
                        let rawBody = trimmed.dropFirst("armour_ug_models".count)
                        let modelTokens = rawBody
                            .split(whereSeparator: { $0 == "," || $0.isWhitespace })
                            .map(String.init)
                        let commaCount = rawBody.filter { $0 == "," }.count
                        if modelTokens.count > 1 && commaCount < modelTokens.count - 1 {
                            changed = true
                            let commentSuffix = parts.comment.isEmpty ? "" : " \(parts.comment)"
                            outLines.append("\(leadingIndent)armour_ug_models\t\t\(modelTokens.joined(separator: ", "))\(commentSuffix)")
                            continue
                        }
                    }
                    outLines.append(line)
                }
                if changed {
                    resultText = outLines.joined(separator: "\n")
                }
            }
        case "descr_movies_tracks.xml":
            if normalized.range(of: "<root", options: .caseInsensitive) != nil,
               normalized.range(of: "</root>", options: .caseInsensitive) == nil {
                resultText = normalized.hasSuffix("\n") ? (normalized + "</root>\n") : (normalized + "\n</root>\n")
                changed = true
            }
        default:
            break
        }

        guard changed else { return false }
        try writeModText(resultText, encodingName: decoded.encodingName, to: destURL)
        return true
    }

    // NOTE: Preserve the model archive header. Do NOT "repair" its declared entry count:
    // the engine reads exactly the declared number of entries, mods ship correct counts, and a
    // line-based recount mis-detects entries (DaC 1273 -> 1286, ESTW changed too), which made the
    // boost text archive read garbage string lengths -> std::bad_alloc -> FatalError(361) on startup.

    /// Feral's engine DB loads every `reference_points` file at startup and treats a missing one as
    /// fatal (std::ios failure -> FatalError 361); Windows tolerated it. Drop only engine entries whose
    /// reference_points file exists nowhere (mod, overlay, Feral loose data or packs) AND whose type is
    /// not used by any unit (`engine <type>` in export_descr_unit.txt). Example: WTW's `great_cros2`
    /// -> siege_engines/palanqui2.modelReferencePoints, which WTW never shipped.
    private static func sanitizeDescrEnginesIfNeeded(
        sourceURL: URL,
        destURL: URL,
        modDataDir: URL?,
        updateDataDir: URL?,
        gameDataDir: URL?
    ) throws -> Bool {
        let decoded = try readModText(at: sourceURL)
        let normalized = decoded.text
            .replacingOccurrences(of: "\r\n", with: "\n")
            .replacingOccurrences(of: "\r", with: "\n")
        let lines = normalized.components(separatedBy: "\n")

        func fileExists(_ rawRel: String) -> Bool {
            let rel = rawRel.replacingOccurrences(of: "\\", with: "/")
            let comps = rel.split(separator: "/").map(String.init).filter { !$0.isEmpty }
            guard !comps.isEmpty else { return true }
            for root in [updateDataDir, modDataDir].compactMap({ $0 }) {
                if findSubdirOrFileCaseInsensitive(in: root, components: comps) != nil { return true }
            }
            if let gameDataDir {
                return FeralPackReader.baseGameContains(relPath: "data/" + comps.joined(separator: "/"),
                                                        gameDataDir: gameDataDir)
            }
            return true  // cannot verify -> keep
        }

        var usedEngines = Set<String>()
        for root in [updateDataDir, modDataDir].compactMap({ $0 }) {
            if let edu = findChildCaseInsensitive(in: root, named: "export_descr_unit.txt"),
               let text = try? readModText(at: edu).text {
                for line in text.components(separatedBy: .newlines) {
                    let toks = splitCodeAndComment(line).code.split(whereSeparator: { $0.isWhitespace || $0 == "," })
                    if toks.count >= 2 && toks[0].lowercased() == "engine" {
                        usedEngines.insert(toks[1].lowercased())
                    }
                }
                break  // update dir wins when present
            }
        }

        // Split into blocks that each start at a `type` line.
        var blockStarts: [Int] = []
        for (i, line) in lines.enumerated() {
            let toks = splitCodeAndComment(line).code.split(whereSeparator: { $0.isWhitespace })
            if toks.first?.lowercased() == "type" { blockStarts.append(i) }
        }
        guard !blockStarts.isEmpty else { return false }
        var drop = [Bool](repeating: false, count: lines.count)
        var changed = false
        for (bi, start) in blockStarts.enumerated() {
            let end = bi + 1 < blockStarts.count ? blockStarts[bi + 1] : lines.count
            let typeToks = splitCodeAndComment(lines[start]).code.split(whereSeparator: { $0.isWhitespace })
            guard typeToks.count >= 2 else { continue }
            let typeName = typeToks[1].lowercased()
            if usedEngines.contains(typeName) { continue }
            var missingRefPoints = false
            for i in start..<end {
                let toks = splitCodeAndComment(lines[i]).code.split(whereSeparator: { $0.isWhitespace || $0 == "," })
                if toks.count >= 2 && toks[0].lowercased() == "reference_points" && !fileExists(String(toks[1])) {
                    missingRefPoints = true
                    break
                }
            }
            if missingRefPoints {
                for i in start..<end { drop[i] = true }
                changed = true
            }
        }
        guard changed else { return false }
        let kept = lines.enumerated().filter { !drop[$0.offset] }.map(\.element)
        try writeModText(kept.joined(separator: "\n"), encodingName: decoded.encodingName, to: destURL)
        return true
    }

    /// Ensures every directory component between `stageDir` and `fileURL` is a real directory
    /// (not a symlink into the source mod), removes any existing symlink/file at `fileURL`,
    /// and returns the safe materialized target URL. Guarantees original mod files are never mutated.
    private static func materializeTargetForWrite(at fileURL: URL, inside stageDir: URL) throws -> URL? {
        let fm = FileManager.default
        let normVar: (String) -> String = { path in
            if path.hasPrefix("/private/var/") { return String(path.dropFirst("/private".count)) }
            if path.hasPrefix("/private/tmp/") { return String(path.dropFirst("/private".count)) }
            return path
        }
        let stdStage = normVar(stageDir.standardizedFileURL.path)
        let stdFile = normVar(fileURL.standardizedFileURL.path)
        let prefix = stdStage.hasSuffix("/") ? stdStage : stdStage + "/"
        guard stdFile.hasPrefix(prefix) else { return nil }

        let relComponents = String(stdFile.dropFirst(prefix.count))
            .split(separator: "/")
            .map(String.init)
        guard relComponents.count >= 1 else { return nil }

        var cur = stageDir.standardizedFileURL
        for idx in 0..<(relComponents.count - 1) {
            cur.appendPathComponent(relComponents[idx], isDirectory: true)
            if let linkTarget = try? fm.destinationOfSymbolicLink(atPath: cur.path) {
                let resolved = URL(fileURLWithPath: linkTarget, relativeTo: cur.deletingLastPathComponent()).standardizedFileURL
                try fm.removeItem(at: cur)
                try fm.createDirectory(at: cur, withIntermediateDirectories: true)
                let children = (try? fm.contentsOfDirectory(at: resolved, includingPropertiesForKeys: nil, options: [])) ?? []
                for child in children {
                    let linkDest = cur.appendingPathComponent(child.lastPathComponent)
                    try? fm.createSymbolicLink(at: linkDest, withDestinationURL: child)
                }
            }
        }

        let target = cur.appendingPathComponent(relComponents[relComponents.count - 1])
        if (try? fm.destinationOfSymbolicLink(atPath: target.path)) != nil || fm.fileExists(atPath: target.path) {
            try fm.removeItem(at: target)
        }
        return target
    }

    private static func materializeAndWriteModText(
        _ text: String,
        encodingName: String,
        at fileURL: URL,
        inside stageDir: URL
    ) throws {
        guard let target = try materializeTargetForWrite(at: fileURL, inside: stageDir) else { return }
        try writeModText(text, encodingName: encodingName, to: target)
    }

    private static func materializeAndWriteRawData(
        _ data: Data,
        at fileURL: URL,
        inside stageDir: URL
    ) throws {
        guard let target = try materializeTargetForWrite(at: fileURL, inside: stageDir) else { return }
        try data.write(to: target, options: .atomic)
    }

    private static func readLocalizedText(at url: URL) throws -> (text: String, encoding: String.Encoding, bom: Data)? {
        let data = try Data(contentsOf: url)
        if data.starts(with: [0xFF, 0xFE]) {
            let body = data.dropFirst(2)
            guard let text = String(data: body, encoding: .utf16LittleEndian) else { return nil }
            return (text, .utf16LittleEndian, Data([0xFF, 0xFE]))
        }
        if data.starts(with: [0xFE, 0xFF]) {
            let body = data.dropFirst(2)
            guard let text = String(data: body, encoding: .utf16BigEndian) else { return nil }
            return (text, .utf16BigEndian, Data([0xFE, 0xFF]))
        }
        if data.starts(with: [0xEF, 0xBB, 0xBF]) {
            let body = data.dropFirst(3)
            guard let text = String(data: body, encoding: .utf8) else { return nil }
            return (text, .utf8, Data([0xEF, 0xBB, 0xBF]))
        }
        if let text = String(data: data, encoding: .utf8) {
            return (text, .utf8, Data())
        }
        if let text = String(data: data, encoding: .windowsCP1252) {
            return (text, .windowsCP1252, Data())
        }
        return nil
    }

    private static func splitLineEnding(_ line: String) -> (content: String, eol: String) {
        if line.hasSuffix("\r\n") {
            return (String(line.dropLast(2)), "\r\n")
        }
        if line.hasSuffix("\r") {
            return (String(line.dropLast(1)), "\r")
        }
        return (line, "")
    }

    private static func findFilesCaseInsensitive(named lowerTarget: String, under dir: URL) -> [URL] {
        let fm = FileManager.default
        guard fm.fileExists(atPath: dir.path) else { return [] }
        var results: [URL] = []
        var visited = Set<String>()

        func walk(_ current: URL) {
            let resolvedURL = current.resolvingSymlinksInPath()
            let resolved = resolvedURL.standardizedFileURL.path
            guard visited.insert(resolved).inserted else { return }
            guard let items = try? fm.contentsOfDirectory(
                at: resolvedURL,
                includingPropertiesForKeys: [.isDirectoryKey, .isSymbolicLinkKey],
                options: [.skipsHiddenFiles]
            ) else { return }
            for item in items {
                let virtualItem = current.appendingPathComponent(item.lastPathComponent)
                let nameLower = item.lastPathComponent.lowercased()
                let vals = try? item.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey])
                let isLink = vals?.isSymbolicLink ?? false
                let effectiveURL = isLink ? item.resolvingSymlinksInPath() : item
                var isDir: ObjCBool = false
                if fm.fileExists(atPath: effectiveURL.path, isDirectory: &isDir), isDir.boolValue {
                    walk(virtualItem)
                } else if nameLower == lowerTarget {
                    results.append(virtualItem)
                }
            }
        }
        walk(dir)
        return results
    }

    /// Only replace the malformed three-line Renegades condition. A bare faction
    /// aborts script creation before any of its later monitors can run.
    private static func repairCampaignMonitor(in dir: URL, stage: URL) throws {
        let malformed = try NSRegularExpression(pattern:
            #"(?im)^([ \t]*monitor_event[ \t]+FactionTurnStart[ \t]+)(\w+)([ \t]*\r?\n[ \t]*and[ \t]+I_SettlementOwner[ \t]+Imperial_City[ \t]+)\2([ \t]*\r?\n[ \t]*)not[ \t]+I_EventCounter[ \t]+(renegades_\w+)[ \t]*==[ \t]*1(?=[ \t]*(?:;|$))"#)
        for strat in findFilesCaseInsensitive(named: "descr_strat.txt", under: dir) {
            let folder = strat.deletingLastPathComponent()
            let name = folder.lastPathComponent.lowercased()
            let script = name == "imperial_campaign" ? "campaign_script.txt" : "\(name)_script.txt"
            guard let url = findChildCaseInsensitive(in: folder, named: script) else { continue }
            let src = try readModText(at: url)
            var fixed = malformed.stringByReplacingMatches(in: src.text, range: NSRange(src.text.startIndex..., in: src.text),
                withTemplate: "$1FactionType $2$3= $2$4and not I_EventCounter $5 = 1")
            // A modder's note left uncommented (TESTWUP Crisis: "MUST FIX - OBLIVION GATE TRAVEL")
            // makes the engine reject the whole script: no events, invasions or garrison script.
            fixed = fixed.replacingOccurrences(of: #"(?m)^([ \t]*)(MUST FIX\b)"#, with: "$1;$2",
                                               options: .regularExpression)
            if fixed != src.text {
                try materializeAndWriteModText(fixed, encodingName: src.encodingName, at: url, inside: stage)
            }
        }
    }

    /// Text keys the engine asks for that TESTWUP lacks (sweep 2026-12-19). Missing keys are
    /// appended, copying an existing equivalent's text where one exists; present keys are never
    /// changed except the two Russian rebel names.
    static func addMissingTextKeys(_ text: String, file: String) -> String {
        let sep = text.contains("\r\n") ? "\r\n" : "\n"
        var values: [String: String] = [:]
        var order: [String] = []
        for line in text.components(separatedBy: sep) {
            guard line.hasPrefix("{"), let close = line.firstIndex(of: "}") else { continue }
            let key = String(line[line.index(after: line.startIndex)..<close])
            if values[key] == nil { order.append(key) }
            values[key] = String(line[line.index(after: close)...])
        }
        var add: [(String, String)] = []
        func put(_ key: String, _ value: String?) {
            guard values[key] == nil, let v = value, !v.isEmpty else { return }
            values[key] = v
            add.append((key, v))
        }
        var out = text
        switch file {
        case "campaign_descriptions.txt":
            put("IMPERIAL_CAMPAIGN_TITLE", "Imperial Campaign")
        case "missions.txt":
            for suffix in ["TITLE", "PROPOSAL", "SUCCESS", "FAILURE"] {
                put("anxileel_convert_dunmers_\(suffix)", values["anxileel_convert_morrowind_\(suffix)"])
            }
            for key in order where key.hasPrefix("dunmers_captureconvert_dagoth_") {
                put("dunmer_captureconvert_dagoth_" + key.dropFirst("dunmers_captureconvert_dagoth_".count), values[key])
            }
            for suffix in ["TITLE", "PROPOSAL"] {
                put("thalmor_skyrim_give_settlement_\(suffix)", values["thalmor_give_settlement_\(suffix)"])
            }
        case "expanded.txt":
            put("EMT_VICTORY_TIMURIDS", "House Dres is Victorious")
            put("EMT_VICTORY_AZTECS", "Ashlanders are Victorious")
            put("EMT_VICTORY_ASHLANDERS", "Akaviri are Victorious")
        case "event_strings.txt":
            // Culture-specific event bodies: the four extra cultures get the northern_european text.
            for key in order where key.hasSuffix("_body_northern_european") {
                let stem = key.dropLast("northern_european".count)
                for culture in ["nordic_culture", "breton_culture", "orcs", "heretic_culture"] {
                    put(stem + culture, values[key])
                }
            }
        case "rebel_faction_descr.txt":
            for (key, english) in [("gladiator_uprising", "The Gladiator Uprising"), ("slave_uprising", "The Slave Uprising")] {
                if let v = values[key], v.unicodeScalars.contains(where: { (0x0400...0x04FF).contains($0.value) }) {
                    out = out.replacingOccurrences(of: "{\(key)}\(v)", with: "{\(key)}\(english)")
                }
            }
        default:
            break
        }
        guard !add.isEmpty else { return out }
        var tail = out.hasSuffix(sep) || out.isEmpty ? "" : sep
        tail += add.map { "{\($0.0)}\($0.1)" }.joined(separator: sep) + sep
        return out + tail
    }

    /// descr_character.txt gives each faction strat models; a model with no `texture` line for
    /// that faction in descr_model_strat.txt draws with the wrong texture (or none). Add the
    /// model's first texture for each such faction, after the model's last texture line.
    static func addMissingStratTextures(modelStrat: String, character: String) -> String {
        func words(_ s: String) -> [String] {
            splitCodeAndComment(s).code.split(whereSeparator: { $0 == " " || $0 == "\t" || $0 == "," }).map(String.init)
        }
        var uses: [String: [String]] = [:]   // model (lowercased) -> factions, in order
        var factions: [String] = []
        for raw in character.components(separatedBy: .newlines) {
            let w = words(raw)
            guard let k = w.first?.lowercased() else { continue }
            if k == "type" { factions = [] }
            if k == "faction" { factions = w.dropFirst().map { $0.lowercased() } }
            if k == "strat_model", w.count >= 2 {
                let m = w[1].lowercased()
                for f in factions where !(uses[m]?.contains(f) ?? false) { uses[m, default: []].append(f) }
            }
        }
        let sep = modelStrat.contains("\r\n") ? "\r\n" : "\n"
        var lines = modelStrat.components(separatedBy: sep)
        var i = 0
        while i < lines.count {
            let w = words(lines[i])
            guard w.count >= 2, w[0].lowercased() == "type", let fs = uses[w[1].lowercased()] else { i += 1; continue }
            var have = Set<String>()
            var firstPath: String?
            var lastTex = -1
            var j = i + 1
            while j < lines.count {
                let wj = words(lines[j])
                if wj.first?.lowercased() == "type" { break }
                if wj.count >= 3, wj[0].lowercased() == "texture" {
                    have.insert(wj[1].lowercased())
                    if firstPath == nil { firstPath = wj[2] }
                    lastTex = j
                }
                j += 1
            }
            if let path = firstPath, lastTex >= 0 {
                let add = fs.filter { !have.contains($0) }.map { "texture\t\t\t\t\($0), \(path)" }
                lines.insert(contentsOf: add, at: lastTex + 1)
                j += add.count
            }
            i = j
        }
        return lines.joined(separator: sep)
    }

    // MARK: - Campaign script / start-file repairs (TESTWUP sweep 2026-12-19)

    /// Settlement names declared in a descr_regions.txt (the line after each column-0 region name,
    /// skipping an optional `legion:` line).
    static func settlementNames(inRegions text: String) -> Set<String> {
        var out = Set<String>()
        var expectSettlement = false
        for raw in text.components(separatedBy: .newlines) {
            let code = splitCodeAndComment(raw).code
            let t = code.trimmingCharacters(in: .whitespaces)
            guard !t.isEmpty else { continue }
            if let first = code.first, !first.isWhitespace {
                expectSettlement = true
                continue
            }
            if expectSettlement {
                if t.lowercased().hasPrefix("legion") { continue }
                out.insert(t.lowercased())
                expectSettlement = false
            }
        }
        return out
    }

    /// Tsardoms leaves some settlement names unindented, including Rome. The
    /// RGB row follows the settlement, creator and rebel faction in each record.
    static func tsardomsSettlementNames(inRegions text: String) -> Set<String> {
        let rows = text.components(separatedBy: .newlines).compactMap { line -> String? in
            let code = splitCodeAndComment(line).code.trimmingCharacters(in: .whitespaces)
            return code.isEmpty ? nil : code
        }
        return Set(rows.indices.dropFirst(3).compactMap { i in
            let rgb = rows[i].split(whereSeparator: \.isWhitespace)
            guard rgb.count == 3, rgb.allSatisfy({ UInt8($0) != nil }) else { return nil }
            return rows[i - 3].lowercased()
        })
    }

    static func regionNames(inRegions text: String) -> [String] {
        text.components(separatedBy: .newlines).compactMap { raw in
            let code = splitCodeAndComment(raw).code
            guard let first = code.first, !first.isWhitespace else { return nil }
            let t = code.trimmingCharacters(in: .whitespaces)
            return t.isEmpty || t.contains(" ") ? nil : t
        }
    }

    /// Repairs one campaign script:
    /// - `if`/monitor blocks whose conditions name a settlement or faction that is not in this
    ///   campaign are commented out (the 199-region maps lack Narzulbur/Largashbur/Mor_Khazgur;
    ///   Stormcloak lacks sicily). Looking those up is at best dead code, at worst a null read.
    /// - `create_unit ... "Name"` with no such EDU unit: try the singular ("X Guards" -> "X Guard"),
    ///   then the Windhelm unit of the same kind; otherwise comment the line out.
    /// - Counters used but never declared get a `declare_counter`, and an undeclared `*_Siege`
    ///   counter also gets the per-turn `inc_counter X -1` its siblings have.
    static func repairCampaignScriptText(_ text: String, settlements: Set<String>, factions: Set<String>,
                                         units: Set<String>) -> String {
        let sep = text.contains("\r\n") ? "\r\n" : "\n"
        var lines = text.components(separatedBy: sep)
        func code(_ i: Int) -> String { splitCodeAndComment(lines[i]).code.trimmingCharacters(in: .whitespaces) }
        func words(_ s: String) -> [String] { s.split(whereSeparator: { $0 == " " || $0 == "\t" }).map(String.init) }

        // 1. Blocks conditioned on settlements/factions absent from this campaign.
        let settlementConds: Set<String> = ["i_settlementundersiege", "i_settlementowner", "i_settlementlevel"]
        let factionConds: Set<String> = ["i_numberofsettlements"]
        func missingRef(_ condLine: String) -> Bool {
            let w = words(condLine.lowercased())
            for (k, tok) in w.enumerated() where k + 1 < w.count {
                if settlementConds.contains(tok), !settlements.isEmpty, !settlements.contains(w[k + 1]) { return true }
                if factionConds.contains(tok), !factions.isEmpty, !factions.contains(w[k + 1]) { return true }
            }
            return false
        }
        let openers: Set<String> = ["if", "while", "monitor_event", "monitor_conditions"]
        let closers: Set<String> = ["end_if", "end_while", "end_monitor"]
        var i = 0
        while i < lines.count {
            let first = words(code(i).lowercased()).first ?? ""
            guard first == "if" || first == "monitor_event" || first == "monitor_conditions" else { i += 1; continue }
            var j = i
            var bad = missingRef(code(i))
            while j + 1 < lines.count {
                let nf = words(code(j + 1).lowercased()).first ?? ""
                guard nf == "and" || nf == "or" || nf == "not" else { break }
                j += 1
                bad = bad || missingRef(code(j))
            }
            guard bad else { i += 1; continue }
            var depth = 0
            var end = i
            for k in i..<lines.count {
                let w = words(code(k).lowercased()).first ?? ""
                if openers.contains(w) { depth += 1 }
                if closers.contains(w) { depth -= 1 }
                if depth == 0 { end = k; break }
            }
            guard end > i else { i += 1; continue }
            for k in i...end where !lines[k].trimmingCharacters(in: .whitespaces).isEmpty {
                lines[k] = ";ironcrown: not in this campaign; " + lines[k]
            }
            i = end + 1
        }

        // 2. create_unit with unit names that do not exist.
        if !units.isEmpty {
            let re = try! NSRegularExpression(pattern: #"(create_unit\s+\S+\s+")([^"]+)(")"#, options: [.caseInsensitive])
            for k in lines.indices {
                let c = splitCodeAndComment(lines[k]).code
                guard let m = re.firstMatch(in: c, range: NSRange(c.startIndex..., in: c)),
                      let r = Range(m.range(at: 2), in: c) else { continue }
                let name = String(c[r])
                guard !units.contains(name.lowercased()) else { continue }
                var candidates: [String] = []
                let singular = name.hasSuffix("s") ? String(name.dropLast()) : name
                candidates.append(singular)
                if let sp = name.firstIndex(of: " ") {
                    let rest = String(name[sp...])
                    candidates.append("Windhelm" + rest)
                    candidates.append("Windhelm" + (rest.hasSuffix("s") ? String(rest.dropLast()) : rest))
                }
                if let good = candidates.first(where: { units.contains($0.lowercased()) }) {
                    lines[k] = lines[k].replacingOccurrences(of: "\"\(name)\"", with: "\"\(good)\"")
                } else {
                    lines[k] = ";ironcrown: no such unit; " + lines[k]
                }
            }
        }

        // 3. Undeclared counters.
        var declared = Set<String>()
        var used: [String] = []
        var decremented = Set<String>()
        for k in lines.indices {
            let w = words(code(k))
            guard w.count >= 2 else { continue }
            switch w[0].lowercased() {
            case "declare_counter": declared.insert(w[1])
            case "set_counter", "inc_counter":
                used.append(w[1])
                if w[0].lowercased() == "inc_counter", w.count >= 3, w[2] == "-1" { decremented.insert(w[1]) }
            default:
                for (n, tok) in w.enumerated() where tok.lowercased() == "i_comparecounter" && n + 1 < w.count {
                    used.append(w[n + 1])
                }
            }
        }
        var seen = Set<String>()
        let missing = used.filter { !declared.contains($0) && seen.insert($0).inserted }
        if !missing.isEmpty, let firstDecl = lines.indices.first(where: { words(code($0)).first?.lowercased() == "declare_counter" }) {
            let indent = String(lines[firstDecl].prefix(while: { $0 == " " || $0 == "\t" }))
            let sieges = missing.filter { $0.hasSuffix("_Siege") && !decremented.contains($0) }
            if !sieges.isEmpty, let dec = lines.indices.first(where: {
                let w = words(code($0)); return w.count >= 3 && w[0] == "inc_counter" && w[1].hasSuffix("_Siege") && w[2] == "-1" }) {
                let ind = String(lines[dec].prefix(while: { $0 == " " || $0 == "\t" }))
                lines.insert(contentsOf: sieges.map { "\(ind)inc_counter \($0) -1" }, at: dec + 1)
            }
            lines.insert(contentsOf: missing.map { "\(indent)declare_counter \($0)" }, at: firstDecl)
        }
        return lines.joined(separator: sep)
    }

    private static func repairCampaignData(
        in campaignRoot: URL, data: URL, stage: URL, units: Set<String>, isTsardoms: Bool
    ) throws {
        let baseRegions = findSubdirOrFileCaseInsensitive(in: data, components: ["world", "maps", "base", "descr_regions.txt"])
        for strat in findFilesCaseInsensitive(named: "descr_strat.txt", under: campaignRoot) {
            let folder = strat.deletingLastPathComponent()
            let name = folder.lastPathComponent.lowercased()
            guard let regionsURL = findChildCaseInsensitive(in: folder, named: "descr_regions.txt") ?? baseRegions,
                  let regionsText = try? readModText(at: regionsURL).text else { continue }
            // Regions without a settlement are left alone: the mod authors removed some on purpose
            // (e.g. Septim Marnor_Province "Daedric Ruins") and the game loads them fine. Rebuilding
            // them from descr_strat.txt.bak (schema 17) produced a level-4 castle with no core
            // building -> "could not create settlement" -> campaign aborted to the menu (2026-12-19).
            let stratText = try readModText(at: strat).text
            var factions = Set<String>()
            for raw in stratText.components(separatedBy: .newlines) {
                let w = splitCodeAndComment(raw).code.split(whereSeparator: { $0 == " " || $0 == "\t" || $0 == "," })
                if w.count >= 2, w[0].lowercased() == "faction" { factions.insert(w[1].lowercased()) }
            }
            let script = name == "imperial_campaign" ? "campaign_script.txt" : "\(name)_script.txt"
            guard let url = findChildCaseInsensitive(in: folder, named: script) else { continue }
            let src = try readModText(at: url)
            let settlements = isTsardoms ? tsardomsSettlementNames(inRegions: regionsText) : settlementNames(inRegions: regionsText)
            let fixed = repairCampaignScriptText(src.text, settlements: settlements, factions: factions, units: units)
            if fixed != src.text {
                try materializeAndWriteModText(fixed, encodingName: src.encodingName, at: url, inside: stage)
            }
        }
    }

    /// Only touch the known line-oriented records. This is a length-prefixed
    /// Boost archive, so refuse unfamiliar layouts rather than reserialize them.
    static func repairBattleSkins(_ text: String) -> String {
        let eol = text.contains("\r\n") ? "\r\n" : "\n"
        var rows = text.components(separatedBy: eol)
        func row(_ i: Int) -> String { rows[i].trimmingCharacters(in: .whitespaces) }
        func encoded(_ s: String) -> String { "\(s.utf8.count) \(s)" }
        let camlorn = ["camlorn_crushers", "camlorn_guards", "camlorn_knights", "camlorn_crossbow"]
        for model in camlorn + ["elsweyr_peasant_archers_e"] {
            let archers = model == "elsweyr_peasant_archers_e"
            let donor = archers ? "egypt" : "camlorn"
            let owners = archers ? ["egypt", "turks", "slave"] : ["camlorn", "slave"]
            let extra = archers ? ["england", "colovia", "eldercouncil"] : ["venice", "ever", "sharn", "mongols"]
            let header = encoded(model)
            guard let start = rows.firstIndex(where: { $0.hasPrefix(header) && $0.trimmingCharacters(in: .whitespaces) == header }),
                  start+2 < rows.count, let lod = ["1 3": 3, "1 4": 4][row(start+1)] else { continue }
            var at = start + 2 + lod
            var edits: [(Int, [String])] = []
            for stride in [4,3] {
                let end = at + 1 + stride * owners.count
                guard end < rows.count, row(at) == String(owners.count) else { break }
                let entries = owners.indices.map { at + 1 + $0 * stride }
                guard Set(entries.map(row)) == Set(owners.map(encoded)),
                      let src = entries.first(where: { row($0) == encoded(donor) }),
                      entries.allSatisfy({ idx in
                          (1..<stride).allSatisfy { offset in
                              var asset = row(idx+offset)
                              if stride == 3 && offset == 2 {
                                  guard asset.hasSuffix(" 0") else { return false }
                                  asset.removeLast(2)
                              }
                              let parts = asset.split(separator: " ", maxSplits: 1)
                              return parts.count == 2 && Int(parts[0]) == parts[1].utf8.count
                          }
                      }) else { break }
                let assets = Array(rows[(src+1)..<(src+stride)])
                edits.append((at, extra.flatMap { [encoded($0)] + assets }))
                at = end
            }
            guard edits.count == 2, row(at).split(separator: " ").first == "1" else { continue }
            for (index, additions) in edits.reversed() {
                rows[index] = String(owners.count + extra.count)
                rows.insert(contentsOf: additions, at: index+1)
            }
        }
        return rows.joined(separator: eol)
    }

    /// Missing optional sprites use the archive's own empty-string encoding,
    /// already used by hundreds of records. Do not substitute an unrelated unit.
    static func repairSpritePaths(_ text: String, available: (String) -> Bool) throws -> String {
        let rx = try NSRegularExpression(
            pattern: #"(?im)^(\d+) (unit_sprites/(?:UPadds/[\w-]+|england_dragon_mount_sprite)\.spr)([ \t]*)(?=\d|\r?$)"#)
        let source = text as NSString
        let result = NSMutableString(string: text)
        var cache: [String: Bool] = [:]
        for m in rx.matches(in: text, range: NSRange(location: 0, length: source.length)).reversed() {
            let path = source.substring(with: m.range(at: 2))
            let n = path.utf8.count
            guard let length = Int(source.substring(with: m.range(at: 1))),
                  length == n || (length == n+1 && m.range(at: 3).length > 0) else { continue }
            if cache[path] == nil { cache[path] = available(path) }
            let field = NSRange(location: m.range.location, length: m.range(at: 1).length + 1 + n)
            if cache[path] == false {
                result.replaceCharacters(in: field, with: "0 ")
            } else if length != n {
                result.replaceCharacters(in: m.range(at: 1), with: String(n))
            }
        }
        return result as String
    }

    /// Compatibility repairs for Tsardoms 3.0. Work on the staging tree only.
    private static func repairTsardomsStage(_ stage: URL, game: URL?) throws {
        guard let data = findSubdirCaseInsensitive(in: stage, components: ["data"]) else { return }
        let fm = FileManager.default

        func file(_ path: String) -> URL {
            data.appendingPathComponent(path)
        }

        func replace(_ path: String, pattern: String, with replacement: String) throws {
            let url = file(path)
            guard fm.fileExists(atPath: url.path) else { return }
            let source = try readModText(at: url)
            let fixed = source.text.replacingOccurrences(of: pattern, with: replacement, options: .regularExpression)
            if fixed != source.text {
                try materializeAndWriteModText(fixed, encodingName: source.encodingName, at: url, inside: stage)
            }
        }

        func exists(_ path: String) -> Bool {
            fm.fileExists(atPath: file(path).path) ||
                (game.map { FeralPackReader.baseGameContains(relPath: "data/" + path, gameDataDir: $0) } ?? false)
        }

        func restore(_ path: String, from donor: String) throws {
            guard !exists(path), isValidTgaHeader(readFileHeader(file(donor), maxBytes: 18)) else { return }
            try copyTsardomsArt(file(path), to: file(donor), in: stage)
        }

        // The installed archive has 944 structurally parsed entries. The header stops
        // at 942, before Jan Zizka (used by three campaign spawns) and the priest.
        // Restrict this to the verified archive. A heuristic recount can corrupt modeldbs.
        let modelDB = file("unit_models/battle_models.modeldb")
        if var archive = try? Data(contentsOf: modelDB),
           SHA256.hash(data: archive).map({ String(format: "%02x", $0) }).joined() ==
               "65d0e2da3d4e36d229693a232f27390b6700089307a2f7867deb75f19e0df8e6",
           let count = archive.range(of: Data(" 942 ".utf8)) {
            archive.replaceSubrange(count, with: " 944 ".utf8)
            try materializeAndWriteRawData(archive, at: modelDB, inside: stage)
        }

        try replace("world/maps/base/descr_regions.txt",
                    pattern: #"(?m)^([ \t]*Osmanli_Rebels),[ \t]*mines(?=[ \t\r]*$)"#, with: "$1")
        try replace("world/maps/campaign/imperial_campaign/campaign_script.txt",
                    pattern: #"(?m)^(monitor_event FactionTurnStart FactionType )Kantakouzenos\b"#,
                    with: "$1kantakouzenos")

        // These two counters are declared above the turn-start monitor. Reset
        // them as the monitor already does for all the other faction IDs.
        try replace("world/maps/campaign/imperial_campaign/campaign_script.txt",
                    pattern: #"(?m)^([ \t]*)declare_counter (faction_ID_(?:achaia|kantakouzenos) 0)(?=[ \t\r]*$)"#,
                    with: "$1set_counter $2")
        if let buildings = try? readModText(at: file("export_descr_buildings.txt")).text,
           buildings.range(of: #"(?m)^[ \t]*levels[ \t]+siege_works\b"#, options: .regularExpression) != nil,
           buildings.range(of: #"(?m)^[ \t]*levels[ \t]+[^;\r\n]*\bcatapult_range\b"#, options: .regularExpression) == nil {
            // The old level name made Feral reject these ancillary conditions.
            // Siege Works recruits the mod's non-gunpowder siege engines.
            try replace("export_descr_ancillaries.txt",
                        pattern: #"(?m)^([ \t]*and SettlementBuildingExists[ \t]+>=[ \t]+)catapult_range\b"#,
                        with: "$1siege_works")
        }

        // Preserve the mod's AI tuning while repairing malformed attribute syntax.
        try replace("descr_campaign_ai_db.xml",
                    pattern: #"(\balliance_against[ \t]*=[ \t]*)50""#, with: "$1\"50\"")
        try replace("descr_campaign_ai_db.xml",
                    pattern: #"(\bstance[ \t]*=[ \t]*"Neutral")(turn_number\b)"#, with: "$1 $2")

        let traitsText = file("text/export_vnvs.txt")
        if fm.fileExists(atPath: traitsText.path), let localized = try readLocalizedText(at: traitsText) {
            let keys = ["House_Achaia_1_Zaccaria_lv", "House_Achaia_2_de_La_Tremouille_lv",
                        "House_Achaia_3_le_Baux_lv", "House_Achaia_4_Acciaiuoli_lv"]
            let existing = localized.text.lowercased()
            let missing = keys.filter { !existing.contains("{\($0.lowercased())}") }
            if !missing.isEmpty {
                let newline = localized.text.contains("\r\n") ? "\r\n" : "\n"
                // Neighboring hidden house traits use the same dash for their level label.
                let added = missing.map { "{\($0)} -" }.joined(separator: newline)
                if let body = (localized.text + newline + added + newline).data(using: localized.encoding) {
                    var bytes = localized.bom
                    bytes.append(body)
                    try materializeAndWriteRawData(bytes, at: traitsText, inside: stage)
                }
            }
        }

        // Achaia's original banner textures are present. The Rhodes CAS pair uses
        // the same rigid banner geometry and same-length material names.
        for suffix in ["", "_rebels"] {
            let banner = "models_strat/symbols/symbol_achaia\(suffix).cas"
            let material = Data("#banner_symbol_rhodes\(suffix)\u{0}".utf8)
            guard !exists(banner),
                  exists("models_strat/symbols/textures/#banner_symbol_achaia\(suffix).dds"),
                  var model = try? Data(contentsOf: file("models_strat/symbols/symbol_rhodes\(suffix).cas")),
                  let slot = model.range(of: material),
                  model.range(of: material, in: slot.upperBound..<model.endIndex) == nil else { continue }
            model.replaceSubrange(slot, with: "#banner_symbol_achaia\(suffix)\u{0}".utf8)
            try materializeAndWriteRawData(model, at: file(banner), inside: stage)
        }

        if let game {
            try repairMapArt(data: data, stage: stage, game: game)
        }
        for faction in ["bulgaria", "wallachia", "moldova", "kantakouzenos", "achaia", "rhodes",
                        "ottoman", "aydin", "karaman", "genoa", "florence", "naples", "trinacria",
                        "austria", "switzerland"] {
            try restore("loading_screen/symbols/symbol128_\(faction).tga", from: "ui/faction_symbols/\(faction).tga")
        }
        for (target, donor) in [
            ("drillmaster_islamic", "drillmaster_islam"),
            ("gm_teutonic_order", "grand_master_of_the_teutonic_order"),
            ("kephale_of_hadrian", "kephale_of_hadrianopolisa")
        ] {
            try restore("ui/ancillaries/\(target).tga", from: "ui/ancillaries/\(donor).tga")
        }

        // Several hundred genuine unit cards are under an extra units/ directory.
        // Route them to the canonical folder for the same faction and dictionary key.
        let nestedCards = file("ui/units/units")
        if let factions = try? fm.contentsOfDirectory(at: nestedCards, includingPropertiesForKeys: [.isDirectoryKey]) {
            for faction in factions where (try? faction.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) == true {
                let cards = try fm.contentsOfDirectory(at: faction, includingPropertiesForKeys: nil)
                for card in cards where card.lastPathComponent.hasPrefix("#") && card.pathExtension.lowercased() == "tga" {
                    let target = file("ui/units/\(faction.lastPathComponent)/\(card.lastPathComponent)")
                    guard !fm.fileExists(atPath: target.path),
                          isValidTgaHeader(readFileHeader(card, maxBytes: 18)) else { continue }
                    try copyTsardomsArt(target, to: card, in: stage)
                }
            }
        }
    }

    private static func copyTsardomsArt(_ target: URL, to donor: URL, in stage: URL) throws {
        // Resolve before materialization, and copy the small image so later stage renames
        // cannot invalidate a symlink into the temporary tree.
        let data = try Data(contentsOf: donor)
        guard let target = try materializeTargetForWrite(at: target, inside: stage) else { return }
        try FileManager.default.createDirectory(at: target.deletingLastPathComponent(), withIntermediateDirectories: true)
        try data.write(to: target, options: .atomic)
    }

    private static func repairMapArt(data: URL, stage: URL, game: URL) throws {
        let fm = FileManager.default
        func exists(_ path: String) -> Bool {
            fm.fileExists(atPath: data.appendingPathComponent(path).path)
                || FeralPackReader.baseGameContains(relPath: "data/"+path, gameDataDir: game)
        }
        // Resolve the mod's actual culture and tier (including castle tiers).
        // Preserve custom card art whenever its declared path exists.
        for file in ["descr_cultures.txt", "descr_sm_factions.txt", "descr_sm_resources.txt"] {
            guard let url = findChildCaseInsensitive(in: data, named: file) else { continue }
            let src = try readModText(at: url)
            let eol = src.text.contains("\r\n") ? "\r\n" : "\n"
            var rows = src.text.components(separatedBy: eol)
            var culture = "", level = ""
            let levels = ["village","moot_and_bailey","town","wooden_castle","large_town","castle",
                          "city","fortress","large_city","citadel","huge_city"]
            for i in rows.indices {
                let code = splitCodeAndComment(rows[i]).code
                let words = code.split(whereSeparator: \.isWhitespace).map(String.init)
                if words.count == 1, levels.contains(words[0]) {
                    level = words[0] == "moot_and_bailey" ? "motte_and_bailey" : words[0]
                }
                guard words.count == 2 else { continue }
                if words[0] == "culture" { culture = words[1]; level = "" }
                let path = words[1]
                let candidate: String
                switch (words[0], path.lowercased()) {
                case ("card", _) where (path.contains("/graeco-roman_") || path.contains("/middle_eastern-egyptian_"))
                       && !level.isEmpty && !culture.isEmpty && culture.allSatisfy({ $0.isLetter || $0 == "_" }):
                    candidate = "data/ui/\(culture)/cities/\(culture)_\(level).tga"
                case ("loading_logo", "loading_screen/symbols/symbol128_farrun.tga"):
                    candidate = "ui/faction_symbols/farrun.tga"
                case ("item", "data/models_strat/res_chitin.cas"):
                    candidate = "data/models_strat/resource_coal.CAS"
                case ("icon", "data/ui/resources/resource_livestock.tga"):
                    candidate = "data/ui/resources/resource_pigs.tga"
                default: continue
                }
                func relative(_ p: String) -> String { p.hasPrefix("data/") ? String(p.dropFirst(5)) : p }
                guard !exists(relative(path)), !exists(relative(path)+".dds"), exists(relative(candidate)) else { continue }
                rows[i] = rows[i].replacingOccurrences(of: path, with: candidate)
            }
            let fixed = rows.joined(separator: eol)
            if fixed != src.text {
                try materializeAndWriteModText(fixed, encodingName: src.encodingName, at: url, inside: stage)
            }
        }
    }

    private static func repairExtendedAssets(data: URL, stage: URL, game: URL?) throws {
        let fm = FileManager.default
        guard let edu = findChildCaseInsensitive(in: data, named: "export_descr_unit.txt"),
              let db = findSubdirOrFileCaseInsensitive(in: data, components: ["unit_models","battle_models.modeldb"])
        else { return }
        let roster = try readModText(at: edu).text.lowercased()
        guard roster.contains("volkiharclan"), roster.contains("camlorn_crushers"),
              roster.contains("elsweyr_peasant_archers_e") else { return }
        let source = try readModText(at: db)
        var repaired = repairBattleSkins(source.text)
        if let game {
            repaired = try repairSpritePaths(repaired) { path in
                fm.fileExists(atPath: data.appendingPathComponent(path).path)
                    || FeralPackReader.baseGameContains(relPath: "data/"+path, gameDataDir: game)
            }
            try repairMapArt(data: data, stage: stage, game: game)
        }
        if repaired != source.text {
            try materializeAndWriteModText(repaired, encodingName: source.encodingName, at: db, inside: stage)
        }

        // Use existing art from this same mod. Never overwrite supplied files.
        func fill(_ target: URL, from src: URL) throws {
            guard !fm.fileExists(atPath: target.path), fm.fileExists(atPath: src.path) else { return }
            let bytes = try Data(contentsOf: src)
            guard !bytes.isEmpty else { return }
            try materializeAndWriteRawData(bytes, at: target, inside: stage)
        }
        if let icons = findSubdirCaseInsensitive(in: data, components: ["ui","ancillaries"]) {
            for (name, donor) in [("scribe_ancillary","civil_admin"), ("security_religious","security_religiousguard"),
                                  ("king_morrowind","morrowind")] {
                try fill(icons.appendingPathComponent(name+".tga"), from: icons.appendingPathComponent(donor+".tga"))
            }
        }
        // Effect models the mod names that exist nowhere (mod, base game, Kingdoms packs; sweep
        // 2026-12-19): descr_burning_building.txt (siege fires) and descr_effect_impacts.txt
        // (thrown-axe impact). Give them an existing effect model of the same mod.
        if let fx = findSubdirCaseInsensitive(in: data, components: ["models_effects"]) {
            for (name, donor) in [("building_fire_glow.cas", "fire_dust_ground.cas"), ("axe_ground.cas", "debri01.cas")]
                where findChildCaseInsensitive(in: fx, named: name) == nil
                    && (game.map { !FeralPackReader.baseGameContains(relPath: "data/models_effects/" + name, gameDataDir: $0) } ?? true) {
                if let src = findChildCaseInsensitive(in: fx, named: donor) {
                    try fill(fx.appendingPathComponent(name), from: src.resolvingSymlinksInPath())
                }
            }
        }
        if let ms = findChildCaseInsensitive(in: data, named: "descr_model_strat.txt"),
           let ch = findChildCaseInsensitive(in: data, named: "descr_character.txt") {
            let src = try readModText(at: ms)
            let fixed = addMissingStratTextures(modelStrat: src.text, character: try readModText(at: ch).text)
            if fixed != src.text {
                try materializeAndWriteModText(fixed, encodingName: src.encodingName, at: ms, inside: stage)
            }
        }
        // Small broken paths (sweep 2026-12-19).
        if let wx = findChildCaseInsensitive(in: data, named: "weather_db.xml") {
            let src = try readModText(at: wx)
            let fixed = src.text
                .replacingOccurrences(of: "morning/texturesmorning_storm_tile.texture",
                                      with: "morning/textures/morning_storm_tile.texture")
                .replacingOccurrences(of: "cloudtile_afternoon_cloudy1.texture", with: "cloudtile_afternoon_cloudy.texture")
            if fixed != src.text {
                try materializeAndWriteModText(fixed, encodingName: src.encodingName, at: wx, inside: stage)
            }
        }
        if let ash = findSubdirCaseInsensitive(in: data, components: ["vegetation", "models", "for_ashland"]),
           let donor = findChildCaseInsensitive(in: ash, named: "branch_page_oak_summer_b.texture"),
           findSubdirOrFileCaseInsensitive(in: ash, components: ["textures", "branch_page_oak_summer.texture"]) == nil {
            try fill(ash.appendingPathComponent("textures").appendingPathComponent("branch_page_oak_summer.texture"),
                     from: donor.resolvingSymlinksInPath())
        }
        if let alt = findSubdirCaseInsensitive(in: data, components: ["blockset", "altmeri", "city_textures"]),
           let donor = findChildCaseInsensitive(in: alt, named: "se_walls_small_stone_normal.texture") {
            try fill(alt.appendingPathComponent("walls_town_small_stone_normal.texture"), from: donor.resolvingSymlinksInPath())
        }
        // Building pictures missing for a culture (sweep 2026-12-19): borrow the nearest existing one.
        if let ui = findSubdirCaseInsensitive(in: data, components: ["ui"]) {
            func pic(_ culture: String, _ file: String) -> URL? {
                guard let dir = findSubdirCaseInsensitive(in: ui, components: [culture, "buildings"]) else { return nil }
                return findChildCaseInsensitive(in: dir, named: file)?.resolvingSymlinksInPath()
            }
            func fillPic(_ culture: String, _ file: String, donors: [(String, String)]) throws {
                guard pic(culture, file) == nil,
                      let dir = findSubdirCaseInsensitive(in: ui, components: [culture, "buildings"]),
                      let src = donors.lazy.compactMap({ pic($0.0, $0.1) }).first else { return }
                try fill(dir.appendingPathComponent(file), from: src)
            }
            // heretic_culture (Volkihar, HRE, Saxons) has no panel picture for its core wall/castle levels.
            for lvl in ["wooden_wall", "stone_wall", "large_stone_wall", "huge_stone_wall", "village",
                        "motte_and_bailey", "wooden_castle", "castle", "fortress", "citadel"] {
                try fillPic("heretic_culture", "#heretic_culture_\(lvl)_constructed.tga",
                            donors: ["eastern_european", "northern_european", "southern_european"].map {
                                ($0, "#\($0)_\(lvl)_constructed.tga") })
            }
            for n in ["lumber_mill2", "lumber_mill3"] {
                try fillPic("northern_european", "#northern_european_\(n)_constructed.tga",
                            donors: [("northern_european", "#northern_european_\(n)_constructed.tga.tga")])
            }
            for culture in ["northern_european", "orcs"] {
                for chain in ["mines", "c_mines"] {
                    for suffix in ["", "_constructed"] {
                        try fillPic(culture, "#\(culture)_\(chain)+s\(suffix).tga",
                                    donors: [(culture, "#\(culture)_\(chain)+1\(suffix).tga")])
                    }
                }
            }
        }
        // Reuse only the identical unit dictionary key, preferring the
        // first listed owner. Skip paths outside the existing faction dirs.
        for (kind, prefix, suffix) in [("units","#",".tga"), ("unit_info","","_info.tga")] {
            guard let root = findSubdirCaseInsensitive(in: data, components: ["ui",kind]) else { continue }
            let dirs = try fm.contentsOfDirectory(at: root.resolvingSymlinksInPath(), includingPropertiesForKeys: nil,
                                                   options: [.skipsHiddenFiles]).map { $0.lastPathComponent.lowercased() }.sorted()
            var key = ""
            for line in roster.split(whereSeparator: \.isNewline) {
                let words = line.prefix(while: { $0 != ";" }).split(whereSeparator: { $0.isWhitespace || $0 == "," }).map(String.init)
                guard words.count >= 2 else { continue }
                if words[0] == "type" { key = "" }
                if words[0] == "dictionary" { key = words[1] }
                guard words[0] == "ownership", !key.isEmpty, key.allSatisfy({ $0.isLetter || $0.isNumber || $0 == "_" || $0 == "-" }) else { continue }
                let owners = words.dropFirst().filter { dirs.contains($0) }
                func file(_ f: String) -> URL { root.appendingPathComponent(f).appendingPathComponent(prefix + key + suffix) }
                let missing = owners.filter { !fm.fileExists(atPath: file($0).path) && $0 != "mercs" }
                guard !missing.isEmpty, !fm.fileExists(atPath: file("mercs").path),
                      let donor = (owners + dirs).first(where: { fm.fileExists(atPath: file($0).path) }) else { continue }
                for f in missing where f != "slave" || !fm.fileExists(atPath: file("rebels").path) {
                    try fill(file(f), from: file(donor))
                }
            }
        }
    }

    /// Post-stage data integrity sanitizer for common mod-data bugs that crash or spam errors
    /// on Feral macOS (e.g., TESTWUP_Enhanced):
    /// 1. `export_descr_unit.txt`: missing commas in `armour_ug_models` lines.
    /// 2. `descr_strat.txt`: `unit <Name> exp ...` referencing units missing from mod EDU.
    /// 3. `export_descr_buildings.txt`: commas in `levels` lines.
    /// 4. `descr_regions.txt`: unrecognized tokens on region resource/hidden-resource lines.
    /// 5. `descr_mercenaries.txt`: region names missing from the campaign's `descr_regions.txt`.
    /// Never modifies original mod files (materializes through `materializeAndWriteModText`).
    private static func sanitizeStagedModDataIntegrity(inStageDir stageDir: URL, game: URL?, isTsardoms: Bool) throws {
        guard let dataDir = findSubdirCaseInsensitive(in: stageDir, components: ["data"]) else {
            return
        }

        // 1. export_descr_unit.txt: collect valid EDU unit names + fix armour_ug_models commas.
        var validEduUnits = Set<String>()
        if let eduURL = findChildCaseInsensitive(in: dataDir, named: "export_descr_unit.txt") {
            let decoded = try readModText(at: eduURL)
            let sep = decoded.text.contains("\r\n") ? "\r\n" : "\n"
            var lines = decoded.text.components(separatedBy: sep)
            var changed = false

            for i in lines.indices {
                let (code, comment) = splitCodeAndComment(lines[i])
                let trimmed = code.trimmingCharacters(in: .whitespaces)
                let lower = trimmed.lowercased()

                if lower.hasPrefix("type"), trimmed.count > 4 {
                    let after = trimmed.dropFirst(4)
                    if after.first?.isWhitespace == true {
                        let unitName = after.trimmingCharacters(in: .whitespaces)
                        if !unitName.isEmpty {
                            validEduUnits.insert(unitName.lowercased())
                        }
                    }
                } else if lower.hasPrefix("armour_ug_models"), trimmed.count > 16 {
                    let leadEnd = code.firstIndex(where: { !$0.isWhitespace }) ?? code.startIndex
                    let indent = String(code[..<leadEnd])
                    let after = trimmed.dropFirst(16)
                    if after.first?.isWhitespace == true {
                        let body = after.trimmingCharacters(in: .whitespaces)
                        let tokens = body
                            .split(whereSeparator: { $0 == "," || $0.isWhitespace })
                            .map(String.init)
                        let commaCount = body.filter { $0 == "," }.count
                        if tokens.count >= 2 && commaCount != tokens.count - 1 {
                            let kw = String(trimmed.prefix(16))
                            lines[i] = "\(indent)\(kw) \(tokens.joined(separator: ", "))\(comment)"
                            changed = true
                        }
                    }
                }
            }

            if changed {
                try materializeAndWriteModText(lines.joined(separator: sep), encodingName: decoded.encodingName, at: eduURL, inside: stageDir)
            }
        }

        // 2. export_descr_buildings.txt: collect hidden_resources + fix comma-separated levels lines.
        var validHiddenResources = Set<String>()
        if let edbURL = findChildCaseInsensitive(in: dataDir, named: "export_descr_buildings.txt") {
            let decoded = try readModText(at: edbURL)
            let sep = decoded.text.contains("\r\n") ? "\r\n" : "\n"
            var lines = decoded.text.components(separatedBy: sep)
            var changed = false

            for i in lines.indices {
                let (code, comment) = splitCodeAndComment(lines[i])
                let trimmed = code.trimmingCharacters(in: .whitespaces)
                let lower = trimmed.lowercased()

                if lower.hasPrefix("hidden_resources"), trimmed.count > 16 {
                    let after = trimmed.dropFirst(16)
                    if after.first?.isWhitespace == true {
                        let toks = after.split(whereSeparator: { $0.isWhitespace || $0 == "," })
                        for t in toks {
                            validHiddenResources.insert(t.lowercased())
                        }
                    }
                } else if lower.hasPrefix("levels"), trimmed.count > 6 {
                    let after = trimmed.dropFirst(6)
                    if after.first?.isWhitespace == true && after.contains(",") {
                        let leadEnd = code.firstIndex(where: { !$0.isWhitespace }) ?? code.startIndex
                        let indent = String(code[..<leadEnd])
                        let kw = String(trimmed.prefix(6))
                        let toks = after
                            .split(whereSeparator: { $0 == "," || $0.isWhitespace })
                            .map(String.init)
                        if !toks.isEmpty {
                            lines[i] = "\(indent)\(kw) \(toks.joined(separator: " "))\(comment)"
                            changed = true
                        }
                    }
                }
            }

            if changed {
                try materializeAndWriteModText(lines.joined(separator: sep), encodingName: decoded.encodingName, at: edbURL, inside: stageDir)
            }
        }

        // 3. descr_sm_resources.txt: collect valid strat map resource names.
        var validSmResources = Set<String>()
        if let resURL = findChildCaseInsensitive(in: dataDir, named: "descr_sm_resources.txt") {
            let decoded = try readModText(at: resURL)
            for rawLine in decoded.text.replacingOccurrences(of: "\r\n", with: "\n").components(separatedBy: "\n") {
                let (code, _) = splitCodeAndComment(rawLine)
                let trimmed = code.trimmingCharacters(in: .whitespaces)
                if trimmed.lowercased().hasPrefix("type"), trimmed.count > 4 {
                    let after = trimmed.dropFirst(4)
                    if after.first?.isWhitespace == true {
                        let name = after.trimmingCharacters(in: .whitespaces).lowercased()
                        if !name.isEmpty { validSmResources.insert(name) }
                    }
                }
            }
        }

        guard let campaignRoot = findSubdirCaseInsensitive(in: dataDir, components: ["world", "maps", "campaign"]) else {
            return
        }

        try repairCampaignMonitor(in: campaignRoot, stage: stageDir)
        try repairCampaignData(in: campaignRoot, data: dataDir, stage: stageDir, units: validEduUnits, isTsardoms: isTsardoms)
        try repairExtendedAssets(data: dataDir, stage: stageDir, game: game)

        // 4. descr_strat.txt: comment out `unit <Name> exp ...` lines whose unit doesn't exist in mod EDU.
        if !validEduUnits.isEmpty {
            let stratFiles = findFilesCaseInsensitive(named: "descr_strat.txt", under: campaignRoot)
            let unitRegex = try? NSRegularExpression(pattern: #"^\s*unit\s+(.+?)\s+exp\b"#, options: [.caseInsensitive])
            for stratURL in stratFiles {
                let decoded = try readModText(at: stratURL)
                let sep = decoded.text.contains("\r\n") ? "\r\n" : "\n"
                var lines = decoded.text.components(separatedBy: sep)
                var changed = false

                for i in lines.indices {
                    let (code, _) = splitCodeAndComment(lines[i])
                    guard let unitRegex,
                          let match = unitRegex.firstMatch(in: code, range: NSRange(code.startIndex..., in: code)),
                          let nameRange = Range(match.range(at: 1), in: code) else {
                        continue
                    }
                    let unitName = code[nameRange].trimmingCharacters(in: .whitespaces)
                    if !unitName.isEmpty && !validEduUnits.contains(unitName.lowercased()) {
                        lines[i] = "; [ironcrown-feral sanitized: unknown EDU unit] " + lines[i]
                        changed = true
                    }
                }

                if changed {
                    try materializeAndWriteModText(lines.joined(separator: sep), encodingName: decoded.encodingName, at: stratURL, inside: stageDir)
                }
            }
        }

        // 5. descr_regions.txt: collect valid region names per campaign dir + strip unrecognized hidden resources.
        let regionFiles = findFilesCaseInsensitive(named: "descr_regions.txt", under: campaignRoot)
        var regionsByCampaign: [String: Set<String>] = [:]
        let rgbRegex = try? NSRegularExpression(pattern: #"^\s*\d+\s+\d+\s+\d+\s*$"#)
        let canValidateResources = !validHiddenResources.isEmpty && !validSmResources.isEmpty

        for regURL in regionFiles {
            let decoded = try readModText(at: regURL)
            let sep = decoded.text.contains("\r\n") ? "\r\n" : "\n"
            var lines = decoded.text.components(separatedBy: sep)
            var changed = false
            var regionNames = Set<String>()
            var recentNonEmpty: [String] = []
            var nextIsResourceLine = false

            for i in lines.indices {
                let (code, comment) = splitCodeAndComment(lines[i])
                let trimmed = code.trimmingCharacters(in: .whitespaces)
                if trimmed.isEmpty { continue }

                if nextIsResourceLine {
                    nextIsResourceLine = false
                    if canValidateResources {
                        let leadEnd = code.firstIndex(where: { !$0.isWhitespace }) ?? code.startIndex
                        let indent = String(code[..<leadEnd])
                        let tokens = trimmed
                            .split(separator: ",", omittingEmptySubsequences: false)
                            .map { $0.trimmingCharacters(in: .whitespaces) }
                            .filter { !$0.isEmpty }
                        let kept = tokens.filter { tok in
                            let l = tok.lowercased()
                            return l == "none" || validHiddenResources.contains(l) || validSmResources.contains(l)
                        }
                        if kept.count != tokens.count {
                            let rebuilt = kept.isEmpty ? "none" : kept.joined(separator: ", ")
                            lines[i] = "\(indent)\(rebuilt)\(comment)"
                            changed = true
                        }
                    }
                    recentNonEmpty.removeAll(keepingCapacity: true)
                    continue
                }

                if let rgbRegex,
                   rgbRegex.firstMatch(in: trimmed, range: NSRange(trimmed.startIndex..., in: trimmed)) != nil {
                    if recentNonEmpty.count >= 4 {
                        let regionName = recentNonEmpty[recentNonEmpty.count - 4]
                        regionNames.insert(regionName.lowercased())
                    }
                    nextIsResourceLine = true
                    continue
                }

                // Optional legion metadata follows the region ID and is
                // not one of the four fields preceding the colour.
                if trimmed.lowercased().hasPrefix("legion:") { continue }
                recentNonEmpty.append(trimmed)
                if recentNonEmpty.count > 8 {
                    recentNonEmpty.removeFirst(recentNonEmpty.count - 8)
                }
            }

            regionsByCampaign[regURL.deletingLastPathComponent().standardizedFileURL.path] = regionNames
            if changed {
                try materializeAndWriteModText(lines.joined(separator: sep), encodingName: decoded.encodingName, at: regURL, inside: stageDir)
                if let staleRwm = findChildCaseInsensitive(in: regURL.deletingLastPathComponent(), named: "map.rwm") {
                    try? FileManager.default.removeItem(at: staleRwm)
                }
            }
        }

        // 6. descr_mercenaries.txt: drop invalid region names on `regions ...` lines.
        let mercFiles = findFilesCaseInsensitive(named: "descr_mercenaries.txt", under: campaignRoot)
        for mercURL in mercFiles {
            let campPath = mercURL.deletingLastPathComponent().standardizedFileURL.path
            guard let validRegions = regionsByCampaign[campPath], !validRegions.isEmpty else {
                continue
            }
            let decoded = try readModText(at: mercURL)
            let sep = decoded.text.contains("\r\n") ? "\r\n" : "\n"
            var lines = decoded.text.components(separatedBy: sep)
            var changed = false

            for i in lines.indices {
                let (code, comment) = splitCodeAndComment(lines[i])
                let trimmed = code.trimmingCharacters(in: .whitespaces)
                if trimmed.lowercased().hasPrefix("regions"), trimmed.count > 7 {
                    let after = trimmed.dropFirst(7)
                    if after.first?.isWhitespace == true {
                        let leadEnd = code.firstIndex(where: { !$0.isWhitespace }) ?? code.startIndex
                        let indent = String(code[..<leadEnd])
                        let kw = String(trimmed.prefix(7))
                        let tokens = after.split(whereSeparator: { $0.isWhitespace }).map(String.init)
                        let kept = tokens.filter { validRegions.contains($0.lowercased()) }
                        if kept.count != tokens.count && !kept.isEmpty {
                            lines[i] = "\(indent)\(kw) \(kept.joined(separator: " "))\(comment)"
                            changed = true
                        }
                    }
                }
            }

            if changed {
                try materializeAndWriteModText(lines.joined(separator: sep), encodingName: decoded.encodingName, at: mercURL, inside: stageDir)
            }
        }

        // 7. data/text/*.txt: strip leading newline right after `{key}` (renders as hollow
        //    16x16 white square box in Feral's .cuf bitmap fonts). Preserves original BOM & encoding.
        if let textDir = findSubdirCaseInsensitive(in: dataDir, components: ["text"]),
           let leadingNlRegex = try? NSRegularExpression(pattern: #"(\{[^}\r\n]+\})[ \t]*\r?\n(?![ \t]*(?:[\r\n{;¬#]|$))"#) {
            let fm = FileManager.default
            var stack: [URL] = [textDir]
            var visitedTextDirs = Set<String>()
            while let current = stack.popLast() {
                let resolved = current.resolvingSymlinksInPath()
                guard visitedTextDirs.insert(resolved.standardizedFileURL.path).inserted else { continue }
                guard let items = try? fm.contentsOfDirectory(
                    at: resolved,
                    includingPropertiesForKeys: [.isDirectoryKey, .isSymbolicLinkKey],
                    options: [.skipsHiddenFiles]
                ) else { continue }
                for item in items {
                    let virtualItem = current.appendingPathComponent(item.lastPathComponent)
                    let vals = try? item.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey])
                    let effectiveURL = (vals?.isSymbolicLink == true) ? item.resolvingSymlinksInPath() : item
                    var isDir: ObjCBool = false
                    if fm.fileExists(atPath: effectiveURL.path, isDirectory: &isDir), isDir.boolValue {
                        stack.append(virtualItem)
                        continue
                    }
                    guard item.lastPathComponent.lowercased().hasSuffix(".txt") else { continue }
                    guard let loc = try readLocalizedText(at: virtualItem) else { continue }
                    let fullRange = NSRange(loc.text.startIndex..., in: loc.text)
                    var sanitized = leadingNlRegex.stringByReplacingMatches(in: loc.text, range: fullRange, withTemplate: "$1")
                    // Sweep 2026-12-19 (TESTWUP): keys the engine asks for but the mod misspelt.
                    switch item.lastPathComponent.lowercased() {
                    case "campaign_descriptions.txt":
                        for (bad, good) in [("{STORMCLOAK_SAXONS_DESCR}The Undead", "{STORMCLOAK_SAXONS_TITLE}The Undead"),
                                            ("{DRAKE_PORTUGAL_DESCR}Great House Dagoth", "{DRAKE_PORTUGAL_TITLE}Great House Dagoth")] {
                            sanitized = sanitized.replacingOccurrences(of: bad, with: good)
                        }
                    case "strat.txt":
                        sanitized = sanitized.replacingOccurrences(of: "{SMT_MISSION-RETURN-PAPAL-SETTLEMENT-SUCCESS}",
                                                                   with: "{SMT_MISSION_RETURN_PAPAL_SETTLEMENT_SUCCESS}")
                    case "export_buildings.txt":
                        sanitized = sanitized.replacingOccurrences(of: #"(?m)^\{taxoffices2_northern_european_desc(?=[^}\w])"#,
                            with: "{taxoffices2_northern_european_desc}", options: .regularExpression)
                    default:
                        break
                    }
                    sanitized = addMissingTextKeys(sanitized, file: item.lastPathComponent.lowercased())
                    if item.lastPathComponent.lowercased() == "export_units.txt" {
                        sanitized = sanitized.replacingOccurrences(of: #"(?m)^Whiterun_Archers_descr_short\}"#,
                            with: "{Whiterun_Archers_descr_short}", options: .regularExpression)
                    }
                    guard sanitized != loc.text, let encoded = sanitized.data(using: loc.encoding) else { continue }
                    var outData = loc.bom
                    outData.append(encoded)
                    try materializeAndWriteRawData(outData, at: virtualItem, inside: stageDir)
                }
            }
        }
    }

    private static func findSubdirOrFileCaseInsensitive(in dir: URL, components: [String]) -> URL? {
        var cur = dir
        for comp in components {
            guard let next = findChildCaseInsensitive(in: cur, named: comp) else { return nil }
            cur = next
        }
        return cur
    }

    private static func stratTextNeedsSanitization(_ text: String) -> Bool {
        if text.range(of: "turns_per_year", options: .caseInsensitive) != nil {
            return true
        }
        let lower = text.lowercased()
        return lower.hasPrefix("seasons") || lower.contains("\nseasons") || lower.contains("\rseasons")
    }

    private static func sanitizeDescrStratIfNeeded(sourceURL: URL, destURL: URL) throws -> Bool {
        let decoded = try readModText(at: sourceURL)
        guard stratTextNeedsSanitization(decoded.text) else { return false }
        let normalized = decoded.text
            .replacingOccurrences(of: "\r\n", with: "\n")
            .replacingOccurrences(of: "\r", with: "\n")

        var changed = false
        var outLines: [String] = []
        let lines = normalized.components(separatedBy: "\n")
        outLines.reserveCapacity(lines.count)
        let posixLocale = Locale(identifier: "en_US_POSIX")

        for line in lines {
            let parts = splitCodeAndComment(line)
            let toks = parts.code.split(omittingEmptySubsequences: true, whereSeparator: { $0.isWhitespace })
            if let first = toks.first?.lowercased() {
                if first == "turns_per_year", toks.count >= 2, let n = Double(toks[1]), n > 0 {
                    let scale = String(format: "%.6f", locale: posixLocale, 1.0 / n)
                    let commentSuffix = parts.comment.isEmpty ? "" : "\t\(parts.comment)"
                    outLines.append("timescale\t\(scale)\(commentSuffix)")
                    changed = true
                    continue
                }
                if first == "seasons" {
                    outLines.append("; [ironcrown-feral] \(line)")
                    changed = true
                    continue
                }
            }
            outLines.append(line)
        }

        guard changed else { return false }
        try writeModText(outLines.joined(separator: "\n"), encodingName: decoded.encodingName, to: destURL)
        return true
    }

    private static func sanitizeMenuLntIfNeeded(sourceURL: URL, destURL: URL) throws -> Bool {
        let decoded = try readModText(at: sourceURL)
        guard decoded.text.contains("\\") else { return false }
        let rewritten = decoded.text.replacingOccurrences(of: "\\", with: "/")
        try writeModText(rewritten, encodingName: decoded.encodingName, to: destURL)
        return true
    }

    private static func buildAIOverrideMap(
        campaignAIXML: URL?,
        formationsAITxt: URL?,
        pathfindingTxt: URL?
    ) -> [String: URL] {
        var map: [String: URL] = [:]
        let fm = FileManager.default
        if let url = campaignAIXML, fm.fileExists(atPath: url.path) {
            map["descr_campaign_ai_db.xml"] = url
        }
        if let url = formationsAITxt, fm.fileExists(atPath: url.path) {
            map["descr_formations_ai.txt"] = url
        }
        if let url = pathfindingTxt, fm.fileExists(atPath: url.path) {
            map["descr_pathfinding.txt"] = url
        }
        return map
    }

    /// Preserves mod-specific `begin_formation <name> ... end_formation` blocks that are missing
    /// from Ironcrown's `descr_formations_ai_improved.txt` override (e.g. `ai_infantry_on_flanks`
    /// in SSHIP and The Elder Scrolls), preventing null formation lookups when the mod's
    /// `config_ai_battle.xml` references them.
    static func mergeMissingFormations(
        overrideText: String,
        modText: String
    ) -> (text: String, addedNames: [String]) {
        let eol = overrideText.contains("\r\n") ? "\r\n" : "\n"
        let normOverride = overrideText
            .replacingOccurrences(of: "\r\n", with: "\n")
            .replacingOccurrences(of: "\r", with: "\n")
        let normMod = modText
            .replacingOccurrences(of: "\r\n", with: "\n")
            .replacingOccurrences(of: "\r", with: "\n")

        func parseFormationHeader(_ line: String) -> String? {
            let code = splitCodeAndComment(line).code
            let toks = code.split(omittingEmptySubsequences: true, whereSeparator: { $0.isWhitespace })
            guard toks.count >= 2, toks[0].lowercased() == "begin_formation" else { return nil }
            return String(toks[1])
        }

        func isFormationEnd(_ line: String) -> Bool {
            let code = splitCodeAndComment(line).code
            let toks = code.split(omittingEmptySubsequences: true, whereSeparator: { $0.isWhitespace })
            return toks.first?.lowercased() == "end_formation"
        }

        var existing = Set<String>()
        for line in normOverride.components(separatedBy: "\n") {
            if let name = parseFormationHeader(line) {
                existing.insert(name.lowercased())
            }
        }

        var addedNames: [String] = []
        var addedBlocks: [String] = []
        var curName: String? = nil
        var curLines: [String] = []

        for line in normMod.components(separatedBy: "\n") {
            if curName == nil {
                if let name = parseFormationHeader(line), !existing.contains(name.lowercased()) {
                    curName = name
                    curLines = [line]
                }
            } else {
                curLines.append(line)
                if isFormationEnd(line) {
                    if let name = curName {
                        existing.insert(name.lowercased())
                        addedNames.append(name)
                        addedBlocks.append(curLines.joined(separator: eol))
                    }
                    curName = nil
                    curLines = []
                }
            }
        }

        guard !addedBlocks.isEmpty else {
            return (overrideText, [])
        }

        var out = overrideText
        if !out.hasSuffix("\n") {
            out += eol
        }
        out += eol + "; [ironcrown-feral] preserved mod formations" + eol
        out += addedBlocks.joined(separator: eol + eol) + eol
        return (out, addedNames)
    }

    /// Preserves mod-specific `<faction_ai_label name="...">...</faction_ai_label>` blocks (e.g.
    /// SSHIP's `difficult`, `islam`, `mongols`) that are missing from Ironcrown's campaign AI XML
    /// override so `descr_strat.txt` ai_label assignments keep working.
    static func mergeMissingCampaignAILabels(
        overrideText: String,
        modText: String
    ) -> (text: String, addedLabels: [String]) {
        func commentRanges(in text: String) -> [Range<String.Index>] {
            var ranges: [Range<String.Index>] = []
            var pos = text.startIndex
            while let start = text.range(of: "<!--", range: pos..<text.endIndex) {
                if let end = text.range(of: "-->", range: start.upperBound..<text.endIndex) {
                    ranges.append(start.lowerBound..<end.upperBound)
                    pos = end.upperBound
                } else {
                    ranges.append(start.lowerBound..<text.endIndex)
                    break
                }
            }
            return ranges
        }

        func isInside(_ idx: String.Index, ranges: [Range<String.Index>]) -> Bool {
            for r in ranges where r.contains(idx) { return true }
            return false
        }

        func extractActiveLabelBlocks(in text: String) -> [(name: String, block: String)] {
            let comments = commentRanges(in: text)
            guard let openRe = try? NSRegularExpression(
                pattern: #"<faction_ai_label\b[^>]*\bname\s*=\s*"([^"]+)"[^>]*>"#,
                options: [.caseInsensitive]
            ) else {
                return []
            }
            let ns = text as NSString
            let matches = openRe.matches(in: text, range: NSRange(location: 0, length: ns.length))
            var result: [(String, String)] = []
            for m in matches {
                guard let fullRange = Range(m.range, in: text),
                      let nameRange = Range(m.range(at: 1), in: text) else { continue }
                if isInside(fullRange.lowerBound, ranges: comments) { continue }
                var searchPos = fullRange.upperBound
                var closeRange: Range<String.Index>? = nil
                while let c = text.range(of: "</faction_ai_label>", options: .caseInsensitive, range: searchPos..<text.endIndex) {
                    if !isInside(c.lowerBound, ranges: comments) {
                        closeRange = c
                        break
                    }
                    searchPos = c.upperBound
                }
                guard let closeRange else { continue }
                let name = String(text[nameRange])
                let block = String(text[fullRange.lowerBound..<closeRange.upperBound])
                result.append((name, block))
            }
            return result
        }

        let overrideComments = commentRanges(in: overrideText)
        var rootCloseRange: Range<String.Index>? = nil
        var scanPos = overrideText.startIndex
        while let r = overrideText.range(of: "</root>", options: .caseInsensitive, range: scanPos..<overrideText.endIndex) {
            if !isInside(r.lowerBound, ranges: overrideComments) {
                rootCloseRange = r
            }
            scanPos = r.upperBound
        }
        guard let rootCloseRange else {
            return (overrideText, [])
        }

        var existing = Set(extractActiveLabelBlocks(in: overrideText).map { $0.name.lowercased() })
        var addedLabels: [String] = []
        var addedBlocks: [String] = []
        for entry in extractActiveLabelBlocks(in: modText) {
            let key = entry.name.lowercased()
            if !existing.contains(key) {
                existing.insert(key)
                addedLabels.append(entry.name)
                addedBlocks.append(entry.block)
            }
        }

        guard !addedBlocks.isEmpty else {
            return (overrideText, [])
        }

        let eol = overrideText.contains("\r\n") ? "\r\n" : "\n"
        let insertion = eol
            + "<!-- [ironcrown-feral] preserved mod faction_ai_label entries -->" + eol
            + addedBlocks.joined(separator: eol + eol) + eol + eol
        var out = overrideText
        out.insert(contentsOf: insertion, at: rootCloseRange.lowerBound)
        return (out, addedLabels)
    }

    private static func seedSavesIfNeeded(from modDir: URL, into savesDir: URL) throws {
        let fm = FileManager.default
        try fm.createDirectory(at: savesDir, withIntermediateDirectories: true)
        let existingSaves = (try? fm.contentsOfDirectory(atPath: savesDir.path)) ?? []
        let alreadyHasSaveFile = existingSaves.contains { $0.lowercased().hasSuffix(".sav") }
        guard !alreadyHasSaveFile,
              let srcSaves = findSubdirCaseInsensitive(in: modDir, components: ["saves"]),
              let items = try? fm.contentsOfDirectory(at: srcSaves, includingPropertiesForKeys: [.isRegularFileKey]) else {
            return
        }
        for item in items {
            guard item.pathExtension.lowercased() == "sav" else { continue }
            let isReg = (try? item.resourceValues(forKeys: [.isRegularFileKey]).isRegularFile) == true
            guard isReg else { continue }
            let dst = savesDir.appendingPathComponent(nfcFileName(item), isDirectory: false)
            if !fm.fileExists(atPath: dst.path) {
                try copyOrCloneFile(from: item, to: dst)
            }
        }
    }

    private static func ensureRuntimeDirectories(
        stageDir: URL,
        savesDir: URL,
        modDir: URL,
        updateDir: URL?
    ) throws {
        let fm = FileManager.default

        let logsDir = stageDir.appendingPathComponent("logs", isDirectory: true)
        try fm.createDirectory(at: logsDir, withIntermediateDirectories: true)

        let logLink = stageDir.appendingPathComponent("log", isDirectory: true)
        if let existing = try? fm.destinationOfSymbolicLink(atPath: logLink.path) {
            if existing != "logs" {
                try fm.removeItem(at: logLink)
                try fm.createSymbolicLink(atPath: logLink.path, withDestinationPath: "logs")
            }
        } else if !fm.fileExists(atPath: logLink.path) {
            try fm.createSymbolicLink(atPath: logLink.path, withDestinationPath: "logs")
        }

        try fm.createDirectory(at: stageDir.appendingPathComponent("replays", isDirectory: true), withIntermediateDirectories: true)
        try fm.createDirectory(at: stageDir.appendingPathComponent("script_save_tmp", isDirectory: true), withIntermediateDirectories: true)

        let savesLink = stageDir.appendingPathComponent("saves", isDirectory: true)
        if let existing = try? fm.destinationOfSymbolicLink(atPath: savesLink.path) {
            if existing != savesDir.path {
                try fm.removeItem(at: savesLink)
                try fm.createSymbolicLink(atPath: savesLink.path, withDestinationPath: savesDir.path)
            }
        } else {
            if fm.fileExists(atPath: savesLink.path) {
                try fm.removeItem(at: savesLink)
            }
            try fm.createSymbolicLink(atPath: savesLink.path, withDestinationPath: savesDir.path)
        }

        let prefsDir = stageDir.appendingPathComponent("preferences", isDirectory: true)
        if !fm.fileExists(atPath: prefsDir.path) {
            try fm.createDirectory(at: prefsDir, withIntermediateDirectories: true)
            if let srcPrefs = findSubdirCaseInsensitive(in: modDir, components: ["preferences"]) {
                try copyDirectoryContentsNonDestructive(from: srcPrefs, to: prefsDir)
            }
            if let updateDir,
               let updPrefs = findSubdirCaseInsensitive(in: updateDir, components: ["preferences"]) {
                try copyDirectoryContentsNonDestructive(from: updPrefs, to: prefsDir)
            }
        }
    }

    private static func copyDirectoryContentsNonDestructive(from src: URL, to dst: URL) throws {
        let fm = FileManager.default
        try fm.createDirectory(at: dst, withIntermediateDirectories: true)
        let existing = (try? fm.contentsOfDirectory(at: dst, includingPropertiesForKeys: nil)) ?? []
        var byNorm = Dictionary(existing.map { (normalizedName($0), $0) }, uniquingKeysWith: { first, _ in first })
        let items = try fm.contentsOfDirectory(at: src, includingPropertiesForKeys: [.isDirectoryKey, .isRegularFileKey, .isSymbolicLinkKey], options: [.skipsHiddenFiles])
        for item in items {
            let vals = try item.resourceValues(forKeys: [.isDirectoryKey, .isRegularFileKey, .isSymbolicLinkKey])
            guard vals.isSymbolicLink != true else { continue }
            if normalizedName(item) == "keys.dat" { continue }
            let target = byNorm[normalizedName(item)] ?? dst.appendingPathComponent(nfcFileName(item))
            if vals.isDirectory == true {
                if let old = byNorm[normalizedName(item)],
                   (try? old.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) != true {
                    try fm.removeItem(at: old)
                }
                try copyDirectoryContentsNonDestructive(from: item, to: target)
            } else if vals.isRegularFile == true {
                try copyOrCloneFile(from: item, to: target)
                byNorm[normalizedName(item)] = target
            }
        }
    }

    static func findFfmpegBinary() -> URL? {
        let fm = FileManager.default
        var candidates = [
            "/opt/homebrew/bin/ffmpeg",
            "/usr/local/bin/ffmpeg",
            "/usr/bin/ffmpeg"
        ]
        if let pathEnv = ProcessInfo.processInfo.environment["PATH"] {
            for dir in pathEnv.split(separator: ":") {
                candidates.append(String(dir) + "/ffmpeg")
            }
        }
        var seen = Set<String>()
        for path in candidates where seen.insert(path).inserted {
            if fm.isExecutableFile(atPath: path) {
                return URL(fileURLWithPath: path, isDirectory: false)
            }
        }
        return nil
    }

    private static func transcodeFmvCacheKey(for sourceURL: URL) -> String {
        let resolved = sourceURL.resolvingSymlinksInPath().standardizedFileURL
        let vals = try? resolved.resourceValues(forKeys: [.fileSizeKey, .contentModificationDateKey])
        let sz = vals?.fileSize ?? 0
        let mt = Int64((vals?.contentModificationDate?.timeIntervalSince1970 ?? 0).rounded())
        let payload = "\(resolved.path)|\(sz)|\(mt)"
        let digest = SHA256.hash(data: Data(payload.utf8))
        return digest.prefix(12).map { String(format: "%02x", $0) }.joined()
    }

    private static func runFfmpegTranscode(ffmpegURL: URL, sourceURL: URL, destMovURL: URL) -> Bool {
        let fm = FileManager.default
        let tmpMovURL = destMovURL.deletingLastPathComponent()
            .appendingPathComponent(".\(destMovURL.lastPathComponent).tmp.\(UUID().uuidString).mov", isDirectory: false)
        defer { try? fm.removeItem(at: tmpMovURL) }

        func invoke(videoCodecArgs: [String]) -> Bool {
            try? fm.removeItem(at: tmpMovURL)
            let proc = Process()
            proc.executableURL = ffmpegURL
            proc.arguments = [
                "-nostdin", "-hide_banner", "-loglevel", "error", "-y",
                "-i", sourceURL.path,
                "-map", "0:v:0", "-map", "0:a:0?"
            ] + videoCodecArgs + [
                "-pix_fmt", "yuv420p",
                "-vf", "scale=trunc(iw/2)*2:trunc(ih/2)*2",
                "-c:a", "aac", "-b:a", "128k", "-ar", "44100", "-ac", "2",
                "-movflags", "+faststart",
                tmpMovURL.path
            ]
            proc.standardOutput = FileHandle.nullDevice
            proc.standardError = FileHandle.nullDevice
            do {
                try proc.run()
                proc.waitUntilExit()
                guard proc.terminationStatus == 0,
                      let sz = try? tmpMovURL.resourceValues(forKeys: [.fileSizeKey]).fileSize,
                      sz > 0 else {
                    return false
                }
                if fm.fileExists(atPath: destMovURL.path) {
                    try? fm.removeItem(at: destMovURL)
                }
                try fm.moveItem(at: tmpMovURL, to: destMovURL)
                return true
            } catch {
                return false
            }
        }

        if invoke(videoCodecArgs: ["-c:v", "h264_videotoolbox", "-q:v", "65"]) {
            return true
        }
        return invoke(videoCodecArgs: ["-c:v", "libx264", "-preset", "ultrafast", "-crf", "20"])
    }

    private static func collectFmvFiles(
        in dir: URL,
        relPrefix: String = "",
        followSymlinkDirs: Bool,
        into out: inout [String: URL]
    ) {
        let fm = FileManager.default
        guard let items = try? fm.contentsOfDirectory(
            at: dir,
            includingPropertiesForKeys: [.isDirectoryKey, .isRegularFileKey],
            options: [.skipsHiddenFiles]
        ) else {
            return
        }
        for item in items {
            let childRel = relPrefix.isEmpty ? normalizedName(item) : "\(relPrefix)/\(normalizedName(item))"
            let isSymlink = (try? fm.destinationOfSymbolicLink(atPath: item.path)) != nil
            let resolved = item.resolvingSymlinksInPath()
            let vals = try? resolved.resourceValues(forKeys: [.isDirectoryKey, .isRegularFileKey])
            if vals?.isDirectory == true {
                if !isSymlink || followSymlinkDirs {
                    collectFmvFiles(
                        in: item,
                        relPrefix: childRel,
                        followSymlinkDirs: followSymlinkDirs,
                        into: &out
                    )
                }
            } else if vals?.isRegularFile == true {
                out[childRel] = item
            }
        }
    }

    /// Transcodes any `.bik` under `stageDir/data/fmv` lacking a sibling `.mov` into `fmvCacheDir`
    /// and symlinks the cached `.mov` inside `stageDir/data/fmv/...` (never writing into original mods).
    static func transcodeMissingFmvMovs(inStageDir stageDir: URL, fmvCacheDir: URL) {
        let fm = FileManager.default
        guard let fmvRoot = findSubdirCaseInsensitive(in: stageDir, components: ["data", "fmv"]) else {
            return
        }
        // Refuse if stageDir/data/fmv itself is a symlink so we never mutate an external directory.
        guard (try? fm.destinationOfSymbolicLink(atPath: fmvRoot.path)) == nil,
              let ffmpegURL = findFfmpegBinary() else {
            return
        }

        struct PendingJob {
            let sourceBik: URL
            let stageMovDest: URL
            let cachedMov: URL
        }
        struct EncodeGroup {
            let sourceBik: URL
            let cachedMov: URL
            var stageMovDests: [URL]
        }

        var itemsByRel: [String: URL] = [:]
        collectFmvFiles(in: fmvRoot, followSymlinkDirs: false, into: &itemsByRel)

        var jobs: [PendingJob] = []
        for bikRel in itemsByRel.keys.sorted() where bikRel.hasSuffix(".bik") {
            let movRel = String(bikRel.dropLast(".bik".count)) + ".mov"
            guard itemsByRel[movRel] == nil, let bikItem = itemsByRel[bikRel] else { continue }
            let parentDir = bikItem.deletingLastPathComponent()
            // Extra guard: only write inside materialized stage subdirectories, never through a symlink.
            guard (try? fm.destinationOfSymbolicLink(atPath: parentDir.path)) == nil else { continue }
            let stem = bikItem.deletingPathExtension().lastPathComponent
            let destMov = parentDir.appendingPathComponent("\(stem).mov", isDirectory: false)
            let resolvedSrc = bikItem.resolvingSymlinksInPath()
            let key = transcodeFmvCacheKey(for: resolvedSrc)
            let cachedMov = fmvCacheDir.appendingPathComponent("\(key).mov", isDirectory: false)
            jobs.append(PendingJob(sourceBik: resolvedSrc, stageMovDest: destMov, cachedMov: cachedMov))
        }

        guard !jobs.isEmpty else { return }
        try? fm.createDirectory(at: fmvCacheDir, withIntermediateDirectories: true)

        var encodeGroupIndices: [String: Int] = [:]
        var encodeGroups: [EncodeGroup] = []
        for job in jobs {
            if let sz = try? job.cachedMov.resourceValues(forKeys: [.fileSizeKey]).fileSize, sz > 0 {
                try? fm.createSymbolicLink(atPath: job.stageMovDest.path, withDestinationPath: job.cachedMov.path)
            } else if let idx = encodeGroupIndices[job.cachedMov.path] {
                encodeGroups[idx].stageMovDests.append(job.stageMovDest)
            } else {
                encodeGroupIndices[job.cachedMov.path] = encodeGroups.count
                encodeGroups.append(
                    EncodeGroup(
                        sourceBik: job.sourceBik,
                        cachedMov: job.cachedMov,
                        stageMovDests: [job.stageMovDest]
                    )
                )
            }
        }

        guard !encodeGroups.isEmpty else { return }
        let group = DispatchGroup()
        let sem = DispatchSemaphore(value: 4)
        let queue = DispatchQueue(label: "org.clankerfarm.ironcrown-feral.fmv-transcode", attributes: .concurrent)
        for enc in encodeGroups {
            group.enter()
            queue.async {
                sem.wait()
                defer {
                    sem.signal()
                    group.leave()
                }
                if runFfmpegTranscode(ffmpegURL: ffmpegURL, sourceURL: enc.sourceBik, destMovURL: enc.cachedMov) {
                    for destMov in enc.stageMovDests {
                        try? fm.createSymbolicLink(atPath: destMov.path, withDestinationPath: enc.cachedMov.path)
                    }
                }
            }
        }
        group.wait()
    }

    private static func countBikWithoutMovInStage(stageDir: URL) -> Int {
        guard let fmvRoot = findSubdirCaseInsensitive(in: stageDir, components: ["data", "fmv"]) else {
            return 0
        }
        return countBikWithoutMov(inFmvRoots: [fmvRoot])
    }

    private static func countBikWithoutMov(modDir: URL, updateDir: URL?) -> Int {
        let roots = ([modDir, updateDir] as [URL?]).compactMap { root in
            root.flatMap { findSubdirCaseInsensitive(in: $0, components: ["data", "fmv"]) }
        }
        return countBikWithoutMov(inFmvRoots: roots)
    }

    private static func countBikWithoutMov(inFmvRoots fmvRoots: [URL]) -> Int {
        var mergedRel: [String: URL] = [:]
        for fmvDir in fmvRoots {
            collectFmvFiles(in: fmvDir, followSymlinkDirs: true, into: &mergedRel)
        }

        let bikPaths = mergedRel.keys.filter { $0.hasSuffix(".bik") }
        var missing = 0
        for bikRel in bikPaths {
            let movRel = String(bikRel.dropLast(".bik".count)) + ".mov"
            if mergedRel[movRel] == nil {
                missing += 1
            }
        }
        return missing
    }

    private static func copyOrCloneFile(from src: URL, to dst: URL) throws {
        let fm = FileManager.default
        let staging = dst.deletingLastPathComponent()
            .appendingPathComponent(".ironcrown-copy-\(UUID().uuidString)", isDirectory: false)
        if clonefile(src.path, staging.path, 0) != 0 {
            try fm.copyItem(at: src, to: staging)
        }
        if fm.fileExists(atPath: dst.path) {
            _ = try fm.replaceItemAt(dst, withItemAt: staging)
        } else {
            try fm.moveItem(at: staging, to: dst)
        }
    }
}
