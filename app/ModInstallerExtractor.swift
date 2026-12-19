import Foundation

enum ModInstallerError: LocalizedError {
    case innoextractNotFound
    case unsupportedInstaller(String)
    case extractionFailed(String)
    case modRootNotFound
    case destinationNotWritable(String)
    case cancelled

    var errorDescription: String? {
        switch self {
        case .innoextractNotFound:
            return "innoextract was not found inside Ironcrown.app or on this Mac. Re-run ./scripts/build-local.sh or install innoextract via Homebrew."
        case .unsupportedInstaller(let name):
            return "\"\(name)\" is not a supported Inno Setup mod installer."
        case .extractionFailed(let details):
            return "Installer extraction failed: \(details)"
        case .modRootNotFound:
            return "Extraction finished, but no Medieval II mod folder (containing data/) was found inside the installer."
        case .destinationNotWritable(let path):
            return "Cannot write to \"\(path)\". Choose another folder to extract the mod into."
        case .cancelled:
            return "Mod extraction was cancelled."
        }
    }
}

struct InstallerReceipt: Codable {
    var installerPath: String
    var installerFileName: String
    var installerFileSize: UInt64
    var installerModifiedAt: TimeInterval
    var binCount: Int
    var extractedModDir: String
    var extractedAt: String
    /// Name of the sidecar file (next to the receipt) listing every file/folder the launcher extracted.
    var manifestFile: String?
}

/// Everything the launcher itself put into an extracted mod folder, relative to that folder.
struct ExtractionManifest: Codable {
    var files: [String]
    var directories: [String]
}

struct ExtractedModRecord {
    let receiptURL: URL
    let receipt: InstallerReceipt
    let manifestURL: URL
    let modDir: URL
}

struct ModUninstallResult {
    let removedFiles: Int
    let keptUserFiles: Int
    let movedToTrash: Bool
}

enum ModInstallerExtractor {
    private static let innoSignature = Data("Inno Setup Setup Data".utf8)

    static func findInnoextractBinary() -> URL? {
        let fm = FileManager.default
        var candidates: [URL] = []
        if let resURL = Bundle.main.resourceURL {
            candidates.append(
                resURL
                    .appendingPathComponent("tools", isDirectory: true)
                    .appendingPathComponent("bin", isDirectory: true)
                    .appendingPathComponent("innoextract")
            )
        }
        candidates.append(URL(fileURLWithPath: "/opt/homebrew/bin/innoextract"))
        candidates.append(URL(fileURLWithPath: "/usr/local/bin/innoextract"))
        candidates.append(URL(fileURLWithPath: "/usr/bin/innoextract"))
        return candidates.first { fm.isExecutableFile(atPath: $0.path) }
    }

    static func isInnoSetupExecutable(_ url: URL) -> Bool {
        let fm = FileManager.default
        var isDir: ObjCBool = false
        guard fm.fileExists(atPath: url.path, isDirectory: &isDir), !isDir.boolValue else {
            return false
        }
        guard url.pathExtension.lowercased() == "exe" else {
            return false
        }
        guard let handle = try? FileHandle(forReadingFrom: url) else {
            return false
        }
        defer { try? handle.close() }

        let maxScanBytes = 16 * 1024 * 1024
        let chunkSize = 1024 * 1024
        let overlap = max(0, innoSignature.count - 1)
        var scanned = 0
        var carry = Data()

        while scanned < maxScanBytes {
            guard let chunk = try? handle.read(upToCount: chunkSize), !chunk.isEmpty else {
                break
            }
            scanned += chunk.count
            var window = carry
            window.append(chunk)
            if window.range(of: innoSignature) != nil {
                return true
            }
            if window.count > overlap {
                carry = window.subdata(in: (window.count - overlap)..<window.count)
            } else {
                carry = window
            }
        }
        return false
    }

