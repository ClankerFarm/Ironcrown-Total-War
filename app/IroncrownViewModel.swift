import AppKit
import Foundation

@MainActor
final class IroncrownViewModel: ObservableObject {
    @Published var settings: LauncherSettings {
        didSet {
            settings.save()
            refreshModCompatibility()
        }
    }
    @Published var manifest: BuildManifest?
    @Published var activeModCompatibility: ModCompatibilityReport?
    @Published var pendingExtendedModeConfirmation: Bool = false
    @Published var isRunning: Bool = false
    @Published var launchError: String?

    // Engine setup & build state
    @Published var gameInputPath: String {
        didSet {
            UserDefaults.standard.set(gameInputPath, forKey: "ironcrown.gameInputPath")
            validation = GameInstallValidation.validate(selectedPath: gameInputPath)
        }
    }
    @Published var modDirPath: String {
        didSet {
            UserDefaults.standard.set(modDirPath, forKey: "ironcrown.modDirPath")
            refreshModConfigs()
        }
    }
    @Published var availableConfigs: [String] = []
    @Published var selectedCfg: String {
        didSet { UserDefaults.standard.set(selectedCfg, forKey: "ironcrown.selectedCfg") }
    }
    @Published var useMod: Bool = false
    @Published var cleanRebuild: Bool = false
    @Published var validation: GameInstallValidation
    @Published var hasCommandLineTools: Bool = true
    @Published var isBuilding: Bool = false
    @Published var progress: Double = 0
    @Published var stageText: String = "Ready to build"
    @Published var logText: String = ""
    @Published var buildError: String?

    // Mod installer extraction state
    @Published var isExtractingMod: Bool = false
    @Published var modExtractProgress: Double = 0
    @Published var modExtractStatus: String = ""
    @Published var modExtractError: String?

    // Diagnostic export state
    @Published var lastExportedDiagnosticURL: URL?
    @Published var diagnosticExportMessage: String?
    @Published var diagnosticExportError: String?

    private var gameProcess: Process?
    private var buildProcess: Process?
    private var buildTask: Task<Void, Never>?
    private var extractProcess: Process?
    private var extractTask: Task<Void, Never>?
    private var lastAnalyzedModKey: String = ""
    private var compatAnalysisTask: Task<Void, Never>?

    @Published private(set) var isPreparingESTW = false
    @Published private(set) var estwPreparationError: String?

    init() {
        AppConstants.migrateLegacyAppSupportIfNeeded()
        let loadedManifest = BuildManifest.load()
        self.manifest = loadedManifest
        let hasSavedSettings = FileManager.default.fileExists(atPath: AppConstants.launcherSettingsURL.path)
        var loadedSettings = LauncherSettings.load()
        if !hasSavedSettings, let loadedManifest, !loadedManifest.modDir.isEmpty {
            loadedSettings.launchMode = .mod
        }
        self.settings = loadedSettings

        let fm = FileManager.default
        let savedGame = UserDefaults.standard.string(forKey: "ironcrown.gameInputPath")
            ?? UserDefaults.standard.string(forKey: "builder.gameInputPath")
            ?? ""
        let savedMod = UserDefaults.standard.string(forKey: "ironcrown.modDirPath")
            ?? UserDefaults.standard.string(forKey: "builder.modDirPath")
            ?? ""
        let savedCfg = UserDefaults.standard.string(forKey: "ironcrown.selectedCfg")
            ?? UserDefaults.standard.string(forKey: "builder.selectedCfg")
            ?? ""

        var initialGame = !savedGame.isEmpty ? savedGame : (loadedManifest?.gameDir ?? "")
        var initialMod = !savedMod.isEmpty ? savedMod : (loadedManifest?.modDir ?? "")
        let initialCfg = !savedCfg.isEmpty ? savedCfg : (loadedManifest?.modCfg ?? "")

        if initialGame.isEmpty || !fm.fileExists(atPath: initialGame) {
            let parent = Bundle.main.bundleURL.deletingLastPathComponent().deletingLastPathComponent()
            let nearbyGame = parent.appendingPathComponent("Medieval II Total War").path
            if fm.fileExists(atPath: nearbyGame) {
                initialGame = nearbyGame
            }
        }
        if initialMod.isEmpty || !fm.fileExists(atPath: initialMod) {
            let parent = Bundle.main.bundleURL.deletingLastPathComponent().deletingLastPathComponent()
            let nearbyMod = parent.appendingPathComponent("The_Elder_Scrolls").path
            if fm.fileExists(atPath: nearbyMod) {
                initialMod = nearbyMod
            }
        }

        self.gameInputPath = initialGame
        self.modDirPath = initialMod
        self.selectedCfg = initialCfg
        self.validation = GameInstallValidation.validate(selectedPath: initialGame)

        refreshModConfigs()
        checkToolchain()

        if settings.launchMode == .mod,
           let custom = settings.customModDir, !custom.isEmpty,
           let exeURL = ModInstallerExtractor.detectInstaller(at: URL(fileURLWithPath: custom)),
           let cached = ModInstallerExtractor.findCachedExtraction(for: exeURL) {
            settings.customModDir = cached.path
            settings.customModCfg = ModDiscovery.discoverConfigs(in: cached.path).first ?? ""
        }
        refreshModCompatibility(force: true)
    }

