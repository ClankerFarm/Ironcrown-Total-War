import Foundation

struct FeralLaunchPreferences: Equatable {
    var skipFeralLauncher: Bool
    var fullscreen: Bool?
    var skipMovies: Bool?
    var enableConsoleShell: Bool?
    var vfsConfigOverrideFilename: String?
    var gameSelected: Int? = nil
    var resetKeysetToClassic: Bool = false
    var enableEventMovies: Bool = false
}

enum FeralPreferencesError: LocalizedError {
    case invalidRegistryRoot(URL, String)
    case xmlSerializationFailed(URL)

    var errorDescription: String? {
        switch self {
        case .invalidRegistryRoot(let url, let rootName):
            return "Unexpected root element <\(rootName)> in Feral registry file \(url.path); expected <registry>."
        case .xmlSerializationFailed(let url):
            return "Failed to serialize XML for \(url.lastPathComponent)."
        }
    }
}

enum FeralPreferencesStore {
    static let setupKeyPath = [
        "HKEY_CURRENT_USER",
        "Software",
        "Original Developer",
        "Medieval II Total War",
        "Setup"
    ]
    static let feralAppKeyPath = [
        "HKEY_CURRENT_USER",
        "Software",
        "Feral Interactive",
        "App"
    ]
    static let macDozeConfigKeyPath = [
        "HKEY_CURRENT_USER",
        "Software",
        "MacDoze",
        "Config"
    ]
    static let systemMonitorConfigKeyPath = [
        "HKEY_CURRENT_USER",
        "Software",
        "SystemMonitor",
        "Config"
    ]

    struct VFSFileMapping: Equatable {
        let srcWindowsPath: String
        let dstPosixPath: String
    }

    struct LaunchArgumentsOptions: Equatable {
        var skipFeralLauncher: Bool
        var vfsModName: String?
        var translatedCfgRelativeVFSPath: String?
        var hasVanillaAIOverrides: Bool
        var skipIntroMovies: Bool
        var unlimitedReinforcements: Bool
        var extraArgs: String
    }

    static func buildLaunchArguments(_ options: LaunchArgumentsOptions) -> [String] {
        var args: [String] = []
        let extra = options.extraArgs
            .split(whereSeparator: { $0.isWhitespace })
            .map(String.init)

        // Feral's HasArg trims leading dashes ("-*"), whereas StripFeralArgs only
        // exact-matches "no-feral-options" / "non-interactive" without dashes before
        // forwarding remaining flags to boost::program_options.
        if options.skipFeralLauncher,
           !extra.contains("no-feral-options"),
           !extra.contains("non-interactive") {
            args.append("no-feral-options")
        }

        if let modName = options.vfsModName, !modName.isEmpty {
            args.append("--features.mod=mods/\(modName)")
            args.append("--io.file_first")
            if let cfgRel = options.translatedCfgRelativeVFSPath, !cfgRel.isEmpty {
                args.append("@\(cfgRel)")
            }
        } else {
            if options.hasVanillaAIOverrides {
                args.append("--io.file_first")
            }
            if options.unlimitedReinforcements {
                args.append(contentsOf: ["--game.unlimited_men_on_battlefield", "1"])
            }
        }

        args.append(contentsOf: extra)
        return args
    }

    private static let stockFileMappings: [(src: String, dst: String)] = [
        ("${DozeAppInstall}\\override_data", "${AppResources}/override_data"),
        ("${DozeAppInstall}\\user_data", "${AppLocal}"),
        ("${DozeAppInstall}\\armies", "${AppLocal}/armies"),
        ("${DozeAppInstall}\\preferences", "${AppLocal}/preferences"),
        ("${DozeAppInstall}\\presets", "${AppLocal}/presets"),
        ("${DozeAppInstall}\\saves", "${AppLocal}/saves"),
        ("${DozeAppInstall}\\replays", "${AppLocal}/replays"),
        ("${DozeAppInstall}\\bookmarks", "${AppLocal}/bookmarks"),
        ("${DozeAppInstall}\\custom", "${AppLocal}/custom"),
        ("${DozeAppInstall}\\logs", "${AppLocal}/logs"),
        ("${DozeAppInstall}\\reports", "${AppLocal}/reports"),
        ("${DozeAppInstall}\\persistent_logs", "${AppLocal}/persistent_logs"),
        ("${DozeAppInstall}\\temp", "${AppLocal}/temp")
    ]

