import Foundation

enum AppConstants {
    static let appName = "Ironcrown"
    static let bundleIdentifier = "org.clankerfarm.ironcrown"
    static let repoOwner = "ClankerFarm"
    static let repoName = "Ironcrown-Total-War"
    static let repoSlug = "\(repoOwner)/\(repoName)"
    static let defaultVersion = "0.5.0"
    static let feralBundleIdentifier = "com.feralinteractive.medieval2"

    static var appSupportDir: URL {
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
            ?? URL(fileURLWithPath: NSHomeDirectory()).appendingPathComponent("Library/Application Support", isDirectory: true)
        return base.appendingPathComponent("ironcrown-feral", isDirectory: true)
    }

    static var stagedEngineDir: URL {
        appSupportDir.appendingPathComponent("engine", isDirectory: true)
    }

    static var stagedModsDir: URL {
        appSupportDir.appendingPathComponent("staged-mods", isDirectory: true)
    }

    static var stagedAIDir: URL {
        appSupportDir.appendingPathComponent("staged-ai", isDirectory: true)
    }

    static var savesDir: URL {
        appSupportDir.appendingPathComponent("saves", isDirectory: true)
    }

    static var installedModsDir: URL {
        appSupportDir.appendingPathComponent("installed-mods", isDirectory: true)
    }

    static var diagnosticsDir: URL {
        appSupportDir.appendingPathComponent("diagnostics", isDirectory: true)
    }

    static var crashesDir: URL {
        appSupportDir.appendingPathComponent("crashes", isDirectory: true)
    }

    static var fmvCacheDir: URL {
        appSupportDir.appendingPathComponent("fmv-cache", isDirectory: true)
    }

    static var launcherSettingsURL: URL {
        appSupportDir.appendingPathComponent("launcher-settings.json")
    }

    static var lastLaunchContextURL: URL {
        appSupportDir.appendingPathComponent("last-launch-context.json")
    }

    static var latestLaunchLogURL: URL {
        appSupportDir.appendingPathComponent("latest-launch.log")
    }

    static var previousLaunchLogURL: URL {
        appSupportDir.appendingPathComponent("previous-launch.log")
    }

    static var feralAppSupportDir: URL {
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
            ?? URL(fileURLWithPath: NSHomeDirectory()).appendingPathComponent("Library/Application Support", isDirectory: true)
        return base
            .appendingPathComponent("Feral Interactive", isDirectory: true)
            .appendingPathComponent("Medieval II Total War", isDirectory: true)
    }

    static var feralPreferencesDataURL: URL {
        feralAppSupportDir.appendingPathComponent("Preferences Data", isDirectory: false)
    }

    static var feralVFSOverrideFileName: String { "ironcrown-vfs-config.xml" }

    static var feralVFSOverrideURL: URL {
        feralAppSupportDir.appendingPathComponent(feralVFSOverrideFileName, isDirectory: false)
    }
}

struct SemVer: Comparable, Equatable, Hashable {
    let major: Int
    let minor: Int
    let patch: Int
    let prerelease: [String]

    init?(_ raw: String) {
        var s = raw.trimmingCharacters(in: .whitespacesAndNewlines)
        if s.hasPrefix("v") || s.hasPrefix("V") {
            s.removeFirst()
        }
        if let plusIdx = s.firstIndex(of: "+") {
            s = String(s[..<plusIdx])
        }
        let parts = s.split(separator: "-", maxSplits: 1, omittingEmptySubsequences: false)
        let nums = parts[0].split(separator: ".")
        guard nums.count >= 2 && nums.count <= 3,
              let maj = Int(nums[0]),
              let min = Int(nums[1]) else {
            return nil
        }
        let pat = nums.count == 3 ? Int(nums[2]) : 0
        guard let pat else { return nil }
        self.major = maj
        self.minor = min
        self.patch = pat
        if parts.count == 2 && !parts[1].isEmpty {
            self.prerelease = parts[1].split(separator: ".").map(String.init)
        } else {
            self.prerelease = []
        }
    }

    static func < (lhs: SemVer, rhs: SemVer) -> Bool {
        if lhs.major != rhs.major { return lhs.major < rhs.major }
        if lhs.minor != rhs.minor { return lhs.minor < rhs.minor }
        if lhs.patch != rhs.patch { return lhs.patch < rhs.patch }

        // Stable release > any prerelease of same x.y.z
        if lhs.prerelease.isEmpty && rhs.prerelease.isEmpty { return false }
        if lhs.prerelease.isEmpty { return false }
        if rhs.prerelease.isEmpty { return true }

        let count = max(lhs.prerelease.count, rhs.prerelease.count)
        for i in 0..<count {
            if i >= lhs.prerelease.count { return true }
            if i >= rhs.prerelease.count { return false }
            let a = lhs.prerelease[i]
            let b = rhs.prerelease[i]
            if a == b { continue }
            switch (Int(a), Int(b)) {
            case let (ai?, bi?): return ai < bi
            case (_?, nil): return true
            case (nil, _?): return false
            case (nil, nil): return a < b
            }
        }
        return false
    }
}

struct LastLaunchContext: Codable, Equatable {
    var launchedAt: String
    var appVersion: String
    var feralVersion: String
    var feralAppPath: String
    var extenderDylibPath: String
    var launchMode: String
    var gameDir: String
    var modDir: String
    var modCfg: String
    var vfsModName: String? = nil
    var stagedModPath: String? = nil
    var translatedCfgPath: String? = nil
    var vfsOverridePath: String? = nil
    var bikWithoutMovCount: Int? = nil
    var m2exMode: Bool? = nil
    var resolvedLaunchMode: String? = nil
    var activeExtras: [String]? = nil
    var arguments: [String]
    var diagnosticLogging: Bool
    var displayMode: String
    var environment: [String: String]

