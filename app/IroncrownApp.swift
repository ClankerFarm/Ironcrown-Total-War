import AppKit
import SwiftUI

final class IroncrownAppDelegate: NSObject, NSApplicationDelegate {
    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApplication.shared.setActivationPolicy(.regular)
        NSApplication.shared.activate(ignoringOtherApps: true)
        LauncherHangWatchdog.start()
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        true
    }
}

@main
struct IroncrownApp: App {
    @NSApplicationDelegateAdaptor(IroncrownAppDelegate.self) private var delegate
    @StateObject private var vm = IroncrownViewModel()
    @StateObject private var updater = GitHubUpdater()

    var body: some Scene {
        WindowGroup(AppConstants.appName) {
            IroncrownView(vm: vm, updater: updater)
                .frame(minWidth: 760, minHeight: 580)
        }
        .defaultSize(width: 800, height: 630)
    }
}

/// Records launcher UI freezes: if the main thread does not answer for 2 s, a `sample` of this
/// process is written to <App Support>/launcher-hangs/ (at most 3 per session) and the freeze
/// length is appended to launcher-hangs/hangs.log once the UI responds again.
enum LauncherHangWatchdog {
    private static let lock = NSLock()
    private static var lastPong = Date()

    static func start() {
        let thread = Thread {
            var samples = 0
            var hangStart: Date?
            let dir = AppConstants.appSupportDir.appendingPathComponent("launcher-hangs", isDirectory: true)
            while true {
                DispatchQueue.main.async {
                    lock.lock(); lastPong = Date(); lock.unlock()
                }
                Thread.sleep(forTimeInterval: 0.5)
                lock.lock(); let silent = Date().timeIntervalSince(lastPong); lock.unlock()
                if silent > 2.0 {
                    if hangStart == nil {
                        hangStart = Date().addingTimeInterval(-silent)
                        if samples < 3 {
                            samples += 1
                            try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
                            let fmt = DateFormatter(); fmt.dateFormat = "yyyyMMdd-HHmmss"
                            let out = dir.appendingPathComponent("hang-\(fmt.string(from: Date())).txt")
                            let proc = Process()
                            proc.executableURL = URL(fileURLWithPath: "/usr/bin/sample")
                            proc.arguments = [String(ProcessInfo.processInfo.processIdentifier), "3", "-file", out.path]
                            proc.standardOutput = FileHandle.nullDevice
                            proc.standardError = FileHandle.nullDevice
                            try? proc.run()
                        }
                    }
                } else if let start = hangStart {
                    hangStart = nil
                    let line = "\(ISO8601DateFormatter().string(from: start)) UI frozen for \(String(format: "%.1f", Date().timeIntervalSince(start))) s\n"
                    try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
                    let log = dir.appendingPathComponent("hangs.log")
                    if let h = try? FileHandle(forWritingTo: log) {
                        _ = try? h.seekToEnd(); h.write(Data(line.utf8)); try? h.close()
                    } else {
                        try? line.write(to: log, atomically: true, encoding: .utf8)
                    }
                }
            }
        }
        thread.name = "ironcrown.hang-watchdog"
        thread.qualityOfService = .utility
        thread.start()
    }
}