    private static let stockExtensionMappings: [(src: String, dst: String, platform: String)] = [
        (".bik", ".mov", "osx,ios"),
        (".bik", ".webm", "linux")
    ]

    static func applyLaunchPreferences(
        _ prefs: FeralLaunchPreferences,
        at preferencesURL: URL = AppConstants.feralPreferencesDataURL,
        vfsLocalURL: URL? = nil
    ) throws {
        let fm = FileManager.default
        try fm.createDirectory(at: preferencesURL.deletingLastPathComponent(), withIntermediateDirectories: true)

        let doc: XMLDocument
        let root: XMLElement
        if fm.fileExists(atPath: preferencesURL.path) {
            let parsed = try XMLDocument(contentsOf: preferencesURL, options: [.nodePreserveWhitespace])
            guard let existingRoot = parsed.rootElement(), existingRoot.name == "registry" else {
                let actual = parsed.rootElement()?.name ?? "(none)"
                throw FeralPreferencesError.invalidRegistryRoot(preferencesURL, actual)
            }
            doc = parsed
            root = existingRoot
        } else {
            root = XMLElement(name: "registry")
            doc = XMLDocument(rootElement: root)
            doc.version = "1.0"
            doc.characterEncoding = "UTF-8"
        }

        let setupKey = ensureKeyPath(setupKeyPath, under: root)
        upsertValue(named: "GameOptionsDialogShown", type: "integer", text: "1", under: setupKey)
        upsertValue(
            named: "GameOptionsDialogShouldShow",
            type: "integer",
            text: prefs.skipFeralLauncher ? "0" : "1",
            under: setupKey
        )
        upsertValue(
            named: "GameOptionsDialogShouldShowBigPicture",
            type: "integer",
            text: prefs.skipFeralLauncher ? "0" : "1",
            under: setupKey
        )
        upsertValue(named: "GameOptionsDialogForceDialog", type: "integer", text: "0", under: setupKey)
        if prefs.skipFeralLauncher {
            upsertValue(named: "DontShowFeralNetWarningAgain", type: "integer", text: "1", under: setupKey)
        }
        if let gameSelected = prefs.gameSelected {
            upsertValue(named: "GameSelected", type: "integer", text: String(gameSelected), under: setupKey)
        }
        if let fullscreen = prefs.fullscreen {
            upsertValue(named: "FullScreen", type: "integer", text: fullscreen ? "1" : "0", under: setupKey)
            // Feral keeps display settings per graphics card and reads those first.
            if let profile = displayProfile(in: setupKey) {
                upsertValue(named: "FullScreen", type: "integer", text: fullscreen ? "1" : "0", under: profile)
            }
        }
        // Always keep NoMovies=0 in Feral's engine so in-campaign historic_event popup videos play.
        // Startup splash/intro skipping when prefs.skipMovies=true is handled selectively by
        // libironcrown_feral.dylib via MFMTW_SKIP_INTRO_MOVIES=1.
        if prefs.skipMovies != nil {
            upsertValue(named: "NoMovies", type: "integer", text: "0", under: setupKey)
        }
        if let enableConsoleShell = prefs.enableConsoleShell {
            upsertValue(named: "EnableConsoleShell", type: "integer", text: enableConsoleShell ? "1" : "0", under: setupKey)
        }

        // After any crash or force-quit Feral records CrashCounter>0 / QuitIntentional=0 and holds the
        // next start on a crash-recovery prompt, so the game never gets past its first frame. Clear both
        // so every Ironcrown launch goes straight into the game.
        upsertValue(named: "CrashCounter", type: "integer", text: "0", under: setupKey)
        let systemMonitorKey = ensureKeyPath(systemMonitorConfigKeyPath, under: root)
        upsertValue(named: "QuitIntentional", type: "integer", text: "1", under: systemMonitorKey)

        if let fullscreen = prefs.fullscreen {
            let macDozeConfigKey = ensureKeyPath(macDozeConfigKeyPath, under: root)
            upsertValue(
                named: "DisableMouseGrab",
                type: "integer",
                text: fullscreen ? "0" : "1",
                under: macDozeConfigKey
            )
        }

        // Feral resets its active registry path to HKCU\Software\Original Developer\Medieval II Total War\Setup
        // before reading VFSConfigPrefsOverride. Clean up any stale value previously written under Feral Interactive\App.
        if let feralAppKey = findKeyPath(feralAppKeyPath, under: root) {
            removeValue(named: "VFSConfigPrefsOverride", under: feralAppKey)
        }
        if let vfsOverride = prefs.vfsConfigOverrideFilename?.trimmingCharacters(in: .whitespacesAndNewlines),
           !vfsOverride.isEmpty {
            upsertValue(named: "VFSConfigPrefsOverride", type: "string", text: vfsOverride, under: setupKey)
        } else {
            removeValue(named: "VFSConfigPrefsOverride", under: setupKey)
        }

        let formatted = serializeRegistryXML(root: root)
        guard let data = formatted.data(using: .utf8) else {
            throw FeralPreferencesError.xmlSerializationFailed(preferencesURL)
        }
        try data.write(to: preferencesURL, options: .atomic)

        if prefs.resetKeysetToClassic || prefs.enableEventMovies {
            let resolvedVfsLocal = vfsLocalURL ?? (
                preferencesURL == AppConstants.feralPreferencesDataURL
                    ? AppConstants.feralAppSupportDir.appendingPathComponent("VFS/Local", isDirectory: true)
                    : nil
            )
            if let resolvedVfsLocal {
                normalizeLocalPreferenceCfgs(
                    in: resolvedVfsLocal,
                    resetKeyset: prefs.resetKeysetToClassic,
                    enableEventMovies: prefs.enableEventMovies
                )
            }
        }
    }