    static func load() -> LastLaunchContext? {
        guard let data = try? Data(contentsOf: AppConstants.lastLaunchContextURL) else {
            return nil
        }
        return try? JSONDecoder().decode(LastLaunchContext.self, from: data)
    }

    func save() {
        let url = AppConstants.lastLaunchContextURL
        try? FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
        if let data = try? encoder.encode(self) {
            try? data.write(to: url, options: .atomic)
        }
    }
}

enum DisplayModeOption: String, Codable, CaseIterable, Identifiable {
    case feralDefault = "feral_default"
    case fullscreen = "fullscreen"
    case windowed = "windowed"

    var id: String { rawValue }
    var label: String {
        switch self {
        case .feralDefault: return "Game Default"
        case .fullscreen: return "Fullscreen"
        case .windowed: return "Windowed"
        }
    }
}

enum FpsLimitOption: Int, Codable, CaseIterable, Identifiable {
    case off = 0
    case fps30 = 30
    case fps60 = 60
    case fps120 = 120

    var id: Int { rawValue }
    var label: String {
        switch self {
        case .off: return "No limit"
        case .fps30: return "30 FPS"
        case .fps60: return "60 FPS"
        case .fps120: return "120 FPS"
        }
    }
}

enum GarrisonScopeOption: String, Codable, CaseIterable, Identifiable {
    case player = "player"
    case all = "all"

    var id: String { rawValue }
    var label: String {
        switch self {
        case .player: return "Your settlements"
        case .all: return "All factions"
        }
    }
}

enum ReplenishOption: Int, Codable, CaseIterable, Identifiable {
    case slow = 1, normal = 2, fast = 3

    var id: Int { rawValue }
    var label: String {
        switch self {
        case .slow: return "Slow"
        case .normal: return "Normal"
        case .fast: return "Fast"
        }
    }
}

enum LaunchModeOption: String, Codable, CaseIterable, Identifiable {
    case vanilla = "vanilla"
    case mod = "mod"

    var id: String { rawValue }
    var label: String {
        switch self {
        case .vanilla: return "Base Game"
        case .mod: return "Mod"
        }
    }
}

enum ModCompatibilityTier: Equatable {
    case standard
    case exceedsStockLimits
    case experimentalEop
}

struct ModCompatibilityReport: Equatable {
    let modDir: String
    var overlayDir: String? = nil
    let factionsCount: Int?
    let culturesCount: Int?
    let religionsCount: Int?
    let unitsCount: Int?
    let regionsCount: Int?
    var hiddenResourcesCount: Int? = nil
    var maxBuildingLevels: Int? = nil
    var buildingChainsCount: Int? = nil
    var stratResourcesCount: Int? = nil
    var geographyDbVersion: UInt32? = nil
    let detectedEopArtifacts: [String]
    let reasons: [String]
    let tier: ModCompatibilityTier

    var exceedsStockCaps: Bool {
        (factionsCount ?? 0) > 31
            || (culturesCount ?? 0) > 7
            || (religionsCount ?? 0) > 10
            || (unitsCount ?? 0) > 500
            || (regionsCount ?? 0) > 199
            || (hiddenResourcesCount ?? 0) > 64
            || (maxBuildingLevels ?? 0) > 9
            || (buildingChainsCount ?? 0) > 128
            || (stratResourcesCount ?? 0) > 28
    }

    var statsSummary: String {
        var parts: [String] = []
        if let f = factionsCount { parts.append("\(f) factions") }
        if let c = culturesCount { parts.append("\(c) cultures") }
        if let r = religionsCount { parts.append("\(r) religions") }
        if let u = unitsCount { parts.append("\(u) units") }
        if let reg = regionsCount { parts.append("\(reg) regions") }
        if let res = stratResourcesCount, res > 28 { parts.append("\(res) resources") }
        if let hr = hiddenResourcesCount, hr > 64 { parts.append("\(hr) hidden res") }
        if let lvl = maxBuildingLevels, lvl > 9 { parts.append("\(lvl) bldg levels") }
        return parts.isEmpty ? "Standard Medieval II mod structure" : parts.joined(separator: " · ")
    }
}

enum ModCompatibilityAnalyzer {
    private static func stripComment(_ line: String) -> String {
        let s = line.split(separator: ";", maxSplits: 1, omittingEmptySubsequences: false).first.map(String.init) ?? ""
        return s.trimmingCharacters(in: .whitespacesAndNewlines)
    }

    private static func readLines(_ url: URL) -> [String]? {
        guard let data = try? Data(contentsOf: url),
              let text = String(data: data, encoding: .utf8) ?? String(data: data, encoding: .isoLatin1) else {
            return nil
        }
        return text.components(separatedBy: .newlines)
    }

    private static func countPrefix(_ lines: [String], keyword: String) -> Int {
        var count = 0
        for raw in lines {
            let line = stripComment(raw)
            if line.isEmpty { continue }
            let lower = line.lowercased()
            if lower == keyword || lower.hasPrefix(keyword + " ") || lower.hasPrefix(keyword + "\t") {
                count += 1
            }
        }
        return count
    }