    func refreshModCompatibility(force: Bool = false) {
        let dir = (settings.launchMode == .mod) ? activeModDir : ""
        let overlay = (settings.launchMode == .mod) ? activeOverlayDir : nil
        let key = "\(settings.launchMode.rawValue)|\(dir)|\(overlay ?? "")"
        if !force && key == lastAnalyzedModKey { return }
        lastAnalyzedModKey = key
        compatAnalysisTask?.cancel()

        guard !dir.isEmpty else {
            activeModCompatibility = nil
            return
        }
        var isDir: ObjCBool = false
        guard FileManager.default.fileExists(atPath: dir, isDirectory: &isDir), isDir.boolValue else {
            activeModCompatibility = nil
            return
        }

        compatAnalysisTask = Task { [weak self] in
            let report = await Task.detached(priority: .utility) {
                ModCompatibilityAnalyzer.analyze(modDir: dir, overlayDir: overlay)
            }.value
            guard !Task.isCancelled, let self else { return }
            if self.activeModDir == dir && self.activeOverlayDir == overlay && self.settings.launchMode == .mod {
                self.activeModCompatibility = report
            }
        }
    }

    var isEngineReady: Bool {
        FileManager.default.isExecutableFile(atPath: AppConstants.engineBinaryURL.path) && manifest != nil
    }

    var bundledVersion: String {
        Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? AppConstants.defaultVersion
    }

    var isEngineOutdated: Bool {
        guard isEngineReady, let manifest else { return false }
        return manifest.version != bundledVersion
    }

    var bundledSDKDirURL: URL? {
        guard let dir = Bundle.main.resourceURL?.appendingPathComponent("sdk", isDirectory: true),
              FileManager.default.fileExists(atPath: dir.appendingPathComponent("sdk-manifest.json").path) else {
            return nil
        }
        return dir
    }

    var hasBundledSDK: Bool {
        bundledSDKDirURL != nil
    }

    var isSDKReady: Bool {
        hasBundledSDK || FileManager.default.fileExists(atPath: AppConstants.sdkManifestURL(for: bundledVersion).path)
    }

    var portSourceRootURL: URL? {
        let fm = FileManager.default
        if let bundled = Bundle.main.resourceURL?.appendingPathComponent("port", isDirectory: true),
           fm.fileExists(atPath: bundled.appendingPathComponent("scripts/build-engine.sh").path) {
            return bundled
        }
        var cur = Bundle.main.bundleURL.deletingLastPathComponent()
        for _ in 0..<5 {
            if fm.fileExists(atPath: cur.appendingPathComponent("scripts/build-engine.sh").path) {
                return cur
            }
            cur = cur.deletingLastPathComponent()
        }
        return nil
    }

    var activeGameDir: String {
        manifest?.gameDir ?? validation.resolvedGameDir
    }

    var activeModDir: String {
        guard settings.launchMode == .mod else { return "" }
        if let custom = settings.customModDir, !custom.isEmpty {
            return custom
        }
        if let builtMod = manifest?.modDir, !builtMod.isEmpty {
            return builtMod
        }
        return modDirPath
    }

    var activeModCfg: String {
        guard settings.launchMode == .mod else { return "" }
        if let custom = settings.customModCfg, !custom.isEmpty {
            return custom
        }
        if !activeModDir.isEmpty && settings.customModDir != nil {
            return ModDiscovery.discoverConfigs(in: activeModDir).first ?? ""
        }
        if let builtCfg = manifest?.modCfg, !builtCfg.isEmpty {
            return builtCfg
        }
        return selectedCfg
    }

    var activeModDisplayName: String {
        if settings.launchMode == .vanilla || activeModDir.isEmpty {
            return "Medieval II: Total War (Base Game)"
        }
        let folder = URL(fileURLWithPath: activeModDir).lastPathComponent
        if folder == "The_Elder_Scrolls" {
            return "The Elder Scrolls: Total War"
        }
        return folder.replacingOccurrences(of: "_", with: " ")
    }

    var availableConfigsForActiveMod: [String] {
        ModDiscovery.discoverConfigs(in: activeModDir)
    }

    var activeModIsUnextractedInstaller: Bool {
        guard settings.launchMode == .mod, !activeModDir.isEmpty else { return false }
        return ModInstallerExtractor.detectInstaller(at: URL(fileURLWithPath: activeModDir)) != nil
    }

    func refreshModConfigs() {
        availableConfigs = ModDiscovery.discoverConfigs(in: modDirPath)
        if availableConfigs.isEmpty {
            selectedCfg = ""
        } else if !availableConfigs.contains(selectedCfg) {
            selectedCfg = availableConfigs[0]
        }
    }

    func checkToolchain() {
        let proc = Process()
        proc.executableURL = URL(fileURLWithPath: "/usr/bin/xcode-select")
        proc.arguments = ["-p"]
        let outPipe = Pipe()
        proc.standardOutput = outPipe
        proc.standardError = Pipe()
        do {
            try proc.run()
            proc.waitUntilExit()
            guard proc.terminationStatus == 0 else {
                hasCommandLineTools = false
                return
            }
            let data = outPipe.fileHandleForReading.readDataToEndOfFile()
            let devDir = String(data: data, encoding: .utf8)?
                .trimmingCharacters(in: .whitespacesAndNewlines) ?? ""
            let fm = FileManager.default
            let clangOK = fm.isExecutableFile(atPath: "/usr/bin/clang++")
                || (!devDir.isEmpty && fm.isExecutableFile(atPath: "\(devDir)/usr/bin/clang++"))
            let pyOK = fm.isExecutableFile(atPath: "/usr/bin/python3")
                || (!devDir.isEmpty && fm.isExecutableFile(atPath: "\(devDir)/usr/bin/python3"))
            hasCommandLineTools = !devDir.isEmpty && clangOK && pyOK
        } catch {
            hasCommandLineTools = false
        }
    }

    func installCommandLineTools() {
        let proc = Process()
        proc.executableURL = URL(fileURLWithPath: "/usr/bin/xcode-select")
        proc.arguments = ["--install"]
        try? proc.run()
    }

