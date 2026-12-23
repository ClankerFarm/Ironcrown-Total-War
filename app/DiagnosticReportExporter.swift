import Foundation

enum DiagnosticReportExporter {
    static func exportReport(
        bundledVersion: String,
        extenderDylibURL: URL?,
        settings: LauncherSettings,
        validation: FeralInstallValidation,
        activeGameDir: String = "",
        activeModDir: String = "",
        activeModCfg: String = ""
    ) throws -> URL {
        let fm = FileManager.default
        let dir = AppConstants.diagnosticsDir
        try fm.createDirectory(at: dir, withIntermediateDirectories: true)

        let now = Date()
        let fileFormatter = DateFormatter()
        fileFormatter.locale = Locale(identifier: "en_US_POSIX")
        fileFormatter.timeZone = TimeZone(secondsFromGMT: 0)
        fileFormatter.dateFormat = "yyyyMMdd-HHmmss"
        let fileName = "ironcrown-feral-diagnostic-\(fileFormatter.string(from: now)).log"
        let outputURL = dir.appendingPathComponent(fileName)

        let lastLaunch = LastLaunchContext.load()
        let resolvedGameDir = firstNonEmpty(activeGameDir, lastLaunch?.gameDir ?? "", validation.resolvedInstallDir)
        let resolvedModDir = firstNonEmpty(
            activeModDir,
            lastLaunch?.modDir ?? "",
            settings.launchMode == .mod ? (settings.customModDir ?? "") : ""
        )
        let resolvedModCfg = firstNonEmpty(
            activeModCfg,
            lastLaunch?.modCfg ?? "",
            settings.launchMode == .mod ? (settings.customModCfg ?? "") : ""
        )

        let crashesDir = AppConstants.crashesDir
        let macDiagnosticDir = fm.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/Logs/DiagnosticReports", isDirectory: true)
        let latestLaunchURL = AppConstants.latestLaunchLogURL

        let crashFiles = sortedFiles(in: crashesDir)
        let macCrashFiles = sortedFiles(in: macDiagnosticDir) { url in
            let lower = url.lastPathComponent.lowercased()
            let matchesApp = lower.contains("medieval ii")
                || lower.contains("medieval2")
                || lower.contains("feral")
                || lower.contains("ironcrown")
            return matchesApp && (lower.hasSuffix(".ips") || lower.hasSuffix(".crash"))
        }

        var out: [String] = []
        func section(_ title: String) {
            out.append("")
            out.append("================================================================================")
            out.append("## \(title)")
            out.append("================================================================================")
        }

        out.append("================================================================================")
        out.append("# IRONCROWN FERAL DIAGNOSTIC REPORT (AI TRIAGE READY)")
        out.append("================================================================================")
        out.append("Generated (UTC):        \(isoTimestamp(now))")
        out.append("Launcher Version:       \(bundledVersion) (\(AppConstants.bundleIdentifier))")
        out.append("Feral Game Version:     \(validation.feralVersion ?? "unknown") (\(validation.bundleIdentifier ?? "unknown"))")
        out.append("Extender Dylib:         \(extenderDylibURL.map { fm.fileExists(atPath: $0.path) ? $0.path : "missing (\($0.path))" } ?? "not found")")
        let plan = EffectiveLaunchPlan.resolve(
            settings.makeLaunchInput(
                hasActiveMod: settings.launchMode == .mod && !resolvedModDir.isEmpty,
                modCompatibility: nil
            )
        )
        out.append("M2EX Mode:              \(plan.m2exMode ? "ON" : "off")")
        out.append("Resolved Launch Mode:   \(plan.resolvedMode.rawValue)")
        out.append("Active Extras:          \(plan.activeExtras.isEmpty ? "(none)" : plan.activeExtras.map(\.rawValue).joined(separator: ", "))")
        out.append("Viewport Fix (Now):     \(settings.viewportFix ? "ENABLED" : "disabled")")
        out.append("Viewport Fix (Launch):  \(ViewportFixReport.load(from: latestLaunchURL, now: now).summary)")
        out.append("Full Diag Log (Now):    \(settings.diagnosticLogging ? "ENABLED" : "disabled")")
        if let lastLaunch {
            out.append("Full Diag Log (Launch): \(lastLaunch.diagnosticLogging ? "ENABLED" : "disabled") at \(lastLaunch.launchedAt)")
        } else {
            out.append("Full Diag Log (Launch): unknown (no last-launch-context.json yet)")
        }

        section("1. AI QUICK TRIAGE SUMMARY")
        out.append("Extender Crash Logs (crashes/): \(crashFiles.count)")
        if let newestCrash = crashFiles.first {
            out.append("  Newest crash: \(newestCrash.lastPathComponent) (\(modifiedString(newestCrash)))")
            let crashText = readTextLossy(newestCrash, maxBytes: 64 * 1024) ?? ""
            let highlights = extractCrashHighlights(crashText)
            if highlights.isEmpty {
                out.append("  (No FATAL/signal marker lines extracted; see full crash section below.)")
            } else {
                for line in highlights {
                    out.append("  > \(line)")
                }
            }
        }

        out.append("macOS DiagnosticReports (.ips): \(macCrashFiles.count)")
        if let newestMac = macCrashFiles.first {
            out.append("  Newest .ips/.crash: \(newestMac.lastPathComponent) (\(modifiedString(newestMac)))")
        }

        if fm.fileExists(atPath: latestLaunchURL.path) {
            let launchText = readTextLossy(latestLaunchURL, maxBytes: 1024 * 1024) ?? ""
            let matches = extractLaunchErrorLines(launchText, limit: 40)
            out.append("latest-launch.log:              present (\(fileSizeString(latestLaunchURL)), modified \(modifiedString(latestLaunchURL)))")
            out.append("  Error/Fatal marker lines: \(matches.totalCount)\(matches.totalCount > 40 ? " (showing last 40)" : "")")
            for item in matches.lines {
                out.append("  L\(item.lineNumber): \(item.text)")
            }
        } else {
            out.append("latest-launch.log:              missing")
        }

        if resolvedGameDir.isEmpty {
            out.append("Active Feral Install:           not configured")
        } else {
            let val = FeralInstallValidation.validate(selectedPath: resolvedGameDir)
            out.append("Active Feral Install:           \(val.resolvedInstallDir)")
            out.append("  Components: .app=\(okStr(val.hasAppBundle)) binary=\(okStr(val.hasExecutable)) Medieval2Data=\(okStr(val.hasDataDir)) Metal=\(okStr(val.hasMetalLib))")
        }

        section("2. SYSTEM & ENVIRONMENT")
        let physGB = Double(ProcessInfo.processInfo.physicalMemory) / 1_073_741_824.0
        out.append("macOS Version:      \(ProcessInfo.processInfo.operatingSystemVersionString)")
        out.append(String(format: "Memory / Cores:     %.1f GB RAM, %d logical cores", physGB, ProcessInfo.processInfo.processorCount))
        out.append("Hardware Model:     \(runQuickCommand("/usr/sbin/sysctl", ["-n", "hw.model"]) ?? "unavailable")")
        out.append("CPU Brand:          \(runQuickCommand("/usr/sbin/sysctl", ["-n", "machdep.cpu.brand_string"]) ?? "unavailable")")
        out.append("Kernel (uname -a):  \(runQuickCommand("/usr/bin/uname", ["-a"]) ?? "unavailable")")
        out.append("innoextract binary: \(ModInstallerExtractor.findInnoextractBinary()?.path ?? "not found")")

        section("3. SETTINGS, LAUNCH CONTEXT & MOD CONFIGURATION")
        appendFileBlock(&out, title: "last-launch-context.json", url: AppConstants.lastLaunchContextURL, maxBytes: 32 * 1024)
        appendFileBlock(&out, title: "launcher-settings.json", url: AppConstants.launcherSettingsURL, maxBytes: 32 * 1024)

        out.append("--- Active Mod Configuration ---")
        out.append("activeModDir: \(resolvedModDir.isEmpty ? "(none)" : resolvedModDir)")
        out.append("activeModCfg: \(resolvedModCfg.isEmpty ? "(none)" : resolvedModCfg)")
        if !resolvedModDir.isEmpty && !resolvedModCfg.isEmpty {
            let cfgURL = URL(fileURLWithPath: resolvedModDir).appendingPathComponent(resolvedModCfg)
            appendFileBlock(&out, title: "Active mod .cfg (\(cfgURL.path))", url: cfgURL, maxBytes: 16 * 1024)
        }
        if let translatedCfgPath = lastLaunch?.translatedCfgPath, !translatedCfgPath.isEmpty {
            let translatedURL = URL(fileURLWithPath: translatedCfgPath)
            appendFileBlock(&out, title: "Translated Feral .cfg (\(translatedURL.path))", url: translatedURL, maxBytes: 16 * 1024)
        }
        appendFileBlock(
            &out,
            title: "ironcrown-vfs-config.xml (\(AppConstants.feralVFSOverrideURL.path))",
            url: AppConstants.feralVFSOverrideURL,
            maxBytes: 16 * 1024
        )
        appendFileBlock(
            &out,
            title: "Feral Preferences Data (\(AppConstants.feralPreferencesDataURL.path))",
            url: AppConstants.feralPreferencesDataURL,
            maxBytes: 16 * 1024
        )

        let receipts = sortedFiles(in: AppConstants.installedModsDir) { $0.path.hasSuffix(".receipt.json") }
        out.append("--- Extracted Mod Receipts (installed-mods/*.receipt.json): \(receipts.count) ---")
        for r in receipts.prefix(10) {
            appendFileBlock(&out, title: r.lastPathComponent, url: r, maxBytes: 8 * 1024)
        }

        out.append("--- Staged Mods (\(AppConstants.stagedModsDir.path)) ---")
        out.append(contentsOf: listDirectorySummary(AppConstants.stagedModsDir))

        out.append("--- Application Support Inventory (\(AppConstants.appSupportDir.path)) ---")
        out.append(contentsOf: listDirectorySummary(AppConstants.appSupportDir))

        section("4. EXTENDER CRASH REPORTS (crashes/)")
        if crashFiles.isEmpty {
            out.append("(none)")
        } else {
            for url in crashFiles.prefix(3) {
                appendFileBlock(&out, title: "\(url.lastPathComponent) (\(modifiedString(url)), \(fileSizeString(url)))", url: url, maxBytes: 64 * 1024)
            }
        }

        section("5. MACOS DIAGNOSTIC REPORTS (~/Library/Logs/DiagnosticReports)")
        if macCrashFiles.isEmpty {
            out.append("(no matching Medieval II / Feral / Ironcrown .ips or .crash reports found)")
        } else {
            for url in macCrashFiles.prefix(2) {
                appendFileBlock(&out, title: "\(url.lastPathComponent) (\(modifiedString(url)), \(fileSizeString(url)))", url: url, maxBytes: 64 * 1024)
            }
        }

        section("6. LATEST LAUNCH LOG (latest-launch.log)")
        if fm.fileExists(atPath: latestLaunchURL.path) {
            out.append(readHeadAndTail(latestLaunchURL, fullLimit: 512 * 1024, headBytes: 64 * 1024, tailBytes: 384 * 1024))
        } else {
            out.append("(missing)")
        }

        section("7. FERAL & MOD GAME LOGS")
        let gameLogs = collectGameLogFiles(
            activeGameDir: resolvedGameDir,
            activeModDir: resolvedModDir,
            stagedModPath: lastLaunch?.stagedModPath
        )
        if gameLogs.isEmpty {
            out.append("(no Feral or mod game logs found)")
        } else {
            for url in gameLogs.prefix(6) {
                let tailText = readTail(url, maxBytes: 128 * 1024)
                out.append("--- \(url.path) (\(modifiedString(url)), \(fileSizeString(url))) ---")
                out.append(tailText)
            }
        }

        let reportText = out.joined(separator: "\n") + "\n"
        try reportText.write(to: outputURL, atomically: true, encoding: .utf8)
        return outputURL
    }