    private static func countReligions(_ lines: [String]) -> Int {
        var inBlock = false
        var blockCount = 0
        var sectionCount = 0
        for raw in lines {
            let line = stripComment(raw)
            if line.isEmpty { continue }
            let lower = line.lowercased()
            if !inBlock && lower == "religions" {
                inBlock = true
                continue
            }
            if inBlock {
                if lower == "{" { continue }
                if lower == "}" { break }
                blockCount += 1
            } else if lower.hasPrefix("religion ") || lower.hasPrefix("religion\t") {
                sectionCount += 1
            }
        }
        return blockCount > 0 ? blockCount : sectionCount
    }

    private static func analyzeBuildings(_ lines: [String]) -> (hiddenResources: Int?, maxLevels: Int, chains: Int) {
        var hiddenResources: Int? = nil
        var maxLevels = 0
        var chains = 0
        for raw in lines {
            let line = stripComment(raw)
            if line.isEmpty { continue }
            let lower = line.lowercased()
            if lower.hasPrefix("hidden_resources ") || lower.hasPrefix("hidden_resources\t") {
                let toks = line.split(whereSeparator: { $0.isWhitespace })
                let count = max(0, toks.count - 1)
                hiddenResources = max(hiddenResources ?? 0, count)
            } else if lower.hasPrefix("levels ") || lower.hasPrefix("levels\t") {
                let toks = line.split(whereSeparator: { $0.isWhitespace })
                maxLevels = max(maxLevels, max(0, toks.count - 1))
            } else if lower.hasPrefix("building ") || lower.hasPrefix("building\t") {
                chains += 1
            }
        }
        return (hiddenResources, maxLevels, chains)
    }

    private static func readGeographyDbVersion(_ url: URL) -> UInt32? {
        guard let fh = try? FileHandle(forReadingFrom: url) else { return nil }
        defer { try? fh.close() }
        guard let data = try? fh.read(upToCount: 4), data.count == 4 else { return nil }
        return UInt32(data[0])
            | (UInt32(data[1]) << 8)
            | (UInt32(data[2]) << 16)
            | (UInt32(data[3]) << 24)
    }

    private static func countRegions(in dataDir: URL) -> Int? {
        let fm = FileManager.default
        var candidates: [URL] = []
        let mapsDir = dataDir.appendingPathComponent("world/maps", isDirectory: true)
        if let enumerator = fm.enumerator(
            at: mapsDir,
            includingPropertiesForKeys: [.isRegularFileKey],
            options: [.skipsHiddenFiles]
        ) {
            while let item = enumerator.nextObject() as? URL {
                if item.lastPathComponent.lowercased() == "descr_regions.txt" {
                    candidates.append(item)
                }
            }
        }
        var best: Int? = nil
        for url in candidates {
            guard let lines = readLines(url) else { continue }
            var rgbCount = 0
            for raw in lines {
                let line = stripComment(raw)
                if line.isEmpty { continue }
                let parts = line.split(whereSeparator: { $0.isWhitespace })
                if parts.count == 3,
                   parts.allSatisfy({ Int($0) != nil }) {
                    rgbCount += 1
                }
            }
            if let cur = best {
                best = max(cur, rgbCount)
            } else {
                best = rgbCount
            }
        }
        return best
    }

