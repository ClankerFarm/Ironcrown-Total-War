import Darwin
import Foundation

enum ESTWEdition: String, Codable, Identifiable {
    case original, unofficialPatch, enhanced

    var id: Self { self }

    var label: String {
        switch self {
        case .original: "Original"
        case .unofficialPatch: "Unofficial Patch"
        case .enhanced: "Tamriel Enhanced v2"
        }
    }

    var launchesNatively: Bool {
        true
    }

    var runtimeNote: String {
        switch self {
        case .original: ""
        case .unofficialPatch: "Runs natively in Ironcrown. Ironcrown overlays the Unofficial Patch folder on top of The Elder Scrolls without modifying either folder (M2TWEOP-only features are not active on macOS)."
        case .enhanced: "Runs natively in Ironcrown. Select the optional Enhanced v2.02 update folder above to overlay v2.02 on top of Enhanced v2."
        }
    }
}

enum ESTWAddOn {
    case unofficialPatch, enhancedUpdate

    var label: String {
        switch self {
        case .unofficialPatch: "Unofficial Patch"
        case .enhancedUpdate: "Enhanced v2.02 update"
        }
    }

    var nearbyFolderNames: [String] {
        switch self {
        case .unofficialPatch: ["The_Elder_Scrolls (UP)"]
        case .enhancedUpdate: ["TESTWUP_Enhanced_v_202", "TESTWUP_Enhanced 2", "TESTWUP_Enhanced patch2"]
        }
    }

    func matches(_ folder: URL) -> Bool {
        let required: [String]
        switch self {
        case .unofficialPatch:
            required = ["The_Elder_Scrolls.cfg", "M2TWEOP GUI.exe", "eopData/gameCfg.json"]
        case .enhancedUpdate:
            return !ESTWPackage.isEnhanced(folder)
                && ESTWPackage.hasFiles([
                    "data/descr_ex.txt",
                    "data/descr_font_db.txt",
                    "data/world/maps/campaign/custom/4Crisis/descr_win_conditions.txt"
                ], in: folder)
        }
        return ESTWPackage.hasFiles(required + ["data/export_descr_unit.txt"], in: folder)
    }
}

enum ESTWPackage: Sendable {
    case unofficialPatch(original: URL, patch: URL)
    case enhanced(mod: URL, update: URL?)

    static func isEnhanced(_ folder: URL) -> Bool {
        hasFiles(["TESTWUP_Enhanced.cfg", "TESTWUP_Enhanced.bat", "script/main.nut", "data/export_descr_unit.txt"], in: folder)
    }

    static func isOriginal(_ path: String) -> Bool {
        guard !path.isEmpty else { return false }
        let url = URL(fileURLWithPath: path, isDirectory: true)
        return hasFiles(["The_Elder_Scrolls.cfg", "data/export_descr_unit.txt"], in: url)
            && !FileManager.default.fileExists(atPath: url.appendingPathComponent("M2TWEOP GUI.exe").path)
            && !FileManager.default.fileExists(atPath: url.appendingPathComponent("TESTWUP_Enhanced.cfg").path)
    }

    fileprivate static func hasFiles(_ paths: [String], in folder: URL) -> Bool {
        paths.allSatisfy { path in
            let url = folder.appendingPathComponent(path)
            return (try? url.resourceValues(forKeys: [.isRegularFileKey]).isRegularFile) == true
        }
    }