    func pickGameSource() {
        let panel = NSOpenPanel()
        panel.title = "Select Medieval II: Total War Folder or medieval2.exe"
        panel.canChooseDirectories = true
        panel.canChooseFiles = true
        panel.allowsMultipleSelection = false
        if let url = panel.runModal() == .OK ? panel.url : nil {
            gameInputPath = url.path
        }
    }

    func pickModFolder() {
        let panel = NSOpenPanel()
        panel.title = "Select Mod Folder or Installer (.exe)"
        panel.canChooseDirectories = true
        panel.canChooseFiles = true
        panel.allowsMultipleSelection = false
        if let url = panel.runModal() == .OK ? panel.url : nil {
            handleSelectedModURL(url, forSetup: true)
        }
    }

    func chooseModFolder() {
        let panel = NSOpenPanel()
        panel.title = "Select Mod Folder or Installer (.exe)"
        panel.canChooseDirectories = true
        panel.canChooseFiles = true
        panel.allowsMultipleSelection = false
        if panel.runModal() == .OK, let url = panel.url {
            handleSelectedModURL(url, forSetup: false)
        }
    }

    func handleSelectedModURL(_ url: URL, forSetup: Bool, autoLaunchAfterExtract: Bool = false) {
        guard !isExtractingMod else { return }
        modExtractError = nil

        if let exeURL = ModInstallerExtractor.detectInstaller(at: url) {
            if let cached = ModInstallerExtractor.findCachedExtraction(for: exeURL) {
                applyResolvedModDirectory(cached, forSetup: forSetup)
                if autoLaunchAfterExtract {
                    launchGame()
                }
                return
            }

            isExtractingMod = true
            modExtractProgress = 0.01
            modExtractStatus = "Starting extraction for \(exeURL.lastPathComponent)…"

            extractTask = Task { [weak self] in
                guard let self else { return }
                defer {
                    self.extractTask = nil
                    self.extractProcess = nil
                    self.isExtractingMod = false
                }

                do {
                    let extractedURL = try await ModInstallerExtractor.extract(
                        exeURL: exeURL,
                        onProcessStarted: { [weak self] proc in
                            Task { @MainActor [weak self] in
                                self?.extractProcess = proc
                            }
                        },
                        onProgress: { [weak self] pct, msg in
                            Task { @MainActor [weak self] in
                                self?.modExtractProgress = pct
                                self?.modExtractStatus = msg
                            }
                        }
                    )
                    self.applyResolvedModDirectory(extractedURL, forSetup: forSetup)
                    if autoLaunchAfterExtract {
                        self.isExtractingMod = false
                        self.launchGame()
                    }
                } catch is CancellationError {
                    self.modExtractStatus = "Mod extraction cancelled"
                } catch ModInstallerError.cancelled {
                    self.modExtractStatus = "Mod extraction cancelled"
                } catch {
                    self.modExtractError = error.localizedDescription
                }
            }
            return
        }

        var isDir: ObjCBool = false
        if FileManager.default.fileExists(atPath: url.path, isDirectory: &isDir), isDir.boolValue {
            applyResolvedModDirectory(url, forSetup: forSetup)
        } else {
            modExtractError = "\"\(url.lastPathComponent)\" is not a supported Inno Setup mod installer (.exe) or mod folder."
        }
    }

    func extractActiveModInstaller() {
        guard settings.launchMode == .mod, !activeModDir.isEmpty else { return }
        handleSelectedModURL(URL(fileURLWithPath: activeModDir), forSetup: false, autoLaunchAfterExtract: false)
    }

    private func applyResolvedModDirectory(_ url: URL, forSetup: Bool) {
        estwPreparationError = nil
        if forSetup {
            modDirPath = url.path
            useMod = true
        } else {
            settings.launchMode = .mod
            settings.customModDir = url.path
            settings.customModCfg = ModDiscovery.discoverConfigs(in: url.path).first ?? ""
        }
    }

    func cancelModExtraction() {
        extractTask?.cancel()
        extractProcess?.terminate()
    }

    func switchModFolder() {
        chooseModFolder()
    }

    func resetModToBuiltDefault() {
        estwPreparationError = nil
        settings.customModDir = nil
        settings.customModCfg = nil
    }