    static func analyze(modDir: String, overlayDir: String? = nil) -> ModCompatibilityReport {
        let fm = FileManager.default
        let modURL = URL(fileURLWithPath: modDir, isDirectory: true)
        let dataDir = modURL.appendingPathComponent("data", isDirectory: true)
        let overlayURL: URL? = overlayDir.flatMap { dir in
            dir.isEmpty ? nil : URL(fileURLWithPath: dir, isDirectory: true)
        }
        let overlayDataDir = overlayURL?.appendingPathComponent("data", isDirectory: true)

        func resolveDataFile(_ relPath: String) -> URL {
            if let overlayDataDir {
                let candidate = overlayDataDir.appendingPathComponent(relPath)
                if fm.fileExists(atPath: candidate.path) {
                    return candidate
                }
            }
            return dataDir.appendingPathComponent(relPath)
        }

        let factions = readLines(resolveDataFile("descr_sm_factions.txt")).map { countPrefix($0, keyword: "faction") }
        let cultures = readLines(resolveDataFile("descr_cultures.txt")).map { countPrefix($0, keyword: "culture") }
        let religions = readLines(resolveDataFile("descr_religions.txt")).map { countReligions($0) }
        let units = readLines(resolveDataFile("export_descr_unit.txt")).map { countPrefix($0, keyword: "type") }
        let stratResources = readLines(resolveDataFile("descr_sm_resources.txt")).map { countPrefix($0, keyword: "type") }
        let buildingsInfo = readLines(resolveDataFile("export_descr_buildings.txt")).map { analyzeBuildings($0) }
        let hiddenResources = buildingsInfo?.hiddenResources
        let maxBuildingLevels = (buildingsInfo?.maxLevels ?? 0) > 0 ? buildingsInfo?.maxLevels : nil
        let buildingChains = (buildingsInfo?.chains ?? 0) > 0 ? buildingsInfo?.chains : nil
        let geographyDbVer = readGeographyDbVersion(resolveDataFile("descr_geography_new.db"))
        let baseRegions = countRegions(in: dataDir)
        let overlayRegions = overlayDataDir.flatMap { countRegions(in: $0) }
        let regions: Int? = switch (baseRegions, overlayRegions) {
        case let (b?, o?): max(b, o)
        case let (b?, nil): b
        case let (nil, o?): o
        case (nil, nil): nil
        }

        var eopHits: [String] = []
        var eopSeen: Set<String> = []
        for rootURL in [modURL, overlayURL].compactMap({ $0 }) {
            guard let rootEntries = try? fm.contentsOfDirectory(atPath: rootURL.path) else { continue }
            let lowerSet = Dictionary(rootEntries.map { ($0.lowercased(), $0) }, uniquingKeysWith: { a, _ in a })
            for marker in ["m2tweoplibrary.dll", "d3d9.dll", "dinput8.dll", "eopdata", "youneuoy_data"] {
                if let orig = lowerSet[marker], eopSeen.insert(orig.lowercased()).inserted {
                    eopHits.append(orig)
                }
            }
            for entry in rootEntries {
                let l = entry.lowercased()
                if l.contains("m2tweop") && l.hasSuffix(".exe") && eopSeen.insert(l).inserted {
                    eopHits.append(entry)
                }
            }
        }

        var reasons: [String] = []
        var exceedsCap = false
        if let f = factions, f > 31 {
            exceedsCap = true
            reasons.append("\(f) factions (the original game allows 31; Ironcrown allows up to 64)")
        }
        if let c = cultures, c > 7 {
            exceedsCap = true
            reasons.append("\(c) cultures (the original game allows 7; Ironcrown allows up to 32)")
        }
        if let r = religions, r > 10 {
            exceedsCap = true
            reasons.append("\(r) religions (the original game allows 10; Ironcrown allows more)")
        }
        if let u = units, u > 500 {
            exceedsCap = true
            reasons.append("\(u) unit types (the original game allows 500; Ironcrown allows up to 2048)")
        }
        if let reg = regions, reg > 199 {
            exceedsCap = true
            reasons.append("\(reg) map regions (the original game allows 199; Ironcrown allows up to 512)")
        }
        if let res = stratResources, res > 28 {
            exceedsCap = true
            reasons.append("\(res) trade resources (the original game allows 28; Ironcrown allows more)")
        }
        if let hr = hiddenResources, hr > 64 {
            exceedsCap = true
            reasons.append("\(hr) hidden building resources (the original game allows 64; Ironcrown allows up to 256)")
        }
        if let lvl = maxBuildingLevels, lvl > 9 {
            exceedsCap = true
            reasons.append("Up to \(lvl) levels per building (the original game allows 9; Ironcrown allows up to 256)")
        }
        if let chains = buildingChains, chains > 128 {
            exceedsCap = true
            reasons.append("\(chains) building types (the original game allows 128; Ironcrown allows more)")
        }
        if geographyDbVer == 0x22 {
            reasons.append("Made for the M2EX engine; its map data is converted automatically")
        }
        if !eopHits.isEmpty {
            reasons.append("Bundles M2TWEOP / Windows DLL injectors (\(eopHits.joined(separator: ", "))) whose custom hooks & Lua scripts do not run on macOS")
        }

        let tier: ModCompatibilityTier
        if !eopHits.isEmpty {
            tier = .experimentalEop
        } else if exceedsCap {
            tier = .exceedsStockLimits
        } else {
            tier = .standard
        }

        return ModCompatibilityReport(
            modDir: modDir,
            overlayDir: overlayDir,
            factionsCount: factions,
            culturesCount: cultures,
            religionsCount: religions,
            unitsCount: units,
            regionsCount: regions,
            hiddenResourcesCount: hiddenResources,
            maxBuildingLevels: maxBuildingLevels,
            buildingChainsCount: buildingChains,
            stratResourcesCount: stratResources,
            geographyDbVersion: geographyDbVer,
            detectedEopArtifacts: eopHits,
            reasons: reasons,
            tier: tier
        )
    }
}

struct FeralInstallValidation: Equatable {
    var resolvedInstallDir: String
    var appBundleURL: URL?
    var executableURL: URL?
    var dataDirURL: URL?
    var hasAppBundle: Bool
    var hasExecutable: Bool
    var hasDataDir: Bool
    var hasMetalLib: Bool
    var feralVersion: String?
    var bundleIdentifier: String?

    var isValid: Bool {
        hasAppBundle && hasExecutable && hasDataDir && hasMetalLib
    }

    static let empty = FeralInstallValidation(
        resolvedInstallDir: "",
        appBundleURL: nil,
        executableURL: nil,
        dataDirURL: nil,
        hasAppBundle: false,
        hasExecutable: false,
        hasDataDir: false,
        hasMetalLib: false,
        feralVersion: nil,
        bundleIdentifier: nil
    )

    static func validate(selectedPath: String) -> FeralInstallValidation {
        let trimmed = selectedPath.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return .empty }

        let fm = FileManager.default
        var candidate = URL(fileURLWithPath: trimmed).standardizedFileURL
        // Normalize if user picked the executable inside Contents/MacOS, the .app bundle, or Medieval2Data
        if candidate.lastPathComponent == "Medieval II Total War" &&
           candidate.deletingLastPathComponent().lastPathComponent == "MacOS" {
            candidate = candidate
                .deletingLastPathComponent()
                .deletingLastPathComponent()
                .deletingLastPathComponent()
        }
        if candidate.pathExtension.lowercased() == "app" || candidate.lastPathComponent == "Medieval2Data" {
            candidate = candidate.deletingLastPathComponent()
        }