    /// The window mode Feral has stored for the graphics card in use, or `nil` when it is unknown.
    static func savedFullscreen(at preferencesURL: URL = AppConstants.feralPreferencesDataURL) -> Bool? {
        guard let root = (try? XMLDocument(contentsOf: preferencesURL, options: []))?.rootElement(),
              root.name == "registry",
              let setupKey = findKeyPath(setupKeyPath, under: root) else {
            return nil
        }
        let stored = displayProfile(in: setupKey).flatMap { value("FullScreen", in: $0) }
            ?? value("FullScreen", in: setupKey)
        switch stored {
        case "0": return false
        case "1": return true
        default: return nil
        }
    }

    static func clearStaleIroncrownVFSOverrideIfPresent(
        at preferencesURL: URL = AppConstants.feralPreferencesDataURL
    ) {
        let fm = FileManager.default
        guard fm.fileExists(atPath: preferencesURL.path),
              let parsed = try? XMLDocument(contentsOf: preferencesURL, options: [.nodePreserveWhitespace]),
              let root = parsed.rootElement(),
              root.name == "registry" else {
            return
        }

        let target = AppConstants.feralVFSOverrideFileName
        var changed = false
        for keyPath in [setupKeyPath, feralAppKeyPath] {
            guard let key = findKeyPath(keyPath, under: root),
                  let children = key.children else { continue }
            for idx in children.indices.reversed() {
                if let el = children[idx] as? XMLElement,
                   el.name == "value",
                   el.attribute(forName: "name")?.stringValue == "VFSConfigPrefsOverride",
                   el.stringValue?.trimmingCharacters(in: .whitespacesAndNewlines) == target {
                    key.removeChild(at: idx)
                    changed = true
                }
            }
        }

        guard changed else { return }
        let formatted = serializeRegistryXML(root: root)
        if let data = formatted.data(using: .utf8) {
            try? data.write(to: preferencesURL, options: .atomic)
        }
    }

    /// Resets `keyset = 1` (Feral's FPS Style Setup) back to `keyset = 0` in any
    /// `medieval2.preference*.cfg` under VFS/Local so classic keybindings stay deterministic
    /// across mods and toggling WASD OFF actually disables WASD.
    static func resetPreferenceKeysetToClassic(in vfsLocalURL: URL) {
        normalizeLocalPreferenceCfgs(in: vfsLocalURL, resetKeyset: true, enableEventMovies: false)
    }