    func startEngineBuild() {
        guard !isBuilding else { return }
        guard validation.isValid else {
            buildError = "Please select a valid Medieval II: Total War install containing medieval2.exe and its DLLs."
            return
        }
        guard hasCommandLineTools else {
            buildError = "Apple Developer Tools are required to compile the lifted game executable. Click \"Install Apple Developer Tools\" above."
            return
        }
        guard let sourceRoot = portSourceRootURL else {
            buildError = "Engine build scripts (scripts/build-engine.sh) were not found."
            return
        }

        let buildScript = sourceRoot.appendingPathComponent("scripts/build-engine.sh")
        let engineDir = AppConstants.engineDir
        let gameDir = validation.resolvedGameDir
        let includeMod = useMod && !modDirPath.isEmpty
        let modDir = modDirPath
        let modCfg = selectedCfg
        let isClean = cleanRebuild
        let version = bundledVersion

        isBuilding = true
        buildError = nil
        progress = 0.02
        stageText = "Preparing native engine build…"
        logText = ""

        buildTask = Task { [weak self] in
            guard let self else { return }
            defer {
                self.buildTask = nil
                self.isBuilding = false
            }

            let sdkDir: URL
            if let bundledSDK = self.bundledSDKDirURL {
                sdkDir = bundledSDK
                self.logText.append("Using bundled Ironcrown SDK v\(version) at \(sdkDir.path)\n")
            } else if self.isSDKReady {
                sdkDir = AppConstants.sdkDir(for: version)
                self.logText.append("Using cached Ironcrown SDK v\(version) at \(sdkDir.path)\n")
            } else {
                do {
                    let sdkFetcher = GitHubUpdater(currentVersion: version)
                    sdkDir = try await sdkFetcher.downloadAndInstallSDK(forVersion: version) { [weak self] msg, pct in
                        self?.stageText = msg
                        self?.progress = pct
                        self?.logText.append("\(msg)\n")
                    }
                } catch is CancellationError {
                    self.stageText = "Build cancelled"
                    return
                } catch {
                    self.stageText = "SDK download failed"
                    self.buildError = "Could not download Ironcrown SDK from GitHub Releases: \(error.localizedDescription)"
                    self.logText.append("ERROR: \(error.localizedDescription)\n")
                    return
                }
            }

            if Task.isCancelled {
                self.stageText = "Build cancelled"
                return
            }

            var args = [
                buildScript.path,
                "--game-dir", gameDir,
                "--engine-dir", engineDir.path,
                "--source-root", sourceRoot.path,
                "--sdk-dir", sdkDir.path,
                "--version", version,
                isClean ? "--clean" : "--incremental"
            ]
            if includeMod {
                args.append(contentsOf: ["--mod-dir", modDir])
                if !modCfg.isEmpty {
                    args.append(contentsOf: ["--mod-cfg", modCfg])
                }
            }

            let exitCode = await self.runBuildProcess(args: args)
            if Task.isCancelled {
                self.stageText = "Build cancelled"
                return
            }
            if exitCode == 0 {
                self.progress = 1.0
                self.stageText = "Engine ready"
                self.manifest = BuildManifest.load()
                if includeMod {
                    self.settings.launchMode = .mod
                }
            } else if exitCode < 0 {
                self.stageText = "Build cancelled"
            } else {
                self.stageText = "Build failed (exit code \(exitCode))"
                self.buildError = "Build failed with exit code \(exitCode). Check the build log below."
            }
        }
    }

    private func runBuildProcess(args: [String]) async -> Int32 {
        await withCheckedContinuation { continuation in
            let proc = Process()
            proc.executableURL = URL(fileURLWithPath: "/bin/bash")
            proc.arguments = args
            let pipe = Pipe()
            proc.standardOutput = pipe
            proc.standardError = pipe
            self.buildProcess = proc

            pipe.fileHandleForReading.readabilityHandler = { [weak self] handle in
                let data = handle.availableData
                guard !data.isEmpty, let chunk = String(data: data, encoding: .utf8) else { return }
                Task { @MainActor [weak self] in
                    self?.consumeLogChunk(chunk)
                }
            }

            proc.terminationHandler = { [weak self] process in
                pipe.fileHandleForReading.readabilityHandler = nil
                Task { @MainActor [weak self] in
                    self?.buildProcess = nil
                    if process.terminationReason == .uncaughtSignal {
                        continuation.resume(returning: -1)
                    } else {
                        continuation.resume(returning: process.terminationStatus)
                    }
                }
            }

            do {
                try proc.run()
            } catch {
                pipe.fileHandleForReading.readabilityHandler = nil
                self.buildProcess = nil
                self.buildError = "Failed to launch build script: \(error.localizedDescription)"
                continuation.resume(returning: 1)
            }
        }
    }

    func cancelBuild() {
        buildTask?.cancel()
        buildProcess?.terminate()
    }

    private func consumeLogChunk(_ chunk: String) {
        logText.append(chunk)
        for rawLine in chunk.split(separator: "\n") {
            let line = String(rawLine)
            if line.hasPrefix("[STAGE 1/4]") {
                progress = 0.15
                stageText = line.replacingOccurrences(of: "[STAGE 1/4] ", with: "")
            } else if line.hasPrefix("[STAGE 2/4]") {
                progress = 0.40
                stageText = line.replacingOccurrences(of: "[STAGE 2/4] ", with: "")
            } else if line.hasPrefix("[STAGE 3/4]") {
                progress = 0.70
                stageText = line.replacingOccurrences(of: "[STAGE 3/4] ", with: "")
            } else if line.hasPrefix("[STAGE 4/4]") {
                progress = 0.90
                stageText = line.replacingOccurrences(of: "[STAGE 4/4] ", with: "")
            }
        }
    }

    private func dataResourceURL(_ filename: String) -> URL? {
        let fm = FileManager.default
        if let portData = portSourceRootURL?.appendingPathComponent("native-port/data/\(filename)"),
           fm.fileExists(atPath: portData.path) {
            return portData
        }
        if let resData = Bundle.main.resourceURL?.appendingPathComponent(filename),
           fm.fileExists(atPath: resData.path) {
            return resData
        }
        return nil
    }

    var activeModIsOriginalESTW: Bool { ESTWPackage.isOriginal(activeModDir) }

    var activeESTWEdition: ESTWEdition {
        let path = activeModDir
        guard !path.isEmpty else { return .original }
        if ESTWPackage.isEnhanced(URL(fileURLWithPath: path, isDirectory: true)) { return .enhanced }
        return activeModIsOriginalESTW ? settings.estwEdition : .original
    }

    var activeOverlayDir: String? {
        switch activeESTWEdition {
        case .original:
            return nil
        case .unofficialPatch:
            guard let patch = estwFolder(.unofficialPatch), ESTWAddOn.unofficialPatch.matches(patch) else {
                return nil
            }
            return patch.path
        case .enhanced:
            return estwFolder(.enhancedUpdate)?.path
        }
    }

    func estwFolder(_ addOn: ESTWAddOn) -> URL? {
        let selected: String?
        switch addOn {
        case .unofficialPatch: selected = settings.estwUnofficialPatch
        case .enhancedUpdate:
            if activeEnhancedUpdateMerged { return nil }
            selected = settings.estwEnhancedUpdate
        }
        if let selected {
            let url = URL(fileURLWithPath: selected, isDirectory: true)
            if addOn.matches(url) { return url }
        }
        guard addOn != .enhancedUpdate else { return nil }
        let nearby = nearbyESTWFolder(addOn)
        return addOn.matches(nearby) ? nearby : nil
    }