        let installDir = candidate
        let directApp = installDir.appendingPathComponent("Medieval II Total War.app", isDirectory: true)
        var appURL: URL? = fm.fileExists(atPath: directApp.path) ? directApp : nil
        if appURL == nil,
           let items = try? fm.contentsOfDirectory(at: installDir, includingPropertiesForKeys: nil, options: [.skipsHiddenFiles]) {
            appURL = items.first { url in
                guard url.pathExtension.lowercased() == "app" else { return false }
                let infoPlist = url.appendingPathComponent("Contents/Info.plist")
                if let dict = NSDictionary(contentsOf: infoPlist),
                   let bid = dict["CFBundleIdentifier"] as? String {
                    return bid == AppConstants.feralBundleIdentifier
                }
                return false
            }
        }

        let resolvedApp = appURL ?? directApp
        var appIsDir: ObjCBool = false
        let hasApp = fm.fileExists(atPath: resolvedApp.path, isDirectory: &appIsDir) && appIsDir.boolValue

        let infoPlist = resolvedApp.appendingPathComponent("Contents/Info.plist")
        let plistDict = NSDictionary(contentsOf: infoPlist)
        let bundleId = plistDict?["CFBundleIdentifier"] as? String
        let shortVer = plistDict?["CFBundleShortVersionString"] as? String
        let exeName = (plistDict?["CFBundleExecutable"] as? String) ?? "Medieval II Total War"

        let exeURL = resolvedApp.appendingPathComponent("Contents/MacOS/\(exeName)")
        let hasExe = hasApp && fm.isExecutableFile(atPath: exeURL.path)

        let metalLibURL = resolvedApp.appendingPathComponent("Contents/Resources/feral.metallib")
        let hasMetal = hasApp && fm.fileExists(atPath: metalLibURL.path)

        let dataDir = installDir.appendingPathComponent("Medieval2Data", isDirectory: true)
        var dataIsDir: ObjCBool = false
        let hasData = fm.fileExists(atPath: dataDir.path, isDirectory: &dataIsDir) && dataIsDir.boolValue

        return FeralInstallValidation(
            resolvedInstallDir: installDir.path,
            appBundleURL: hasApp ? resolvedApp : nil,
            executableURL: hasExe ? exeURL : nil,
            dataDirURL: hasData ? dataDir : nil,
            hasAppBundle: hasApp,
            hasExecutable: hasExe,
            hasDataDir: hasData,
            hasMetalLib: hasMetal,
            feralVersion: shortVer,
            bundleIdentifier: bundleId
        )
    }

    static func autoDetectCandidates(bundleURL: URL) -> [URL] {
        let fm = FileManager.default
        var results: [URL] = []
        var seen = Set<String>()

        func appendCandidate(_ url: URL) {
            let std = url.standardizedFileURL.path
            if seen.insert(std).inserted {
                results.append(URL(fileURLWithPath: std, isDirectory: true))
            }
        }

        // Check local-game/ and sibling Medieval II Total War walking up from the app bundle & CWD
        for start in [bundleURL, URL(fileURLWithPath: fm.currentDirectoryPath, isDirectory: true)] {
            var cur = start.standardizedFileURL
            for _ in 0..<6 {
                appendCandidate(cur.appendingPathComponent("local-game/Medieval II Total War", isDirectory: true))
                appendCandidate(cur.appendingPathComponent("local-game", isDirectory: true))
                appendCandidate(cur.appendingPathComponent("Medieval II Total War", isDirectory: true))
                let parent = cur.deletingLastPathComponent()
                if parent.path == cur.path { break }
                cur = parent
            }
        }

        // Steam default macOS library location
        let steamDefault = fm.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/Application Support/Steam/steamapps/common/Medieval II Total War", isDirectory: true)
        appendCandidate(steamDefault)
        appendCandidate(URL(fileURLWithPath: "/Applications/Medieval II Total War", isDirectory: true))
        appendCandidate(URL(fileURLWithPath: "/Applications", isDirectory: true))

        return results
    }
}

struct LauncherSettings: Codable, Equatable {
    // Schema version for idempotent settings migrations
    var settingsSchemaVersion: Int = 3

    // General
    var launchMode: LaunchModeOption = .vanilla
    var m2exMode: Bool = false
    var wasdCamera: Bool = false
    var displayMode: DisplayModeOption = .feralDefault
    var skipIntroMovies: Bool = false
    var showFpsOverlay: Bool = false
    var fpsLimit: FpsLimitOption = .off

    // Extra (Battle, Camera, Campaign, Garrisons, Replenishment, Console)
    var dragRotateWithOption: Bool = false
    var disableBattleCutscenes: Bool = false
    var alwaysAllowDeployment: Bool = false
    var tacticalZoom: Bool = false
    var freeBattleCamera: Bool = false
    var freeLook: Bool = false
    var fixedCameraAngle: Bool = false
    var hideBattleHud: Bool = false
    var battleAiControl: Bool = false
    var aiAlwaysAttacks: Bool = false
    var unlimitedReinforcements: Bool = false
    var noHeavyFog: Bool = false
    var unitKillCounts: Bool = false
    var clearFormationMarkers: Bool = false
    var runByDefault: Bool = false
    var expandedConsole: Bool = false
    var unitHealthBars: Bool = false
    var ownedTerritoryVision: Bool = false
    var disableAdoptionOffers: Bool = false
    var groupArmyCards: Bool = false
    var reshapeGroups: Bool = false
    var autoGarrisons: Bool = false
    var garrisonScope: GarrisonScopeOption = .player
    var replenishEnabled: Bool = false
    var replenish: ReplenishOption = .normal
    var replenishScope: GarrisonScopeOption = .player