    /// Updates `medieval2.preference*.cfg` under VFS/Local so `keyset` resets to 0 (classic)
    /// and `movies` / `event_movies` stay enabled (`1`) for custom event popup videos.
    static func normalizeLocalPreferenceCfgs(
        in vfsLocalURL: URL,
        resetKeyset: Bool,
        enableEventMovies: Bool
    ) {
        let fm = FileManager.default
        guard fm.fileExists(atPath: vfsLocalURL.path) else { return }

        var prefsDirs: [URL] = [
            vfsLocalURL.appendingPathComponent("preferences", isDirectory: true)
        ]
        let modsDir = vfsLocalURL.appendingPathComponent("mods", isDirectory: true)
        if let modSubdirs = try? fm.contentsOfDirectory(
            at: modsDir,
            includingPropertiesForKeys: [.isDirectoryKey],
            options: [.skipsHiddenFiles]
        ) {
            for modDir in modSubdirs {
                prefsDirs.append(modDir.appendingPathComponent("preferences", isDirectory: true))
            }
        }

        for dir in prefsDirs {
            guard let files = try? fm.contentsOfDirectory(
                at: dir,
                includingPropertiesForKeys: [.isRegularFileKey],
                options: [.skipsHiddenFiles]
            ) else { continue }
            for fileURL in files {
                let lower = fileURL.lastPathComponent.lowercased()
                guard lower.hasPrefix("medieval2.preference") && lower.hasSuffix(".cfg") else { continue }
                guard let content = try? String(contentsOf: fileURL, encoding: .utf8) else { continue }
                let eol = content.contains("\r\n") ? "\r\n" : "\n"
                var changed = false
                let updatedLines = content
                    .components(separatedBy: .newlines)
                    .map { line -> String in
                        let trimmed = line.trimmingCharacters(in: .whitespaces)
                        let parts = trimmed.split(separator: "=", maxSplits: 1).map {
                            $0.trimmingCharacters(in: .whitespaces).lowercased()
                        }
                        guard parts.count == 2 else { return line }
                        if resetKeyset && parts[0] == "keyset" && parts[1] == "1" {
                            changed = true
                            return "keyset = 0"
                        }
                        if enableEventMovies && (parts[0] == "event_movies" || parts[0] == "movies") && parts[1] == "0" {
                            changed = true
                            return "\(parts[0]) = 1"
                        }
                        return line
                    }
                if changed {
                    let rewritten = updatedLines.joined(separator: eol)
                    try? rewritten.write(to: fileURL, atomically: true, encoding: .utf8)
                }
            }
        }
    }

    /// Removes `VFS/Local/mods/<vfsModName>/preferences/keys.dat` if it matches a Windows
    /// mod-bundled `keys.dat` (or differs in format/size from Feral's stock `keys.dat`) so corrupted
    /// Windows keymaps (e.g., Russian The_Elder_Scrolls or older TESTWUP keys.dat) cannot linger.
    static func cleanModKeysDatIfPolluted(
        vfsModName: String,
        gameAppResourcesURL: URL?,
        modDir: URL,
        updateDir: URL?,
        vfsLocalURL: URL? = nil
    ) {
        let fm = FileManager.default
        let trimmed = vfsModName.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return }

        let resolvedLocal = vfsLocalURL ?? AppConstants.feralAppSupportDir.appendingPathComponent("VFS/Local", isDirectory: true)
        let localKeysURL = resolvedLocal
            .appendingPathComponent("mods", isDirectory: true)
            .appendingPathComponent(trimmed, isDirectory: true)
            .appendingPathComponent("preferences", isDirectory: true)
            .appendingPathComponent("keys.dat", isDirectory: false)
        guard fm.fileExists(atPath: localKeysURL.path),
              let localData = try? Data(contentsOf: localKeysURL) else {
            return
        }

        func findModKeysData(in root: URL?) -> Data? {
            guard let root else { return nil }
            guard let rootItems = try? fm.contentsOfDirectory(at: root, includingPropertiesForKeys: nil, options: [.skipsHiddenFiles]),
                  let prefsDir = rootItems.first(where: { $0.lastPathComponent.lowercased() == "preferences" }),
                  let prefItems = try? fm.contentsOfDirectory(at: prefsDir, includingPropertiesForKeys: nil, options: [.skipsHiddenFiles]),
                  let keysFile = prefItems.first(where: { $0.lastPathComponent.lowercased() == "keys.dat" }) else {
                return nil
            }
            return try? Data(contentsOf: keysFile)
        }

        let modKeysData = findModKeysData(in: modDir)
        let updKeysData = findModKeysData(in: updateDir)
        let stockKeysData = gameAppResourcesURL
            .map { $0.appendingPathComponent("override_data/preferences/keys.dat", isDirectory: false) }
            .flatMap { try? Data(contentsOf: $0) }

        let matchesModPayload = (modKeysData != nil && localData == modKeysData) || (updKeysData != nil && localData == updKeysData)
        let sizeMismatchWithStock = (stockKeysData != nil && localData.count != stockKeysData!.count)
        let triviallyCorrupt = localData.count < 1024