    private func nearbyESTWFolder(_ addOn: ESTWAddOn) -> URL {
        let parent = URL(fileURLWithPath: activeModDir, isDirectory: true)
            .deletingLastPathComponent()
        for name in addOn.nearbyFolderNames {
            let candidate = parent.appendingPathComponent(name, isDirectory: true)
            if addOn.matches(candidate) { return candidate }
        }
        return parent.appendingPathComponent(addOn.nearbyFolderNames[0], isDirectory: true)
    }

    func chooseESTWFolder(_ addOn: ESTWAddOn) {
        let panel = NSOpenPanel()
        panel.message = "Choose the extracted \(addOn.label) folder."
        panel.canChooseFiles = false
        panel.canChooseDirectories = true
        let nearby = nearbyESTWFolder(addOn)
        panel.directoryURL = estwFolder(addOn)
            ?? (addOn.matches(nearby) ? nearby : nearby.deletingLastPathComponent())
        guard panel.runModal() == .OK, let url = panel.url else { return }
        guard addOn.matches(url) else {
            estwPreparationError = "Choose the extracted \(addOn.label) folder containing its data folder."
            return
        }
        switch addOn {
        case .unofficialPatch: settings.estwUnofficialPatch = url.path
        case .enhancedUpdate: settings.estwEnhancedUpdate = url.path
        }
        estwPreparationError = nil
    }

    func selectESTWEdition(_ edition: ESTWEdition) {
        settings.estwEdition = edition
        estwPreparationError = nil
    }

    func removeESTWUpdate() {
        settings.estwEnhancedUpdate = nil
        estwPreparationError = nil
    }

    /// Whether the v2.02 update was already merged into the active Tamriel Enhanced folder.
    var activeEnhancedUpdateMerged: Bool {
        let path = URL(fileURLWithPath: activeModDir).standardizedFileURL.path
        return activeESTWEdition == .enhanced && settings.estwMergedEnhancedMods.contains(path)
    }

    /// Moves the selected v2.02 update into the Tamriel Enhanced folder itself.
    func mergeESTWUpdate() {
        guard !isPreparingESTW, activeESTWEdition == .enhanced,
              let update = estwFolder(.enhancedUpdate) else { return }
        estwPreparationError = nil
        let mod = URL(fileURLWithPath: activeModDir, isDirectory: true)
        isPreparingESTW = true
        Task {
            defer { isPreparingESTW = false }
            do {
                try await Task.detached(priority: .userInitiated) {
                    try ESTWMerge.mergeEnhancedUpdate(update, into: mod)
                }.value
                settings.estwEnhancedUpdate = nil
                let path = mod.standardizedFileURL.path
                if !settings.estwMergedEnhancedMods.contains(path) {
                    settings.estwMergedEnhancedMods.append(path)
                }
            } catch {
                estwPreparationError = "Merge failed: \(error.localizedDescription)"
            }
        }
    }

    func prepareESTWExport() {
        guard !isPreparingESTW else { return }
        estwPreparationError = nil
        let activeMod = URL(fileURLWithPath: activeModDir, isDirectory: true)
        let package: ESTWPackage
        switch activeESTWEdition {
        case .original:
            return
        case .unofficialPatch:
            guard let patch = estwFolder(.unofficialPatch), ESTWAddOn.unofficialPatch.matches(patch) else {
                estwPreparationError = "Choose the extracted Unofficial Patch folder first."
                return
            }
            package = .unofficialPatch(original: activeMod, patch: patch)
        case .enhanced:
            package = .enhanced(mod: activeMod, update: estwFolder(.enhancedUpdate))
        }

        let panel = NSOpenPanel()
        panel.message = "Choose where Ironcrown should create the prepared mod folder."
        panel.prompt = "Prepare Here"
        panel.canChooseFiles = false
        panel.canChooseDirectories = true
        panel.canCreateDirectories = true
        panel.directoryURL = FileManager.default.urls(for: .downloadsDirectory, in: .userDomainMask).first
        guard panel.runModal() == .OK, let destination = panel.url else { return }

        let game = activeGameDir.isEmpty ? nil : URL(fileURLWithPath: activeGameDir, isDirectory: true)
        isPreparingESTW = true
        Task {
            defer { isPreparingESTW = false }
            do {
                let prepared = try await Task.detached(priority: .userInitiated) {
                    try package.prepare(in: destination, protecting: game)
                }.value
                NSWorkspace.shared.activateFileViewerSelecting([prepared])
            } catch {
                estwPreparationError = error.localizedDescription
            }
        }
    }

    func switchToExtendedModeAndLaunch() {
        settings.compatibilityMode = .extended
        pendingExtendedModeConfirmation = false
        launchGame(bypassCompatibilityPrompt: true)
    }