    static func detectInstaller(at url: URL) -> URL? {
        let fm = FileManager.default
        var isDir: ObjCBool = false
        guard fm.fileExists(atPath: url.path, isDirectory: &isDir) else {
            return nil
        }

        if !isDir.boolValue {
            return isInnoSetupExecutable(url) ? url : nil
        }

        if isExtractedModDirectory(url) {
            return nil
        }

        func findExeCandidates(in dir: URL) -> [URL] {
            guard let entries = try? fm.contentsOfDirectory(
                at: dir,
                includingPropertiesForKeys: [.isDirectoryKey, .fileSizeKey],
                options: [.skipsHiddenFiles]
            ) else {
                return []
            }
            return entries.filter { $0.pathExtension.lowercased() == "exe" }
        }

        var exeCandidates = findExeCandidates(in: url)
        if exeCandidates.isEmpty {
            if let subdirs = try? fm.contentsOfDirectory(
                at: url,
                includingPropertiesForKeys: [.isDirectoryKey],
                options: [.skipsHiddenFiles]
            ) {
                for sub in subdirs {
                    var subIsDir: ObjCBool = false
                    if fm.fileExists(atPath: sub.path, isDirectory: &subIsDir), subIsDir.boolValue {
                        exeCandidates.append(contentsOf: findExeCandidates(in: sub))
                    }
                }
            }
        }

        let innoMatches = exeCandidates.filter { isInnoSetupExecutable($0) }
        guard !innoMatches.isEmpty else { return nil }
        return innoMatches.max { lhs, rhs in
            fileSize(lhs) < fileSize(rhs)
        }
    }

    private static func isExtractedModDirectory(_ dir: URL) -> Bool {
        let nonPrefCfgs = ModDiscovery.discoverConfigs(in: dir.path).filter { name in
            let lower = name.lowercased()
            return lower != "medieval2.preference.cfg" && lower != "preferences.cfg" && !lower.contains("preference")
        }
        if !nonPrefCfgs.isEmpty {
            return true
        }

        let fm = FileManager.default
        let dataDir = dir.appendingPathComponent("data", isDirectory: true)
        var dataIsDir: ObjCBool = false
        guard fm.fileExists(atPath: dataDir.path, isDirectory: &dataIsDir), dataIsDir.boolValue else {
            return false
        }

        let markers = [
            "export_descr_unit.txt",
            "export_descr_buildings.txt",
            "descr_sm_factions.txt",
            "descr_strat.txt",
            "world",
            "text",
            "ui"
        ]
        return markers.contains { fm.fileExists(atPath: dataDir.appendingPathComponent($0).path) }
    }

    static func findCachedExtraction(for exeURL: URL) -> URL? {
        let fm = FileManager.default
        let modsRoot = AppConstants.installedModsDir
        guard let entries = try? fm.contentsOfDirectory(
            at: modsRoot,
            includingPropertiesForKeys: nil,
            options: [.skipsHiddenFiles]
        ) else {
            return nil
        }

        let targetName = exeURL.lastPathComponent
        let targetSize = fileSize(exeURL)
        let targetBins = siblingBinCount(for: exeURL)

        for entry in entries where entry.path.hasSuffix(".receipt.json") {
            guard let data = try? Data(contentsOf: entry),
                  let receipt = try? JSONDecoder().decode(InstallerReceipt.self, from: data) else {
                continue
            }
            guard receipt.installerFileName == targetName,
                  receipt.installerFileSize == targetSize,
                  receipt.binCount == targetBins else {
                continue
            }
            let recordedURL = URL(fileURLWithPath: receipt.extractedModDir, isDirectory: true)
            let fallbackURL = modsRoot.appendingPathComponent(recordedURL.lastPathComponent, isDirectory: true)
            for candidate in [recordedURL, fallbackURL] {
                let dataDir = candidate.appendingPathComponent("data", isDirectory: true)
                var isDataDir: ObjCBool = false
                if fm.fileExists(atPath: dataDir.path, isDirectory: &isDataDir), isDataDir.boolValue {
                    return candidate
                }
            }
        }
        return nil
    }

    /// Default extraction target: the folder the installer .exe lives in.
    /// Falls back to the launcher's own installed-mods folder when that folder is read-only.
    static func defaultDestination(for exeURL: URL) -> URL {
        let installerDir = exeURL.deletingLastPathComponent()
        if FileManager.default.isWritableFile(atPath: installerDir.path) {
            return installerDir
        }
        return AppConstants.installedModsDir
    }

