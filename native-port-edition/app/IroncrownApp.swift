import AppKit
import SwiftUI

final class IroncrownAppDelegate: NSObject, NSApplicationDelegate {
    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApplication.shared.setActivationPolicy(.regular)
        NSApplication.shared.activate(ignoringOtherApps: true)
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
        WindowGroup("Ironcrown") {
            IroncrownView(vm: vm, updater: updater)
                .frame(minWidth: 740, minHeight: 560)
                .task {
                    await updater.checkForUpdates()
                }
        }
        .defaultSize(width: 780, height: 610)
    }
}