    func launchGame(bypassCompatibilityPrompt: Bool = false) {
        guard !isRunning && !isBuilding && !isExtractingMod && !isPreparingESTW else { return }
        if !activeESTWEdition.launchesNatively {
            prepareESTWExport()
            return
        }
        launchError = nil

        let gameDir = activeGameDir
        guard !gameDir.isEmpty, FileManager.default.fileExists(atPath: gameDir) else {
            launchError = "Game directory not found: \(gameDir)"
            return
        }

        let engineURL = AppConstants.engineBinaryURL
        guard FileManager.default.isExecutableFile(atPath: engineURL.path) else {
            launchError = "Native engine not built yet. Open the Setup tab to build it."
            return
        }

        if settings.launchMode == .mod && activeModDir.isEmpty {
            launchError = "Choose a mod folder or switch Launch Target to Base Game (Vanilla)."
            return
        }

        if !bypassCompatibilityPrompt && settings.launchMode == .mod && settings.compatibilityMode == .standard {
            let report = activeModCompatibility ?? ModCompatibilityAnalyzer.analyze(modDir: activeModDir, overlayDir: activeOverlayDir)
            activeModCompatibility = report
            if report.requiresExtendedMode {
                pendingExtendedModeConfirmation = true
                return
            }
        }

        if settings.launchMode == .mod,
           let exeURL = ModInstallerExtractor.detectInstaller(at: URL(fileURLWithPath: activeModDir)) {
            if let cached = ModInstallerExtractor.findCachedExtraction(for: exeURL) {
                applyResolvedModDirectory(cached, forSetup: false)
            } else {
                handleSelectedModURL(exeURL, forSetup: false, autoLaunchAfterExtract: true)
                return
            }
        }

        var args: [String] = [gameDir]
        let modDir = activeModDir
        let updatePath: String?
        switch activeESTWEdition {
        case .original:
            updatePath = nil
        case .unofficialPatch:
            guard let patch = estwFolder(.unofficialPatch), ESTWAddOn.unofficialPatch.matches(patch) else {
                launchError = "Choose the extracted Unofficial Patch folder first, or switch Elder Scrolls Edition back to Original."
                return
            }
            updatePath = patch.path
        case .enhanced:
            updatePath = estwFolder(.enhancedUpdate)?.path
        }
        let overlaySavesDir: URL? = (activeESTWEdition == .unofficialPatch)
            ? AppConstants.appSupportDir
                .appendingPathComponent("saves", isDirectory: true)
                .appendingPathComponent("The_Elder_Scrolls_UP", isDirectory: true)
            : nil
        if !modDir.isEmpty {
            let modFolderName = URL(fileURLWithPath: modDir).lastPathComponent
            let cfg = activeModCfg
            do {
                try ensureOverlayModSymlink(modDir: modDir, modFolderName: modFolderName, updateDir: updatePath, savesDir: overlaySavesDir)
                if !cfg.isEmpty,
                   let declaredName = ModDiscovery.declaredModFolderName(in: modDir, cfgFile: cfg),
                   declaredName.caseInsensitiveCompare(modFolderName) != .orderedSame {
                    try ensureOverlayModSymlink(modDir: modDir, modFolderName: declaredName, updateDir: updatePath, savesDir: overlaySavesDir)
                }
            } catch {
                launchError = "Failed to link mod in overlay: \(error.localizedDescription)"
                return
            }
            if !cfg.isEmpty {
                args.append("@mods/\(modFolderName)/\(cfg)")
            } else {
                args.append("--features.mod=mods/\(modFolderName)")
            }
        }

        let extra = settings.extraArgs
            .split(whereSeparator: { $0.isWhitespace })
            .map(String.init)
        args.append(contentsOf: extra)

        var env = ProcessInfo.processInfo.environment
        env["MFMTW_WASD"] = settings.wasdCamera ? "1" : "0"
        env["MFMTW_COMPAT_MODE"] = settings.compatibilityMode.rawValue
        env["MFMTW_CMD_DRAG"] = settings.cmdDragFormation ? "1" : "0"
        env["MFMTW_DRAG_ROTATE_OPTION"] = settings.dragRotateWithOption ? "1" : "0"
        env["MFMTW_CAMPAIGN_ROTATE_CAMERA"] = settings.campaignRotateCamera ? "1" : "0"
        env["MFMTW_UNIVERSAL_ARMOUR"] = settings.universalArmourUpgrades ? "1" : "0"
        env["MFMTW_POP_ON_DISBAND"] = settings.populationOnDisband ? "1" : "0"
        env["MFMTW_NO_EVENT_CUTSCENES"] = settings.disableBattleCutscenes ? "1" : "0"
        env["MFMTW_UNLIMITED_MEN"] = settings.unlimitedReinforcements ? "1" : "0"
        env["MFMTW_BATTLE_SPEED_12X"] = settings.battleSpeed12x ? "1" : "0"
        env["MFMTW_CLEAR_FORMATION_MARKERS"] = settings.clearFormationMarkers ? "1" : "0"
        env["MFMTW_RUN_DEFAULT"] = settings.runByDefault ? "1" : "0"
        env["MFMTW_EXPANDED_CONSOLE"] = settings.expandedConsole ? "1" : "0"
        env["MFMTW_HEALTH_BARS"] = settings.unitHealthBars ? "1" : "0"
        env["MFMTW_OWNED_TERRITORY_VISION"] = settings.ownedTerritoryVision ? "1" : "0"
        env["MFMTW_IMPROVED_CAMERA"] = settings.improvedCamera ? "1" : "0"
        env["MFMTW_IMPROVED_CAMPAIGN_AI"] = settings.improvedCampaignAI ? "1" : "0"
        if settings.improvedCampaignAI,
           let xmlURL = dataResourceURL("descr_campaign_ai_db_improved.xml") {
            env["MFMTW_CAMPAIGN_AI_XML"] = xmlURL.path
        } else {
            env.removeValue(forKey: "MFMTW_CAMPAIGN_AI_XML")
        }
        env["MFMTW_IMPROVED_BATTLE_AI"] = settings.improvedBattleAI ? "1" : "0"
        if settings.improvedBattleAI,
           let formURL = dataResourceURL("descr_formations_ai_improved.txt"),
           let pathURL = dataResourceURL("descr_pathfinding_improved.txt") {
            env["MFMTW_FORMATIONS_AI_TXT"] = formURL.path
            env["MFMTW_PATHFINDING_TXT"] = pathURL.path
        } else {
            env.removeValue(forKey: "MFMTW_FORMATIONS_AI_TXT")
            env.removeValue(forKey: "MFMTW_PATHFINDING_TXT")
        }
        env["MFMTW_EASY_NIGHTFIGHT"] = settings.easyNightFight ? "1" : "0"
        if !modDir.isEmpty {
            if updatePath != nil {
                let modFolderName = URL(fileURLWithPath: modDir).lastPathComponent
                let overlayURL = AppConstants.appSupportDir
                    .appendingPathComponent("install", isDirectory: true)
                    .appendingPathComponent("mods", isDirectory: true)
                    .appendingPathComponent(modFolderName, isDirectory: true)
                env["MFMTW_MOD_DIR"] = overlayURL.path
            } else {
                env["MFMTW_MOD_DIR"] = modDir
            }
        } else {
            env.removeValue(forKey: "MFMTW_MOD_DIR")
        }
        env["MFMTW_GARRISONS"] = settings.autoGarrisons ? "1" : "0"
        env["MFMTW_GARRISON_SCOPE"] = settings.garrisonScope.rawValue
        env["MFMTW_REPLENISH"] = settings.replenishEnabled ? String(settings.replenish.rawValue) : "0"
        env["MFMTW_REPLENISH_SCOPE"] = settings.replenishScope.rawValue
        env["MFMTW_FPS_OVERLAY"] = settings.showFpsOverlay ? "1" : "0"
        if let iconURL = Bundle.main.url(forResource: "AppIcon", withExtension: "icns") {
            env["MFMTW_APP_ICON"] = iconURL.path
        } else {
            env.removeValue(forKey: "MFMTW_APP_ICON")
        }
        let isLegacyEngineBinary = AppConstants.engineBinaryURL.lastPathComponent == "mod_for_mac_tw"
        let setRuntimeEnv: (String, String?) -> Void = { suffix, value in
            let primaryKey = "IRONCROWN-TW_\(suffix)"
            let legacyKey = "MOD-FOR-MAC-TW_\(suffix)"
            if let value {
                env[primaryKey] = value
                if isLegacyEngineBinary {
                    env[legacyKey] = value
                } else {
                    env.removeValue(forKey: legacyKey)
                }
            } else {
                env.removeValue(forKey: primaryKey)
                env.removeValue(forKey: legacyKey)
            }
        }
        if settings.frameLimit != .off {
            setRuntimeEnv("FPS_LIMIT", settings.frameLimit.rawValue)
        } else {
            setRuntimeEnv("FPS_LIMIT", nil)
        }
        let effectiveVsync = (settings.frameLimit != .off) && settings.vsync
        setRuntimeEnv("VSYNC", effectiveVsync ? "1" : "0")
        setRuntimeEnv("FULLSCREEN", settings.displayMode.rawValue)
        setRuntimeEnv("AA", settings.postAA ? "1" : "0")
        if settings.anisotropy > 0 {
            setRuntimeEnv("ANISO", String(settings.anisotropy))
        } else {
            setRuntimeEnv("ANISO", nil)
        }
        env.removeValue(forKey: "RECOMP_TEX_UPSCALE")
        env.removeValue(forKey: "RECOMP_TEX_UPSCALE_MB")
        switch settings.textureQuality {
        case .original:
            env.removeValue(forKey: "RECOMP_LOD_BIAS")
        case .sharp:
            env["RECOMP_LOD_BIAS"] = "-0.5"
        }
        setRuntimeEnv("GFX", settings.graphicsBackend.rawValue)
        if settings.graphicsBackend == .metal {
            env["RECOMP_REVERSED_Z"] = "0"
        } else {
            env.removeValue(forKey: "RECOMP_REVERSED_Z")
        }
        env.removeValue(forKey: "RECOMP_UPSCALER")
        env.removeValue(forKey: "RECOMP_RENDER_SCALE")
        if settings.diagnosticLogging {
            env["MFMTW_DIAGNOSTIC_LOG"] = "1"
            setRuntimeEnv("FPS_REPORT", "5")
            env["MFMTW_INPUT_LOG"] = "1"
            setRuntimeEnv("INPUT_TRACE", "1")
        } else {
            env.removeValue(forKey: "MFMTW_DIAGNOSTIC_LOG")
            if settings.fpsLogReport {
                setRuntimeEnv("FPS_REPORT", "5")
            } else {
                setRuntimeEnv("FPS_REPORT", nil)
            }
            if settings.inputTrace {
                env["MFMTW_INPUT_LOG"] = "1"
                setRuntimeEnv("INPUT_TRACE", "1")
            } else {
                env.removeValue(forKey: "MFMTW_INPUT_LOG")
                setRuntimeEnv("INPUT_TRACE", nil)
            }
        }
        if settings.runtimeTrace {
            env["MFMTW_TRACE"] = "1"
        } else {
            env.removeValue(forKey: "MFMTW_TRACE")
        }

        let scopedPrefixes = ["MFMTW_", "IRONCROWN-TW_", "MOD-FOR-MAC-TW_", "RECOMP_"]
        let scopedEnv = env.filter { key, _ in
            scopedPrefixes.contains { key.hasPrefix($0) }
        }
        let isoFmt = ISO8601DateFormatter()
        isoFmt.formatOptions = [.withInternetDateTime]
        let launchedAt = isoFmt.string(from: Date())
        let launchContext = LastLaunchContext(
            launchedAt: launchedAt,
            appVersion: bundledVersion,
            engineVersion: manifest?.version ?? "unknown",
            engineBinary: engineURL.path,
            launchMode: settings.launchMode.rawValue,
            gameDir: gameDir,
            modDir: modDir,
            modCfg: modDir.isEmpty ? "" : activeModCfg,
            arguments: args,
            diagnosticLogging: settings.diagnosticLogging,
            graphicsBackend: settings.graphicsBackend.rawValue,
            displayMode: settings.displayMode.rawValue,
            frameLimit: settings.frameLimit.rawValue,
            environment: scopedEnv
        )
        launchContext.save()

        let logURL = AppConstants.appSupportDir.appendingPathComponent("latest-launch.log")
        try? FileManager.default.createDirectory(at: AppConstants.appSupportDir, withIntermediateDirectories: true)
        let headerLines = [
            "=== Ironcrown Launch ===",
            "Timestamp (UTC): \(launchedAt)",
            "App Version: \(bundledVersion) | Built Engine Version: \(manifest?.version ?? "unknown")",
            "Mode: \(settings.launchMode.rawValue) | Compatibility: \(settings.compatibilityMode.rawValue) | Diagnostic Logging: \(settings.diagnosticLogging ? "ON" : "off")",
            "Binary: \(engineURL.path)",
            "Game Dir: \(gameDir)",
            "Mod Dir: \(modDir.isEmpty ? "(none)" : modDir)",
            "Mod Cfg: \((modDir.isEmpty || activeModCfg.isEmpty) ? "(none)" : activeModCfg)",
            "Args: \(args.joined(separator: " "))",
            "========================",
            ""
        ].joined(separator: "\n")
        try? headerLines.write(to: logURL, atomically: true, encoding: .utf8)
        let logHandle = try? FileHandle(forWritingTo: logURL)
        _ = try? logHandle?.seekToEnd()

        let proc = Process()
        proc.executableURL = engineURL
        proc.arguments = args
        proc.environment = env
        if let logHandle {
            proc.standardOutput = logHandle
            proc.standardError = logHandle
        }

        settings.save()
        isRunning = true
        gameProcess = proc

        do {
            try proc.run()
            try? logHandle?.close()
            NSApplication.shared.terminate(nil)
        } catch {
            try? logHandle?.close()
            gameProcess = nil
            isRunning = false
            launchError = "Failed to launch game: \(error.localizedDescription)"
        }
    }