    static func extract(
        exeURL: URL,
        destinationParent: URL,
        onProcessStarted: @escaping @Sendable (Process) -> Void,
        onProgress: @escaping @Sendable (Double, String) -> Void
    ) async throws -> URL {
        guard let innoextractURL = findInnoextractBinary() else {
            throw ModInstallerError.innoextractNotFound
        }
        guard isInnoSetupExecutable(exeURL) else {
            throw ModInstallerError.unsupportedInstaller(exeURL.lastPathComponent)
        }

        let fm = FileManager.default
        let installedRoot = AppConstants.installedModsDir
        try fm.createDirectory(at: installedRoot, withIntermediateDirectories: true)

        let destRoot = destinationParent.standardizedFileURL
        try? fm.createDirectory(at: destRoot, withIntermediateDirectories: true)
        guard fm.isWritableFile(atPath: destRoot.path) else {
            throw ModInstallerError.destinationNotWritable(destRoot.path)
        }

        // Stage inside the destination so the final move is a cheap same-volume rename.
        let stagingName = ".ironcrown-staging-\(UUID().uuidString)"
        let stagingDir = destRoot.appendingPathComponent(stagingName, isDirectory: true)
        try fm.createDirectory(at: stagingDir, withIntermediateDirectories: true)

        var cleanupStaging = true
        defer {
            if cleanupStaging {
                try? fm.removeItem(at: stagingDir)
            }
        }

        await MainActor.run {
            onProgress(0.01, "Preparing to unpack \(exeURL.lastPathComponent)…")
        }

        let (exitCode, tailLines) = await runInnoextract(
            binaryURL: innoextractURL,
            exeURL: exeURL,
            outputDir: stagingDir,
            onProcessStarted: onProcessStarted,
            onProgress: onProgress
        )

        if Task.isCancelled || exitCode < 0 {
            throw ModInstallerError.cancelled
        }
        if exitCode != 0 {
            let summary = tailLines.suffix(6).joined(separator: " | ")
            throw ModInstallerError.extractionFailed(summary.isEmpty ? "exit code \(exitCode)" : summary)
        }

        await MainActor.run {
            onProgress(0.96, "Locating extracted mod files…")
        }

        guard let modRoot = locateModRoot(in: stagingDir) else {
            throw ModInstallerError.modRootNotFound
        }

        let canonicalName = determineCanonicalModName(
            modRoot: modRoot,
            stagingDirName: stagingName,
            exeURL: exeURL
        )

        await MainActor.run {
            onProgress(0.98, "Finalizing \(canonicalName)…")
        }

        mergeSupplementalAppData(stagingDir: stagingDir, into: modRoot)
        performSafeCleanup(in: modRoot)

        // Never delete anything already in the user's folder: pick a free name instead.
        var finalName = canonicalName
        var finalDir = destRoot.appendingPathComponent(finalName, isDirectory: true)
        var suffix = 2
        while fm.fileExists(atPath: finalDir.path) {
            finalName = "\(canonicalName)_\(suffix)"
            finalDir = destRoot.appendingPathComponent(finalName, isDirectory: true)
            suffix += 1
        }
        try fm.moveItem(at: modRoot, to: finalDir)

        try? fm.removeItem(at: stagingDir)
        cleanupStaging = false

        // Receipts stay in the launcher's support folder (keyed by destination path) so future
        // launches find the extraction wherever it was placed and never extract again.
        // A sidecar manifest lists exactly what was extracted, so Uninstall touches nothing else.
        var pathHash: UInt64 = 5381
        for byte in finalDir.path.utf8 { pathHash = (pathHash &* 33) &+ UInt64(byte) }
        let receiptBase = "\(finalName)-\(String(pathHash, radix: 16))"
        let receiptURL = installedRoot.appendingPathComponent("\(receiptBase).receipt.json")
        let manifestName = "\(receiptBase).files.json"
        var manifestSaved = false
        if let manifestData = try? JSONEncoder().encode(buildManifest(for: finalDir)) {
            manifestSaved = (try? manifestData.write(
                to: installedRoot.appendingPathComponent(manifestName),
                options: .atomic
            )) != nil
        }
        let receipt = InstallerReceipt(
            installerPath: exeURL.path,
            installerFileName: exeURL.lastPathComponent,
            installerFileSize: fileSize(exeURL),
            installerModifiedAt: modifiedTimestamp(exeURL),
            binCount: siblingBinCount(for: exeURL),
            extractedModDir: finalDir.path,
            extractedAt: ISO8601DateFormatter().string(from: Date()),
            manifestFile: manifestSaved ? manifestName : nil
        )
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
        if let receiptData = try? encoder.encode(receipt) {
            try? receiptData.write(to: receiptURL, options: .atomic)
        }

        let readyName = finalName
        await MainActor.run {
            onProgress(1.0, "Ready: \(readyName)")
        }
        return finalDir
    }