    // Graphics (off until the player turns them on)
    var enhancedGraphics: Bool = false
    var bloodPools: Bool = false

    // Advanced (Launch & Diagnostics)
    var skipFeralLauncher: Bool = true
    var diagnosticLogging: Bool = false
    var showSessionTimer: Bool = false
    var extraArgs: String = ""
    var hasSeenFeralMigrationNotice: Bool = false
    var enableBetaUpdates: Bool = false

    // Mod selection & ESTW Add-Ons
    var customModDir: String?
    var customModCfg: String?
    var estwEdition: ESTWEdition = .original
    var estwUnofficialPatch: String?
    var estwEnhancedUpdate: String?
    var estwMergedEnhancedMods: [String] = []

    private enum LegacyCodingKeys: String, CodingKey {
        case enableExtender
    }

    init() {}

    init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        let schema = try c.decodeIfPresent(Int.self, forKey: .settingsSchemaVersion) ?? 0

        wasdCamera = try c.decodeIfPresent(Bool.self, forKey: .wasdCamera) ?? false
        displayMode = (try? c.decodeIfPresent(DisplayModeOption.self, forKey: .displayMode)) ?? .feralDefault
        skipIntroMovies = try c.decodeIfPresent(Bool.self, forKey: .skipIntroMovies) ?? false
        showFpsOverlay = try c.decodeIfPresent(Bool.self, forKey: .showFpsOverlay) ?? false
        fpsLimit = (try? c.decodeIfPresent(FpsLimitOption.self, forKey: .fpsLimit)) ?? .off

        dragRotateWithOption = try c.decodeIfPresent(Bool.self, forKey: .dragRotateWithOption) ?? false
        disableBattleCutscenes = try c.decodeIfPresent(Bool.self, forKey: .disableBattleCutscenes) ?? false
        alwaysAllowDeployment = try c.decodeIfPresent(Bool.self, forKey: .alwaysAllowDeployment) ?? false
        tacticalZoom = try c.decodeIfPresent(Bool.self, forKey: .tacticalZoom) ?? false
        freeBattleCamera = try c.decodeIfPresent(Bool.self, forKey: .freeBattleCamera) ?? false
        freeLook = try c.decodeIfPresent(Bool.self, forKey: .freeLook) ?? false
        fixedCameraAngle = try c.decodeIfPresent(Bool.self, forKey: .fixedCameraAngle) ?? false
        hideBattleHud = try c.decodeIfPresent(Bool.self, forKey: .hideBattleHud) ?? false
        battleAiControl = try c.decodeIfPresent(Bool.self, forKey: .battleAiControl) ?? false
        aiAlwaysAttacks = try c.decodeIfPresent(Bool.self, forKey: .aiAlwaysAttacks) ?? false
        unlimitedReinforcements = try c.decodeIfPresent(Bool.self, forKey: .unlimitedReinforcements) ?? false
        noHeavyFog = try c.decodeIfPresent(Bool.self, forKey: .noHeavyFog) ?? false
        unitKillCounts = try c.decodeIfPresent(Bool.self, forKey: .unitKillCounts) ?? false
        clearFormationMarkers = try c.decodeIfPresent(Bool.self, forKey: .clearFormationMarkers) ?? false
        runByDefault = try c.decodeIfPresent(Bool.self, forKey: .runByDefault) ?? false
        expandedConsole = try c.decodeIfPresent(Bool.self, forKey: .expandedConsole) ?? false
        unitHealthBars = try c.decodeIfPresent(Bool.self, forKey: .unitHealthBars) ?? false
        ownedTerritoryVision = try c.decodeIfPresent(Bool.self, forKey: .ownedTerritoryVision) ?? false
        disableAdoptionOffers = try c.decodeIfPresent(Bool.self, forKey: .disableAdoptionOffers) ?? false
        groupArmyCards = try c.decodeIfPresent(Bool.self, forKey: .groupArmyCards) ?? false
        reshapeGroups = try c.decodeIfPresent(Bool.self, forKey: .reshapeGroups) ?? false
        autoGarrisons = try c.decodeIfPresent(Bool.self, forKey: .autoGarrisons) ?? false
        garrisonScope = try c.decodeIfPresent(GarrisonScopeOption.self, forKey: .garrisonScope) ?? .player
        replenishEnabled = try c.decodeIfPresent(Bool.self, forKey: .replenishEnabled) ?? false
        replenish = (try? c.decodeIfPresent(ReplenishOption.self, forKey: .replenish)) ?? .normal
        replenishScope = try c.decodeIfPresent(GarrisonScopeOption.self, forKey: .replenishScope) ?? .player

        enhancedGraphics = try c.decodeIfPresent(Bool.self, forKey: .enhancedGraphics) ?? false
        bloodPools = try c.decodeIfPresent(Bool.self, forKey: .bloodPools) ?? false

        skipFeralLauncher = try c.decodeIfPresent(Bool.self, forKey: .skipFeralLauncher) ?? true
        diagnosticLogging = try c.decodeIfPresent(Bool.self, forKey: .diagnosticLogging) ?? false
        showSessionTimer = try c.decodeIfPresent(Bool.self, forKey: .showSessionTimer) ?? false
        extraArgs = try c.decodeIfPresent(String.self, forKey: .extraArgs) ?? ""
        hasSeenFeralMigrationNotice = try c.decodeIfPresent(Bool.self, forKey: .hasSeenFeralMigrationNotice) ?? false
        enableBetaUpdates = try c.decodeIfPresent(Bool.self, forKey: .enableBetaUpdates) ?? false