    func prepare(in exportRoot: URL, protecting game: URL? = nil) throws -> URL {
        let name: String
        let layers: [URL]
        let update: URL?
        switch self {
        case .unofficialPatch(let original, let patch):
            guard Self.isOriginal(original.path) else {
                throw PreparationError("Choose the original Elder Scrolls: Total War folder again.")
            }
            guard ESTWAddOn.unofficialPatch.matches(patch) else {
                throw PreparationError("Choose the extracted Unofficial Patch folder containing its data folder.")
            }
            name = "The_Elder_Scrolls"
            layers = [original, patch]
            update = nil
        case .enhanced(let mod, let selectedUpdate):
            guard Self.isEnhanced(mod) else {
                throw PreparationError("Choose the standalone Tamriel Enhanced v2 mod folder again.")
            }
            if let selectedUpdate, !ESTWAddOn.enhancedUpdate.matches(selectedUpdate) {
                throw PreparationError("Choose the extracted Enhanced v2.02 update folder containing its data folder.")
            }
            name = "TESTWUP_Enhanced"
            layers = [mod]
            update = selectedUpdate
        }

        let fm = FileManager.default
        let destination = exportRoot.resolvingSymlinksInPath().standardizedFileURL
        let destinationPath = destination.path.lowercased()
        for source in layers + [update, game].compactMap({ $0 }) {
            let inputPath = source.resolvingSymlinksInPath().standardizedFileURL.path.lowercased()
            if destinationPath == inputPath || destinationPath.hasPrefix(inputPath + "/") {
                throw PreparationError("Choose a destination outside the game, original mod, and add-on folders.")
            }
        }
        let temporary = destination.appendingPathComponent(".preparing-\(UUID().uuidString)", isDirectory: true)
        let finished = destination.appendingPathComponent(name, isDirectory: true)
        guard !fm.fileExists(atPath: finished.path) else {
            throw PreparationError("“\(name)” already exists there. Choose a different destination folder.")
        }
        try fm.createDirectory(at: temporary, withIntermediateDirectories: false)
        defer { try? fm.removeItem(at: temporary) }

        let runtimeFolders: Set<String> = ["log", "replays", "saves", "script_save_tmp"]
        for layer in layers {
            try merge(layer, into: temporary, skipping: runtimeFolders)
        }
        if let update {
            try merge(update.appendingPathComponent("data"), into: temporary.appendingPathComponent("data"))
        }
        for folder in ["log", "replays", "saves"] {
            try fm.createDirectory(at: temporary.appendingPathComponent(folder), withIntermediateDirectories: true)
        }

        if case .enhanced = self {
            // The Enhanced distribution still writes its log under the original mod name.
            let cfg = temporary.appendingPathComponent("TESTWUP_Enhanced.cfg")
            let text = try String(contentsOf: cfg, encoding: .isoLatin1)
            let updated = text.replacingOccurrences(of: "mods/The_Elder_Scrolls/log/", with: "mods/TESTWUP_Enhanced/log/")
            if updated != text {
                try updated.write(to: cfg, atomically: true, encoding: .isoLatin1)
            }
        }

        try fm.moveItem(at: temporary, to: finished)
        return finished
    }

    private func merge(_ source: URL, into destination: URL, skipping ignored: Set<String> = []) throws {
        let fm = FileManager.default
        let keys: Set<URLResourceKey> = [.isDirectoryKey, .isRegularFileKey, .isSymbolicLinkKey]
        let incoming = try fm.contentsOfDirectory(at: source, includingPropertiesForKeys: Array(keys), options: [.skipsHiddenFiles])
        let existing = try fm.contentsOfDirectory(at: destination, includingPropertiesForKeys: [.isDirectoryKey])
        let byName = Dictionary(uniqueKeysWithValues: existing.map { (windowsName($0), $0) })
        var seen: Set<String> = []

        for item in incoming {
            let key = windowsName(item)
            guard !ignored.contains(key) else { continue }
            guard seen.insert(key).inserted else {
                throw PreparationError("Two files differ only by case in \(source.path).")
            }
            let properties = try item.resourceValues(forKeys: keys)
            guard properties.isSymbolicLink == false,
                  properties.isRegularFile == true || properties.isDirectory == true else {
                throw PreparationError("Unsupported file in the mod package: \(item.path)")
            }
            let target = byName[key] ?? destination.appendingPathComponent(item.lastPathComponent)
            if let old = byName[key] {
                let oldIsDirectory = try old.resourceValues(forKeys: [.isDirectoryKey]).isDirectory == true
                if !oldIsDirectory || properties.isDirectory != true {
                    try fm.removeItem(at: old)
                }
            }
            if properties.isDirectory == true {
                try fm.createDirectory(at: target, withIntermediateDirectories: true)
                try merge(item, into: target)
            } else if clonefile(item.path, target.path, 0) != 0 {
                // Cross-volume copies and file systems without APFS cloning use a normal copy.
                try fm.copyItem(at: item, to: target)
            }
        }
    }

    private func windowsName(_ url: URL) -> String {
        url.lastPathComponent.precomposedStringWithCanonicalMapping.lowercased()
    }

    private struct PreparationError: LocalizedError {
        let errorDescription: String?
        init(_ message: String) { errorDescription = message }
    }
}