    private func ensureOverlayModSymlink(modDir: String, modFolderName: String, updateDir: String? = nil, savesDir: URL? = nil) throws {
        let modsDir = AppConstants.appSupportDir
            .appendingPathComponent("install", isDirectory: true)
            .appendingPathComponent("mods", isDirectory: true)
        let linkURL = modsDir.appendingPathComponent(modFolderName, isDirectory: true)
        let modURL = URL(fileURLWithPath: modDir, isDirectory: true)
        let updateURL = updateDir.flatMap { $0.isEmpty ? nil : URL(fileURLWithPath: $0, isDirectory: true) }
        try ModOverlay.syncModEntry(modDir: modURL, updateDir: updateURL, savesDir: savesDir, at: linkURL)

        let fm = FileManager.default
        let writeModDir = AppConstants.appSupportDir
            .appendingPathComponent("install-writes", isDirectory: true)
            .appendingPathComponent("mods", isDirectory: true)
            .appendingPathComponent(modFolderName, isDirectory: true)
        let sourceMarker = writeModDir.appendingPathComponent(".ironcrown-source")
        let normalizedMod = modURL.standardizedFileURL.path
        let normalizedUpdate = updateURL?.standardizedFileURL.path ?? ""
        let fingerprint = "\(normalizedMod)|\(normalizedUpdate)"
        let existingFingerprint = try? String(contentsOf: sourceMarker, encoding: .utf8)
        let writeDataDir = writeModDir.appendingPathComponent("data", isDirectory: true)
        if existingFingerprint != fingerprint {
            if fm.fileExists(atPath: writeDataDir.path) {
                try? fm.removeItem(at: writeDataDir)
            }
            try? fm.createDirectory(at: writeModDir, withIntermediateDirectories: true)
            try? fingerprint.write(to: sourceMarker, atomically: true, encoding: .utf8)
        }
    }

