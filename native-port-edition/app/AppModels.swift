import Foundation

enum AppConstants {
    static let appName = "Ironcrown"
    static let repoOwner = "ClankerFarm"
    static let repoName = "Ironcrown-Total-War"
    static let repoSlug = "\(repoOwner)/\(repoName)"
    static let defaultVersion = "0.3.3"

    static var appSupportDir: URL {
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
            ?? URL(fileURLWithPath: NSHomeDirectory()).appendingPathComponent("Library/Application Support", isDirectory: true)
        return base.appendingPathComponent("ironcrown-tw", isDirectory: true)
    }

    static var legacyAppSupportDir: URL {
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
            ?? URL(fileURLWithPath: NSHomeDirectory()).appendingPathComponent("Library/Application Support", isDirectory: true)
        return base.appendingPathComponent("mod-for-mac-tw", isDirectory: true)
    }

    static func migrateLegacyAppSupportIfNeeded() {
        let fm = FileManager.default
        let target = appSupportDir
        let legacy = legacyAppSupportDir
        if !fm.fileExists(atPath: target.path) && fm.fileExists(atPath: legacy.path) {
            try? fm.moveItem(at: legacy, to: target)
        }
        if fm.fileExists(atPath: launcherSettingsURL.path),
           let raw = try? String(contentsOf: launcherSettingsURL, encoding: .utf8) {
            let updated = raw.replacingOccurrences(
                of: "/Library/Application Support/mod-for-mac-tw/",
                with: "/Library/Application Support/ironcrown-tw/"
            )
            if updated != raw {
                try? updated.write(to: launcherSettingsURL, atomically: true, encoding: .utf8)
            }
        }
        if let entries = try? fm.contentsOfDirectory(
            at: installedModsDir,
            includingPropertiesForKeys: nil,
            options: [.skipsHiddenFiles]
        ) {
            for entry in entries where entry.path.hasSuffix(".receipt.json") {
                guard let raw = try? String(contentsOf: entry, encoding: .utf8) else { continue }
                let updated = raw.replacingOccurrences(
                    of: "/Library/Application Support/mod-for-mac-tw/",
                    with: "/Library/Application Support/ironcrown-tw/"
                )
                if updated != raw {
                    try? updated.write(to: entry, atomically: true, encoding: .utf8)
                }
            }
        }
    }

    static var engineDir: URL {
        appSupportDir.appendingPathComponent("engine", isDirectory: true)
    }

    static var engineBinaryURL: URL {
        let binDir = engineDir.appendingPathComponent("bin", isDirectory: true)
        let preferred = binDir.appendingPathComponent("ironcrown_tw")
        if FileManager.default.fileExists(atPath: preferred.path) {
            return preferred
        }
        let legacy = binDir.appendingPathComponent("mod_for_mac_tw")
        if FileManager.default.fileExists(atPath: legacy.path) {
            return legacy
        }
        return preferred
    }

    static var engineManifestURL: URL {
        engineDir.appendingPathComponent("build-manifest.json")
    }

    static var launcherSettingsURL: URL {
        appSupportDir.appendingPathComponent("launcher-settings.json")
    }

    static var lastLaunchContextURL: URL {
        appSupportDir.appendingPathComponent("last-launch-context.json")
    }

    static var diagnosticsDir: URL {
        appSupportDir.appendingPathComponent("diagnostics", isDirectory: true)
    }

    static var defaultBuilderCacheDir: URL {
        appSupportDir.appendingPathComponent("builder-cache", isDirectory: true)
    }

    static var sdkRootDir: URL {
        appSupportDir.appendingPathComponent("sdk", isDirectory: true)
    }

    static var installedModsDir: URL {
        appSupportDir.appendingPathComponent("installed-mods", isDirectory: true)
    }

    static func sdkDir(for version: String) -> URL {
        sdkRootDir.appendingPathComponent("v\(version)", isDirectory: true)
    }

