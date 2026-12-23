import Foundation

/// What the last launch log says about the picture-size fix. The launcher quits when the game
/// starts, so this is read the next time it opens.
enum ViewportFixReport: Equatable {
    /// The last launch did not ask for the fix, or predates it.
    case notRequested
    case applied
    /// The main fix did not match this game build; the backup is active.
    case backupOnly
    /// The library loaded but could not fix this game build.
    case failed
    /// The library never reported in.
    case notLoaded

    /// Written to the launch log header by the launcher.
    static let requestedHeader = "Viewport Fix: requested"
    /// Written by the extender (feral-extender/src/hooks_viewport.cpp); keep the two in step.
    static let statusPrefix = "[ironcrown-feral][viewport-fix] status="

    static func parse(log: String) -> ViewportFixReport {
        var requested = false
        var statuses = Set<String>()
        for line in log.split(whereSeparator: \.isNewline) {
            if line.hasPrefix(requestedHeader) {
                requested = true
            } else if let marker = line.range(of: statusPrefix) {
                statuses.insert(String(line[marker.upperBound...].prefix { $0 != " " }))
            }
        }
        guard requested else { return .notRequested }
        // Helper processes inherit the library and report "unsupported", so the best result wins.
        if statuses.contains("ok") { return .applied }
        if statuses.contains("partial") { return .backupOnly }
        return statuses.isEmpty ? .notLoaded : .failed
    }

    /// Reads the start of the launch log, where both markers are written.
    static func load(from url: URL, now: Date = Date()) -> ViewportFixReport {
        guard let handle = try? FileHandle(forReadingFrom: url) else { return .notRequested }
        defer { try? handle.close() }
        guard let data = try? handle.read(upToCount: 256 * 1024) else { return .notRequested }
        let report = parse(log: String(decoding: data, as: UTF8.self))
        if report == .notLoaded,
           let attrs = try? FileManager.default.attributesOfItem(atPath: url.path),
           let started = (attrs[.creationDate] as? Date) ?? (attrs[.modificationDate] as? Date),
           now.timeIntervalSince(started) < 20 {
            return .notRequested  // The game may still be starting.
        }
        return report
    }

    var summary: String {
        switch self {
        case .notRequested: return "not requested"
        case .applied: return "applied"
        case .backupOnly: return "backup only (main fix did not match this game build)"
        case .failed: return "FAILED (game build not recognised or patch rejected)"
        case .notLoaded: return "NOT LOADED (no report from the extender library)"
        }
    }

    var warning: String? {
        switch self {
        case .notRequested, .applied:
            return nil
        case .backupOnly:
            return "Your game version differs from the one this fix was made for, so Ironcrown used a backup fix last time. Please report it if the picture still shrinks."
        case .failed:
            return "The picture size fix didn’t work with your game version last time. Check for an Ironcrown update."
        case .notLoaded:
            return "The picture size fix didn’t load last time, so the picture may still shrink. Export the log in Advanced to report this."
        }
    }
}