        customModDir = try c.decodeIfPresent(String.self, forKey: .customModDir)
        customModCfg = try c.decodeIfPresent(String.self, forKey: .customModCfg)
        let previousESTWEdition = try c.decodeIfPresent(ESTWEdition.self, forKey: .estwEdition)
        estwEdition = previousESTWEdition == .unofficialPatch ? .unofficialPatch : .original
        estwUnofficialPatch = try c.decodeIfPresent(String.self, forKey: .estwUnofficialPatch)
        estwEnhancedUpdate = try c.decodeIfPresent(String.self, forKey: .estwEnhancedUpdate)
        estwMergedEnhancedMods = try c.decodeIfPresent([String].self, forKey: .estwMergedEnhancedMods) ?? []

        if let decodedMode = try c.decodeIfPresent(LaunchModeOption.self, forKey: .launchMode) {
            launchMode = decodedMode
        } else if let customModDir, !customModDir.isEmpty {
            launchMode = .mod
        } else {
            launchMode = .vanilla
        }

        if schema == 0 {
            m2exMode = false
            let legacy = try decoder.container(keyedBy: LegacyCodingKeys.self)
            let legacyEnableExtender = try legacy.decodeIfPresent(Bool.self, forKey: .enableExtender) ?? true
            if !legacyEnableExtender {
                autoGarrisons = false
                replenishEnabled = false
                ownedTerritoryVision = false
                disableAdoptionOffers = false
                groupArmyCards = false
                reshapeGroups = false
                unitHealthBars = false
                runByDefault = false
                dragRotateWithOption = false
                clearFormationMarkers = false
                disableBattleCutscenes = false
                alwaysAllowDeployment = false
                tacticalZoom = false
                freeBattleCamera = false
                freeLook = false
                fixedCameraAngle = false
                hideBattleHud = false
                battleAiControl = false
                aiAlwaysAttacks = false
                unlimitedReinforcements = false
                noHeavyFog = false
                unitKillCounts = false
                wasdCamera = false
                expandedConsole = false
                fpsLimit = .off
                showFpsOverlay = false
                showSessionTimer = false
                skipIntroMovies = false
                enhancedGraphics = false
                bloodPools = false
            }
        } else {
            m2exMode = try c.decodeIfPresent(Bool.self, forKey: .m2exMode) ?? false
        }

        // Schema 3: turn "Skip the Feral launcher" on once for everyone. Turning it off
        // afterwards is saved with schema 3 and respected.
        if schema < 3 {
            skipFeralLauncher = true
        }

        settingsSchemaVersion = 3
    }

    func makeLaunchInput(
        hasActiveMod: Bool,
        modCompatibility: ModCompatibilityReport?
    ) -> EffectiveLaunchInput {
        let overrideDisplayFullscreen: Bool?
        switch displayMode {
        case .feralDefault: overrideDisplayFullscreen = nil
        case .fullscreen: overrideDisplayFullscreen = true
        case .windowed: overrideDisplayFullscreen = false
        }
        return EffectiveLaunchInput(
            launchMode: launchMode,
            hasActiveMod: hasActiveMod,
            m2exMode: m2exMode,
            overrideDisplayFullscreen: overrideDisplayFullscreen,
            skipFeralLauncher: skipFeralLauncher,
            diagnosticLogging: diagnosticLogging,
            extraArgs: extraArgs,
            autoGarrisons: autoGarrisons,
            garrisonScope: garrisonScope,
            replenishEnabled: replenishEnabled,
            replenish: replenish,
            replenishScope: replenishScope,
            ownedTerritoryVision: ownedTerritoryVision,
            disableAdoptionOffers: disableAdoptionOffers,
            groupArmyCards: groupArmyCards,
            reshapeGroups: reshapeGroups,
            unitHealthBars: unitHealthBars,
            runByDefault: runByDefault,
            dragRotateWithOption: dragRotateWithOption,
            clearFormationMarkers: clearFormationMarkers,
            disableBattleCutscenes: disableBattleCutscenes,
            alwaysAllowDeployment: alwaysAllowDeployment,
            tacticalZoom: tacticalZoom,
            freeBattleCamera: freeBattleCamera,
            freeLook: freeLook,
            fixedCameraAngle: fixedCameraAngle,
            hideBattleHud: hideBattleHud,
            battleAiControl: battleAiControl,
            aiAlwaysAttacks: aiAlwaysAttacks,
            unlimitedReinforcements: unlimitedReinforcements,
            noHeavyFog: noHeavyFog,
            unitKillCounts: unitKillCounts,
            wasdCamera: wasdCamera,
            expandedConsole: expandedConsole,
            skipIntroMovies: skipIntroMovies,
            showFpsOverlay: showFpsOverlay,
            showSessionTimer: showSessionTimer,
            fpsLimit: fpsLimit,
            enhancedGraphics: enhancedGraphics,
            bloodPools: bloodPools,
            modCompatibility: modCompatibility
        )
    }

    static func load() -> LauncherSettings {
        let url = AppConstants.launcherSettingsURL
        guard let data = try? Data(contentsOf: url),
              let decoded = try? JSONDecoder().decode(LauncherSettings.self, from: data) else {
            return LauncherSettings()
        }
        return decoded
    }

    func save() {
        let url = AppConstants.launcherSettingsURL
        try? FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
        if let data = try? encoder.encode(self) {
            try? data.write(to: url, options: .atomic)
        }
    }
}