    static func sdkManifestURL(for version: String) -> URL {
        sdkDir(for: version).appendingPathComponent("sdk-manifest.json")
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

struct BuildManifest: Codable, Equatable {
    var version: String
    var repo: String
    var gameDir: String
    var modDir: String
    var modName: String
    var modCfg: String
    var exeSha256: String
    var builtAt: String

    static func load() -> BuildManifest? {
        guard let data = try? Data(contentsOf: AppConstants.engineManifestURL) else {
            return nil
        }
        return try? JSONDecoder().decode(BuildManifest.self, from: data)
    }
}

struct LastLaunchContext: Codable, Equatable {
    var launchedAt: String
    var appVersion: String
    var engineVersion: String
    var engineBinary: String
    var launchMode: String
    var gameDir: String
    var modDir: String
    var modCfg: String
    var arguments: [String]
    var diagnosticLogging: Bool
    var graphicsBackend: String
    var displayMode: String
    var frameLimit: String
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

enum FrameLimitOption: String, Codable, CaseIterable, Identifiable {
    case fps30 = "30"
    case fps60 = "60"
    case fps120 = "120"
    case off = "off"

    var id: String { rawValue }
    var label: String {
        switch self {
        case .fps30: return "30 FPS"
        case .fps60: return "60 FPS"
        case .fps120: return "120 FPS"
        case .off: return "Off"
        }
    }
}

enum DisplayModeOption: String, Codable, CaseIterable, Identifiable {
    case window = "window"
    case desktop = "desktop"
    case exclusive = "exclusive"

    var id: String { rawValue }
    var label: String {
        switch self {
        case .window: return "Windowed"
        case .desktop: return "Borderless Fullscreen"
        case .exclusive: return "Exclusive Fullscreen"
        }
    }
}

enum TextureQualityOption: String, Codable, CaseIterable, Identifiable {
    case original = "original"
    case sharp = "sharp"

    var id: String { rawValue }
    var label: String {
        switch self {
        case .original: return "Original"
        case .sharp: return "Sharper (LOD bias)"
        }
    }
}

enum GraphicsBackendOption: String, Codable, CaseIterable, Identifiable {
    case sdlGpu = "gpu"
    case metal = "metal"

    var id: String { rawValue }
    var label: String {
        switch self {
        case .sdlGpu: return "SDL GPU on Metal (stable)"
        case .metal: return "Native Metal (experimental)"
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
        case .vanilla: return "Base Game (Vanilla)"
        case .mod: return "Mod"
        }
    }
}

enum CompatibilityModeOption: String, Codable, CaseIterable, Identifiable {
    case standard = "standard"
    case extended = "extended"

    var id: String { rawValue }
    var label: String {
        switch self {
        case .standard: return "Standard (Verified)"
        case .extended: return "Extended (Experimental)"
        }
    }
}

enum ModCompatibilityTier: Equatable {
    case standard
    case requiresExtended
    case experimentalEop
}

struct ModCompatibilityReport: Equatable {
    let modDir: String
    let factionsCount: Int?
    let culturesCount: Int?
    let religionsCount: Int?
    let unitsCount: Int?
    let regionsCount: Int?
    let detectedEopArtifacts: [String]
    let reasons: [String]
    let tier: ModCompatibilityTier

    var requiresExtendedMode: Bool { tier != .standard }

    var statsSummary: String {
        var parts: [String] = []
        if let f = factionsCount { parts.append("\(f) factions") }
        if let c = culturesCount { parts.append("\(c) cultures") }
        if let r = religionsCount { parts.append("\(r) religions") }
        if let u = unitsCount { parts.append("\(u) units") }
        if let reg = regionsCount { parts.append("\(reg) regions") }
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

    private static func countRegions(in dataDir: URL) -> Int? {
        let fm = FileManager.default
        var candidates: [URL] = []
        let baseRegions = dataDir.appendingPathComponent("world/maps/base/descr_regions.txt")
        if fm.fileExists(atPath: baseRegions.path) {
            candidates.append(baseRegions)
        }
        let campaignDir = dataDir.appendingPathComponent("world/maps/campaign", isDirectory: true)
        if let subs = try? fm.contentsOfDirectory(at: campaignDir, includingPropertiesForKeys: nil, options: [.skipsHiddenFiles]) {
            for sub in subs {
                let p = sub.appendingPathComponent("descr_regions.txt")
                if fm.fileExists(atPath: p.path) {
                    candidates.append(p)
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
            reasons.append("Uses \(f) factions (vanilla engine cap: 31)")
        }
        if let c = cultures, c > 7 {
            exceedsCap = true
            reasons.append("Uses \(c) cultures (vanilla engine cap: 7)")
        }
        if let r = religions, r > 10 {
            exceedsCap = true
            reasons.append("Uses \(r) religions (vanilla engine cap: 10)")
        }
        if let u = units, u > 500 {
            exceedsCap = true
            reasons.append("Uses \(u) unit types in EDU (vanilla engine cap: 500)")
        }
        if let reg = regions, reg > 199 {
            exceedsCap = true
            reasons.append("Uses \(reg) campaign regions (vanilla engine cap: 199)")
        }
        if !eopHits.isEmpty {
            reasons.append("Bundles M2TWEOP / Windows DLL injectors (\(eopHits.joined(separator: ", "))) whose custom hooks & Lua scripts do not run on macOS")
        }

        let tier: ModCompatibilityTier
        if !eopHits.isEmpty {
            tier = .experimentalEop
        } else if exceedsCap {
            tier = .requiresExtended
        } else {
            tier = .standard
        }

        return ModCompatibilityReport(
            modDir: modDir,
            factionsCount: factions,
            culturesCount: cultures,
            religionsCount: religions,
            unitsCount: units,
            regionsCount: regions,
            detectedEopArtifacts: eopHits,
            reasons: reasons,
            tier: tier
        )
    }
}

struct LauncherSettings: Codable, Equatable {
    // General
    var launchMode: LaunchModeOption = .vanilla
    var compatibilityMode: CompatibilityModeOption = .standard
    var wasdCamera: Bool = false
    var improvedCamera: Bool = false
    var improvedCampaignAI: Bool = false
    var improvedBattleAI: Bool = false
    var easyNightFight: Bool = false
    var frameLimit: FrameLimitOption = .fps60
    var vsync: Bool = true
    var displayMode: DisplayModeOption = .window
    var showFpsOverlay: Bool = false

    // Extra
    var cmdDragFormation: Bool = false
    var dragRotateWithOption: Bool = false
    var campaignRotateCamera: Bool = false
    var universalArmourUpgrades: Bool = false
    var populationOnDisband: Bool = false
    var disableBattleCutscenes: Bool = false
    var unlimitedReinforcements: Bool = false
    var battleSpeed12x: Bool = false
    var clearFormationMarkers: Bool = false
    var runByDefault: Bool = false
    var expandedConsole: Bool = false
    var unitHealthBars: Bool = true
    var ownedTerritoryVision: Bool = false
    var autoGarrisons: Bool = false
    var garrisonScope: GarrisonScopeOption = .player
    var replenishEnabled: Bool = false
    var replenish: ReplenishOption = .normal
    var replenishScope: GarrisonScopeOption = .player

    // Advanced
    var postAA: Bool = false
    var anisotropy: Int = 0
    var textureQuality: TextureQualityOption = .original
    var graphicsBackend: GraphicsBackendOption = .sdlGpu
    var diagnosticLogging: Bool = false
    var fpsLogReport: Bool = false
    var runtimeTrace: Bool = false
    var inputTrace: Bool = false
    var extraArgs: String = ""

    // Optional mod override without rebuilding
    var customModDir: String?
    var customModCfg: String?
    var estwEdition: ESTWEdition = .original
    var estwUnofficialPatch: String?
    var estwEnhancedUpdate: String?
    /// Tamriel Enhanced folders the v2.02 update was merged into.
    var estwMergedEnhancedMods: [String] = []

    init() {}

    init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        wasdCamera = try c.decodeIfPresent(Bool.self, forKey: .wasdCamera) ?? false
        improvedCamera = try c.decodeIfPresent(Bool.self, forKey: .improvedCamera) ?? false
        improvedCampaignAI = try c.decodeIfPresent(Bool.self, forKey: .improvedCampaignAI) ?? false
        improvedBattleAI = try c.decodeIfPresent(Bool.self, forKey: .improvedBattleAI) ?? false
        easyNightFight = try c.decodeIfPresent(Bool.self, forKey: .easyNightFight) ?? false
        frameLimit = try c.decodeIfPresent(FrameLimitOption.self, forKey: .frameLimit) ?? .fps60
        vsync = try c.decodeIfPresent(Bool.self, forKey: .vsync) ?? true
        displayMode = try c.decodeIfPresent(DisplayModeOption.self, forKey: .displayMode) ?? .window
        showFpsOverlay = try c.decodeIfPresent(Bool.self, forKey: .showFpsOverlay) ?? false
        cmdDragFormation = try c.decodeIfPresent(Bool.self, forKey: .cmdDragFormation) ?? false
        dragRotateWithOption = try c.decodeIfPresent(Bool.self, forKey: .dragRotateWithOption) ?? false
        campaignRotateCamera = try c.decodeIfPresent(Bool.self, forKey: .campaignRotateCamera) ?? false
        universalArmourUpgrades = try c.decodeIfPresent(Bool.self, forKey: .universalArmourUpgrades) ?? false
        populationOnDisband = try c.decodeIfPresent(Bool.self, forKey: .populationOnDisband) ?? false
        disableBattleCutscenes = try c.decodeIfPresent(Bool.self, forKey: .disableBattleCutscenes) ?? false
        unlimitedReinforcements = try c.decodeIfPresent(Bool.self, forKey: .unlimitedReinforcements) ?? false
        battleSpeed12x = try c.decodeIfPresent(Bool.self, forKey: .battleSpeed12x) ?? false
        clearFormationMarkers = try c.decodeIfPresent(Bool.self, forKey: .clearFormationMarkers) ?? false
        runByDefault = try c.decodeIfPresent(Bool.self, forKey: .runByDefault) ?? false
        expandedConsole = try c.decodeIfPresent(Bool.self, forKey: .expandedConsole) ?? false
        unitHealthBars = try c.decodeIfPresent(Bool.self, forKey: .unitHealthBars) ?? true
        ownedTerritoryVision = try c.decodeIfPresent(Bool.self, forKey: .ownedTerritoryVision) ?? false
        autoGarrisons = try c.decodeIfPresent(Bool.self, forKey: .autoGarrisons) ?? false
        garrisonScope = try c.decodeIfPresent(GarrisonScopeOption.self, forKey: .garrisonScope) ?? .player
        replenishEnabled = try c.decodeIfPresent(Bool.self, forKey: .replenishEnabled) ?? false
        replenish = (try? c.decodeIfPresent(ReplenishOption.self, forKey: .replenish)) ?? .normal
        replenishScope = try c.decodeIfPresent(GarrisonScopeOption.self, forKey: .replenishScope) ?? .player
        postAA = try c.decodeIfPresent(Bool.self, forKey: .postAA) ?? false
        anisotropy = try c.decodeIfPresent(Int.self, forKey: .anisotropy) ?? 0
        if let rawTex = try c.decodeIfPresent(String.self, forKey: .textureQuality) {
            if rawTex == "extreme" {
                textureQuality = .sharp
            } else {
                textureQuality = TextureQualityOption(rawValue: rawTex) ?? .original
            }
        } else {
            textureQuality = .original
        }
        graphicsBackend = try c.decodeIfPresent(GraphicsBackendOption.self, forKey: .graphicsBackend) ?? .sdlGpu
        diagnosticLogging = try c.decodeIfPresent(Bool.self, forKey: .diagnosticLogging) ?? false
        fpsLogReport = try c.decodeIfPresent(Bool.self, forKey: .fpsLogReport) ?? false
        runtimeTrace = try c.decodeIfPresent(Bool.self, forKey: .runtimeTrace) ?? false
        inputTrace = try c.decodeIfPresent(Bool.self, forKey: .inputTrace) ?? false
        extraArgs = try c.decodeIfPresent(String.self, forKey: .extraArgs) ?? ""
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
        compatibilityMode = try c.decodeIfPresent(CompatibilityModeOption.self, forKey: .compatibilityMode) ?? .standard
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

struct GameInstallValidation: Equatable {
    var resolvedGameDir: String
    var hasExe: Bool
    var hasMsvcp71: Bool
    var hasMsvcr71: Bool
    var hasGranny2: Bool

    var isValid: Bool {
        hasExe && hasMsvcp71 && hasMsvcr71 && hasGranny2
    }

    static func validate(selectedPath: String) -> GameInstallValidation {
        let trimmed = selectedPath.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else {
            return GameInstallValidation(resolvedGameDir: "", hasExe: false, hasMsvcp71: false, hasMsvcr71: false, hasGranny2: false)
        }
        var url = URL(fileURLWithPath: trimmed)
        var isDir: ObjCBool = false
        if FileManager.default.fileExists(atPath: url.path, isDirectory: &isDir), !isDir.boolValue {
            url = url.deletingLastPathComponent()
        }
        let fm = FileManager.default
        let exe = fm.fileExists(atPath: url.appendingPathComponent("medieval2.exe").path)
        let msvcp = fm.fileExists(atPath: url.appendingPathComponent("msvcp71.dll").path)
        let msvcr = fm.fileExists(atPath: url.appendingPathComponent("msvcr71.dll").path)
        let granny = fm.fileExists(atPath: url.appendingPathComponent("granny2.dll").path)
        return GameInstallValidation(
            resolvedGameDir: url.path,
            hasExe: exe,
            hasMsvcp71: msvcp,
            hasMsvcr71: msvcr,
            hasGranny2: granny
        )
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

        func rank(_ name: String) -> Int {
            if name == preferred && !isPreferenceConfig(name) { return 0 }
            if isPreferenceConfig(name) { return 3 }
            if declaredModFolderName(in: trimmed, cfgFile: name) != nil { return 1 }
            return 2
        }

        return cfgs.sorted { lhs, rhs in
            let rl = rank(lhs)
            let rr = rank(rhs)
            if rl != rr { return rl < rr }
            return lhs < rhs
        }
    }
}