    func openAppSupportSubfolder(_ name: String?) {
        let url = name.map { AppConstants.appSupportDir.appendingPathComponent($0, isDirectory: true) }
            ?? AppConstants.appSupportDir
        try? FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
        NSWorkspace.shared.open(url)
    }

    func openLatestLog() {
        let logURL = AppConstants.appSupportDir.appendingPathComponent("latest-launch.log")
        if FileManager.default.fileExists(atPath: logURL.path) {
            NSWorkspace.shared.open(logURL)
        } else {
            openAppSupportSubfolder(nil)
        }
    }

    func exportDiagnosticLog() {
        diagnosticExportError = nil
        do {
            let url = try DiagnosticReportExporter.exportReport(
                bundledVersion: bundledVersion,
                bundledSDKDir: bundledSDKDirURL,
                settings: settings,
                manifest: manifest,
                buildLog: logText,
                activeGameDir: activeGameDir,
                activeModDir: activeModDir,
                activeModCfg: activeModCfg
            )
            lastExportedDiagnosticURL = url
            diagnosticExportMessage = "Exported \(url.lastPathComponent)"
            NSWorkspace.shared.activateFileViewerSelecting([url])
        } catch {
            diagnosticExportMessage = nil
            diagnosticExportError = "Failed to export diagnostic log: \(error.localizedDescription)"
        }
    }

    func revealExportedDiagnosticLog() {
        if let url = lastExportedDiagnosticURL, FileManager.default.fileExists(atPath: url.path) {
            NSWorkspace.shared.activateFileViewerSelecting([url])
        } else {
            openAppSupportSubfolder("diagnostics")
        }
    }

    func copyExportedDiagnosticPath() {
        guard let url = lastExportedDiagnosticURL else { return }
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString(url.path, forType: .string)
    }
}