enum ModDiscovery {
    private static func isPreferenceConfig(_ name: String) -> Bool {
        let lower = name.lowercased()
        return lower == "medieval2.preference.cfg" || lower == "preferences.cfg" || lower.contains("preference")
    }

    static func declaredModFolderName(in modDir: String, cfgFile: String) -> String? {
        let trimmedDir = modDir.trimmingCharacters(in: .whitespacesAndNewlines)
        let trimmedCfg = cfgFile.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmedDir.isEmpty, !trimmedCfg.isEmpty else { return nil }
        let cfgURL = URL(fileURLWithPath: trimmedDir).appendingPathComponent(trimmedCfg)
        guard let data = try? Data(contentsOf: cfgURL),
              let text = String(data: data, encoding: .utf8) ?? String(data: data, encoding: .isoLatin1) else {
            return nil
        }

        for rawLine in text.components(separatedBy: .newlines) {
            var line = rawLine
            if let hash = line.firstIndex(of: "#") { line = String(line[..<hash]) }
            if let semi = line.firstIndex(of: ";") { line = String(line[..<semi]) }
            line = line.trimmingCharacters(in: .whitespacesAndNewlines)
            guard !line.isEmpty, let eq = line.firstIndex(of: "=") else { continue }

            let key = line[..<eq].trimmingCharacters(in: .whitespacesAndNewlines).lowercased()
            guard key == "mod" else { continue }

            var value = line[line.index(after: eq)...].trimmingCharacters(in: .whitespacesAndNewlines)
            if (value.hasPrefix("\"") && value.hasSuffix("\"")) ||
               (value.hasPrefix("'") && value.hasSuffix("'")) {
                value = String(value.dropFirst().dropLast()).trimmingCharacters(in: .whitespacesAndNewlines)
            }
            value = value.replacingOccurrences(of: "\\", with: "/")
            while value.hasSuffix("/") { value.removeLast() }
            if value.lowercased().hasPrefix("mods/") {
                value = String(value.dropFirst(5))
            }
            let component = value.split(separator: "/").last.map(String.init) ?? ""
            guard !component.isEmpty, component != ".", component != ".." else { return nil }
            return component
        }
        return nil
    }

    private static func isBackupOrCopyConfig(_ fileName: String) -> Bool {
        let stem = URL(fileURLWithPath: fileName).deletingPathExtension().lastPathComponent
            .trimmingCharacters(in: .whitespacesAndNewlines)
            .lowercased()
        let suffixes = [" - copy", "_copy", " copy", "-copy", " - backup", "_backup", " backup", "-backup", " - old", "_old", " old", ".bak", "_bak", " - bak", " (copy)"]
        if suffixes.contains(where: { stem.hasSuffix($0) }) { return true }
        if stem.contains(" - copy") || stem.contains("backup") { return true }
        return false
    }

    private static func eopDeclaredCfgFile(in modDir: String) -> String? {
        let uiCfgURL = URL(fileURLWithPath: modDir)
            .appendingPathComponent("eopData", isDirectory: true)
            .appendingPathComponent("config", isDirectory: true)
            .appendingPathComponent("uiCfg.json", isDirectory: false)
        guard let data = try? Data(contentsOf: uiCfgURL),
              let json = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
              let raw = json["modCfgFile"] as? String else {
            return nil
        }
        let cleaned = URL(fileURLWithPath: raw.replacingOccurrences(of: "\\", with: "/")).lastPathComponent
            .trimmingCharacters(in: .whitespacesAndNewlines)
        return cleaned.isEmpty ? nil : cleaned
    }

    static func discoverConfigs(in modDir: String) -> [String] {
        let trimmed = modDir.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return [] }
        let url = URL(fileURLWithPath: trimmed)
        guard let items = try? FileManager.default.contentsOfDirectory(at: url, includingPropertiesForKeys: nil) else {
            return []
        }
        let cfgs = items
            .filter { $0.pathExtension.lowercased() == "cfg" }
            .map { $0.lastPathComponent }
        let preferred = "\(url.lastPathComponent).cfg"
        let eopPreferred = eopDeclaredCfgFile(in: trimmed)

        func rank(_ name: String) -> Int {
            if isPreferenceConfig(name) { return 5 }
            if let eopPreferred, name.caseInsensitiveCompare(eopPreferred) == .orderedSame { return 0 }
            if name.caseInsensitiveCompare(preferred) == .orderedSame { return 0 }
            let hasMod = declaredModFolderName(in: trimmed, cfgFile: name) != nil
            let isBackup = isBackupOrCopyConfig(name)
            if hasMod && !isBackup { return 1 }
            if !hasMod && !isBackup { return 2 }
            if hasMod && isBackup { return 3 }
            return 4
        }

        return cfgs.sorted { lhs, rhs in
            let rl = rank(lhs)
            let rr = rank(rhs)
            if rl != rr { return rl < rr }
            // Compare filename stems without ".cfg" so ASCII space (0x20) in "Name - Copy.cfg"
            // never beats "." (0x2E) in "Name.cfg".
            let sl = URL(fileURLWithPath: lhs).deletingPathExtension().lastPathComponent
            let sr = URL(fileURLWithPath: rhs).deletingPathExtension().lastPathComponent
            let stemCmp = sl.localizedCaseInsensitiveCompare(sr)
            if stemCmp != .orderedSame { return stemCmp == .orderedAscending }
            return lhs < rhs
        }
    }
}