    private static func relativeEntries(in modDir: URL) -> [(rel: String, isDir: Bool)] {
        let base = modDir.standardizedFileURL.path
        guard let enumerator = FileManager.default.enumerator(
            at: modDir,
            includingPropertiesForKeys: [.isDirectoryKey, .isSymbolicLinkKey],
            options: []
        ) else {
            return []
        }
        var out: [(String, Bool)] = []
        for case let url as URL in enumerator {
            let path = url.standardizedFileURL.path
            guard path.hasPrefix(base + "/") else { continue }
            let vals = try? url.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey])
            let isDir = vals?.isDirectory == true && vals?.isSymbolicLink != true
            out.append((String(path.dropFirst(base.count + 1)), isDir))
        }
        return out
    }

    private static func buildManifest(for modDir: URL) -> ExtractionManifest {
        let entries = relativeEntries(in: modDir)
        return ExtractionManifest(
            files: entries.filter { !$0.isDir }.map(\.rel),
            directories: entries.filter { $0.isDir }.map(\.rel)
        )
    }

    /// The launcher's record for a mod folder it extracted itself (with a file list), or nil
    /// for any folder the launcher did not extract.
    static func extractionRecord(forModDir dir: URL) -> ExtractedModRecord? {
        let fm = FileManager.default
        let installedRoot = AppConstants.installedModsDir
        let target = dir.standardizedFileURL.path
        var isDir: ObjCBool = false
        guard fm.fileExists(atPath: target, isDirectory: &isDir), isDir.boolValue,
              let entries = try? fm.contentsOfDirectory(
                at: installedRoot,
                includingPropertiesForKeys: nil,
                options: [.skipsHiddenFiles]
              ) else {
            return nil
        }
        for entry in entries where entry.path.hasSuffix(".receipt.json") {
            guard let data = try? Data(contentsOf: entry),
                  let receipt = try? JSONDecoder().decode(InstallerReceipt.self, from: data),
                  let manifestName = receipt.manifestFile else {
                continue
            }
            let recorded = URL(fileURLWithPath: receipt.extractedModDir, isDirectory: true)
            guard recorded.standardizedFileURL.path == target else { continue }
            let manifestURL = installedRoot.appendingPathComponent(manifestName)
            guard fm.fileExists(atPath: manifestURL.path) else { continue }
            return ExtractedModRecord(receiptURL: entry, receipt: receipt, manifestURL: manifestURL, modDir: recorded)
        }
        return nil
    }

    static func loadManifest(_ record: ExtractedModRecord) throws -> ExtractionManifest {
        try JSONDecoder().decode(ExtractionManifest.self, from: Data(contentsOf: record.manifestURL))
    }

    /// Removes only what the launcher extracted. If the folder holds nothing else, the whole
    /// folder goes to the Trash; otherwise the listed files are deleted and anything the user
    /// added is left in place.
    static func uninstall(_ record: ExtractedModRecord) throws -> ModUninstallResult {
        let fm = FileManager.default
        let manifest = try loadManifest(record)
        let modDir = record.modDir.standardizedFileURL
        let listedFiles = Set(manifest.files)
        let listedDirs = Set(manifest.directories)

        let current = relativeEntries(in: modDir)
        // Finder's .DS_Store files don't count as user files.
        let userFiles = current.filter {
            !$0.isDir && !listedFiles.contains($0.rel) && ($0.rel as NSString).lastPathComponent != ".DS_Store"
        }
        let userDirs = current.filter { $0.isDir && !listedDirs.contains($0.rel) }

        var removed = 0
        var trashed = false
        if userFiles.isEmpty && userDirs.isEmpty {
            removed = current.filter { !$0.isDir && listedFiles.contains($0.rel) }.count
            do {
                try fm.trashItem(at: modDir, resultingItemURL: nil)
                trashed = true
            } catch {
                try fm.removeItem(at: modDir)
            }
        } else {
            for rel in manifest.files {
                let url = modDir.appendingPathComponent(rel)
                guard (try? fm.attributesOfItem(atPath: url.path)) != nil else { continue }
                if (try? fm.removeItem(at: url)) != nil { removed += 1 }
            }
            // Remove now-empty folders the launcher created, deepest first; then the root if empty.
            for rel in manifest.directories.sorted(by: { $0.count > $1.count }) {
                let url = modDir.appendingPathComponent(rel, isDirectory: true)
                if let contents = try? fm.contentsOfDirectory(atPath: url.path),
                   contents.allSatisfy({ $0 == ".DS_Store" }) {
                    try? fm.removeItem(at: url)
                }
            }
            if let contents = try? fm.contentsOfDirectory(atPath: modDir.path),
               contents.allSatisfy({ $0 == ".DS_Store" }) {
                try? fm.removeItem(at: modDir)
            }
        }

        try? fm.removeItem(at: record.manifestURL)
        try? fm.removeItem(at: record.receiptURL)
        return ModUninstallResult(removedFiles: removed, keptUserFiles: userFiles.count, movedToTrash: trashed)
    }

    private final class OutputCollector: @unchecked Sendable {
        private let lock = NSLock()
        private var buffer = ""
        private var recentLines: [String] = []
        private var lastPercent: Double = 0

        func consume(_ chunk: String) -> (Double, String)? {
            lock.lock()
            defer { lock.unlock() }

            buffer.append(chunk)
            let normalized = buffer.replacingOccurrences(of: "\r\n", with: "\n").replacingOccurrences(of: "\r", with: "\n")
            var parts = normalized.components(separatedBy: "\n")
            buffer = parts.popLast() ?? ""

            var latestUpdate: (Double, String)?
            for raw in parts {
                let line = raw.trimmingCharacters(in: .whitespacesAndNewlines)
                guard !line.isEmpty else { continue }
                recentLines.append(line)
                if recentLines.count > 40 {
                    recentLines.removeFirst(recentLines.count - 40)
                }
                if let pct = parsePercent(in: line) {
                    lastPercent = max(lastPercent, min(100.0, pct))
                    let scaled = min(0.95, (lastPercent / 100.0) * 0.95)
                    latestUpdate = (scaled, String(format: "Extracting mod files… %.0f%%", lastPercent))
                } else if line.hasPrefix("Opening ") {
                    let name = line.replacingOccurrences(of: "Opening ", with: "").trimmingCharacters(in: CharacterSet(charactersIn: "\""))
                    let fileName = URL(fileURLWithPath: name).lastPathComponent
                    latestUpdate = (max(0.02, (lastPercent / 100.0) * 0.95), "Unpacking \(fileName)…")
                }
            }
            return latestUpdate
        }

        func tail() -> [String] {
            lock.lock()
            defer { lock.unlock() }
            return recentLines
        }

        private func parsePercent(in line: String) -> Double? {
            guard let pctRange = line.range(of: "%") else { return nil }
            let prefix = line[..<pctRange.lowerBound]
            var digits = ""
            for ch in prefix.reversed() {
                if ch.isNumber || ch == "." {
                    digits.insert(ch, at: digits.startIndex)
                } else {
                    break
                }
            }
            return Double(digits)
        }
    }

    private static func runInnoextract(
        binaryURL: URL,
        exeURL: URL,
        outputDir: URL,
        onProcessStarted: @escaping @Sendable (Process) -> Void,
        onProgress: @escaping @Sendable (Double, String) -> Void
    ) async -> (Int32, [String]) {
        await withCheckedContinuation { continuation in
            let proc = Process()
            proc.executableURL = binaryURL
            proc.arguments = [
                "--exclude-temp",
                "--progress=1",
                "--color=0",
                "--output-dir", outputDir.path,
                exeURL.path
            ]

            let pipe = Pipe()
            proc.standardOutput = pipe
            proc.standardError = pipe
            let collector = OutputCollector()

            pipe.fileHandleForReading.readabilityHandler = { handle in
                let data = handle.availableData
                guard !data.isEmpty else { return }
                let text = String(data: data, encoding: .utf8) ?? String(data: data, encoding: .isoLatin1) ?? ""
                if let (pct, msg) = collector.consume(text) {
                    Task { @MainActor in
                        onProgress(pct, msg)
                    }
                }
            }

            proc.terminationHandler = { process in
                pipe.fileHandleForReading.readabilityHandler = nil
                let remaining = pipe.fileHandleForReading.readDataToEndOfFile()
                if !remaining.isEmpty {
                    let text = String(data: remaining, encoding: .utf8) ?? String(data: remaining, encoding: .isoLatin1) ?? ""
                    _ = collector.consume(text + "\n")
                }
                let code: Int32 = (process.terminationReason == .uncaughtSignal) ? -1 : process.terminationStatus
                continuation.resume(returning: (code, collector.tail()))
            }

            do {
                try proc.run()
                onProcessStarted(proc)
            } catch {
                pipe.fileHandleForReading.readabilityHandler = nil
                continuation.resume(returning: (1, [error.localizedDescription]))
            }
        }
    }

    private static func locateModRoot(in stagingDir: URL) -> URL? {
        let fm = FileManager.default
        var candidates: [URL] = []

        func hasDataDir(_ dir: URL) -> Bool {
            var isDir: ObjCBool = false
            return fm.fileExists(atPath: dir.appendingPathComponent("data", isDirectory: true).path, isDirectory: &isDir) && isDir.boolValue
        }

        func subdirs(of dir: URL) -> [URL] {
            guard let items = try? fm.contentsOfDirectory(
                at: dir,
                includingPropertiesForKeys: [.isDirectoryKey],
                options: [.skipsHiddenFiles]
            ) else {
                return []
            }
            return items.filter { item in
                var isDir: ObjCBool = false
                return fm.fileExists(atPath: item.path, isDirectory: &isDir) && isDir.boolValue
            }
        }

        let appDir = stagingDir.appendingPathComponent("app", isDirectory: true)
        let appModsDir = appDir.appendingPathComponent("mods", isDirectory: true)
        for sub in subdirs(of: appModsDir) where hasDataDir(sub) {
            candidates.append(sub)
        }
        for sub in subdirs(of: appDir) where hasDataDir(sub) {
            candidates.append(sub)
        }
        if hasDataDir(appDir) {
            candidates.append(appDir)
        }

        // General BFS up to depth 3
        if candidates.isEmpty {
            var queue: [(URL, Int)] = [(stagingDir, 0)]
            while !queue.isEmpty {
                let (cur, depth) = queue.removeFirst()
                if cur != stagingDir && hasDataDir(cur) {
                    candidates.append(cur)
                }
                if depth < 3 {
                    for sub in subdirs(of: cur) {
                        queue.append((sub, depth + 1))
                    }
                }
            }
        }

        guard !candidates.isEmpty else { return nil }

        return candidates.max { lhs, rhs in
            scoreModRoot(lhs) < scoreModRoot(rhs)
        }
    }

    private static func scoreModRoot(_ dir: URL) -> Int {
        let fm = FileManager.default
        var score = 1
        if !ModDiscovery.discoverConfigs(in: dir.path).isEmpty {
            score += 10
        }
        if fm.fileExists(atPath: dir.appendingPathComponent("data/export_descr_unit.txt").path) {
            score += 5
        }
        if dir.deletingLastPathComponent().lastPathComponent.lowercased() == "mods" {
            score += 3
        }
        return score
    }

    private static func determineCanonicalModName(modRoot: URL, stagingDirName: String, exeURL: URL) -> String {
        let configs = ModDiscovery.discoverConfigs(in: modRoot.path)
        for cfg in configs {
            if let declared = ModDiscovery.declaredModFolderName(in: modRoot.path, cfgFile: cfg) {
                return sanitizeFolderName(declared)
            }
        }
        let folderName = modRoot.lastPathComponent
        if folderName.lowercased() != "app" && folderName != stagingDirName && !folderName.isEmpty {
            return sanitizeFolderName(folderName)
        }
        let stem = exeURL.deletingPathExtension().lastPathComponent
        return sanitizeFolderName(stem)
    }

    private static func sanitizeFolderName(_ raw: String) -> String {
        let trimmed = raw.trimmingCharacters(in: .whitespacesAndNewlines)
        let underscored = trimmed.replacingOccurrences(of: " ", with: "_")
        let cleaned = underscored.replacingOccurrences(of: "/", with: "_")
        return cleaned.isEmpty ? "ExtractedMod" : cleaned
    }

    private static func mergeSupplementalAppData(stagingDir: URL, into modRoot: URL) {
        let fm = FileManager.default
        let appDir = stagingDir.appendingPathComponent("app", isDirectory: true)
        let appDataDir = appDir.appendingPathComponent("data", isDirectory: true)
        var isAppDataDir: ObjCBool = false
        guard fm.fileExists(atPath: appDataDir.path, isDirectory: &isAppDataDir), isAppDataDir.boolValue else {
            return
        }
        guard modRoot.standardizedFileURL != appDir.standardizedFileURL else {
            return
        }
        let destDataDir = modRoot.appendingPathComponent("data", isDirectory: true)
        guard let enumerator = fm.enumerator(
            at: appDataDir,
            includingPropertiesForKeys: [.isRegularFileKey],
            options: [.skipsHiddenFiles]
        ) else {
            return
        }
        let srcBasePath = appDataDir.standardizedFileURL.path
        for case let srcURL as URL in enumerator {
            guard let vals = try? srcURL.resourceValues(forKeys: [.isRegularFileKey]),
                  vals.isRegularFile == true else {
                continue
            }
            let srcPath = srcURL.standardizedFileURL.path
            guard srcPath.hasPrefix(srcBasePath + "/") else { continue }
            let relPath = String(srcPath.dropFirst(srcBasePath.count + 1))
            let destURL = destDataDir.appendingPathComponent(relPath)
            if !fm.fileExists(atPath: destURL.path) {
                try? fm.createDirectory(at: destURL.deletingLastPathComponent(), withIntermediateDirectories: true)
                try? fm.copyItem(at: srcURL, to: destURL)
            }
        }
    }

    private static func performSafeCleanup(in modRoot: URL) {
        let fm = FileManager.default
        let staleMapRwm = modRoot.appendingPathComponent("data/world/maps/base/map.rwm")
        if fm.fileExists(atPath: staleMapRwm.path) {
            try? fm.removeItem(at: staleMapRwm)
        }
    }

    private static func fileSize(_ url: URL) -> UInt64 {
        let attrs = try? FileManager.default.attributesOfItem(atPath: url.path)
        return (attrs?[.size] as? NSNumber)?.uint64Value ?? 0
    }

    private static func modifiedTimestamp(_ url: URL) -> TimeInterval {
        let attrs = try? FileManager.default.attributesOfItem(atPath: url.path)
        return (attrs?[.modificationDate] as? Date)?.timeIntervalSince1970 ?? 0
    }

    private static func siblingBinCount(for exeURL: URL) -> Int {
        let dir = exeURL.deletingLastPathComponent()
        guard let items = try? FileManager.default.contentsOfDirectory(
            at: dir,
            includingPropertiesForKeys: nil,
            options: [.skipsHiddenFiles]
        ) else {
            return 0
        }
        return items.filter { $0.pathExtension.lowercased() == "bin" }.count
    }
}