    // MARK: - Helpers

    private static func firstNonEmpty(_ candidates: String...) -> String {
        for c in candidates {
            let trimmed = c.trimmingCharacters(in: .whitespacesAndNewlines)
            if !trimmed.isEmpty { return trimmed }
        }
        return ""
    }

    private static func okStr(_ flag: Bool) -> String {
        flag ? "OK" : "MISSING"
    }

    private static func isoTimestamp(_ date: Date) -> String {
        let fmt = ISO8601DateFormatter()
        fmt.formatOptions = [.withInternetDateTime]
        return fmt.string(from: date)
    }

    private static func modifiedString(_ url: URL) -> String {
        guard let vals = try? url.resourceValues(forKeys: [.contentModificationDateKey]),
              let date = vals.contentModificationDate else {
            return "unknown"
        }
        return isoTimestamp(date)
    }

    private static func fileSizeString(_ url: URL) -> String {
        guard let vals = try? url.resourceValues(forKeys: [.fileSizeKey]),
              let size = vals.fileSize else {
            return "? bytes"
        }
        if size >= 1024 * 1024 {
            return String(format: "%.2f MB", Double(size) / 1_048_576.0)
        }
        if size >= 1024 {
            return String(format: "%.1f KB", Double(size) / 1024.0)
        }
        return "\(size) B"
    }