enum ESTWMerge {
    /// Copies the Enhanced v2.02 update's `data` files over `mod/data`
    /// (update files win, everything else in the mod is kept), then moves the
    /// update folder to the Trash. Only for Tamriel Enhanced; run on request.
    static func mergeEnhancedUpdate(_ update: URL, into mod: URL) throws {
        guard ESTWPackage.isEnhanced(mod) else {
            throw MergeError("Choose the Tamriel Enhanced v2 mod folder as the active mod first.")
        }
        guard ESTWAddOn.enhancedUpdate.matches(update) else {
            throw MergeError("The selected folder is not the Enhanced v2.02 update.")
        }
        let modPath = mod.resolvingSymlinksInPath().standardizedFileURL.path.lowercased()
        let updatePath = update.resolvingSymlinksInPath().standardizedFileURL.path.lowercased()
        if modPath == updatePath || modPath.hasPrefix(updatePath + "/") || updatePath.hasPrefix(modPath + "/") {
            throw MergeError("The update folder and the mod folder must be separate folders.")
        }
        try copyOver(update.appendingPathComponent("data"), into: mod.appendingPathComponent("data"))
        try FileManager.default.trashItem(at: update, resultingItemURL: nil)
    }

    private static func name(_ url: URL) -> String {
        url.lastPathComponent.precomposedStringWithCanonicalMapping.lowercased()
    }

    private static func copyOver(_ source: URL, into destination: URL) throws {
        let fm = FileManager.default
        let keys: Set<URLResourceKey> = [.isDirectoryKey, .isRegularFileKey, .isSymbolicLinkKey]
        try fm.createDirectory(at: destination, withIntermediateDirectories: true)
        let existing = try fm.contentsOfDirectory(at: destination, includingPropertiesForKeys: [.isDirectoryKey])
        let byName = Dictionary(existing.map { (name($0), $0) }, uniquingKeysWith: { first, _ in first })
        for item in try fm.contentsOfDirectory(at: source, includingPropertiesForKeys: Array(keys), options: [.skipsHiddenFiles]) {
            let values = try item.resourceValues(forKeys: keys)
            guard values.isSymbolicLink != true else { continue }
            // Keep the mod's own spelling of a name (the game is case-insensitive).
            let target = byName[name(item)] ?? destination.appendingPathComponent(item.lastPathComponent)
            if values.isDirectory == true {
                if let old = byName[name(item)],
                   (try? old.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) != true {
                    try fm.removeItem(at: old)
                }
                try copyOver(item, into: target)
            } else if values.isRegularFile == true {
                let staging = destination.appendingPathComponent(".ironcrown-merge-\(UUID().uuidString)")
                if clonefile(item.path, staging.path, 0) != 0 {
                    try fm.copyItem(at: item, to: staging)
                }
                if fm.fileExists(atPath: target.path) {
                    _ = try fm.replaceItemAt(target, withItemAt: staging)
                } else {
                    try fm.moveItem(at: staging, to: target)
                }
            }
        }
    }

    private struct MergeError: LocalizedError {
        let errorDescription: String?
        init(_ message: String) { errorDescription = message }
    }
}

enum ModOverlay {
    static let markerFileName = ".ironcrown-overlay"

    /// Syncs `linkURL` to expose `modDir`, optionally overlaid with `updateDir`
    /// using a sparse symlink tree (update files win; untouched base files and
    /// subdirectories link directly to `modDir`). Never modifies `modDir` or
    /// `updateDir`, and never deletes an unmanaged directory lacking our marker.
    static func syncModEntry(modDir: URL, updateDir: URL?, savesDir: URL? = nil, at linkURL: URL) throws {
        let fm = FileManager.default
        try fm.createDirectory(at: linkURL.deletingLastPathComponent(), withIntermediateDirectories: true)

        if let existingDest = try? fm.destinationOfSymbolicLink(atPath: linkURL.path) {
            if updateDir == nil && existingDest == modDir.path {
                return
            }
            try fm.removeItem(at: linkURL)
        } else if fm.fileExists(atPath: linkURL.path) {
            let marker = linkURL.appendingPathComponent(markerFileName)
            let entries = (try? fm.contentsOfDirectory(atPath: linkURL.path)) ?? []
            let disposableOnly = entries.allSatisfy { name in
                let lower = name.lowercased()
                return lower == ".ds_store" || lower == "log" || lower == "script_save_tmp"
            }
            guard fm.fileExists(atPath: marker.path) || disposableOnly else {
                // Preserve unmanaged user/install directories.
                return
            }
            try fm.removeItem(at: linkURL)
        }

        guard let updateDir else {
            try fm.createSymbolicLink(atPath: linkURL.path, withDestinationPath: modDir.path)
            return
        }

        let materialized = try collectMaterializedDirs(under: updateDir)
        try fm.createDirectory(at: linkURL, withIntermediateDirectories: true)
        fm.createFile(atPath: linkURL.appendingPathComponent(markerFileName).path, contents: Data())
        try populateOverlay(
            relPath: "",
            modSubdir: modDir,
            updateSubdir: updateDir,
            destDir: linkURL,
            materializedDirs: materialized
        )
        if let savesDir {
            try fm.createDirectory(at: savesDir, withIntermediateDirectories: true)
            let savesLink = linkURL.appendingPathComponent("saves")
            if fm.fileExists(atPath: savesLink.path) || (try? fm.destinationOfSymbolicLink(atPath: savesLink.path)) != nil {
                try fm.removeItem(at: savesLink)
            }
            try fm.createSymbolicLink(atPath: savesLink.path, withDestinationPath: savesDir.path)
        }
    }