        if matchesModPayload || sizeMismatchWithStock || triviallyCorrupt {
            try? fm.removeItem(at: localKeysURL)
        }
    }

    static func writeVFSConfigOverride(
        baseVFSConfigURL: URL?,
        mappings: [VFSFileMapping],
        to outputURL: URL = AppConstants.feralVFSOverrideURL
    ) throws {
        let fm = FileManager.default
        try fm.createDirectory(at: outputURL.deletingLastPathComponent(), withIntermediateDirectories: true)

        let doc: XMLDocument
        let root: XMLElement
        if let baseURL = baseVFSConfigURL,
           fm.fileExists(atPath: baseURL.path),
           let parsed = try? XMLDocument(contentsOf: baseURL, options: []),
           let existingRoot = parsed.rootElement(),
           existingRoot.name == "vfs" {
            doc = parsed
            root = existingRoot
        } else {
            root = XMLElement(name: "vfs")
            root.addAttribute(XMLNode.attribute(withName: "version", stringValue: "1.0") as! XMLNode)

            let filesGroup = XMLElement(name: "group")
            for entry in stockFileMappings {
                let fileEl = XMLElement(name: "file")
                fileEl.addAttribute(XMLNode.attribute(withName: "src", stringValue: entry.src) as! XMLNode)
                fileEl.addAttribute(XMLNode.attribute(withName: "dst", stringValue: entry.dst) as! XMLNode)
                filesGroup.addChild(fileEl)
            }
            root.addChild(filesGroup)

            let extGroup = XMLElement(name: "group")
            for ext in stockExtensionMappings {
                let extEl = XMLElement(name: "extension")
                extEl.addAttribute(XMLNode.attribute(withName: "src", stringValue: ext.src) as! XMLNode)
                extEl.addAttribute(XMLNode.attribute(withName: "dst", stringValue: ext.dst) as! XMLNode)
                extEl.addAttribute(XMLNode.attribute(withName: "platform", stringValue: ext.platform) as! XMLNode)
                extGroup.addChild(extEl)
            }
            root.addChild(extGroup)

            doc = XMLDocument(rootElement: root)
            doc.version = "1.0"
            doc.characterEncoding = "UTF-8"
        }

        if !mappings.isEmpty {
            let group = XMLElement(name: "group")
            for mapping in mappings {
                let fileEl = XMLElement(name: "file")
                fileEl.addAttribute(
                    XMLNode.attribute(withName: "src", stringValue: mapping.srcWindowsPath) as! XMLNode
                )
                fileEl.addAttribute(
                    XMLNode.attribute(withName: "dst", stringValue: mapping.dstPosixPath) as! XMLNode
                )
                group.addChild(fileEl)
            }
            root.addChild(group)
        }

        let data = doc.xmlData(options: [.nodePrettyPrint])
        try data.write(to: outputURL, options: .atomic)
    }

    // MARK: - XML Helpers

    private static func findKeyPath(_ path: [String], under root: XMLElement) -> XMLElement? {
        var current = root
        for segment in path {
            guard let existing = current.elements(forName: "key").first(where: {
                $0.attribute(forName: "name")?.stringValue == segment
            }) else {
                return nil
            }
            current = existing
        }
        return current
    }

    private static func ensureKeyPath(_ path: [String], under root: XMLElement) -> XMLElement {
        var current = root
        for segment in path {
            if let existing = current.elements(forName: "key").first(where: {
                $0.attribute(forName: "name")?.stringValue == segment
            }) {
                current = existing
            } else {
                let created = XMLElement(name: "key")
                created.addAttribute(XMLNode.attribute(withName: "name", stringValue: segment) as! XMLNode)
                current.addChild(created)
                current = created
            }
        }
        return current
    }

    private static func value(_ name: String, in key: XMLElement) -> String? {
        key.elements(forName: "value")
            .first { $0.attribute(forName: "name")?.stringValue == name }?
            .stringValue?
            .trimmingCharacters(in: .whitespacesAndNewlines)
    }

    /// Feral stores display settings in one subkey of Setup per graphics card. Returns the one for
    /// the card named in `CardRenderer`, or the only one there is when no card is named.
    private static func displayProfile(in setupKey: XMLElement) -> XMLElement? {
        let profiles = setupKey.elements(forName: "key").filter { key in
            value("FullScreen", in: key) != nil
                || (value("ScreenW", in: key) != nil && value("ScreenH", in: key) != nil)
        }
        guard let renderer = value("CardRenderer", in: setupKey), !renderer.isEmpty else {
            return profiles.count == 1 ? profiles[0] : nil
        }
        // The renderer may add detail after the card's name: "Apple M2" matches "Apple M2 (Metal)".
        // The longest name wins, so an "Apple M2 Max" does not pick the "Apple M2" subkey.
        var best: (name: String, key: XMLElement)?
        for key in profiles {
            guard let name = key.attribute(forName: "name")?.stringValue, !name.isEmpty,
                  name == renderer || renderer.hasPrefix(name + " "),
                  name.count > (best?.name.count ?? 0) else { continue }
            best = (name, key)
        }
        return best?.key
    }

    private static func upsertValue(named name: String, type: String, text: String, under key: XMLElement) {
        if let existing = key.elements(forName: "value").first(where: {
            $0.attribute(forName: "name")?.stringValue == name
        }) {
            setAttribute(named: "type", value: type, on: existing)
            existing.stringValue = text
        } else {
            let created = XMLElement(name: "value", stringValue: text)
            created.addAttribute(XMLNode.attribute(withName: "name", stringValue: name) as! XMLNode)
            created.addAttribute(XMLNode.attribute(withName: "type", stringValue: type) as! XMLNode)
            key.addChild(created)
        }
    }

    private static func removeValue(named name: String, under key: XMLElement) {
        guard let children = key.children else { return }
        for idx in children.indices.reversed() {
            if let el = children[idx] as? XMLElement,
               el.name == "value",
               el.attribute(forName: "name")?.stringValue == name {
                key.removeChild(at: idx)
            }
        }
    }

    private static func setAttribute(named name: String, value: String, on element: XMLElement) {
        if let attr = element.attribute(forName: name) {
            attr.stringValue = value
        } else {
            element.addAttribute(XMLNode.attribute(withName: name, stringValue: value) as! XMLNode)
        }
    }

    private static func serializeRegistryXML(root: XMLElement) -> String {
        var lines: [String] = ["<?xml version=\"1.0\" encoding=\"UTF-8\"?>"]
        appendRegistryElement(root, depth: 0, to: &lines)
        return lines.joined(separator: "\n") + "\n"
    }

    private static func appendRegistryElement(_ element: XMLElement, depth: Int, to lines: inout [String]) {
        let indent = String(repeating: "    ", count: depth)
        let tag = element.name ?? "key"
        let childElements = element.children?.compactMap { $0 as? XMLElement } ?? []

        if tag == "registry" {
            lines.append("<registry>")
            for child in childElements {
                appendRegistryElement(child, depth: depth + 1, to: &lines)
            }
            lines.append("</registry>")
            return
        }

        if tag == "key" {
            let keyName = escapeXMLAttribute(element.attribute(forName: "name")?.stringValue ?? "")
            if childElements.isEmpty {
                lines.append("\(indent)<key name=\"\(keyName)\"></key>")
            } else {
                lines.append("\(indent)<key name=\"\(keyName)\">")
                for child in childElements {
                    appendRegistryElement(child, depth: depth + 1, to: &lines)
                }
                lines.append("\(indent)</key>")
            }
            return
        }

        let valName = escapeXMLAttribute(element.attribute(forName: "name")?.stringValue ?? "")
        let valType = escapeXMLAttribute(element.attribute(forName: "type")?.stringValue ?? "string")
        let valText = escapeXMLText(element.stringValue ?? "")
        lines.append("\(indent)<value name=\"\(valName)\" type=\"\(valType)\">\(valText)</value>")
    }

    private static func escapeXMLAttribute(_ raw: String) -> String {
        var out = ""
        out.reserveCapacity(raw.count)
        for ch in raw {
            switch ch {
            case "&": out.append("&amp;")
            case "<": out.append("&lt;")
            case ">": out.append("&gt;")
            case "\"": out.append("&quot;")
            default: out.append(ch)
            }
        }
        return out
    }

    private static func escapeXMLText(_ raw: String) -> String {
        var out = ""
        out.reserveCapacity(raw.count)
        for ch in raw {
            switch ch {
            case "&": out.append("&amp;")
            case "<": out.append("&lt;")
            case ">": out.append("&gt;")
            default: out.append(ch)
            }
        }
        return out
    }
}