    private static func sortedFiles(in dir: URL, filter: ((URL) -> Bool)? = nil) -> [URL] {
        let fm = FileManager.default
        guard let items = try? fm.contentsOfDirectory(
            at: dir,
            includingPropertiesForKeys: [.isRegularFileKey, .contentModificationDateKey],
            options: [.skipsHiddenFiles]
        ) else {
            return []
        }
        return items.filter { url in
            let isFile = (try? url.resourceValues(forKeys: [.isRegularFileKey]).isRegularFile) ?? false
            guard isFile else { return false }
            return filter?(url) ?? true
        }.sorted { lhs, rhs in
            let ld = (try? lhs.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast
            let rd = (try? rhs.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast
            return ld > rd
        }
    }

    private static func listDirectorySummary(_ dir: URL) -> [String] {
        let fm = FileManager.default
        guard let items = try? fm.contentsOfDirectory(
            at: dir,
            includingPropertiesForKeys: [.isDirectoryKey, .fileSizeKey, .contentModificationDateKey],
            options: [.skipsHiddenFiles]
        ) else {
            return ["  (not present)"]
        }
        if items.isEmpty { return ["  (empty)"] }
        return items.sorted(by: { $0.lastPathComponent < $1.lastPathComponent }).map { url in
            let vals = try? url.resourceValues(forKeys: [.isDirectoryKey, .fileSizeKey, .contentModificationDateKey])
            let isDir = vals?.isDirectory ?? false
            let kind = isDir ? "dir " : "file"
            let size = isDir ? "-" : fileSizeString(url)
            let mod = modifiedString(url)
            return "  [\(kind)] \(url.lastPathComponent) (\(size), \(mod))"
        }
    }

    private static func collectGameLogFiles(
        activeGameDir: String,
        activeModDir: String,
        stagedModPath: String? = nil
    ) -> [URL] {
        let fm = FileManager.default
        var candidateDirs: [URL] = []

        let feralSupport = AppConstants.feralAppSupportDir
        candidateDirs.append(feralSupport.appendingPathComponent("VFS/Local/logs", isDirectory: true))
        candidateDirs.append(feralSupport.appendingPathComponent("VFS/Local/persistent_logs", isDirectory: true))
        candidateDirs.append(feralSupport.appendingPathComponent("logs", isDirectory: true))

        if let stagedModPath, !stagedModPath.isEmpty {
            let stageURL = URL(fileURLWithPath: stagedModPath, isDirectory: true)
            candidateDirs.append(stageURL.appendingPathComponent("logs", isDirectory: true))
            candidateDirs.append(stageURL.appendingPathComponent("log", isDirectory: true))
        }

        if !activeModDir.isEmpty {
            let modFolder = URL(fileURLWithPath: activeModDir).lastPathComponent
            candidateDirs.append(
                AppConstants.stagedModsDir
                    .appendingPathComponent(modFolder, isDirectory: true)
                    .appendingPathComponent("logs", isDirectory: true)
            )
            candidateDirs.append(
                AppConstants.stagedModsDir
                    .appendingPathComponent(modFolder, isDirectory: true)
                    .appendingPathComponent("log", isDirectory: true)
            )
            candidateDirs.append(URL(fileURLWithPath: activeModDir).appendingPathComponent("logs", isDirectory: true))
            candidateDirs.append(URL(fileURLWithPath: activeModDir).appendingPathComponent("log", isDirectory: true))
        }
        if !activeGameDir.isEmpty {
            candidateDirs.append(
                URL(fileURLWithPath: activeGameDir)
                    .appendingPathComponent("Medieval2Data/logs", isDirectory: true)
            )
        }

        var seenDirs = Set<String>()
        var seenFiles = Set<String>()
        var found: [URL] = []
        for dir in candidateDirs {
            let canonDir = dir.resolvingSymlinksInPath().path
            guard seenDirs.insert(canonDir).inserted, fm.fileExists(atPath: canonDir) else { continue }
            for file in sortedFiles(in: dir) {
                let ext = file.pathExtension.lowercased()
                guard ext == "txt" || ext == "log" else { continue }
                let canonFile = file.resolvingSymlinksInPath().path
                if seenFiles.insert(canonFile).inserted {
                    found.append(file)
                }
            }
        }
        return found.sorted { lhs, rhs in
            let lhsSys = lhs.lastPathComponent.lowercased() == "system.log.txt"
            let rhsSys = rhs.lastPathComponent.lowercased() == "system.log.txt"
            if lhsSys != rhsSys { return lhsSys }
            let ld = (try? lhs.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast
            let rd = (try? rhs.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast
            return ld > rd
        }
    }

    private static func appendFileBlock(_ out: inout [String], title: String, url: URL, maxBytes: Int) {
        out.append("--- \(title) ---")
        if !FileManager.default.fileExists(atPath: url.path) {
            out.append("(not present)")
            return
        }
        if let text = readTextLossy(url, maxBytes: maxBytes) {
            let trimmed = text.trimmingCharacters(in: .newlines)
            out.append(trimmed.isEmpty ? "(empty)" : trimmed)
        } else {
            out.append("(unreadable)")
        }
    }

    private static func readTextLossy(_ url: URL, maxBytes: Int) -> String? {
        guard let handle = try? FileHandle(forReadingFrom: url) else { return nil }
        defer { try? handle.close() }
        guard let data = try? handle.read(upToCount: maxBytes) else { return nil }
        return String(data: data, encoding: .utf8) ?? String(decoding: data, as: UTF8.self)
    }

    private static func readTail(_ url: URL, maxBytes: Int) -> String {
        guard let handle = try? FileHandle(forReadingFrom: url) else { return "(unreadable)" }
        defer { try? handle.close() }
        let total = (try? handle.seekToEnd()) ?? 0
        if total == 0 { return "(empty)" }
        let limit = UInt64(maxBytes)
        if total <= limit {
            try? handle.seek(toOffset: 0)
            let data = (try? handle.readToEnd()) ?? Data()
            return String(data: data, encoding: .utf8) ?? String(decoding: data, as: UTF8.self)
        }
        try? handle.seek(toOffset: total - limit)
        let data = (try? handle.readToEnd()) ?? Data()
        let text = String(data: data, encoding: .utf8) ?? String(decoding: data, as: UTF8.self)
        return "[... truncated \(total - limit) leading bytes of \(total) total bytes ...]\n" + text
    }

    private static func readHeadAndTail(_ url: URL, fullLimit: Int, headBytes: Int, tailBytes: Int) -> String {
        guard let handle = try? FileHandle(forReadingFrom: url) else { return "(unreadable)" }
        defer { try? handle.close() }
        let total = (try? handle.seekToEnd()) ?? 0
        if total == 0 { return "(empty)" }
        if total <= UInt64(fullLimit) {
            try? handle.seek(toOffset: 0)
            let data = (try? handle.readToEnd()) ?? Data()
            return String(data: data, encoding: .utf8) ?? String(decoding: data, as: UTF8.self)
        }
        try? handle.seek(toOffset: 0)
        let headData = (try? handle.read(upToCount: headBytes)) ?? Data()
        let tailOffset = total > UInt64(tailBytes) ? (total - UInt64(tailBytes)) : 0
        try? handle.seek(toOffset: tailOffset)
        let tailData = (try? handle.readToEnd()) ?? Data()
        let head = String(data: headData, encoding: .utf8) ?? String(decoding: headData, as: UTF8.self)
        let tail = String(data: tailData, encoding: .utf8) ?? String(decoding: tailData, as: UTF8.self)
        let skipped = total - UInt64(headData.count) - UInt64(tailData.count)
        return head
            + "\n\n[... skipped \(skipped) middle bytes of \(total) total bytes ...]\n\n"
            + tail
    }

    private static func extractCrashHighlights(_ text: String) -> [String] {
        var matches: [String] = []
        for raw in text.components(separatedBy: .newlines) {
            let line = raw.trimmingCharacters(in: .whitespaces)
            if line.hasPrefix("FATAL:")
                || line.contains("SIGSEGV")
                || line.contains("SIGBUS")
                || line.contains("SIGABRT")
                || line.contains("unslid")
                || line.hasPrefix("Exception") {
                matches.append(line)
                if matches.count >= 12 { break }
            }
        }
        return matches
    }

    private static func extractLaunchErrorLines(
        _ text: String,
        limit: Int
    ) -> (totalCount: Int, lines: [(lineNumber: Int, text: String)]) {
        let needles = [
            "fatal:",
            "error",
            "failed",
            "exception",
            "err:",
            "abort",
            "sigsegv",
            "sigbus",
            "sigabrt",
            "missing",
            "not found"
        ]
        var all: [(lineNumber: Int, text: String)] = []
        let split = text.components(separatedBy: .newlines)
        for (idx, raw) in split.enumerated() {
            let trimmed = raw.trimmingCharacters(in: .whitespaces)
            guard !trimmed.isEmpty else { continue }
            let lower = trimmed.lowercased()
            if needles.contains(where: { lower.contains($0) }) {
                all.append((idx + 1, String(trimmed.prefix(240))))
            }
        }
        let slice = all.suffix(limit)
        return (all.count, Array(slice))
    }

    private static func runQuickCommand(_ executable: String, _ args: [String]) -> String? {
        guard FileManager.default.isExecutableFile(atPath: executable) else { return nil }
        let proc = Process()
        proc.executableURL = URL(fileURLWithPath: executable)
        proc.arguments = args
        let pipe = Pipe()
        proc.standardOutput = pipe
        proc.standardError = pipe
        do {
            try proc.run()
        } catch {
            return nil
        }
        let timer = DispatchSource.makeTimerSource(queue: DispatchQueue.global(qos: .utility))
        timer.schedule(deadline: .now() + 2.0)
        timer.setEventHandler {
            if proc.isRunning { proc.terminate() }
        }
        timer.resume()
        let data = pipe.fileHandleForReading.readDataToEndOfFile()
        proc.waitUntilExit()
        timer.cancel()
        guard proc.terminationStatus == 0 else { return nil }
        let text = String(data: data, encoding: .utf8)?.trimmingCharacters(in: .whitespacesAndNewlines)
        return (text?.isEmpty == false) ? text : nil
    }
}