    private static let skippedUpdateTopLevelDirs: Set<String> = ["log", "replays", "saves", "script_save_tmp"]

    private static func normalizedName(_ url: URL) -> String {
        url.lastPathComponent.precomposedStringWithCanonicalMapping.lowercased()
    }

    private static func collectMaterializedDirs(under root: URL) throws -> Set<String> {
        let fm = FileManager.default
        var dirs: Set<String> = [""]
        func walk(_ dir: URL, rel: String) throws {
            let entries = try fm.contentsOfDirectory(
                at: dir,
                includingPropertiesForKeys: [.isDirectoryKey, .isRegularFileKey],
                options: []
            )
            for item in entries {
                let name = item.lastPathComponent
                if name == ".DS_Store" || name == markerFileName { continue }
                let vals = try item.resourceValues(forKeys: [.isDirectoryKey])
                let childRel = rel.isEmpty ? normalizedName(item) : "\(rel)/\(normalizedName(item))"
                if rel.isEmpty && skippedUpdateTopLevelDirs.contains(childRel) { continue }
                if vals.isDirectory == true {
                    try walk(item, rel: childRel)
                } else if !rel.isEmpty {
                    // Mark this directory and all ancestors as materialized.
                    var cur = rel
                    while !cur.isEmpty {
                        if !dirs.insert(cur).inserted { break }
                        if let slash = cur.lastIndex(of: "/") {
                            cur = String(cur[..<slash])
                        } else {
                            cur = ""
                        }
                    }
                }
            }
        }
        try walk(root, rel: "")
        return dirs
    }

    private static func populateOverlay(
        relPath: String,
        modSubdir: URL?,
        updateSubdir: URL?,
        destDir: URL,
        materializedDirs: Set<String>
    ) throws {
        let fm = FileManager.default
        let keys: [URLResourceKey] = [.isDirectoryKey]

        var modEntries: [String: URL] = [:]
        if let modSubdir, fm.fileExists(atPath: modSubdir.path) {
            for item in try fm.contentsOfDirectory(at: modSubdir, includingPropertiesForKeys: keys, options: []) {
                let name = item.lastPathComponent
                if name == ".DS_Store" || name == markerFileName { continue }
                modEntries[normalizedName(item)] = item
            }
        }

        var updateEntries: [String: URL] = [:]
        if let updateSubdir, fm.fileExists(atPath: updateSubdir.path) {
            for item in try fm.contentsOfDirectory(at: updateSubdir, includingPropertiesForKeys: keys, options: []) {
                let name = item.lastPathComponent
                if name == ".DS_Store" || name == markerFileName { continue }
                let key = normalizedName(item)
                if relPath.isEmpty && skippedUpdateTopLevelDirs.contains(key) { continue }
                updateEntries[key] = item
            }
        }

        let allKeys = Set(modEntries.keys).union(updateEntries.keys).sorted()
        for key in allKeys {
            if let updateItem = updateEntries[key] {
                let isDir = (try? updateItem.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) == true
                let childRel = relPath.isEmpty ? key : "\(relPath)/\(key)"
                let destItem = destDir.appendingPathComponent(updateItem.lastPathComponent)
                let modChild = modEntries[key].flatMap { url -> URL? in
                    let modIsDir = (try? url.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) == true
                    return modIsDir ? url : nil
                }
                if isDir && materializedDirs.contains(childRel) {
                    try fm.createDirectory(at: destItem, withIntermediateDirectories: true)
                    try populateOverlay(
                        relPath: childRel,
                        modSubdir: modChild,
                        updateSubdir: updateItem,
                        destDir: destItem,
                        materializedDirs: materializedDirs
                    )
                } else if isDir, let modChild {
                    try fm.createSymbolicLink(atPath: destItem.path, withDestinationPath: modChild.path)
                } else {
                    try fm.createSymbolicLink(atPath: destItem.path, withDestinationPath: updateItem.path)
                }
            } else if let modItem = modEntries[key] {
                let destItem = destDir.appendingPathComponent(modItem.lastPathComponent)
                try fm.createSymbolicLink(atPath: destItem.path, withDestinationPath: modItem.path)
            }
        }
    }
}
