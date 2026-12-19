import Foundation

enum ModInstallerError: LocalizedError {
    case innoextractNotFound
    case unsupportedInstaller(String)
    case extractionFailed(String)
    case modRootNotFound
    case cancelled

    var errorDescription: String? {
        switch self {
        case .innoextractNotFound:
            return "innoextract was not found inside Ironcrown.app or on this Mac. Re-download Ironcrown or install innoextract via Homebrew."
        case .unsupportedInstaller(let name):
            return "\"\(name)\" is not a supported Inno Setup mod installer."
        case .extractionFailed(let details):
            return "Installer extraction failed: \(details)"
        case .modRootNotFound:
            return "Extraction finished, but no Medieval II mod folder (containing data/) was found inside the installer."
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

    static func extract(
        exeURL: URL,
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

        let stagingName = ".staging-\(UUID().uuidString)"
        let stagingDir = installedRoot.appendingPathComponent(stagingName, isDirectory: true)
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

        let finalDir = installedRoot.appendingPathComponent(canonicalName, isDirectory: true)
        if fm.fileExists(atPath: finalDir.path) {
            try fm.removeItem(at: finalDir)
        }
        try fm.moveItem(at: modRoot, to: finalDir)

        try? fm.removeItem(at: stagingDir)
        cleanupStaging = false

        let receipt = InstallerReceipt(
            installerPath: exeURL.path,
            installerFileName: exeURL.lastPathComponent,
            installerFileSize: fileSize(exeURL),
            installerModifiedAt: modifiedTimestamp(exeURL),
            binCount: siblingBinCount(for: exeURL),
            extractedModDir: finalDir.path,
            extractedAt: ISO8601DateFormatter().string(from: Date())
        )
        let receiptURL = installedRoot.appendingPathComponent("\(canonicalName).receipt.json")
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
        if let receiptData = try? encoder.encode(receipt) {
            try? receiptData.write(to: receiptURL, options: .atomic)
        }

        await MainActor.run {
            onProgress(1.0, "Ready: \(canonicalName)")
        }
        return finalDir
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
